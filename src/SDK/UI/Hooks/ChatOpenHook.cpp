#include "ChatOpenHook.hpp"

#include "Framework/Hook.hpp"
#include "Framework/Log.hpp"
#include "Framework/Memory.hpp"

#include <windows.h>

#include <atomic>

namespace mc::chatopen {

namespace {

// sub_1402149C0 (chat) y sub_1402148F0 (comando) solo validan y delegan la
// apertura en otra rutina: no tocan estado propio antes de crear la pantalla,
// asi que devolver 0 no deja al cliente a medio camino.
constexpr uintptr_t kOpenChatScreen = 0x2149C0;
constexpr uintptr_t kOpenCommandChatScreen = 0x2148F0;

std::atomic<bool> g_armed{false};
std::atomic<bool> g_installed{false};
std::atomic<int> g_request{0};

// Firma laxa a proposito: solo el primer argumento esta confirmado. Reenviar
// rcx/rdx/r8 tal cual mantiene al original intacto cuando no interceptamos.
using OpenFn = char(__fastcall*)(void*, void*, void*);

OpenFn g_origChat = nullptr;
OpenFn g_origCommand = nullptr;

char __fastcall detourChat(void* a, void* b, void* c)
{
    if (g_armed.load(std::memory_order_relaxed))
    {
        g_request.store((int)Request::Chat, std::memory_order_relaxed);
        return 0;
    }

    __try
    {
        return g_origChat ? g_origChat(a, b, c) : (char)0;
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        return 0;
    }
}

char __fastcall detourCommand(void* a, void* b, void* c)
{
    if (g_armed.load(std::memory_order_relaxed))
    {
        g_request.store((int)Request::Command, std::memory_order_relaxed);
        return 0;
    }

    __try
    {
        return g_origCommand ? g_origCommand(a, b, c) : (char)0;
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        return 0;
    }
}

} // namespace

void setArmed(bool armed)
{
    g_armed.store(armed, std::memory_order_relaxed);
    if (!armed)
        g_request.store(0, std::memory_order_relaxed);
}

bool armed()
{
    return g_armed.load(std::memory_order_relaxed);
}

Request consume()
{
    const int v = g_request.exchange(0, std::memory_order_relaxed);
    if (v < 0 || v > 2)
        return Request::None;
    return (Request)v;
}

bool install()
{
    if (g_installed.load())
        return true;

    void* target = (void*)mem::resolve(kOpenChatScreen);
    if (!target || !mem::isReadable((uintptr_t)target, 8))
    {
        MC_LOG_ERROR("[Chat] chat screen RVA 0x%llX not resolved",
                     (unsigned long long)kOpenChatScreen);
        return false;
    }

    if (!hook::create(target, (void*)&detourChat, (void**)&g_origChat))
        return false;

    void* targetCmd = (void*)mem::resolve(kOpenCommandChatScreen);
    if (targetCmd && mem::isReadable((uintptr_t)targetCmd, 8) &&
        hook::create(targetCmd, (void*)&detourCommand, (void**)&g_origCommand))
    {
        MC_LOG("[Chat] vanilla chat/command screens intercepted");
    }
    else
    {
        MC_LOG_ERROR("[Chat] command screen RVA 0x%llX not intercepted",
                     (unsigned long long)kOpenCommandChatScreen);
    }

    g_installed.store(true);
    return true;
}

void uninstall()
{
    if (!g_installed.load())
        return;

    g_armed.store(false);
    hook::remove((void*)mem::resolve(kOpenChatScreen));
    hook::remove((void*)mem::resolve(kOpenCommandChatScreen));
    g_installed.store(false);
}

}
