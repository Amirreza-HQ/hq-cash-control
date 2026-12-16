# HQ Cash Control

[![Release](https://img.shields.io/github/v/release/Avash-HQ/hq-cash-control?style=flat-square&color=1f6feb)](https://github.com/Avash-HQ/hq-cash-control/releases/latest)
[![Build](https://img.shields.io/github/actions/workflow/status/Avash-HQ/hq-cash-control/build.yml?style=flat-square&label=build)](https://github.com/Avash-HQ/hq-cash-control/actions/workflows/build.yml)
[![License: MIT](https://img.shields.io/badge/license-MIT-green?style=flat-square)](LICENSE)
![Target](https://img.shields.io/badge/PS5-GTA%20VI%20PPSA38500%2001.002.001-6e40c9?style=flat-square)

**Smooth, predictable 3-tier linear cash controls and native DualSense on-screen prompts for GTA VI on PS5** — covering **ATMs**, the **BuckMe** phone app, and **Jason's Stash**.

By default, holding Left/Right on GTA VI's money pickers accelerates exponentially and overshoots the exact amount you want. **HQ Cash Control** replaces that runaway acceleration with clean, console-style 3-tier stepping (`Fine` / `Medium` / `Large`) and renders matching controls right on screen.

---

## Features

- **3-Tier Linear Controls (`Fine` / `Medium` / `Large`)**
  - **Tap:** Instant single step.
  - **Hold:** Waits a short delay (`320 ms`), then rolls smoothly at a steady, constant linear pace (`75 ms` per step — ~13.3 steps/sec). Zero exponential runaway.
- **Full Coverage Across Every Cash Picker**
  - **ATMs:** Withdraw & Deposit
  - **BuckMe App:** *Buck Yourself* (Checking ↔ Family Savings transfers)
  - **Jason's Stash:** Withdraw & Deposit (keeps native `L1`/`R1` Min/Max shortcuts completely intact!)
- **Native In-Game Control Prompts**
  - Displays dynamic step hints using GTA VI's built-in UI text system (`D-Pad`, `L1`/`R1`, `L2`/`R2`), updating automatically if you customize step sizes in `config.txt`.
  - Works in **SDR and HDR**, **1080p and 4K**, with or without frame-generation mods.
- **Automatic Save-Load Recovery**
  - Detects when GTA VI reloads UI memory on Save Load / New Game and re-attaches automatically within a second.
- **Live Configuration Reload**
  - Edit `/data/hq-cash-control/config.txt` to tweak any step size, hold speed, trigger threshold, or prompt toggle — reloads automatically while idle with zero restarts.
- **Clean Coexistence**
  - Built to run alongside **`ps5-mvfg`**, **`VI-Patch`**, **`kstuff`**, and custom radio payloads using dynamic `.text` cave allocation and clean `scePadReadState` hook chaining.
  - Restores all original game strings cleanly if unloaded or hot-reloaded.

---

## Controls

| Action | ATM (Withdraw / Deposit) | BuckMe App (*Buck Yourself*) | Jason's Stash (Withdraw / Deposit) |
| :--- | :--- | :--- | :--- |
| **Fine Step** | `D-Pad Left` / `Right` (`-$1` / `+$1`) | `D-Pad Left` / `Right` (`-$100` / `+$100`) | `D-Pad Left` / `Right` (`-$1` / `+$1`) |
| **Medium Step** | `L1` / `R1` (`-$100` / `+$100`) | `L1` / `R1` (`-$1,000` / `+$1,000`) | `D-Pad Down` / `Up` (`-$100` / `+$100`) |
| **Large Step** | `L2` / `R2` (`-$1,000` / `+$1,000`) | `L2` / `R2` (`-$10,000` / `+$10,000`) | `L2` / `R2` (`-$1,000` / `+$1,000`) |
| **Native Min / Max** | — | — | `L1` / `R1` (unchanged) |

All custom bindings activate **only while an amount picker is open**, and normal controller inputs return immediately the moment you exit or confirm.

---

## Installation (PS5)

> **Requirements:** Jailbroken PS5 with `elfldr` / Payload Manager and **GTA VI (`PPSA38500` version `01.002.001`)**. Tested cleanly on FW `12.40` (CFI-1000A).

1. Download **`hq-cash-control.elf`** from the [Latest Release](https://github.com/Avash-HQ/hq-cash-control/releases/latest).
2. Send it to your PS5 using either method:
   - **Payload Manager (`http://<PS5-IP>:8084`):** Upload `hq-cash-control.elf` and click Launch.
   - **`elfldr` (port `9021`):** Send `hq-cash-control.elf` via your favorite payload sender (`nc` / socat / PS5 Payload Tool).
3. You can send **`hq-cash-control.elf` either before launching GTA VI or while already in-game** — it attaches automatically and waits cleanly if `ps5-mvfg` is still initializing.
4. *(Hot-reload support)* Launching a newer version automatically signals the running instance to detach cleanly, restore vanilla text pointers, and hand over without restarting your game.

### Recommended Payload Order

1. `kstuff` (if needed on your firmware)
2. `ps5-mvfg` (optional frame generation)
3. Launch **GTA VI**
4. `hq-cash-control.elf` *(and any audio/radio payloads — order between them doesn't matter)*

---

## Configuration

On first launch, HQ Cash Control creates **`/data/hq-cash-control/config.txt`** with sensible defaults:

```ini
# HQ Cash Control configuration (changes reload automatically)
# Fine = D-Pad Left/Right, Medium = L1/R1 (D-Pad Down/Up on Stash), Large = L2/R2

# ATM & Stash step sizes ($1 minimum step)
atm_fine=1
atm_med=100
atm_large=1000

# BuckMe app step sizes ($100 minimum step, rounded to $100)
buckme_fine=100
buckme_med=1000
buckme_large=10000

# Linear hold timing in milliseconds (tap -> hold_delay_ms -> steady repeat_ms)
hold_delay_ms=320
repeat_ms=75

# Analog L2/R2 thresholds (0..255)
trigger_press=100
trigger_release=60

# Center left stick X while ATM/BuckMe picker is open (1=yes, 0=no)
lock_lstick=1

# Show a PS5 popup once when HQ Cash Control starts (1=yes, 0=no)
startup_notify=1

# Show native on-screen button prompts on ATM/BuckMe/Stash (1=yes, 0=no)
show_prompts=1
```

Edit and save via FTP / Web File Manager — changes take effect automatically the next time no cash menu is open.

---

## Status Page & Logs

While running on your PS5, open **`http://<PS5-IP>:9196/`** in any browser on your local network to view live attachment status, current active screen (`ATM`, `BuckMe`, `Stash`, or `idle`), and the session log.

Logs are also written to **`/data/hq-cash-control/cash.log`** (with previous session rotated to `cash.prev.log`).

---

## Building from Source

Host unit & machine-code hook tests run locally without PS5 hardware; building the PS5 `.elf` requires [PS5 Payload SDK](https://github.com/ps5-payload-dev/sdk) (`v0.50` tested in CI).

```bash
# Run host unit + live x86-64 pad_hook tests (requires clang/gcc + python3)
make test

# Cross-compile hq-cash-control.elf for PS5
export PS5_PAYLOAD_SDK=/path/to/ps5-payload-sdk
make
```

<details>
<summary><strong>Technical Overview (How it works under the hood)</strong></summary>

1. **Dynamic Pad Hook (`src/cave/pad_hook.S` + `src/cave_find.h`):** Scans executable `.text` padding (`CASH_CA_LO..CASH_CA_HI`) for a free code cave, installs a minimal PIC hook ahead of `scePadReadState` via GOT chaining (`CASH_PAD_GOT_RVA`), captures raw controller state (`raw_buttons`, `raw_l2`, `raw_r2`), suppresses intercepted step inputs while a picker is active, and injects deterministic 1-frame pulses.
2. **Script VM & World Module Detection (`src/screen_detect.h`):** Dynamically locates GTA VI's relocated script VM bytecode module (`HASH1_*`/`HASH2_*` 128-bit signatures) and Stash world-module class across ASLR and save reloads, validating active UI controller + step object instances (`SCREEN_ATM`, `SCREEN_BUCKME`, `SCREEN_STASH`) plus exact min/max boundaries.
3. **Atomic Step Synchronization (`src/repeater.h` + `src/main.c`):** Pre-aligns picker amount addresses cleanly (`amt - sign * base_unit`), zeroes BuckMe's internal rapid-step accumulator (`BM_CTRL + 0x1C8`) to prevent acceleration artifacts, and pulses `BTN_LEFT`/`BTN_RIGHT` so native UI audio feedback, validation, and balance previews stay 100% authentic.
4. **Resident GXT2 Prompt Integration (`src/prompts.h`):** Verifies the resident GXT2 text bank (`GXT_BANK_VTABLE`) and patches screen-specific text objects into dedicated unused `.bss` buffers (`0xE7C5880..0xE7C5FFF`), restoring original pointers on screen close/reload.

</details>

---

## License

Released under the [MIT License](LICENSE) — created by **Avash ([Avash-HQ](https://github.com/Avash-HQ))**.
