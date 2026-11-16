# KittyDLL

<img src="assets/RepoBG.png" alt="KittyDLL banner" width="100%" />

A utility client for Minecraft: Windows 10 Edition (Bedrock), build `0.15.10.0`.

[![C++20](https://img.shields.io/badge/C%2B%2B-20-00599C?style=flat-square&logo=c%2B%2B&logoColor=white)](https://en.cppreference.com/w/cpp/20)
[![DirectX 11](https://img.shields.io/badge/DirectX-11-68217A?style=flat-square)](https://learn.microsoft.com/windows/win32/direct3d11/dx-graphics-overviews)
[![Bedrock](https://img.shields.io/badge/Bedrock-0.15.10.0-3C8527?style=flat-square)](https://www.minecraft.net/)
[![Windows](https://img.shields.io/badge/Windows-10%2F11%20x64-0078D6?style=flat-square&logo=windows&logoColor=white)](https://www.microsoft.com/windows)
[![CMake](https://img.shields.io/badge/CMake-3.25%2B-064F8C?style=flat-square&logo=cmake&logoColor=white)](https://cmake.org/)
[![License](https://img.shields.io/badge/License-ADPSL--1.1-red?style=flat-square)](LICENSE)
[![Version](https://img.shields.io/badge/Version-1.1.0-brightgreen?style=flat-square)](#)

---

## Overview

KittyDLL is a DLL-based client for Minecraft: Windows 10 Edition `0.15.10.0`. It uses a DirectX 11 overlay for its interface and provides a collection of HUD, visual, cosmetic and utility modules.

The project includes:

- An ImGui-based in-game interface.
- A module system with individual settings and keybinds.
- A customizable HUD with persistent layouts.
- Theme and configuration management.
- Chat commands for managing modules and settings.
- A game SDK targeting Bedrock `0.15.10.0`.

KittyDLL focuses on client-side utilities and visual modifications. It does not include combat or movement cheats such as reach, velocity, fly or aim assistance.

**Scripting:** KittyDLL includes a Luau runtime. For users primarily interested in scripting, the original AzyreDLL build is recommended.

**Compatibility:** The SDK relies on build-specific offsets and structures. Other Minecraft versions are not supported.

## Table of Contents

- [Overview](#overview)
- [Features](#features)
- [Interface](#interface)
- [Modules](#modules)
- [Commands](#commands)
- [Project Structure](#project-structure)
- [Building](#building)
- [Configuration and Storage](#configuration-and-storage)
- [Project Scope](#project-scope)
- [License](#license)

---

## Features

| Component | Description |
|---|---|
| Rendering | DirectX 11 Present hook, ImGui rendering and background blur |
| Module system | 38 modules with individual settings and keybind support |
| HUD editor | Movable and resizable HUD elements with saved positions |
| Themes | Built-in themes, custom accent colors and per-element styling |
| Configurations | Save, load and manage named configuration presets |
| Logging | File-based diagnostics and module error handling |
| Game information | FPS and game-state information in the Info tab |

## Interface

KittyDLL currently uses the **Regular** interface style, based on the original KittyDLL UI.

The interface contains three main sections:

- **Modules:** Browse, search and configure installed modules.
- **Configs:** Manage saved configurations.
- **Info:** View client and game information.

Additional interface features include:

- Module cards with icons, settings buttons and toggle switches.
- Individual module settings panels.
- A customizable HUD editor.
- A loading screen displayed during initialization.

### Controls

| Input | Action |
|---|---|
| `INSERT` | Open or close the menu |
| Right-click module | Configure its keybind |
| Left-click and drag HUD element | Change its position |
| Drag HUD scale handle | Resize the element |

---

## Modules

Modules are registered through `MC_REGISTER_MODULE` and managed by the module manager.

Each module can implement lifecycle callbacks such as `onEnable`, `onTick`, `onFrame`, `onRender` and `onShutdown`.

Module execution is isolated so that an exception in one module does not bring down the entire client.

### Movement (1)

| Module | Description |
|---|---|
| AutoSprint | Automatically enables sprinting |

### Visuals (26)

| Module | Description |
|---|---|
| AmbientParticles | Renders ambient particles around the player |
| Animations | Controls swing timing, item transforms and sword blocking animations |
| ArrayList | Displays enabled modules in a configurable list |
| Cosmetics | Adds cosmetic wings and halos to players |
| Crosshair | Replaces the default crosshair |
| FreeLook | Allows camera movement without changing the player's facing direction |
| FullBright | Increases brightness in dark areas |
| HUD | Displays player statistics |
| Keystrokes | Displays keyboard and mouse inputs, including CPS |
| MotionBlur | Applies frame-based motion blur |
| NameProtect | Replaces the local player's displayed name |
| NameTags | Displays player names and health |
| NoHurtCam | Disables the hurt camera effect |
| Notifications | Displays client notifications |
| PlaceHighlights | Highlights recently placed blocks |
| PlayerList | Displays a custom player list with heads and health bars |
| PotionHUD | Displays active potion effects |
| Radar | Displays nearby players and friends |
| SessionStats | Displays session statistics |
| Spotify | Displays currently playing Spotify tracks, including album artwork |
| TargetHUD | Displays information about the last player hit |
| Trail | Renders a trail behind the player |
| Trajectories | Displays predicted projectile trajectories |
| Watermark | Displays a configurable client watermark |
| Waypoints | Saves locations with labels and per-server profiles |
| Zoom | Provides adjustable camera zoom |

### Miscellaneous (9)

| Module | Description |
|---|---|
| AntiAFK | Prevents inactivity detection |
| AntiBot | Filters bots, NPCs and holograms from player lists |
| Friends | Manages a local friend list |
| IRC | Provides an in-game IRC connection |
| Killsults | Sends a configured message when a nearby kill is detected |
| PlayerNotifier | Notifies about player joins, leaves, deaths and attacks |
| SkinStealer | Saves loaded player skins as PNG files |
| Spammer | Sends messages from a configurable rotation |
| UnlockFPS | Removes the game's frame rate limit |

### Interface (2)

| Module | Description |
|---|---|
| Interface | Configures themes, colors, fonts, rounding, spacing and the loading screen |
| Chat | Replaces the vanilla chat with a custom history panel |

---

## Commands

Commands are entered through the in-game chat. The default prefix is `.` and can be changed.

| Command | Description |
|---|---|
| `.bind <module> <key>` | Assigns a keybind to a module |
| `.binds` | Lists configured keybinds |
| `.config <save\|load\|list> [name]` | Manages configuration presets |
| `.friend <add\|remove\|list> [name]` | Manages the friend list |
| `.help` | Lists available commands |
| `.irc <join\|leave\|msg\|nick>` | Controls the IRC connection |
| `.prefix <char>` | Changes the command prefix |
| `.skin steal <player\|all>` | Saves loaded player skins |
| `.toggle <module>` | Enables or disables a module |

---

## Project Structure

The project is organized into separate components for the game SDK, rendering, interface, modules and supporting systems.

```text
Base/
├── build.ps1
├── CMakeLists.txt
├── resources/
│   └── UI assets, icons, logos and backgrounds
└── src/
    ├── Commands/
    │   └── Chat commands
    ├── Config/
    │   └── Configuration and preset management
    ├── Features/
    │   └── ECS, friends, raycasting, HUD registry and game features
    ├── Framework/
    │   └── Hooks, memory, logging, math and compatibility
    ├── GUI/
    │   └── Menu, widgets, themes and loading screen
    ├── Input/
    │   └── Keyboard, mouse and keybind handling
    ├── Modules/
    │   └── Movement, Visuals, Misc and Interface
    ├── Networking/
    │   └── IRC and Spotify integration
    ├── Render/
    │   └── DirectX 11, blur, sprites and Direct2D
    ├── SDK/
    │   └── Minecraft Bedrock 0.15.10.0 SDK
    │       ├── Client/
    │       ├── Core/
    │       ├── Entity/
    │       ├── World/
    │       ├── Gameplay/
    │       ├── Inventory/
    │       ├── Network/
    │       ├── UI/
    │       └── Engine/
    └── DllMain.cpp
```

### Architecture

A few rules guide the implementation:

| Area | Approach |
|---|---|
| SDK access | Modules access game functionality through `SDK/Core/Game` or the ECS rather than directly reading raw offsets |
| Error handling | Module callbacks are guarded by `ModuleManager`; failing modules are disabled |
| Threading | Commands are queued and processed on the DirectX Present thread |
| Compiler compatibility | Platform-specific code is isolated in `Framework/Compat.hpp` |

---

## Building

### Requirements

- Windows 10 or 11 (x64).
- CMake 3.25 or newer.
- Windows SDK with C++/WinRT headers for MSVC builds.
- An x64 C++ toolchain:
  - Visual Studio 2022/2026 (MSVC) — recommended.
  - clang-cl.
  - MinGW-w64.

Third-party dependencies are downloaded through CMake `FetchContent` during configuration:

- Dear ImGui
- MinHook
- nlohmann/json
- SoLoud
- EnTT

No third-party libraries are vendored in the repository.

### PowerShell build

Run the following commands from `Base/`:

```powershell
.\build.ps1                 # Release build
.\build.ps1 -Config Debug   # Debug build
.\build.ps1 -Clean          # Clean and reconfigure
.\build.ps1 -Reconfigure    # Reconfigure CMake
.\build.ps1 -Jobs 8         # Set maximum parallel jobs
```

The script handles CMake configuration, compilation and DLL locking during rebuilds.

The resulting DLL is located at:

```text
build/Release/KittyDLL.dll
```

### Manual build

Using Visual Studio:

```powershell
cmake -S . -B build -G "Visual Studio 18 2026" -A x64
cmake --build build --config Release --parallel
```

Alternative toolchains:

**clang-cl**

```powershell
cmake -B build -G "Visual Studio 18 2026" -A x64 -T ClangCL
```

**MinGW-w64**

```powershell
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release `
      -DCMAKE_C_COMPILER=gcc -DCMAKE_CXX_COMPILER=g++
```

Release is the recommended configuration for normal use. Debug builds are supported but produce considerably larger binaries.

### Running

1. Build `KittyDLL.dll`.
2. Launch Minecraft: Windows 10 Edition `0.15.10.0`.
3. Inject the DLL into the game process using your preferred injector.
4. Press `INSERT` to open the interface.

The client hooks into DirectX 11's Present call to render its overlay.

---

## Configuration and Storage

Runtime files are stored in the Minecraft package's `LocalState` directory.

```text
%LOCALAPPDATA%\Packages\<Minecraft package>\LocalState\Amatayakul\
├── Configs\
│   ├── default.json
│   └── settings.json
├── Presets\
├── Skins\
├── hud.json
└── amatayakul_sdk.log
```

| File / Directory | Contents |
|---|---|
| `Configs/` | Default module states, keybinds and global settings |
| `Presets/` | User-created configuration presets |
| `Skins/` | PNG files saved by SkinStealer |
| `hud.json` | HUD positions and scale values |
| `amatayakul_sdk.log` | Client diagnostic log |

The `Amatayakul` directory name is retained for compatibility with existing installations.

The client resolves the Minecraft package path through WinRT during initialization. Non-MSVC builds use the `RoamingState` fallback.

---

## Project Scope

KittyDLL is intended for visual customization, HUD features and general client-side utilities.

The following features are outside the project's scope:

- Reach, hitbox and hit-registration modifications.
- Knockback, velocity, timer, fly, speed and scaffold.
- Criticals, auto-clickers and aim assistance.
- Packet manipulation intended to alter combat outcomes.
- Other modifications that interfere with how the game processes combat.

Contributions involving HUD improvements, rendering, cosmetics, chat, social features and non-combat utilities are within scope.

---

## License

KittyDLL is distributed under the **an4rch Development Public Source License (ADPSL) v1.1**.

See [LICENSE](LICENSE) for the full license terms.
