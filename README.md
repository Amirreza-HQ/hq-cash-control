<h1 align="center">HQ Cash Control</h1>

<p align="center">
  A complete rework of GTA VI's cash-picking controls on PS5 — linear 3-tier stepping, native PS5 numeric keypad entry, and DualSense prompts for ATMs, BuckMe, and Jason's Stash.
</p>

<p align="center">
  <a href="https://github.com/Amirreza-HQ/hq-cash-control/releases/latest"><img src="https://img.shields.io/github/v/release/Amirreza-HQ/hq-cash-control?style=for-the-badge&color=1f6feb&label=Download" alt="Download Latest Release"></a>
  <img src="https://img.shields.io/badge/PS5-GTA%20VI%20PPSA38500-6e40c9?style=for-the-badge" alt="PS5 GTA VI PPSA38500">
  <img src="https://img.shields.io/badge/Update-01.002.001-2ea043?style=for-the-badge" alt="Update 01.002.001">
  <a href="LICENSE"><img src="https://img.shields.io/badge/License-MIT-30363D?style=for-the-badge" alt="MIT License"></a>
</p>

<p align="center">
  <a href="#overview">Overview</a> &middot;
  <a href="#preview">Preview</a> &middot;
  <a href="#controls">Controls</a> &middot;
  <a href="#installation">Installation</a> &middot;
  <a href="#configuration">Configuration</a> &middot;
  <a href="#technical--troubleshooting">Technical</a>
</p>

---

## Overview

In vanilla GTA VI, every money transfer screen — ATMs, the BuckMe phone app, and Jason's Stash — gives you only a single step direction paired with aggressive exponential hold acceleration. Tapping takes too long for larger amounts, while holding ramps up so abruptly that you constantly overshoot the target and spend several seconds fighting the counter back and forth.

**HQ Cash Control** reworks that entire interaction into a clean, predictable 3-tier linear control system with built-in UI prompts so it feels native to the game:

- **Full money-menu coverage:** Reworks **ATMs** (Withdraw & Deposit), the **BuckMe** phone app (*Buck Yourself*), and **Jason's Stash** (Withdraw & Deposit).
- **Exact numeric keypad entry *(New in v1.1.0)*:** Press `△` on **ATMs** or **Jason's Stash** to open the native PS5 numeric keypad and type any exact dollar amount directly, automatically clamped to your valid min/max balance.
- **Predictable linear pacing:** Tap for an exact single step, or hold for a brief initial pause followed by a steady, constant repeat rate with zero exponential drift.
- **Native on-screen prompts:** Renders matching DualSense button hints directly through GTA VI's own UI text system in both SDR and HDR at any resolution.
- **Run anytime with zero payload ordering:** Send it before launching GTA VI or while already in-game. Sending a newer `.elf` replaces the running instance without restarting the game.
- **Broad mod compatibility & recovery:** Designed to run cleanly alongside other GTA VI PS5 mods and payloads — including **`ps5-fg-ng`**, **`ps5-mvfg`**, **`VI-Patch`**, **`ViceTuner`**, **`LPZ-Framegen`**, **`HQ Quick Nav`**, custom radio mods, mod menus, and more. Allocates its own dedicated 64 KiB memory block (leaving **0 permanent bytes** in `eboot.bin`'s `.text` or `.bss`), waits cleanly for cold-boot hook resolution, recovers automatically across save loads, and lets you tune all step sizes live via `config.txt`.

---

## Preview

<p align="center">
  <img src="docs/demo.webp" width="100%" alt="HQ Cash Control live ATM demo — smooth 3-tier linear stepping">
  <br>
  <sub><b>Live Demo</b> — stepping smoothly across $1,000, $100, and $1 tiers with zero exponential overshoot</sub>
</p>

> **New in v1.1.0:** Press `△` on **ATMs** or **Jason's Stash** to open the native PS5 numeric keypad and type any exact amount directly (PS5's built-in screen capture automatically hides system keypad overlays for privacy, so it isn't shown in the clip above).

<br>

<details>
<summary><strong>Before &amp; After comparison screenshots</strong></summary>

<br>

<p align="center">
  <img src="docs/before.png" width="100%" alt="Before — vanilla GTA VI ATM deposit screen">
  <br>
  <sub><b>Before</b> — vanilla ATM picker with a single D-Pad step and exponential hold acceleration</sub>
</p>

<br>

<p align="center">
  <img src="docs/after.png" width="100%" alt="After — GTA VI ATM deposit screen with HQ Cash Control">
  <br>
  <sub><b>After</b> — HQ Cash Control with 3-tier linear controls and native on-screen DualSense prompts</sub>
</p>

</details>

---

## Controls

| Menu | Fine | Medium | Large | Native Extras |
| :--- | :--- | :--- | :--- | :--- |
| **ATMs** *(Withdraw / Deposit)* | `D-Pad Left` / `Right` (`±$1`) | `L1` / `R1` (`±$100`) | `L2` / `R2` (`±$1,000`) | `△` opens PS5 numeric keypad |
| **BuckMe** *(Buck Yourself)* | `D-Pad Left` / `Right` (`±$100`) | `L1` / `R1` (`±$1,000`) | `L2` / `R2` (`±$10,000`) | — |
| **Jason's Stash** *(Withdraw / Deposit)* | `D-Pad Left` / `Right` (`±$1`) | `D-Pad Down` / `Up` (`±$100`) | `L2` / `R2` (`±$1,000`) | `△` opens PS5 numeric keypad; `L1` / `R1` keep native Min / Max |

Tap any tier for an immediate step; holding pauses for `320 ms` and then steps at a uniform `75 ms` interval. Custom bindings activate only while a cash picker is open and restore normal controller behavior immediately on exit. Press `△` on ATMs or Jason's Stash anytime to type an exact amount via the PS5 keypad.

---

## Installation

> **Target:** Jailbroken PS5 running **GTA VI (`PPSA38500` `01.002.001`)**. Tested on firmware `12.40` (`CFI-1000A`).

1. Download **`hq-cash-control.elf`** from the [latest release](https://github.com/Amirreza-HQ/hq-cash-control/releases/latest).
2. Send it to your PS5 using **Payload Manager** (`http://<PS5-IP>:8084` — upload and launch) or any payload sender via **`elfldr`** on port `9021`.
3. Launch it **either before starting GTA VI or while already in-game**. Launching a newer version automatically signals the active process to restore original UI strings and hand over cleanly.

---

## Configuration

On first launch the payload creates **`/data/hq-cash-control/config.txt`**. Any edits reload automatically the next time no cash menu is open, and the on-screen button prompts update automatically to reflect your custom amounts.

```ini
# Step sizes for ATMs & Jason's Stash ($1 minimum)
atm_fine=1
atm_med=100
atm_large=1000

# Step sizes for the BuckMe phone app ($100 minimum)
buckme_fine=100
buckme_med=1000
buckme_large=10000

# Linear hold timing in milliseconds
hold_delay_ms=320
repeat_ms=75

# Analog L2/R2 press and release thresholds (0..255)
trigger_press=100
trigger_release=60

# Center left stick X while a picker is open (1=yes, 0=no)
lock_lstick=1

# Startup PS5 notification (1=yes, 0=no)
startup_notify=1

# Built-in on-screen DualSense prompts (1=yes, 0=no)
show_prompts=1

# Native PS5 numeric keypad via Triangle on ATMs & Jason's Stash (1=yes, 0=no)
enable_keypad=1
```

---

## Technical & Troubleshooting

<details>
<summary><strong>Status page & log files</strong></summary>

- Open **`http://<PS5-IP>:9196/`** from any browser on your local network while the payload is running to inspect attachment state, the currently active cash screen (`ATM`, `BuckMe`, `Stash`, or `idle`), and live session logs.
- Logs are written to **`/data/hq-cash-control/cash.log`**, with the previous run rotated to **`/data/hq-cash-control/cash.prev.log`**.

</details>

<details>
<summary><strong>Building from source</strong></summary>

Host unit and machine-code hook tests run locally with `clang` or `gcc` and `python3`. Cross-compiling the PS5 payload requires [PS5 Payload SDK](https://github.com/ps5-payload-dev/sdk) (`v0.50`).

```bash
make test

export PS5_PAYLOAD_SDK=/path/to/ps5-payload-sdk
make
```

</details>

<details>
<summary><strong>Under the hood</strong></summary>

1. **Dynamic `.text` cave & GOT chaining (`src/cave/pad_hook.S`, `src/cave_find.h`):** Scans executable padding for a free code cave and chains `scePadReadState` through its GOT entry (`CASH_PAD_GOT_RVA`) so it coexists cleanly with `ps5-mvfg` and other pad hooks.
2. **Script VM & World module detection (`src/screen_detect.h`):** Locates relocated bytecode script classes and Stash world-module classes using 128-bit signatures across ASLR and save reloads, validating active UI controller/step instances and exact min/max boundaries.
3. **Deterministic linear pulses (`src/repeater.h`, `src/main.c`):** Pre-aligns picker amount values, clears BuckMe's internal rapid-step accumulator (`BM_CTRL + 0x1C8`) before each pulse to eliminate acceleration artifacts, and injects 1-frame pulses so native UI audio and balance previews remain intact.
4. **Resident GXT2 prompt patching (`src/prompts.h`):** Verifies the resident GXT2 text bank (`GXT_BANK_VTABLE`), maps screen-specific text objects into dedicated unused `.bss` buffers (`0xE7C5880..0xE7C5FFF`), and restores original string pointers on exit or hot-reload.
5. **Native PS5 keypad & single-call RPC (`src/ime_keypad.h`, `src/cave/sysui_hook.S`):** Invokes `libSceImeDialog` (`SCE_IME_TYPE_NUMBER`) on the game's pad thread through a lock-protected RPC slot, suppresses post-overlay input cooldown on ATMs via a dynamic `sceSystemServiceGetStatus` GOT hook, and applies typed amounts with closed-loop verification.

</details>

---

## License

Released under the [MIT License](LICENSE) — developed by [Amirreza](https://github.com/Amirreza-HQ).
