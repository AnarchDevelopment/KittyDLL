<div align="center">

<img src="assets/RepoBG.png" alt="KittyDLL banner" width="100%" />

# KittyDLL

**A legit utility mod for Minecraft: Windows 10 Edition — Bedrock `0.15.10.0` (x64, DX11).**

[![C++20](https://img.shields.io/badge/C%2B%2B-20-00599C?style=flat-square&logo=c%2B%2B&logoColor=white)](https://en.cppreference.com/w/cpp/20)
[![DirectX 11](https://img.shields.io/badge/DirectX-11-68217A?style=flat-square)](https://learn.microsoft.com/windows/win32/direct3d11/dx-graphics-overviews)
[![Bedrock](https://img.shields.io/badge/Bedrock-0.15.10.0-3C8527?style=flat-square)](https://www.minecraft.net/)
[![Windows](https://img.shields.io/badge/Windows-10%2F11%20x64-0078D6?style=flat-square&logo=windows&logoColor=white)](https://www.microsoft.com/windows)
[![CMake](https://img.shields.io/badge/CMake-3.25%2B-064F8C?style=flat-square&logo=cmake&logoColor=white)](https://cmake.org/)
[![License](https://img.shields.io/badge/License-ADPSL--1.1-red?style=flat-square)](LICENSE)
[![Version](https://img.shields.io/badge/Version-1.1.0-brightgreen?style=flat-square)](#)

</div>

---

## Overview

**KittyDLL** is an injected DirectX 11 overlay and module framework for **Minecraft: Windows 10 Edition (Bedrock) build `0.15.10.0`**. It provides a glass-styled in-game menu, a HUD editor, keybind management and named configs — all built on a game SDK pinned to that exact build.

The client is deliberately **legit-only**. It does not ship combat or movement exploits: no reach, hitbox, knockback, criticals, timer, velocity or fly. Everything here is HUD, cosmetics, quality-of-life and social/utility tooling that a player could reasonably want while still playing the game normally.

> **Scripting:** KittyDLL ships without the Luau runtime and does not execute scripts. For scripting, the original **AzyreDLL** version is the recommended build — not KittyDLL.

> **Disclaimer:** KittyDLL is intended for educational and research purposes. Use it at your own risk and in compliance with the terms of service of any platform you connect to. The SDK reads build-specific offsets, so it only works on Bedrock `0.15.10.0`.

---

## Table of Contents

- [Overview](#overview)
- [Feature Highlights](#feature-highlights)
- [Interface](#interface)
- [Modules](#modules)
- [Dot-Commands](#dot-commands)
- [Project Structure](#project-structure)
- [Building](#building)
- [Configuration & Files](#configuration--files)
- [Legit Policy](#legit-policy)
- [License](#license)

---

## Feature Highlights

| Area | What you get |
|------|--------------|
| **Overlay** | DirectX 11 Present hook, ImGui menu and HUD drawn over the game, GPU-accurate acrylic/glass blur |
| **Modules** | 38 self-contained modules with per-module settings sheets, keybinds and animated toggles |
| **HUD** | Editable HUD layout (drag + scale handle), positions persisted to `hud.json` |
| **Themes** | Presets including the default **Kitty and Amatayakul** red→pink gradient, plus per-element colour control |
| **Configs** | Named presets saved to the client folder, created/loaded/deleted from the Configs tab |
| **Diagnostics** | Rolling file log, module error isolation, FPS and game-state readouts in the Info tab |

---

## Interface

One style only — **Regular** — ported from the legacy KittyDLL UI:

- Header with the `Amatayakul │ Kitty` logo row and the `Modules` / `Configs` / `Info` tabs.
- Module grid with per-module icon, search box, settings gear and gradient toggle switch.
- Settings sheets, config panels and HUD widgets share the same translucent card treatment.
- A one-shot loading splash with fade in/out and a `KittyDLL loaded!` greeting on inject.

Press **INSERT** to toggle the menu. Right-click a module card to bind a key. With the menu open the HUD can be dragged and scaled in place.

---

## Modules

Registered statically with `MC_REGISTER_MODULE`; lifecycle hooks (`onEnable`, `onTick`, `onFrame`, `onRender`, `onShutdown`) are guarded so a faulty module is disabled instead of taking the process down.

### Movement (1)

| Module | Description |
|--------|-------------|
| **AutoSprint** | Automatically sprints |

### Visuals (26)

| Module | Description |
|--------|-------------|
| **AmbientParticles** | Ambient particles floating around you |
| **Animations** | Swing timing, item transforms and the sword block pose |
| **ArrayList** | On-screen list of enabled modules (multiple styles) |
| **Cosmetics** | Wings and halo on players |
| **Crosshair** | Custom crosshair |
| **FreeLook** | Look around while keeping the player facing unchanged |
| **FullBright** | Maximum brightness in dark areas |
| **HUD** | On-screen player statistics |
| **Keystrokes** | Animated WASD/mouse key display — modern or legacy style, with CPS and X/U click counting |
| **MotionBlur** | Ghost-frame motion blur |
| **NameProtect** | Replaces your name in-game (streaming-friendly) |
| **NameTags** | Floating name tags with health |
| **NoHurtCam** | Disables the hurt camera shake |
| **Notifications** | On-screen notifications |
| **PlaceHighlights** | Fading highlight on blocks you place |
| **PlayerList** | TAB-style player overlay with heads, health bars and gradient highlighting |
| **PotionHUD** | Animated active-effects display with effect sprites |
| **Radar** | 2D radar with nearby players and friends |
| **SessionStats** | Session statistics panel |
| **Spotify** | "Now playing" widget (OAuth + album art) |
| **TargetHUD** | Information card for the last player you hit |
| **Trail** | Leaves a trail behind the player |
| **Trajectories** | Predicts the arc of a thrown/held projectile |
| **Watermark** | Client watermark (KittyDLL Mode, Solstice, Rise) |
| **Waypoints** | Saveable points of interest with per-server profiles and labels |
| **Zoom** | Smooth scroll-adjustable zoom |

### Misc (9)

| Module | Description |
|--------|-------------|
| **AntiAFK** | Prevents inactivity kicks |
| **AntiBot** | Filters bots/NPCs/holograms from player lists |
| **Friends** | Friend list management (middle-click to toggle) |
| **IRC** | In-game bridge to an IRC channel |
| **Killsults** | Sends a message after every kill detected nearby |
| **PlayerNotifier** | Join/leave/death/under-attack alerts |
| **SkinStealer** | Saves loaded player skins as PNG files |
| **Spammer** | Chat message rotation |
| **UnlockFPS** | Removes the frame rate cap |

### Interface (2)

| Module | Description |
|--------|-------------|
| **Interface** | Appearance settings (theme preset, accent colours, font, rounding, spacing, splash) |
| **Chat** | Replaces the vanilla chat with a custom history panel |

---

## Dot-Commands

Entered in chat with a configurable prefix (default `.`):

| Command | Description |
|---------|-------------|
| `.bind <module> <key>` | Bind a key to a module |
| `.binds` | List all active keybinds |
| `.config <save\|load\|list> [name]` | Manage configuration presets |
| `.friend <add\|remove\|list> [name]` | Manage the friend list |
| `.help` | Show available commands |
| `.irc <join\|leave\|msg\|nick>` | IRC bridge control |
| `.prefix <char>` | Change the command prefix |
| `.skin steal <player\|all>` | Save loaded player skins as PNGs |
| `.toggle <module>` | Toggle a module on/off |

---

## Project Structure

```
Base/
├── build.ps1              PowerShell build (CMake configure + build, DLL-lock handling)
├── CMakeLists.txt         Build definition, FetchContent dependencies
├── resources/             RC file, UI PNGs (logos, backgrounds, module icons)
├── src/
│   ├── Commands/          Dot-commands (bind, binds, config, friend, help, irc, prefix, skin, toggle)
│   ├── Config/            JSON configuration, presets, global settings, base-directory resolution
│   ├── Features/          ECS, friends, bot filter, smoothing, raycasting, world chunks, HUD registry
│   ├── Framework/         Hooking, memory, logging, math, sound, compat layer
│   ├── GUI/               Menu (Regular style), widgets, theme, splash
│   ├── Input/             Input system, wheel/mouse hooks, keybinds
│   ├── Modules/           Feature modules (Movement / Visuals / Misc / Interface)
│   ├── Networking/        IRC bridge and Spotify service
│   ├── Render/            DX11 Present hook, BlurHelper, EffectSprites, ResourceSprites, D2D
│   ├── SDK/               Game SDK pinned to Bedrock 0.15.10.0
│   │   ├── Client/        Client, camera view, move input
│   │   ├── Core/          Game facade and runtime discovery
│   │   ├── Entity/        Actor and LocalPlayer
│   │   ├── World/         Level, blocks, block sources
│   │   ├── Gameplay/      GameMode and effects
│   │   ├── Inventory/     Inventory and item instances
│   │   ├── Network/       Packet definitions (TextPacket, etc.)
│   │   ├── UI/            Chat and chat hooks
│   │   └── Engine/        Memory patches, offsets, vtables
│   └── DllMain.cpp        Bootstrap, logging, window title
└── ...
```

Design rules kept throughout:

| Rule | Enforcement |
|------|-------------|
| **Modules never touch raw offsets** | Everything goes through `SDK/Core/Game` or the ECS in `Features/` |
| **Fail-safe isolation** | `ModuleManager` guards every dispatch; a throwing module is disabled |
| **Thread discipline** | Commands are queued off-thread and drained on the Present thread |
| **Portable toolchains** | MSVC-only SEH is remapped by `Framework/Compat.hpp`; clang-cl and MinGW must still compile |

---

## Building

### Prerequisites

- **Windows 10 or 11 (x64)**
- **CMake 3.25+**
- **Windows SDK** with C++/WinRT headers (MSVC builds)
- An x64 C++ toolchain: **Visual Studio 2022/2026 (MSVC)** — recommended — or **clang-cl** / **MinGW-w64** for compile validation

All third-party dependencies (Dear ImGui, MinHook, nlohmann/json, SoLoud, EnTT) are fetched by CMake `FetchContent`; nothing is vendored.

### Quick build (PowerShell)

From `Base/`:

```powershell
.\build.ps1                 # Release -> build\Release\KittyDLL.dll
.\build.ps1 -Config Debug   # Debug build
.\build.ps1 -Clean          # wipe build\ and reconfigure
.\build.ps1 -Reconfigure    # re-run CMake only
.\build.ps1 -Jobs 8         # cap parallel compile jobs
```

The script configures only when the cache is missing (or on `-Clean` / `-Reconfigure`), detects a DLL still loaded by the game and moves it aside before relinking, then prints elapsed time, size and timestamp.

### Manual build

```powershell
cmake -S . -B build -G "Visual Studio 18 2026" -A x64
cmake --build build --config Release --parallel
```

Alternative toolchains:

```powershell
# clang-cl
cmake -B build -G "Visual Studio 18 2026" -A x64 -T ClangCL

# MinGW-w64 (Ninja, single-config)
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release `
      -DCMAKE_C_COMPILER=gcc -DCMAKE_CXX_COMPILER=g++
```

Output: `Base/build/Release/KittyDLL.dll`.

> `Release` is the supported configuration for playing. `Debug` builds fine but is considerably larger.

### Using it

1. Build the DLL.
2. Launch **Minecraft: Windows 10 Edition `0.15.10.0`**.
3. Inject `KittyDLL.dll` into the game process with your loader of choice — the overlay attaches to the DX11 `Present` call.
4. Press **INSERT** for the menu.

The client stores nothing outside its own data folder, and the game process is never patched on disk (in-memory hooks only).

---

## Configuration & Files

Runtime state lives in the game package's `LocalState`:

```
%LOCALAPPDATA%\Packages\<Minecraft package>\LocalState\Amatayakul\
├── Configs\
│   ├── default.json     # module states, keybinds, settings
│   └── settings.json    # global client settings (command prefix, etc.)
├── Presets\             # named configs created from the Configs tab
├── Skins\               # PNGs written by SkinStealer / .skin steal
├── hud.json             # HUD element positions and scale
└── amatayakul_sdk.log   # diagnostic log
```

The folder name stays `Amatayakul` for backward compatibility with existing installs. The base path is resolved from the real game package via WinRT at boot and cached on the bootstrap thread; non-MSVC builds fall back to the `RoamingState` path.

---

## Legit Policy

KittyDLL is a **legit** utility mod, not a cheat client. The following are intentionally **out of scope** and pull requests adding them will be declined:

- reach, hitbox or hit-registration changes
- knockback, velocity, timer, fly, speed or scaffold
- criticals, auto-clickers or aim assistance
- packet manipulation that alters combat outcomes
- anything else that changes how the game adjudicates fights

What is in scope: HUD, cosmetics, render effects, chat/social utilities, automation of *non-combat* actions and quality-of-life input helpers.

---

## License

Source-available under the **an4rch Development Public Source License (ADPSL) v1.1**. See [LICENSE](LICENSE) for the full terms.

---

<div align="center">

**KittyDLL** — a cute witch, a blur pipeline and 38 legit modules for Bedrock `0.15.10.0`.

</div>
