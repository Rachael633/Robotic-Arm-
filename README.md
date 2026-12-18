# Tendon-driven robotic hand

A 3D-printed, tendon-driven robotic hand. The servos sit in a fixed forearm housing and pull
tendons through PTFE sleeves. The plan is a working hand first, then real-time speech to ASL.

This first step is the **test finger**: one finger, two joints, two servos, controlled by typing
commands from your laptop.

| Folder | What it is |
|---|---|
| [`firmware/test_finger/`](firmware/test_finger/test_finger.ino) | ESP32 code for the test finger |
| [`sim/wokwi/`](sim/wokwi/README.md) | run the test finger in your browser with the Wokwi simulator, no hardware needed |

## What you need

Items marked **guess** come from the design brief and are not confirmed yet. If you have
different parts, say so and the code can be changed to match.

- ESP32 dev board, the common ESP32-WROOM "DevKit" kind (**guess**)
- PCA9685 16-channel servo driver board (for example Adafruit 815 or a clone)
- 2x MG996R servos: one for the base knuckle, one for the middle knuckle
- A 6 V power supply for the servos that can give **at least 5 A** (each MG996R can draw about
  2.5 A when it strains). Do not power servos from the ESP32 or from USB.
- Jumper wires and a USB cable for the ESP32

## Wiring

```
 ESP32                PCA9685                       6 V supply
 -----                -------                       ----------
 3V3  -------------->  VCC   (logic power)
 GND  -------------->  GND  <-------------------->  -  (negative)
 GPIO21 (SDA) ------>  SDA
 GPIO22 (SCL) ------>  SCL
                       V+ (green screw terminal) <-  +  (positive)
                       channel 0  <- knuckle servo (base joint, MCP)
                       channel 1  <- middle servo  (middle + tip joints, PIP/DIP)
```

- Servo plugs go on the 3-pin headers: **brown/black wire on the pin labelled GND**, red on V+,
  orange/yellow (signal) on PWM. A plug put on backwards won't work and can damage the servo.
- The ESP32 ground, the PCA9685 ground and the supply's negative must all be connected. A missing
  common ground is the most common reason servos twitch or don't move.
- **ESP32-S3 boards:** they usually use GPIO8 (SDA) and GPIO9 (SCL). Change `SDA_PIN` and
  `SCL_PIN` at the top of the sketch.
- Keep a way to cut the 6 V supply quickly (a switch, or just unplug it) while testing.

## Flashing the code

1. Install the [Arduino IDE](https://www.arduino.cc/en/software) (version 2).
2. Add ESP32 support: **File > Preferences > Additional boards manager URLs**, paste
   `https://espressif.github.io/arduino-esp32/package_esp32_index.json`, then
   **Tools > Board > Boards Manager**, search `esp32`, install **esp32 by Espressif Systems**.
3. Install the servo driver library: **Tools > Manage Libraries**, search
   `Adafruit PWM Servo Driver`, install it (accept the extra libraries it asks for).
4. Open `firmware/test_finger/test_finger.ino`.
5. **Tools > Board > esp32 > ESP32 Dev Module** (or your board), and pick the port under
   **Tools > Port**.
6. Click **Upload**. If it hangs at "Connecting...", hold the **BOOT** button on the ESP32 until
   the upload starts.
7. Open **Tools > Serial Monitor**, set it to **115200 baud** and **Newline**. You should see
   `Test finger ready.`

## Calibrating (do this first)

Servos have no idea where your finger's limits are. Out of the box the code only lets each joint
move in a small safe window (1400 to 1600 microseconds) so nothing can snap. Calibration finds
the real open and closed positions and saves them on the ESP32, so you only do it once (and
again if you rebuild the finger or re-tie a tendon).

**Before the first power-up**, leave the tendons loose or the spools off the servos: on power-up
the servos jump to the "open" position.

For each joint (0 = knuckle, 1 = middle), with the tendons attached:

1. `RAW 0 1500` moves the joint to the servo's centre.
2. Step towards open in small amounts, for example `RAW 0 1400`, `RAW 0 1300`... Stop when the
   finger is straight and the tendon is just taut, without the servo buzzing or straining.
3. `SETOPEN 0` saves that position as fully open.
4. Step the other way (`RAW 0 1600`, `RAW 0 1700`...) until the joint is fully bent. Back off a
   little from the point where it stops moving or the servo hums.
5. `SETCLOSED 0` saves it as fully closed.
6. Repeat for joint 1. Then `STATUS` shows the saved values.

Steps of 50 to 100 microseconds are a good size. If a servo hums or gets hot, it is straining
against the tendon: send `OFF` and back off that limit. `RESETCAL` returns to the safe defaults.

## Moving the finger

Positions go from `0` (open) to `1` (closed). The optional last number is how long the move takes
in milliseconds (default 500).

| Type this | It does |
|---|---|
| `F` | close the finger (make a fist) |
| `O` | open the finger |
| `P 1 1` | both joints closed (same as `F`) |
| `P 1 0` | bend only at the knuckle, finger straight ("bent B" shape) |
| `P 0 1 800` | hook the finger ("X" shape) over 0.8 seconds |
| `M 1 0.5` | move only the middle joint to half way |
| `OFF` | stop driving the servos so they go limp |
| `STATUS` | show the calibration and where each joint is |
| `HELP` | list the commands |

Bench test from the design brief: the finger is "done" when it bends to set angles repeatably and
can hold a light object. Try `F` and `O` 50 times and check it lands in the same place.

## Known limits

- The servos jump to "open" on power-up, because hobby servos can't report where they are.
- After `OFF`, the next command starts from the last commanded position, so the servo may jump
  if you moved the finger by hand.
- No watchdog yet. The software plan's "relax after 2 s without commands" belongs to the later
  streaming protocol; while you type by hand it would keep opening the finger.
- `setOscillatorFrequency(27000000)` is the typical value for PCA9685 boards; individual boards
  vary by a few percent, which calibration absorbs.
