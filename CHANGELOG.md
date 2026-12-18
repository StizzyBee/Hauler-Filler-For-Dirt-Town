# Changelog

## 1.2.2 — Capacity & Stability Update

**Fixed**

- **Hauler beds no longer over-report capacity.** Grid-backed beds (vanilla and modded haulers) could claim far more volume than they physically hold — e.g. a modded hauler reported 21.2 m³ while physically holding ~12.5 m³ — so pouring continued well past the rim and massively overfilled. Capacity is now computed from the physically valid grid range (floor to rim, excluding sub-floor phantom space and cells outside the bed), with a bounding-box safety net.
- **Dead hotkeys after switching seats/vehicles.** A transient memory-guard fault during seat transitions permanently disabled the spawner until the game was restarted: menu toggle, hold-pour and next-material all went dead (and keybind edits in `hauler_fill.ini` appeared to do nothing, because the menu was force-closed every tick). The fault state is now self-healing — it pauses the spawner briefly with backoff, retries automatically, and logs the recovery.
- **Auto-stop is anchored to reality.** Remaining capacity and the "Container full" stop now derive from the game's own measurement of what is physically in the bed.

**Improved**

- Memory reads during seat transitions are guarded per machine: a transiently invalid pointer skips that machine instead of aborting the whole site read.
- The controlled-machine pointer is validated against the site's machine list; during seat switches the mod falls back to the seat slot instead of dereferencing a stale pointer (fixes momentary wrong-machine reads such as `feeder` while seated in a hauler).
- Faster spill/stall detection. When material genuinely spills out of a bed or bucket, the mod learns that machine's real capacity and all future pours into it stop earlier automatically (per machine, tightest observation wins, cleared on restart).
- New diagnostics in the loader log (`grid_diag`, `loader_diag`, and a one-shot window-focus note) to make troubleshooting easier.

**Notes**

- Beds now report accurate (smaller) capacities. To fill closer to the rim, raise **Target Fill %** toward 100 in the menu.
- No ini changes; existing `hauler_fill.ini` files and keybinds carry over unchanged.

---

## 1.2.1

- Support for Dirt Town build `25c710534b58`.
- Fixed quick-coupler bucket detection.
- Removed the `ml->engine` guard.

## 1.1.0

- Support for Dirt Town build `3c3449b46d64` and Mod Loader 4.0.0.
- Modded haulers, carried tipper beds, and modded wheel loaders.
- Initial source, SDK headers, ImGui, and build script.

---

# Nexus release notes (paste-ready, 1.2.2)

```
Version 1.2.2 — Capacity & Stability Update

FIXED
- Hauler beds no longer over-report capacity. Grid-backed beds (vanilla and
  modded haulers) could claim far more volume than they physically hold (e.g.
  reporting 21 m3 on a bed that fits ~12.5 m3), so pours ran well past the rim
  and massively overfilled. Capacity is now computed from the physically valid
  grid range with a bounding-box safety net, and the "container full" stop is
  anchored to the game's own measurement of the bed contents.

- Fixed dead hotkeys after switching seats/vehicles. A transient memory-guard
  fault could permanently disable the spawner until restart: menu toggle,
  hold-pour and next-material all went dead, and keybind edits in
  hauler_fill.ini appeared to do nothing. The fault state now auto-recovers
  with backoff and logs the recovery.

IMPROVED
- Seat-transition memory reads are guarded per machine: one transiently invalid
  pointer now skips that machine instead of aborting the whole read.
- Stale controlled-machine pointers are validated during seat switches
  (fixes momentary wrong-machine readings while getting in/out of vehicles).
- Faster spill/stall detection: when material genuinely spills out, the mod
  learns that machine's real capacity and future pours into it stop earlier
  automatically.
- New diagnostics in the loader log to make troubleshooting easier.

NOTES
- Beds now report accurate (smaller) capacities. To fill closer to the rim,
  raise Target Fill % toward 100 in the menu.
- No ini changes; existing settings and keybinds carry over unchanged.
```