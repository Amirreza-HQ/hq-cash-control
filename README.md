<h1 align="center">HQ Cash Control</h1>

<p align="center">
  Linear cash controls and on-screen DualSense prompts for Grand Theft Auto VI on PS5.
</p>

<p align="center">
  <code>PPSA38500</code> &nbsp;&middot;&nbsp;
  <code>01.002.001</code> &nbsp;&middot;&nbsp;
  <a href="https://github.com/Avash-HQ/hq-cash-control/releases/latest">Download</a>
</p>

---

In vanilla GTA VI, holding Left or Right on an ATM, the BuckMe app, or Jason's Stash accelerates exponentially, making it tedious to select an exact amount without tapping repeatedly or overshooting.

**HQ Cash Control** is a PS5 payload that replaces that exponential acceleration with three fixed linear step sizes (fine, medium, large) and displays the matching button hints directly in the game's UI. You can send the payload before starting GTA VI or at any point while playing, and it runs alongside `ps5-mvfg`, `VI-Patch`, `kstuff`, custom radio payloads, and other mods.

<p><img src="docs/before.png" width="100%" alt="Vanilla GTA VI ATM deposit screen"></p>

<p><img src="docs/after.png" width="100%" alt="GTA VI ATM deposit screen with HQ Cash Control prompts"></p>

## Controls

| Menu | Fine | Medium | Large | Notes |
| :--- | :--- | :--- | :--- | :--- |
| **ATMs** (Withdraw / Deposit) | `D-Pad Left` / `Right` (`±$1`) | `L1` / `R1` (`±$100`) | `L2` / `R2` (`±$1,000`) | — |
| **BuckMe** (Buck Yourself) | `D-Pad Left` / `Right` (`±$100`) | `L1` / `R1` (`±$1,000`) | `L2` / `R2` (`±$10,000`) | — |
| **Jason's Stash** (Withdraw / Deposit) | `D-Pad Left` / `Right` (`±$1`) | `D-Pad Down` / `Up` (`±$100`) | `L2` / `R2` (`±$1,000`) | `L1` / `R1` keep native Min / Max |

Tap a button for a single step; holding pauses for `320 ms` and then repeats at a steady linear pace. Normal controller bindings return as soon as the cash picker closes.

## Installation

1. Download **`hq-cash-control.elf`** from the [latest release](https://github.com/Avash-HQ/hq-cash-control/releases/latest).
2. Send it to your PS5 using **Payload Manager** (`http://<PS5-IP>:8084` — upload and launch) or any payload sender on `elfldr` port `9021`.
3. You can send it before launching GTA VI or while already in-game. Launching a newer `.elf` replaces the running instance without restarting the game.

## Compatibility

- Tested on PS5 firmware `12.40` (`CFI-1000A`) with **GTA VI (`PPSA38500` `01.002.001`)**.
- Runs alongside `ps5-mvfg`, `VI-Patch`, `kstuff`, custom radio payloads, and other mods.
- Re-resolves game script addresses automatically if you load a save or start a new game.
- Prompts use GTA VI's built-in text objects, so they render in both SDR and HDR at any output resolution.

## Configuration

On first run the payload writes **`/data/hq-cash-control/config.txt`**. Edits reload automatically whenever no cash menu is open, and the on-screen button hints update to match your custom step values.

```ini
# Step sizes for ATMs & Jason's Stash ($1 minimum)
atm_fine=1
atm_med=100
atm_large=1000

# Step sizes for BuckMe ($100 minimum)
buckme_fine=100
buckme_med=1000
buckme_large=10000

# Hold timing in milliseconds
hold_delay_ms=320
repeat_ms=75

# Analog L2/R2 press & release thresholds (0..255)
trigger_press=100
trigger_release=60

# Center left stick X while a picker is open (1=yes, 0=no)
lock_lstick=1

# Startup PS5 notification (1=yes, 0=no)
startup_notify=1

# On-screen DualSense button prompts (1=yes, 0=no)
show_prompts=1
```

## Status and logs

While running, the payload serves a plain-text status and log page at **`http://<PS5-IP>:9196/`** showing whether it is attached to the game and which screen is active (`ATM`, `BuckMe`, `Stash`, or `idle`). Logs are written to **`/data/hq-cash-control/cash.log`** (previous session in `cash.prev.log`).

## Building

Host tests run with `clang` or `gcc` and `python3`. Cross-compiling the PS5 payload requires [PS5 Payload SDK](https://github.com/ps5-payload-dev/sdk) (`v0.50`).

```bash
make test

export PS5_PAYLOAD_SDK=/path/to/ps5-payload-sdk
make
```

<details>
<summary>Technical notes</summary>

1. **Pad hook (`src/cave/pad_hook.S`, `src/cave_find.h`):** Scans free `.text` padding for a cave and chains `scePadReadState` via its GOT slot (`CASH_PAD_GOT_RVA`) rather than overwriting other pad hooks.
2. **Screen detection (`src/screen_detect.h`):** Locates relocated VM script bytecode classes and Stash world-module classes using 128-bit signatures across ASLR and save reloads, validating active controller/step objects and bounds.
3. **Linear pulse stepping (`src/repeater.h`, `src/main.c`):** Pre-aligns picker amounts, clears BuckMe's rapid-step accumulator (`BM_CTRL + 0x1C8`) to prevent acceleration artifacts, and injects 1-frame pulses so native UI audio and balance previews work normally.
4. **Prompt patching (`src/prompts.h`):** Validates the resident GXT2 text bank (`GXT_BANK_VTABLE`), redirects screen-specific text objects to dedicated `.bss` buffers (`0xE7C5880..0xE7C5FFF`), and restores original string pointers on exit or hot-reload.

</details>

## License

MIT — see [LICENSE](LICENSE). Written by [Avash](https://github.com/Avash-HQ).
