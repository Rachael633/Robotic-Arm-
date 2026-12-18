# Try the test finger in your browser (no hardware needed)

[Wokwi](https://wokwi.com) is a free online electronics simulator. It runs the real test finger
code on a pretend ESP32, with a pretend PCA9685 board and two servos you can watch turn.

You need a free Wokwi account (sign in with Google or GitHub) so you can save the project. The
setup takes about 10 minutes and you only do it once.

Wokwi has no built-in PCA9685 part, so this folder includes a small simulated one
(`pca9685.chip.c`). It is only for the simulator; it never goes on the real board.

## Files in this folder

| File | What it is |
|---|---|
| `diagram.json` | the circuit: ESP32, PCA9685, two servos and the wires between them |
| `pca9685.chip.json`, `pca9685.chip.c` | the simulated PCA9685 board |
| `libraries.txt` | tells Wokwi to install the Adafruit servo driver library |

The code itself is the real sketch, [`firmware/test_finger/test_finger.ino`](../../firmware/test_finger/test_finger.ino).

## Set it up (once)

Each step that says "copy" means: open the file on GitHub, click the **Copy raw file** button
(two overlapping squares, top right of the file), then paste into Wokwi.

1. Go to <https://wokwi.com/projects/new/esp32> and sign in. You get a project with a
   `sketch.ino` tab and a `diagram.json` tab.
2. **Add the simulated PCA9685.** In the diagram area on the right, click the blue **+** button,
   choose **Custom Chip**, type the name `pca9685`, pick **C**, and click **Create Chip**.
   Two new tabs appear: `pca9685.chip.json` and `pca9685.chip.c`.
3. Click the `pca9685.chip.json` tab, select everything in it (Ctrl+A, or Cmd+A on a Mac), and
   paste in a copy of [`pca9685.chip.json`](pca9685.chip.json).
4. Do the same for the `pca9685.chip.c` tab with [`pca9685.chip.c`](pca9685.chip.c).
5. Do the same for the `diagram.json` tab with [`diagram.json`](diagram.json). The diagram now
   shows the ESP32, the PCA9685 and two servos, already wired.
6. Do the same for the `sketch.ino` tab with
   [`firmware/test_finger/test_finger.ino`](../../firmware/test_finger/test_finger.ino).
7. **Add the library.** Click the **Library Manager** tab (next to the file tabs), click the
   purple **+**, search `Adafruit PWM Servo Driver`, and click it. A `libraries.txt` tab appears.
8. Click **Save** (top left) and give the project a name, so you don't have to do this again.

## Run it

1. Click the green **Play** button above the diagram. The first build takes up to a minute.
2. A Serial Monitor opens under the diagram and shows `Test finger ready.`
3. Click in the box at the bottom of the Serial Monitor and type commands, pressing Enter after
   each one.

Try this, in order:

| Type | What you should see |
|---|---|
| `HELP` | the list of commands |
| `F` | both servos turn a little: the finger "closes" inside the small safe range it uses before calibration |
| `O` | they turn back |
| `RAW 0 1000` then `SETOPEN 0` | the knuckle servo swings one way, and that position is saved as "open" |
| `RAW 0 2000` then `SETCLOSED 0` | it swings the other way, saved as "closed" |
| `RAW 1 1000`, `SETOPEN 1`, `RAW 1 2000`, `SETCLOSED 1` | the same for the middle servo |
| `F` and `O` | now both servos make the full swing |
| `P 1 0` then `P 0 1 2000` | only the knuckle closes; then it opens while the middle joint closes slowly over 2 seconds |
| `STATUS` | the saved limits and where each joint is |
| `M 0 2` | an error message, because positions must be between 0 and 1 |

Click **Stop**, then **Play** again, and type `STATUS`: the calibration you saved is still there,
just as it would be on the real ESP32.

## What the simulator does not show

- **Real forces.** The pretend servos never strain, stall or snap a tendon, so the calibration
  values you pick here mean nothing for the real finger. Calibrate again on the real hardware.
- **Power problems.** Weak power supplies and missing ground wires, the most common real-world
  faults, can't happen here.
- On the real board, the servos jump to "open" at power-up. In the simulator they just start
  there.
