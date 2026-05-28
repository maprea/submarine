# Submarine — Toddler Music Box

A screen-free, button-only music box built for a toddler who loves *Yellow Submarine*. The idea is simple: pick up the box, press a button, and the music plays. No screen to stare at, no app to navigate, no subscription — just a handful of favourite songs accessible with one finger.

It runs on an Arduino Nano and a DFPlayer Mini module, is powered by two rechargeable 18650 cells, and lives in a custom enclosure. The playlist lives on a microSD card, so swapping or adding songs only requires a file copy.

---

## Safety

> Working with Li-ion cells carries real risks. Follow these precautions:

- Use matched 18650 cells (same brand, capacity, age).
- Never use dented, swollen, or damaged cells.
- Do not leave charging unattended for long periods.
- Keep cells away from heat sources and flammable materials.
- If a cell gets hot, swells, or smells unusual — stop immediately and move it outdoors.

> This project is provided as-is for educational and personal use. The author accepts no responsibility for damage, injury, or loss resulting from building or using this device. Build and use at your own risk.

---

## Features

- Screen-free, big-button interface
- PREV / PLAY-PAUSE / NEXT navigation (PREV restarts the current track once it's past the first few seconds)
- 5 shortcut buttons — jump directly to a favourite track
- Long-press PREV or NEXT to adjust volume
- Auto-sleep after 5 minutes of inactivity; wake with PLAY/PAUSE
- Rechargeable via USB (TP4056 + 18650 cells)
- Expandable playlist — add songs by copying files to the SD card

---

## Bill of Materials

| Component | Qty | Notes |
|-----------|-----|-------|
| Arduino Nano | 1 | ATmega328P |
| DFPlayer Mini | 1 | [DFRobot wiki](https://wiki.dfrobot.com/dfr0299/docs/20905) |
| microSD card | 1 | ≤32 GB, formatted FAT32 |
| MT3608 boost converter module | 1 | Adjust trimpot to output 5 V |
| TP4056 charger module **with protection** | 1 | Must include DW01A protection chip — check listing carefully |
| 18650 Li-ion cells | 2 | Matched pair (same brand, same age) |
| Speaker | 1 | 3 W, 4 Ω or 8 Ω |
| Tactile push buttons | 8 | Any momentary push-to-make type |
| On/off toggle switch | 1 | |
| Resistor 1 kΩ | 1 | Voltage divider for DFPlayer RX line |
| Resistor 2.2 kΩ | 1 | Voltage divider for DFPlayer RX line |
| Prototype board or PCB | 1 | |
| Jumper wires | — | |

> **TP4056 note:** There are two variants of this module. The one with protection usually has 6 pads (including OUT+ and OUT−); the plain one only has 4. You need the 6-pad version. It should ship a protection IC (DW01A) and a dual mosfet package (8205A) to be sure.

---

## Wiring

![Schematic](submarine_schematics.png)

### Pin mapping

| Arduino pin | Connected to |
|-------------|--------------|
| D2 | PREV button |
| D3 | PLAY/PAUSE button (also sleep wake-up interrupt) |
| D4 | NEXT button |
| D5 | FAV 1 button |
| D6 | FAV 2 button |
| D7 | FAV 3 button |
| D8 | FAV 4 button |
| D9 | FAV 5 button |
| D10 | DFPlayer TX → Nano RX |
| D11 | DFPlayer RX ← Nano TX (via 1 kΩ / 2.2 kΩ voltage divider) |

All buttons are wired between their pin and GND. The firmware enables internal pull-up resistors, so no external pull-ups are needed.

### Voltage divider on DFPlayer RX

The Arduino Nano outputs 5 V logic; the DFPlayer RX pin expects 3.3 V. A simple resistor divider on the TX line of the Nano protects the module:

```
Nano D11 ── 1 kΩ ── DFPlayer RX
                 └── 2.2 kΩ ── GND
```

### Power path

```
2× 18650 (parallel)
        │
   TP4056 (OUT+ / OUT−)   ← charge via USB here
        │
   MT3608 boost (set to 5 V)
        │
      5 V rail
      ├── Arduino Nano VIN
      └── DFPlayer Mini VCC
```

> **Important:** Always connect the rest of the circuit to **OUT+** and **OUT−** on the TP4056, never to B+ / B−. Using the B pins bypasses the protection circuit entirely.

---

## SD Card Setup

1. Format the card as **FAT32**.
2. Create a folder named **`Mp3`** at the root of the card (exact capitalisation).
3. Copy your MP3 files into that folder, named with a 4-digit prefix:

```
Mp3/
  0001_Yellow Submarine.mp3
  0002_Eleanor Rigby.mp3
  0003_For No One.mp3
  ...
```

The firmware auto-detects the highest track number on startup — you can add songs without touching the code.

### Example playlist

| # | Song |
|---|------|
| 0001 | Yellow Submarine |
| 0002 | Eleanor Rigby |
| 0003 | For No One |
| 0004 | Come Together |
| 0005 | Octopus's Garden |
| 0006 | Here Comes The Sun |
| 0007 | Something |
| 0008 | Yendo de la cama al living |
| 0009 | Peluca telefónica |
| 0010 | Inconsciente colectivo |
| 0011 | Demoliendo hoteles |
| 0012 | Raros peinados nuevos |
| … | … |

---

## Customising the Favourite Buttons

The 5 FAV buttons jump directly to a specific track number. Each button can hold **up to 5 different songs**, selected by how many times you press it in quick succession (within `MULTI_PRESS_MS`, default 2 s): one press plays the first song, two presses the second, and so on. Edit the array at the top of `submarine.ino`:

```cpp
const uint16_t FAV_SONGS[FAV_ROWS][NUM_FAV] = {
//    FAV1 FAV2 FAV3 FAV4 FAV5
    {  1,   5,  10,  15,  20 },   // 1× press
    {  2,   6,  11,  16,  21 },   // 2× press
    {  0,   0,   0,   0,   0 },   // 3× press
    {  0,   0,   0,   0,   0 },   // 4× press
    {  0,   0,   0,   0,   0 },   // 5× press
};
```

- **Rows** = press count (top row = single press, next row = double press, …).
- **Columns** = the five FAV buttons (FAV1 … FAV5).
- Each number is the 4-digit prefix of the file you want. So `5` → `0005_Octopus's Garden.mp3`.
- A `0` means "not set" — pressing that many times falls back to the single-press song in the top row. This is why the unused rows above are all `0`.

So with the example above, pressing FAV1 once plays track `1`; pressing it twice within 2 seconds plays track `2`; pressing it three or more times falls back to track `1`.

You can also tweak these constants near the top of the file:

| Constant | Default | Meaning |
|----------|---------|---------|
| `VOLUME_DEFAULT` | 20 | Starting volume (0–30) |
| `INACTIVITY_TIMEOUT` | 300000 | ms before auto-sleep (5 min) |
| `LONG_PRESS_VOL` | 1000 | ms hold before volume changes |
| `PREV_RESTART_MS` | 5000 | ms into a track after which PREV restarts it instead of going back |
| `MULTI_PRESS_MS` | 2000 | max gap between FAV presses counted as one sequence |

---

## Uploading the Code

1. Install [Arduino IDE](https://www.arduino.cc/en/software).
2. Open the Library Manager and install **DFRobotDFPlayerMini**.
3. Open `submarine.ino`.
4. Select **Tools → Board → Arduino Nano** and **Processor → ATmega328P (Old Bootloader)** if your Nano is an older clone.
5. Connect the Nano via USB and click **Upload**.

---

## Using the Box

| Button | Short press | Long press (hold > 1 s) |
|--------|-------------|-------------------------|
| PREV | Previous track, or restart current track (see below) | Volume down (steps every 0.5 s) |
| PLAY/PAUSE | Play / Pause | — |
| NEXT | Next track | Volume up (steps every 0.5 s) |
| FAV 1–5 | Jump to favourite track (press 2× quickly for a second song) | — |

- **PREV** behaves like a typical music player: press it within the first **5 seconds** of a track to skip to the *previous* track, or press it later to *restart the current* track from the beginning. (On the very first track, PREV always restarts it.)
- After the last track, playback stops and the inactivity timer starts.
- After 5 minutes of being paused or idle the box goes to sleep (very low power draw).
- Press **PLAY/PAUSE** to wake it; it resumes the last track it was on.

---

## Charging

- Plug a USB cable into the **TP4056 module** (not the Arduino).
- The module's LED turns red while charging and blue (or green, depending on variant) when done.
- It is simplest to charge with the box switched off. Pass-through charging while playing is not wired in this design.
- With 2× 3000 mAh cells you can expect roughly **30–50 hours of playback** and about **12 days of standby**.

---

## Troubleshooting

| Symptom | Likely cause | Fix |
|---------|-------------|-----|
| LED blinks rapidly at startup | DFPlayer not detected | Check D10/D11 wiring; reseat SD card; verify card is FAT32 with a `Mp3` folder |
| No sound | Speaker wiring or volume at 0 | Check speaker connection; long-press NEXT to raise volume |
| Box shuts off immediately | MT3608 not outputting 5 V | Turn the trimpot slowly clockwise while measuring output with a multimeter |
| Wrong song on FAV button | FAV_SONGS array mismatch | Edit `FAV_SONGS` in `submarine.ino` to match your track numbers |
| Plays from track 1 after wake | Expected behaviour | The box remembers the last track and resumes it after wake |
