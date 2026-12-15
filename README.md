# HQ Cash Control (`0.1.0`)

Smooth, linear **Crimson Desert-style** 3-tier cash controls for **GTA VI (`PPSA38500` `01.002.001`)** on **ATMs** and the **BuckMe** phone app — no more exponential runaway when holding Left/Right.

Designed to coexist cleanly with **`ps5-mvfg`**, **HQ Radio**, and **VI-Patch**.

## Default Controls (While ATM or BuckMe Amount Picker is Open)

| Tier | Buttons | ATM Step | BuckMe Step |
| :--- | :--- | :---: | :---: |
| **Fine** | `D-Pad Left` / `D-Pad Right` | `-$1` / `+$1` | `-$100` / `+$100` |
| **Medium** | `L1` / `R1` | `-$100` / `+$100` | `-$1,000` / `+$1,000` |
| **Large** | `L2` / `R2` | `-$1,000` / `+$1,000` | `-$10,000` / `+$10,000` |

- **Tap**: Immediate single step.
- **Hold**: Waits `320 ms`, then rolls smoothly at a constant linear pace (`75 ms` per step — ~13.3 steps/sec).
- Automatically pauses and restores normal controls the instant you exit the ATM or BuckMe transfer screen.

## Customizing Step Sizes & Speed

On first launch, HQ Cash Control creates `/data/hq-cash-control/config.txt` on your PS5:

```ini
atm_fine=1
atm_med=100
atm_large=1000
buckme_fine=100
buckme_med=1000
buckme_large=10000
hold_delay_ms=320
repeat_ms=75
lock_lstick=1
startup_notify=1
```

Changes to `config.txt` reload automatically while idle (no restart needed).

## How to Build via GitHub Actions

1. Create a new private repository on GitHub.
2. Upload all files and folders from this folder (including the hidden `.github` folder!).
3. Open the **Actions** tab, click the latest **Build HQ Cash Control** run, and wait ~30 seconds.
4. Download the **`hq-cash-control-0.1.0`** artifact and unzip **`hq-cash-control.elf`**.

## Payload Order on PS5

1. `kstuff` (if needed)
2. `ps5-mvfg` (optional frame generation)
3. Launch GTA VI (you can send `hq-cash-control.elf` before or after the game starts)
4. `hq-radio` + `hq-cash-control.elf` (can be sent in either order)
