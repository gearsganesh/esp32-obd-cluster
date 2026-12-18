# ESP32 OBD-II Instrument Cluster

A premium-looking digital instrument cluster for any OBD-II car. An ESP32 pairs with a **Bluetooth LE ELM327** adapter, polls the ECU and drives a touch display. One firmware runs on every screen size: the UI is laid out from the panel's resolution and shape, so the 2.8", 3.5" and 1.75" round panels need only a board profile.

![Drive page on 2.8", 3.5" and 1.75" round](docs/screens/drive_all_sizes.png)

## Features

| Page | What it shows |
|---|---|
| **Race ECU** | Ported from the Gearsmotortune head-unit app (dark mode): 15-LED shift strip (starts at the shift rpm, flashes blue 500 rpm later), segmented bar tach, SPEED / GEAR (estimated from Etios Liva ratios) / RPM panels, 8 channel tiles (water, battery, throttle, load, intake, MAP, ignition, km/L) that flash red on warning |
| **Drive** | 270° RPM arc with tick scale and redline zone, big digital speed, F1-style shift-light strip, coolant / intake / AFR / boost side gauges, boot needle sweep |
| **Engine** | Coolant, oil temp, intake air, battery, engine load, ignition timing |
| **Air / Fuel** | AFR (wide-band lambda), boost, MAF, throttle, short/long fuel trims |
| **Trend** | 30 s rolling chart of speed and RPM |
| **Performance** | Automatic 0-100 km/h (0-60 mph) timer, best/last run, top speed, peak boost |
| **Trip** | Distance, drive time, average speed, fuel used, average and instant economy |
| **Diagnostics** | Read / clear trouble codes (stored + pending, MIL state, descriptions), VIN, protocol, adapter info, poll rate |
| **Settings** | Metric/imperial, fuel type, boost in psi, shift light / redline / scale, brightness, demo mode, forget adapter, touch calibration |

Also included:
- **Warning banner** on every page for critical coolant, oil temperature, charging voltage or low fuel. Tap it to dismiss.
- **Colour-coded thresholds** on every gauge (normal / amber / red).
- **Demo mode** with a built-in ELM327 emulator and a vehicle model, so the cluster runs on the bench without a car.

Swipe left/right to change pages.

<details><summary>All pages, 320x240 (2.8")</summary>

![](docs/screens/pages_320x240.png)
</details>
<details><summary>All pages, 480x320 (3.5")</summary>

![](docs/screens/pages_480x320.png)
</details>
<details><summary>All pages, 466x466 round (1.75")</summary>

![](docs/screens/pages_466_round.png)
</details>

## Hardware

Default target: **ESP32-2432S028R "Cheap Yellow Display"**, an ESP32 with a 2.8" 320x240 ILI9341 panel and XPT2046 resistive touch on one board.

| PlatformIO env | Hardware |
|---|---|
| `cyd28` | ESP32-2432S028R 2.8" (ILI9341) |
| `cyd28_st7789` | Newer CYD revision with 2 USB ports (ST7789 panel). Use this if colours look inverted |
| `ili9341_28` | ESP32 DevKit + separate 2.8" ILI9341 SPI module. Wiring is in [`src/board/board_ili9341_28.h`](src/board/board_ili9341_28.h) |
| `st7796_35` | ESP32 DevKit + 3.5" 480x320 ST7796 SPI module, same wiring |
| `ili9341_28_split` (default) | ESP32 DevKit + 2.8" ILI9341 with touch on its own SPI bus, backlight on 3V3 (the nova-box bench unit). Wiring in [`src/board/board_ili9341_28_split.h`](src/board/board_ili9341_28_split.h) |

**OBD adapter:** any **BLE** ELM327 clone (Vgate iCar Pro BLE, Veepeak BLE, OBDLink CX, Carista, generic "OBDII"/"V-LINK" BLE dongles). The firmware detects the common GATT layouts (`FFF0`, `FFE0`, `18F0`, and a generic notify+write fallback).
> Classic-Bluetooth-only adapters (the very cheap "OBDII" ones paired with PIN 1234) are **not** BLE and won't be found. Check that yours says BLE / Bluetooth 4.0.

## Build & flash

1. Install [VS Code](https://code.visualstudio.com/) + the **PlatformIO** extension (or `pip install platformio`).
2. Open this folder, choose the environment for your board (bottom status bar, or `default_envs` in `platformio.ini`).
3. Connect the board over USB and run **Upload** (`pio run -e cyd28 -t upload`), then **Monitor** for logs.

### First boot
1. **Touch calibration.** Tap the arrow in each corner. This runs once and is saved. Hold your finger on the screen while powering up to redo it, or use *Settings → Calibrate touch*.
2. **Adapter.** Plug the ELM327 into the car's OBD port and switch the ignition on. The cluster scans for 5 s, picks the most likely adapter and remembers its address for instant reconnects. Use *Settings → Forget adapter* to pair a different one.
3. **No car nearby?** Turn on *Settings → Demo mode*.

The status bar shows the link state: `SCANNING` → `ADAPTER INIT` → `SEARCHING ECU` → `ONLINE`. `IGNITION OFF` means the adapter is connected but the ECU isn't answering; battery voltage is still shown.

## Build & flash from the Raspberry Pi (nova-box)

The ESP32 is plugged into the Pi over USB (`/dev/ttyUSB0`, CH340). PlatformIO lives in a venv on the Pi:

```bash
ssh nova-box
cd ~/apps/esp32-obd
~/pio-venv/bin/pio run -t upload --upload-port /dev/ttyUSB0
```

The first build takes ~9 min on the Pi (deep+ dependency scan), later ones ~6 min.
A full backup of the previous "ESP32 Pod" firmware is at `~/backups/pod-0.9_full_4MB.bin`
(restore: `~/pio-venv/bin/esptool --port /dev/ttyUSB0 write-flash 0 ~/backups/pod-0.9_full_4MB.bin`).

**Serial console** (115200 baud, one command per line): `DEMO 0|1` (saved), `PAGE n`, `STATUS`.
Opening the port resets the board; wait ~15 s for boot (10 s of that is the optional touch-calibration prompt on an uncalibrated unit).

**Screenshots without looking at the panel:** the simulator also builds headless with plain g++ (no SDL, no zlib;
it writes `.ppm`). See `-DCLUSTER_HEADLESS`; `~/apps/sim-build` on the Pi has a build.

## How it works

```
 ┌───────────── core 0 ──────────────┐        ┌────────── core 1 ──────────┐
 │ NimBLE ⇄ ElmTransport ⇄ OBD worker│ writes │ channel table → LVGL pages │
 │  (BLE or emulator)    ELM327 text │ ─────► │  units, thresholds, trip   │
 └───────────────────────────────────┘        └────────────────────────────┘
```

- **`src/obd/`**: the ELM327 session and poll scheduler. It doesn't depend on the transport: BLE on the device, the emulator in demo mode and on the PC.
  - Init: `ATZ ATE0 ATL0 ATS0 ATH0 ATAT1 ATSP0`, then the supported-PID bitmaps (`0100/0120/0140/0160`). Only PIDs the ECU supports are polled; a PID that keeps returning `NO DATA` is dropped.
  - Tiered polling: RPM and speed every cycle; MAP, throttle, lambda, load, MAF and timing two per cycle; temperatures, trims, fuel and voltage one every other cycle.
  - On CAN cars it appends the ELM "response count" digit (`010C1`), which roughly doubles the update rate. It turns itself off automatically if an adapter rejects it.
  - Fallbacks: wide-band lambda `0x34` → `0x24` → commanded `0x44`; voltage `0x42` → `ATRV`; fuel rate `0x5E` → estimated from MAF → speed-density (MAP/IAT/RPM + the engine size set in Settings).
- **`src/core/`**: channel table (canonical metric units + thresholds), unit conversion, trip computer, 0-100 timer, settings (NVS).
- **`src/ui/`**: LVGL 9 pages and the theme / layout engine.
- **`src/hal/`, `src/board/`**: LovyanGFX display/touch/backlight glue and the board profiles.

## Adapting to another display

Sizes are written against a 240 px reference and scaled with `S()`. Fonts are picked from a size ladder of Barlow Semi Condensed renders, and round panels get their own layout (gauge around the rim, content kept inside the circle). To support a new panel:

1. Copy a header in `src/board/` and set the LovyanGFX panel, bus and touch config plus `BOARD_NAME`, `BOARD_ROTATION`, `BOARD_ROUND`, `BOARD_TOUCH_CAL`.
2. Add it to `src/board/board.h` and add an `[env:...]` in `platformio.ini`.

No UI code changes are needed. The screenshots above come from the same UI code at 320x240, 480x320 and 466x466.

**1.75" round (466x466 AMOLED):** the round layout is finished and checked in the simulator. These modules are usually ESP32-S3 boards with a CO5300/SH8601 QSPI panel and a CST92xx touch chip, and LovyanGFX has drivers for both. Their pin and offset settings vary by vendor, so a board profile for it will be added once the exact module is known.

## PC simulator & tests

The UI, the OBD stack and the emulator also build on Linux/macOS with SDL2. Use the simulator to preview layout changes without flashing:

```bash
sudo apt install cmake libsdl2-dev zlib1g-dev     # macOS: brew install cmake sdl2
cmake -S simulator -B build && cmake --build build -j
./build/cluster_sim                      # 320x240 window, mouse = touch, drag to swipe
./build/cluster_sim --size 480x320
./build/cluster_sim --size 466 --round
./build/cluster_sim --shot out --at 12   # headless: PNG of every page after 12 s of demo driving
./build/obd_tests                        # ELM327 parser + end-to-end pipeline tests
```

Fonts are generated with `tools/gen_fonts.sh` (needs `npm i -g lv_font_conv`).

## Notes

- **Update rate** depends on the adapter and the car's protocol: roughly 10-25 PID requests/s on CAN cars with a decent BLE adapter (shown on the Diagnostics page). The 0-100 timer interpolates between speed samples, but its accuracy is still limited by that rate.
- **Fuel figures** use PID 0x5E when available, otherwise an estimate from air mass (petrol density). Treat them as indicative.
- **AFR** needs a wide-band O2 sensor PID. Cars with only narrow-band sensors show the ECU's commanded value.
- Don't operate the touch screen while driving. Clear codes only with the engine off.

Fonts: Barlow Semi Condensed (SIL OFL, see `assets/fonts/OFL-Barlow.txt`) and Font Awesome symbols as shipped with LVGL.
