// Test finger firmware: drives the two joints of one tendon finger
// (knuckle = MCP, middle = PIP+DIP coupled) from typed serial commands.
//
// Hardware (see README.md): ESP32 dev board + PCA9685 servo driver + 2x MG996R.
// Type HELP in the Serial Monitor (115200 baud, "Newline" line ending).

#include <Wire.h>
#include <Adafruit_PWMServoDriver.h>
#include <Preferences.h>  // ESP32 flash storage, so calibration survives power-off

// ---- Settings you may need to change -------------------------------------
// GUESS: classic ESP32 dev board (ESP32-WROOM). On ESP32-S3 boards use 8 and 9.
const int SDA_PIN = 21;
const int SCL_PIN = 22;

const int NUM_JOINTS = 2;
const char *JOINT_NAMES[NUM_JOINTS] = {"knuckle", "middle"};
const uint8_t CHANNEL[NUM_JOINTS] = {0, 1};  // PCA9685 output each servo plugs into

// Hard limits no command can go past, even RAW. 500-2500 us is the widest
// range hobby servos accept; MG996R usually turns about 180 degrees across it.
const int PULSE_MIN_US = 500;
const int PULSE_MAX_US = 2500;

// Until you calibrate, a joint only moves in this small, safe window around
// the servo's centre, so an uncalibrated finger cannot snap a tendon.
const int DEFAULT_OPEN_US = 1400;
const int DEFAULT_CLOSED_US = 1600;

const int DEFAULT_MOVE_MS = 500;  // how long a move takes if you don't say
const int MAX_MOVE_MS = 10000;
const int STEP_MS = 10;           // update servos 100 times a second
// ---------------------------------------------------------------------------

Adafruit_PWMServoDriver pca = Adafruit_PWMServoDriver();  // default I2C address 0x40
Preferences prefs;

struct Joint {
  int openUs, closedUs;    // calibration: pulse width for fully open / fully closed
  float fromUs, toUs, nowUs;
  uint32_t startMs, durMs;
  bool limp;               // true = no signal, servo can be turned by hand
};
Joint joints[NUM_JOINTS];

char line[64];
int lineLen = 0;
uint32_t lastStepMs = 0;

// ---- Motion ---------------------------------------------------------------

void startMove(int j, float targetUs, int ms) {
  Joint &jt = joints[j];
  jt.fromUs = jt.nowUs;
  jt.toUs = constrain(targetUs, PULSE_MIN_US, PULSE_MAX_US);
  jt.startMs = millis();
  jt.durMs = ms;
  jt.limp = false;
}

// 0.0 = open, 1.0 = closed, mapped through this joint's calibration.
float posToUs(int j, float pos) {
  return joints[j].openUs + pos * (joints[j].closedUs - joints[j].openUs);
}

float usToPos(int j, float us) {
  int span = joints[j].closedUs - joints[j].openUs;
  return span == 0 ? 0 : (us - joints[j].openUs) / span;
}

void stepMotion() {
  uint32_t now = millis();
  for (int j = 0; j < NUM_JOINTS; j++) {
    Joint &jt = joints[j];
    if (jt.limp) continue;
    float t = jt.durMs == 0 ? 1.0 : (float)(now - jt.startMs) / jt.durMs;
    t = constrain(t, 0.0, 1.0);
    float s = t * t * (3 - 2 * t);  // smoothstep: ease in and out instead of jerking
    jt.nowUs = jt.fromUs + (jt.toUs - jt.fromUs) * s;
    pca.writeMicroseconds(CHANNEL[j], (uint16_t)jt.nowUs);
  }
}

void goLimp(int j) {
  joints[j].limp = true;
  pca.setPWM(CHANNEL[j], 0, 4096);  // full off: no pulses, servo stops holding
}

// ---- Calibration storage --------------------------------------------------

void loadCalibration() {
  prefs.begin("finger", true);
  for (int j = 0; j < NUM_JOINTS; j++) {
    char key[8];
    snprintf(key, sizeof key, "open%d", j);
    joints[j].openUs = prefs.getInt(key, DEFAULT_OPEN_US);
    snprintf(key, sizeof key, "closed%d", j);
    joints[j].closedUs = prefs.getInt(key, DEFAULT_CLOSED_US);
  }
  prefs.end();
}

void saveCalibration() {
  prefs.begin("finger", false);
  for (int j = 0; j < NUM_JOINTS; j++) {
    char key[8];
    snprintf(key, sizeof key, "open%d", j);
    prefs.putInt(key, joints[j].openUs);
    snprintf(key, sizeof key, "closed%d", j);
    prefs.putInt(key, joints[j].closedUs);
  }
  prefs.end();
}

// ---- Commands -------------------------------------------------------------

void printHelp() {
  Serial.println(F(
    "Commands (0 = open, 1 = closed; ms = move time, optional):\n"
    "  P <knuckle> <middle> [ms]  move both joints, e.g. P 0.5 1 800\n"
    "  M <joint> <pos> [ms]       move one joint (joint 0 = knuckle, 1 = middle)\n"
    "  O [ms] / F [ms]            open the finger / close it fully\n"
    "  OFF                        stop driving the servos (they go limp)\n"
    "  STATUS                     show calibration and positions\n"
    "Calibration (do this before anything else, see README):\n"
    "  RAW <joint> <us>           move to a raw pulse width, 500-2500\n"
    "  SETOPEN <joint>            save the current RAW pulse as fully open\n"
    "  SETCLOSED <joint>          save the current RAW pulse as fully closed\n"
    "  RESETCAL                   go back to the small safe default range"));
}

void printStatus() {
  for (int j = 0; j < NUM_JOINTS; j++) {
    Joint &jt = joints[j];
    Serial.printf("joint %d %-7s ch%d  open=%dus closed=%dus  now=%dus (pos %.2f)%s\n",
                  j, JOINT_NAMES[j], CHANNEL[j], jt.openUs, jt.closedUs,
                  (int)jt.nowUs, usToPos(j, jt.nowUs), jt.limp ? "  LIMP" : "");
  }
}

bool validJoint(int j) {
  if (j >= 0 && j < NUM_JOINTS) return true;
  Serial.printf("ERR joint must be 0 to %d\n", NUM_JOINTS - 1);
  return false;
}

bool validPos(float p) {
  if (p >= 0 && p <= 1) return true;
  Serial.println(F("ERR position must be between 0 (open) and 1 (closed)"));
  return false;
}

bool validMs(int ms) {
  if (ms >= 0 && ms <= MAX_MOVE_MS) return true;
  Serial.printf("ERR move time must be 0 to %d ms\n", MAX_MOVE_MS);
  return false;
}

void handleCommand(char *cmd) {
  for (char *c = cmd; *c && *c != ' '; c++) *c = toupper(*c);

  int j, ms = DEFAULT_MOVE_MS, us;
  float a, b;
  int n;

  if (strcmp(cmd, "HELP") == 0 || strcmp(cmd, "?") == 0) {
    printHelp();
  } else if (strcmp(cmd, "STATUS") == 0) {
    printStatus();
  } else if ((n = sscanf(cmd, "P %f %f %d", &a, &b, &ms)) >= 2) {
    if (!validPos(a) || !validPos(b) || !validMs(ms)) return;
    startMove(0, posToUs(0, a), ms);
    startMove(1, posToUs(1, b), ms);
    Serial.println(F("OK"));
  } else if ((n = sscanf(cmd, "M %d %f %d", &j, &a, &ms)) >= 2) {
    if (!validJoint(j) || !validPos(a) || !validMs(ms)) return;
    startMove(j, posToUs(j, a), ms);
    Serial.println(F("OK"));
  } else if ((cmd[0] == 'O' || cmd[0] == 'F') && (cmd[1] == 0 || cmd[1] == ' ')) {
    sscanf(cmd + 1, "%d", &ms);
    if (!validMs(ms)) return;
    float pos = cmd[0] == 'O' ? 0 : 1;
    for (int k = 0; k < NUM_JOINTS; k++) startMove(k, posToUs(k, pos), ms);
    Serial.println(F("OK"));
  } else if (strcmp(cmd, "OFF") == 0) {
    for (int k = 0; k < NUM_JOINTS; k++) goLimp(k);
    Serial.println(F("OK servos limp"));
  } else if (sscanf(cmd, "RAW %d %d", &j, &us) == 2) {
    if (!validJoint(j)) return;
    if (us < PULSE_MIN_US || us > PULSE_MAX_US) {
      Serial.printf("ERR pulse must be %d to %d us\n", PULSE_MIN_US, PULSE_MAX_US);
      return;
    }
    startMove(j, us, DEFAULT_MOVE_MS);  // slow, so a typo can't yank the tendon
    Serial.println(F("OK"));
  } else if (sscanf(cmd, "SETOPEN %d", &j) == 1 || sscanf(cmd, "SETCLOSED %d", &j) == 1) {
    if (!validJoint(j)) return;
    bool isOpen = cmd[3] == 'O';
    int target = (int)joints[j].toUs;
    int other = isOpen ? joints[j].closedUs : joints[j].openUs;
    if (abs(target - other) < 50) {
      Serial.println(F("ERR open and closed must be at least 50us apart; move with RAW first"));
      return;
    }
    (isOpen ? joints[j].openUs : joints[j].closedUs) = target;
    saveCalibration();
    Serial.printf("OK joint %d %s = %dus (saved)\n", j, isOpen ? "open" : "closed", target);
  } else if (strcmp(cmd, "RESETCAL") == 0) {
    for (int k = 0; k < NUM_JOINTS; k++) {
      joints[k].openUs = DEFAULT_OPEN_US;
      joints[k].closedUs = DEFAULT_CLOSED_US;
    }
    saveCalibration();
    Serial.println(F("OK calibration reset to the safe default range"));
  } else if (cmd[0] != 0) {
    Serial.println(F("ERR unknown command, type HELP"));
  }
}

// ---- Arduino entry points -------------------------------------------------

void setup() {
  Serial.begin(115200);
  Wire.begin(SDA_PIN, SCL_PIN);
  pca.begin();
  pca.setOscillatorFrequency(27000000);  // value Adafruit's examples use; see README to fine-tune
  pca.setPWMFreq(50);                    // standard servo rate
  loadCalibration();

  // Servos have no position feedback, so on power-up they jump to "open".
  for (int j = 0; j < NUM_JOINTS; j++) {
    joints[j].nowUs = joints[j].openUs;
    startMove(j, joints[j].openUs, 0);
  }
  stepMotion();

  Serial.println(F("\nTest finger ready."));
  printStatus();
  Serial.println(F("Type HELP for commands."));
}

void loop() {
  while (Serial.available()) {
    char c = Serial.read();
    if (c == '\n' || c == '\r') {
      line[lineLen] = 0;
      if (lineLen > 0) handleCommand(line);
      lineLen = 0;
    } else if (lineLen < (int)sizeof(line) - 1) {
      line[lineLen++] = c;
    }
  }
  if (millis() - lastStepMs >= STEP_MS) {
    lastStepMs = millis();
    stepMotion();
  }
}
