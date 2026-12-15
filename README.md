# Hauler Fill

![Hauler Fill Header](nexus_header.jpg)

A C++ code mod for **Dirt Town** (`0.2.0`, build `25c710534b58`, plus `3c3449b46d64` & `5c25db8fe242`) using **Dirt Town Resilient Mod Loader** (`4.1.0+`) or **Dirt Town Mod Loader** (`4.0.0+`). Smoothly fills hauler beds and attached wheel loader buckets (including quick-coupler attachments) with gravel, dirt, or any active material on your current site without overspill.

---

## Features

- **Vanilla & Modded Haulers (`ContainerGrid`):** Fills directly into the bed's grid container for even, zero-overspill loading — works for vanilla haulers, modded dump trucks/haulers (e.g. `mj_da60`), and carried tipper beds (e.g. `hooklift_tipper`).
- **Wheel Loader Buckets (Vanilla & Modded):** Detects attached loader buckets (`bucket`, `large_bucket`, `loader_planing_bucket`, `loader_rock_bucket`, `flipper`, companion buckets) and pours inside the bucket bounds with an automatic `4` grains/tick cap.
- **Any Active Site Material:** Automatically reads the material palette from the active site (`gravel`, `dirt`, `sand`, `rock`, etc.). *(Note: `rock` pours as loose rock grains.)*
- **Anti-Overspill & Safety Guards:**
  - Stops automatically at your **Target Fill %** (`10%–100%`, default `85%`) or when the container is full.
  - Blocks pouring if the hauler bed (`axis_y[1] < 0.82`) or loader bucket (`axis_y[1] < 0.55`) is tilted, or if material is spilling out (such as an open tailgate).
  - Latches pouring off until the key/button is released if you exit/switch vehicles or hit a safety stop.
- **Paper-Styled ImGui Menu (`Insert`):** Live vehicle/bucket detection, fill gauge (`m³`), material selector, sliders (**Drop Height**, **Grains / Tick**, **Target Fill %**), and a **Hold to Pour** button.
- **Multiplayer Support:**
  - **Haulers:** Works for both **Host** and **Guests** when driving (syncs across players).
  - **Wheel Loader Buckets:** **Host only** in multiplayer.

---

## Requirements

- **Dirt Town** `0.2.0` (builds `25c710534b58` / `3c3449b46d64` / `5c25db8fe242`)
- **Dirt Town Resilient Mod Loader** ([Nexus Mods #392](https://www.nexusmods.com/dirttown/mods/392)) or **Dirt Town Mod Loader** (`4.0.0+` / `2.4.0+`)

---

## Installation (Players)

1. Install **Dirt Town Resilient Mod Loader** (or **Dirt Town Mod Loader 4.0.0+**) (`version.dll` placed next to `dirttown.exe` in your Dirt Town game folder).
2. Download `Hauler_Fill_v1.2.1.zip` and either:
   - Extract the `hauler_fill/` folder (containing `hauler_fill.dll` and `mod.toml`) into `...\Dirt Town\mods\hauler_fill\`, **or**
   - Place the `.zip` directly inside `...\Dirt Town\mods\`.
3. Launch Dirt Town, sit in a hauler or a wheel loader with a bucket attached, and press **`Insert`** or hold **`Delete`**.

---

## Controls & Configuration

Settings and keybinds are saved in `Dirt Town\mod_configs\hauler_fill.ini` (auto-generated on first launch):

| Setting | Default | Description |
| --- | --- | --- |
| `toggle menu` | `Insert` | Opens or closes the Hauler Fill clipboard menu |
| `alt toggle menu` | `RightShift` | Alternate key to open or close the clipboard menu |
| `hold pour` | `Delete` | Hold to pour the selected material into the bed or bucket |
| `next material` | `F7` | Cycles through active site materials |
| `default material` | `gravel` | Preferred material selected when a site loads |
| `spawn height` | `0.02` | Drop height in metres (`0.00` to `1.50`) |
| `grains per tick` | `30` | Grains poured per tick (`5` to `120`; loader buckets cap at `4`) |
| `target fill pct` | `85` | Auto-stop fill percentage (`10` to `100`) |
| `spawn safety` | `true` | Enforce tilt and overspill/stall auto-stop guards |
| `toggle safety` | `none` | Optional hotkey to toggle Spawn Safety ON or OFF |

---

## Building from Source

### Prerequisites
- **Visual Studio 2022 Community** (Desktop development with C++ / `vcvars64.bat`, x64 MSVC toolset)
- Included dependencies:
  - `sdk/` (`modloader.h`, `paper.h`, `imconfig_game.h`)
  - `third_party/imgui-1.92.9-docking/`

### Build Steps
Run `build.bat` from a command prompt (or double-click it):

```bat
build.bat
```

It compiles Dear ImGui `1.92.9-docking` and `src\hauler_fill.cpp` (`/std:c++20 /O2 /MT /W4 /WX`) and outputs `mod\hauler_fill.dll`. Copy `mod\hauler_fill.dll` and `mod\mod.toml` into `...\Dirt Town\mods\hauler_fill\`.

---

## Project Structure

```text
dirt_town_hauler_fill/
├── build.bat                         # MSVC x64 build script
├── nexus_header.jpg / .png           # Banner header image
├── mod/
│   ├── hauler_fill.dll               # Compiled mod DLL
│   └── mod.toml                      # Mod Loader manifest & settings schema
├── sdk/
│   ├── imconfig_game.h
│   ├── modloader.h                   # Dirt Town Mod Loader C API (v5)
│   └── paper.h                       # Paper HUD / ImGui theme helpers
├── src/
│   └── hauler_fill.cpp               # Main mod implementation
└── third_party/
    └── imgui-1.92.9-docking/         # Dear ImGui 1.92.9 docking source
```

---

## Credits

- **StizzyBee** — [Dirt Town Resilient Mod Loader](https://www.nexusmods.com/dirttown/mods/392)
- **veilednet** — Mod Loader C API specification & `paper.h`
- **ocornut** — [Dear ImGui](https://github.com/ocornut/imgui)
