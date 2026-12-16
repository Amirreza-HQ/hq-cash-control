# HQ Cash Control

[![Release](https://img.shields.io/github/v/release/Avash-HQ/hq-cash-control?style=flat-square&color=1f6feb)](https://github.com/Avash-HQ/hq-cash-control/releases/latest)
[![License: MIT](https://img.shields.io/badge/license-MIT-green?style=flat-square)](LICENSE)
![PS5 GTA VI](https://img.shields.io/badge/PS5-GTA%20VI%20PPSA38500%2001.002.001-6e40c9?style=flat-square)

**Tired of GTA VI's money slider flying past the exact amount you want?**

In the unmodded game, picking cash amounts at an **ATM**, in the **BuckMe** app, or at **Jason's Stash** is frustrating — tapping takes forever, and holding Left or Right speeds up exponentially until you completely overshoot your number.

**HQ Cash Control** is a lightweight PS5 payload that replaces that runaway acceleration with **three simple, steady step speeds** (`Fine` / `Medium` / `Large`) and adds **native PlayStation button prompts right on screen** so you always know which buttons do what.

![Before and After — HQ Cash Control](docs/before-after.png)

---

## Why Players Love It

- **Works everywhere you move cash:** Supports **ATMs** (Withdraw & Deposit), the **BuckMe** phone app (*Buck Yourself*), and **Jason's Stash** (Withdraw & Deposit).
- **Zero overshoot:** Tap for a single exact step, or hold for a smooth, steady pace that never snowballs out of control.
- **Built-in DualSense prompts:** Shows your exact controls right in the game's UI (works in both **SDR and HDR**, at any resolution, with or without frame gen).
- **Run it anytime:** Send it before opening GTA VI **or** while you're already in-game — there's no strict order to worry about.
- **Plays nicely with other mods:** Tested alongside **`ps5-mvfg`**, **`VI-Patch`**, **`kstuff`**, and custom radio mods, and built to coexist cleanly with other payloads too.
- **Hands-off once running:** Keeps working automatically after you load another save, and turns itself off whenever you exit a money screen so your normal controls are never touched.

---

## Controls

| Menu | Fine Step | Medium Step | Large Step | Native Extras |
| :--- | :--- | :--- | :--- | :--- |
| **ATMs** *(Withdraw & Deposit)* | `D-Pad Left/Right` (`-$1` / `+$1`) | `L1` / `R1` (`-$100` / `+$100`) | `L2` / `R2` (`-$1,000` / `+$1,000`) | — |
| **BuckMe App** *(Buck Yourself)* | `D-Pad Left/Right` (`-$100` / `+$100`) | `L1` / `R1` (`-$1,000` / `+$1,000`) | `L2` / `R2` (`-$10,000` / `+$10,000`) | — |
| **Jason's Stash** *(Withdraw & Deposit)* | `D-Pad Left/Right` (`-$1` / `+$1`) | `D-Pad Down/Up` (`-$100` / `+$100`) | `L2` / `R2` (`-$1,000` / `+$1,000`) | `L1` / `R1` *(Min / Max unchanged)* |

---

## How to Install

> **What you need:** A jailbroken PS5 running **GTA VI (`PPSA38500` update `01.002.001`)**.

### Option 1 — Payload Manager *(Easiest)*
1. Download **`hq-cash-control.elf`** from the [**Latest Release**](https://github.com/Avash-HQ/hq-cash-control/releases/latest).
2. Open Payload Manager in your browser (`http://<PS5-IP>:8084`), upload `hq-cash-control.elf`, and click **Launch**.
3. Play! You can launch it **before starting GTA VI or while already in the game**.

### Option 2 — Any Other Payload Sender
- Send **`hq-cash-control.elf`** to your PS5 on port `9021` (`elfldr`) using your preferred sender — again, before or during the game.

*(Updating is effortless: just send the new `.elf` file anytime and it replaces the old one cleanly without needing to restart GTA VI.)*

---

## Customizing Amounts & Speed *(Optional)*

You don't need to touch any settings — defaults are ready out of the box.
If you ever want bigger or smaller jumps (or faster scrolling), edit **`/data/hq-cash-control/config.txt`** on your PS5 via FTP or Web File Manager:

```ini
# Step sizes for ATMs & Jason's Stash ($1 minimum)
atm_fine=1
atm_med=100
atm_large=1000

# Step sizes for the BuckMe phone app ($100 minimum)
buckme_fine=100
buckme_med=1000
buckme_large=10000

# Hold timing in milliseconds (wait before repeating, then time per step)
hold_delay_ms=320
repeat_ms=75

# Analog L2/R2 press & release sensitivity (0..255)
trigger_press=100
trigger_release=60

# Keep Left Stick centered while picking an amount (1=yes, 0=no)
lock_lstick=1

# Show a PS5 notification once on startup (1=yes, 0=no)
startup_notify=1

# Show the built-in DualSense button prompts on screen (1=yes, 0=no)
show_prompts=1
```

Just save the file — your changes apply automatically without restarting the game, and the on-screen button prompts update to match your custom amounts.

---

## Troubleshooting & Technical Details

<details>
<summary><strong>Status Page & Log Files (If something isn't working)</strong></summary>

- Open **`http://<PS5-IP>:9196/`** in a browser on your network while the payload is running to see whether it's attached to GTA VI and what screen it sees (`ATM`, `BuckMe`, `Stash`, or `idle`).
- Logs are also saved on your PS5 at **`/data/hq-cash-control/cash.log`** (with the previous session backed up as `cash.prev.log`).

</details>

<details>
<summary><strong>Building from Source</strong></summary>

Host unit tests run locally with `clang`/`gcc` and `python3`; building `hq-cash-control.elf` uses the [PS5 Payload SDK](https://github.com/ps5-payload-dev/sdk) (`v0.50`).

```bash
# Run host unit & machine-code hook tests
make test

# Cross-compile for PS5
export PS5_PAYLOAD_SDK=/path/to/ps5-payload-sdk
make
```

</details>

<details>
<summary><strong>Under the Hood (For Developers)</strong></summary>

1. **Dynamic `.text` Cave & GOT Chaining (`src/cave/pad_hook.S`, `src/cave_find.h`):** Scans free executable padding for a cave and chains `scePadReadState` via its GOT entry (`CASH_PAD_GOT_RVA`) so it coexists cleanly with `ps5-mvfg` and other pad hooks.
2. **Script VM & World Module Tracking (`src/screen_detect.h`):** Locates relocated VM script bytecode classes via 128-bit signatures across ASLR and save reloads, validating active controller/step instances and exact min/max bounds.
3. **Deterministic Stepping (`src/repeater.h`, `src/main.c`):** Pre-aligns picker amount values, clears BuckMe's internal rapid-step accumulator (`BM_CTRL + 0x1C8`) to eliminate exponential speedups, and injects clean 1-frame pulses so native sounds and UI previews remain intact.
4. **Resident GXT2 Prompt Hooks (`src/prompts.h`):** Updates screen-specific text objects safely using unused `.bss` buffers (`0xE7C5880..0xE7C5FFF`) and restores original pointers on exit or hot-reload.

</details>

---

**MIT License** — made by **Avash ([Avash-HQ](https://github.com/Avash-HQ))**.
