/*
  ObstacleCar firmware  v1.0
  ------------------------------------------------------------------
  Hardware
    - Arduino Uno
    - HW-130 motor shield (L293D, clone of Adafruit Motor Shield v1)
    - 4x DC motors on M1..M4
    - HC-05 / HC-06 Bluetooth module
    - 2x HC-SR04 ultrasonic sensors (front-left and front-right)

  Library (Arduino IDE -> Library Manager):
    "Adafruit Motor Shield library" by Adafruit  (the V1 library, header AFMotor.h)
    NOT "Adafruit Motor Shield V2 Library".

  Modes
    MANUAL : the PC sends wheel speeds. A dead-man timer stops the car if the
             link goes quiet, and a collision guard blocks forward motion when
             something is too close.
    AUTO   : the car drives itself and avoids obstacles (state machine:
             CRUISE -> BACKUP -> TURN, with ESCAPE for corners).

  Protocol (text lines, 9600 baud, optional "*HH" XOR checksum at the end)
    PC  -> car : D,<left>,<right>     wheel speeds -255..255 (manual)
                 P                    poll (keep-alive in auto mode)
                 MODE,M | MODE,A      switch mode
                 STOP                 emergency stop (also forces manual)
                 SET,<KEY>,<value>    KEY = CRUISE | STOP | SLOW | GUARD | TURN
                 HELLO                identify
    car -> PC  : T,<mode>,<state>,<distL>,<distR>,<outL>,<outR>,<flags>,<errors>*HH
                 (one telemetry line is sent as the reply to every valid command)

  Why replies only?  SoftwareSerial is effectively half-duplex: while the
  Arduino transmits, it cannot receive. Letting the PC be the "bus master"
  (it talks, the car answers) avoids the two sides talking over each other.
*/

#include <AFMotor.h>

// ======================= CONFIG =======================
// 0 = Bluetooth via SoftwareSerial on BT_RX_PIN / BT_TX_PIN (default: the two SERVO headers)
// 1 = Bluetooth on pins 0/1 (hardware Serial). More robust, but you must unplug the
//     Bluetooth module's TX wire every time you upload a sketch.
#define USE_HW_SERIAL 0
#define LINK_BAUD 9600            // HC-05 / HC-06 factory default

// The HW-130 servo headers (SER1 / SERVO_2) are wired to D10 / D9 and already have
// 5V and GND pins next to them, so the HC-05 plugs in without soldering.
// The motor library does not use D9/D10 for DC motors.
// If you'd rather use the analog header, set these to A0 / A1.
#define BT_RX_PIN 10   // Arduino RX  <- HC-05 TXD
#define BT_TX_PIN 9    // Arduino TX  -> HC-05 RXD (through a 1k/2k divider)

#if !USE_HW_SERIAL
  #include <SoftwareSerial.h>
  SoftwareSerial btSerial(BT_RX_PIN, BT_TX_PIN);
#endif

// ---- Ultrasonic sensors (shield analog header) ----
const uint8_t US_L_TRIG = A2;
const uint8_t US_L_ECHO = A3;
const uint8_t US_R_TRIG = A4;
const uint8_t US_R_ECHO = A5;

// 1 = two sensors (left + right). 0 = ONLY the left sensor (A2/A3) is used:
//     mount it in the middle of the car, facing straight ahead. The right
//     sensor is ignored and its reading just mirrors the left one.
#define USE_RIGHT_SENSOR 0

const uint16_t MAX_CM = 300;                    // no echo / farther = "clear"
const unsigned long ECHO_TIMEOUT_US = 20000UL;  // caps blocking time per ping (~3.4 m)
const uint16_t SENSOR_PERIOD_MS = USE_RIGHT_SENSOR ? 30 : 40;  // 2 sensors: alternate, each every 60 ms

// ---- Motors ----
AF_DCMotor motor1(1), motor2(2), motor3(3), motor4(4);
AF_DCMotor* const MOTORS[4] = {&motor1, &motor2, &motor3, &motor4};
// Which side each motor (M1..M4) is on: 0 = left, 1 = right.  <-- match your wiring
const uint8_t MOTOR_SIDE[4]   = {0, 0, 1, 1};
// Set to true for any wheel that spins backwards when the car should go forward.
const bool    MOTOR_INVERT[4] = {true, true, true, true};       // all 4 were wired backwards

const uint8_t MIN_PWM   = 90;   // below this TT motors only hum; non-zero commands map to MIN_PWM..255
const uint8_t SLEW_STEP = 25;   // max speed change per control tick when speeding up (soft start)

// ---- Timing ----
const uint16_t CONTROL_PERIOD_MS = 20;   // 50 Hz control loop
const uint16_t DEADMAN_MS        = 500;  // manual: stop if no D command for this long

// ---- Runtime-tunable parameters (SET command) ----
struct Params {
  int cruise;   // AUTO: cruise speed (0..255)
  int stopCm;   // AUTO: closer than this -> back up and turn
  int slowCm;   // AUTO: below this -> slow down and steer away
  int guardCm;  // MANUAL: block forward motion below this (0 = off)
  int turnPwm;  // AUTO: speed used when backing up / turning
};
Params P = {130, 25, 60, 18, 150};   // calm cruise 130, stop at 25 cm, slow from 60 cm, turn 150

// ======================= STATE =======================
enum Mode : uint8_t { MODE_MANUAL, MODE_AUTO };
enum AutoState : uint8_t { AS_CRUISE, AS_BACKUP, AS_TURN, AS_ESCAPE,
                           AS_BRAKE, AS_LOOK_R, AS_MEAS_R, AS_LOOK_L, AS_MEAS_L, AS_UTURN };
const char STATE_CODES[] = "CBTEKRrLlU";   // telemetry letter for each AutoState

Mode mode = MODE_MANUAL;
AutoState aState = AS_CRUISE;
unsigned long aStateSince = 0;
int8_t turnDir = 1;                 // +1 = turn right, -1 = turn left
uint8_t recentAvoids = 0;
unsigned long lastAvoidMs = 0;

int cmdL = 0, cmdR = 0;             // last manual command
int targetL = 0, targetR = 0;       // after mode logic
int outL = 0, outR = 0;             // after slew limiting (what the wheels get, before deadband shaping)
unsigned long lastCmdMs = 0;
bool guardActive = false;
bool deadman = true;
uint8_t errorCount = 0;             // rejected lines (bad checksum / unknown command), wraps at 255

struct Sonar {
  uint8_t trig, echo;
  uint16_t hist[3];
  uint8_t idx;
  uint16_t value;                   // median of the last 3 readings
};
Sonar sonars[2] = {
  {US_L_TRIG, US_L_ECHO, {MAX_CM, MAX_CM, MAX_CM}, 0, MAX_CM},
  {US_R_TRIG, US_R_ECHO, {MAX_CM, MAX_CM, MAX_CM}, 0, MAX_CM},
};
uint8_t nextSonar = 0;

// Non-blocking line reader: one per input stream (USB and Bluetooth).
// NOTE: every struct used as a function parameter must be defined up here, before
// the first function, because the Arduino IDE auto-inserts function prototypes there.
struct LineReader {
  Stream *s;
  char buf[48];
  uint8_t len;
  bool overflow;
};

unsigned long lastSensorMs = 0, lastControlMs = 0;

// ======================= SENSORS =======================
uint16_t median3(uint16_t a, uint16_t b, uint16_t c) {
  uint16_t t;
  if (a > b) { t = a; a = b; b = t; }
  if (b > c) { t = b; b = c; c = t; }
  if (a > b) { t = a; a = b; b = t; }
  return b;
}

uint16_t pingCm(uint8_t trig, uint8_t echo) {
  digitalWrite(trig, LOW);
  delayMicroseconds(3);
  digitalWrite(trig, HIGH);
  delayMicroseconds(10);
  digitalWrite(trig, LOW);
  // pulseInLong() uses micros(), so it stays accurate while interrupts
  // (SoftwareSerial, millis) are running. pulseIn() would under-read.
  unsigned long us = pulseInLong(echo, HIGH, ECHO_TIMEOUT_US);
  if (us == 0) return MAX_CM;                    // timeout = nothing in range
  unsigned long cm = us / 58UL;
  return cm > MAX_CM ? MAX_CM : (uint16_t)cm;
}

void updateSonar(Sonar &s) {
  s.hist[s.idx] = pingCm(s.trig, s.echo);
  s.idx = (s.idx + 1) % 3;
  s.value = median3(s.hist[0], s.hist[1], s.hist[2]);  // kills single-reading spikes
}

// ======================= MOTORS =======================
int lastApplied[4] = {0, 0, 0, 0};

void applyMotor(uint8_t i, int v) {
  if (MOTOR_INVERT[i]) v = -v;
  if (v == lastApplied[i]) return;               // only talk to the shield on change
  lastApplied[i] = v;
  if (v == 0) {
    MOTORS[i]->setSpeed(0);
    MOTORS[i]->run(RELEASE);
    return;
  }
  MOTORS[i]->setSpeed((uint8_t)abs(v));
  MOTORS[i]->run(v > 0 ? FORWARD : BACKWARD);
}

// Deadband compensation: 1..255 -> MIN_PWM..255 so small commands still move the car.
int shapePwm(int v) {
  if (v == 0) return 0;
  int a = constrain(abs(v), 1, 255);
  a = map(a, 1, 255, MIN_PWM, 255);
  return v > 0 ? a : -a;
}

// Accelerate gently, brake fast. Soft starts stop the current spike that
// resets the Arduino when 4 motors start at once (brown-out).
int slew(int cur, int target) {
  bool slowingDown = (abs(target) < abs(cur)) || ((target ^ cur) < 0);
  int step = slowingDown ? SLEW_STEP * 3 : SLEW_STEP;
  if (target > cur + step) return cur + step;
  if (target < cur - step) return cur - step;
  return target;
}

void writeMotors(int left, int right) {
  int l = shapePwm(left), r = shapePwm(right);
  for (uint8_t i = 0; i < 4; i++) applyMotor(i, MOTOR_SIDE[i] == 0 ? l : r);
}

void hardStop() {
  cmdL = cmdR = targetL = targetR = outL = outR = 0;
  writeMotors(0, 0);
}

// ======================= AUTO MODE =======================
void setAutoState(AutoState s, unsigned long now) {
  aState = s;
  aStateSince = now;
}

void autoStep(unsigned long now) {
  uint16_t dL = sonars[0].value, dR = sonars[1].value;
  uint16_t dmin = min(dL, dR);
  unsigned long t = now - aStateSince;

  switch (aState) {
    case AS_CRUISE: {
      if (dmin < P.stopCm) {
        // Several avoids in a short window = probably a corner -> bigger escape turn.
        recentAvoids = (now - lastAvoidMs < 4000UL) ? recentAvoids + 1 : 1;
        lastAvoidMs = now;
#if USE_RIGHT_SENSOR
        turnDir = (dR >= dL) ? 1 : -1;            // turn toward the more open side
#else
        turnDir = -turnDir;                       // one sensor: can't tell sides apart, so alternate
#endif
        // There is no rear sensor, so reversing is blind: only back up when the
        // obstacle is too close to spin in place, otherwise turn right away.
        setAutoState(dmin < (uint16_t)(P.stopCm * 2 / 3) ? AS_BACKUP
                     : (recentAvoids >= 3 ? AS_ESCAPE : AS_TURN), now);
        targetL = targetR = 0;
        break;
      }
      int speed = P.cruise;
      int steer = 0;
      if (dmin < P.slowCm) {
        speed = map(dmin, P.stopCm, P.slowCm, P.cruise / 2, P.cruise);
        // Positive diff = right side more open -> steer right (left wheels faster).
        int diff = (int)min(dR, (uint16_t)P.slowCm) - (int)min(dL, (uint16_t)P.slowCm);
        steer = diff * 3;
      }
      targetL = constrain(speed + steer, -255, 255);
      targetR = constrain(speed - steer, -255, 255);
      break;
    }

    case AS_BACKUP:
      targetL = targetR = -P.turnPwm;
      if (t > 250) setAutoState(recentAvoids >= 3 ? AS_ESCAPE : AS_TURN, now);
      break;

    case AS_TURN:
    case AS_ESCAPE: {
      targetL = turnDir * P.turnPwm;              // spin in place
      targetR = -turnDir * P.turnPwm;
      unsigned long minT = (aState == AS_ESCAPE) ? 900 : 250;
#if USE_RIGHT_SENSOR
      bool clear = dmin > (uint16_t)P.slowCm;
#else
      // One forward sensor: accept a shorter clear path (stop distance + 15 cm),
      // otherwise in a small room it almost never sees "clear" and keeps spinning.
      bool clear = dmin > (uint16_t)(P.stopCm + 15);
#endif
      if ((t > minT && clear) || t > 2500) {
        if (aState == AS_ESCAPE) recentAvoids = 0;
        setAutoState(AS_CRUISE, now);
      }
      break;
    }
    default:
      setAutoState(AS_CRUISE, now);
      break;
  }
}

// ---------------- One forward sensor: stop, look right, look left, choose ----------------
// Every move is short and timed, so the car never spins endlessly, and it only
// decides while standing still, when the sensor reading is reliable.
const unsigned long BRAKE_MS   = 200;  // stand still long enough for 3+ fresh readings
const unsigned long BACK_MS    = 250;  // short blind reverse, only when very close
const unsigned long LOOK_MS    = 490;  // how far each look turns (about 60 degrees; tune on your floor)
const unsigned long WEAVE_HALF_MS = 400; // while cruising, swing gently left/right so the narrow
const int           WEAVE_PCT     = 40;  //   beam sweeps a wider path (catches corners and chair legs)
const unsigned long MEASURE_MS = 220;  // pause after each look before deciding
const unsigned long UTURN_MS   = 900;  // both sides blocked: turn around

void spin(int8_t dir) {               // +1 = right, -1 = left
  targetL = dir * P.turnPwm;
  targetR = -dir * P.turnPwm;
}

void autoStepSingle(unsigned long now) {
  uint16_t d = sonars[0].value;
  unsigned long t = now - aStateSince;
  uint16_t clearCm = P.stopCm + 20;   // what counts as a free path when choosing

  switch (aState) {
    case AS_CRUISE: {
      if (d < (uint16_t)P.stopCm) {
        targetL = targetR = outL = outR = 0;   // brake now, skip the ramp
        writeMotors(0, 0);
        setAutoState(AS_BRAKE, now);
        break;
      }
      int speed = P.cruise;
      if (d < (uint16_t)P.slowCm) speed = map(d, P.stopCm, P.slowCm, P.cruise * 6 / 10, P.cruise);
      int weave = (int)((long)speed * WEAVE_PCT / 100);
      if ((now / WEAVE_HALF_MS) & 1) weave = -weave;
      targetL = constrain(speed + weave, -255, 255);
      targetR = constrain(speed - weave, -255, 255);
      break;
    }
    case AS_BRAKE:
      targetL = targetR = 0;
      if (t > BRAKE_MS) {
        if (d > clearCm) setAutoState(AS_CRUISE, now);
        else if (d < (uint16_t)(P.stopCm / 2)) setAutoState(AS_BACKUP, now);
        else setAutoState(AS_LOOK_R, now);
      }
      break;
    case AS_BACKUP:
      targetL = targetR = -P.turnPwm;
      if (t > BACK_MS) setAutoState(AS_LOOK_R, now);
      break;
    case AS_LOOK_R:
      spin(1);
      if (t > LOOK_MS) setAutoState(AS_MEAS_R, now);
      break;
    case AS_MEAS_R:
      targetL = targetR = 0;
      if (t > MEASURE_MS) setAutoState(d > clearCm ? AS_CRUISE : AS_LOOK_L, now);
      break;
    case AS_LOOK_L:
      spin(-1);                                  // back past the centre to the left side
      if (t > 2 * LOOK_MS) setAutoState(AS_MEAS_L, now);
      break;
    case AS_MEAS_L:
      targetL = targetR = 0;
      if (t > MEASURE_MS) setAutoState(d > clearCm ? AS_CRUISE : AS_UTURN, now);
      break;
    case AS_UTURN:
      spin(-1);
      if (t > UTURN_MS) setAutoState(AS_BRAKE, now);   // stop and check again
      break;
    default:
      setAutoState(AS_CRUISE, now);
  }
}

// ======================= CONTROL LOOP =======================
void controlTick(unsigned long now) {
  if (mode == MODE_MANUAL) {
    deadman = (now - lastCmdMs > DEADMAN_MS);
    targetL = deadman ? 0 : cmdL;
    targetR = deadman ? 0 : cmdR;

    // Collision guard: remove the forward part of the command, keep the turning part.
    guardActive = false;
    uint16_t dmin = min(sonars[0].value, sonars[1].value);
    if (P.guardCm > 0 && dmin < (uint16_t)P.guardCm) {
      int fwd = (targetL + targetR) / 2;
      if (fwd > 0) {
        targetL -= fwd;
        targetR -= fwd;
        guardActive = true;
      }
    }
  } else {
    guardActive = false;
    deadman = false;
#if USE_RIGHT_SENSOR
    autoStep(now);
#else
    autoStepSingle(now);
#endif
  }

  outL = slew(outL, targetL);
  outR = slew(outR, targetR);
  writeMotors(outL, outR);
}

// ======================= PROTOCOL =======================
char stateChar() {
  if (mode == MODE_AUTO) return STATE_CODES[aState];
  if (guardActive) return 'G';
  return (outL || outR) ? 'D' : 'I';
}

void sendTelemetry(Stream &s) {
  char buf[64];
  uint8_t flags = (guardActive ? 1 : 0) | (deadman ? 2 : 0);
  int n = snprintf(buf, sizeof(buf), "T,%c,%c,%u,%u,%d,%d,%u,%u",
                   mode == MODE_AUTO ? 'A' : 'M', stateChar(),
                   sonars[0].value, sonars[1].value, outL, outR, flags, errorCount);
  uint8_t cs = 0;
  for (int i = 0; i < n; i++) cs ^= (uint8_t)buf[i];
  s.print(buf);
  s.print('*');
  if (cs < 16) s.print('0');
  s.println(cs, HEX);
}

void rejectLine() { errorCount++; }

void handleLine(char *line, Stream &from) {
  // Optional checksum: "payload*HH"
  char *star = strchr(line, '*');
  if (star) {
    *star = '\0';
    uint8_t want = (uint8_t)strtol(star + 1, NULL, 16);
    uint8_t cs = 0;
    for (char *p = line; *p; p++) cs ^= (uint8_t)*p;
    if (cs != want) { rejectLine(); return; }
  }

  char *cmd = strtok(line, ",");
  if (!cmd) return;

  if (!strcmp(cmd, "D")) {
    char *a = strtok(NULL, ",");
    char *b = strtok(NULL, ",");
    if (!a || !b) { rejectLine(); return; }
    cmdL = constrain(atoi(a), -255, 255);
    cmdR = constrain(atoi(b), -255, 255);
    lastCmdMs = millis();                         // feeds the dead-man timer
  } else if (!strcmp(cmd, "P")) {
    // poll only
  } else if (!strcmp(cmd, "MODE")) {
    char *m = strtok(NULL, ",");
    if (!m) { rejectLine(); return; }
    if (m[0] == 'A' && mode != MODE_AUTO) {
      mode = MODE_AUTO;
      recentAvoids = 0;
      setAutoState(AS_CRUISE, millis());
    } else if (m[0] == 'M' && mode != MODE_MANUAL) {
      mode = MODE_MANUAL;
      cmdL = cmdR = 0;
      lastCmdMs = 0;
    }
  } else if (!strcmp(cmd, "STOP")) {
    mode = MODE_MANUAL;
    lastCmdMs = 0;
    hardStop();
  } else if (!strcmp(cmd, "SET")) {
    char *k = strtok(NULL, ",");
    char *v = strtok(NULL, ",");
    if (!k || !v) { rejectLine(); return; }
    int val = atoi(v);
    if      (!strcmp(k, "CRUISE")) P.cruise  = constrain(val, 0, 255);
    else if (!strcmp(k, "STOP"))   P.stopCm  = constrain(val, 5, 200);
    else if (!strcmp(k, "SLOW"))   P.slowCm  = constrain(val, 10, 300);
    else if (!strcmp(k, "GUARD"))  P.guardCm = constrain(val, 0, 200);
    else if (!strcmp(k, "TURN"))   P.turnPwm = constrain(val, 0, 255);
    else { rejectLine(); return; }
    if (P.slowCm <= P.stopCm) P.slowCm = P.stopCm + 10;   // keeps map() valid
  } else if (!strcmp(cmd, "HELLO")) {
    from.println(F("HELLO,ObstacleCar,1.0"));
    return;
  } else {
    rejectLine();
    return;
  }
  sendTelemetry(from);
}

void pollReader(LineReader &r) {
  while (r.s->available()) {
    char c = (char)r.s->read();
    if (c == '\r') continue;
    if (c == '\n') {
      if (!r.overflow && r.len > 0) {
        r.buf[r.len] = '\0';
        handleLine(r.buf, *r.s);
      }
      r.len = 0;
      r.overflow = false;
    } else if (r.len < sizeof(r.buf) - 1) {
      r.buf[r.len++] = c;
    } else {
      r.overflow = true;                          // drop the whole line
    }
  }
}

LineReader usbReader = {&Serial, {0}, 0, false};
#if !USE_HW_SERIAL
LineReader btReader  = {&btSerial, {0}, 0, false};
#endif

// ======================= SETUP / LOOP =======================
void setup() {
  pinMode(US_L_TRIG, OUTPUT);
  pinMode(US_L_ECHO, INPUT);
  pinMode(US_R_TRIG, OUTPUT);
  pinMode(US_R_ECHO, INPUT);
  digitalWrite(US_L_TRIG, LOW);
  digitalWrite(US_R_TRIG, LOW);

  Serial.begin(LINK_BAUD);              // USB: same protocol, handy for bench tests
#if !USE_HW_SERIAL
  btSerial.begin(LINK_BAUD);
  btSerial.println(F("HELLO,ObstacleCar,1.0"));
#endif
  Serial.println(F("HELLO,ObstacleCar,1.0"));
  hardStop();
}

void loop() {
  pollReader(usbReader);
#if !USE_HW_SERIAL
  pollReader(btReader);
#endif

  unsigned long now = millis();
  if (now - lastSensorMs >= SENSOR_PERIOD_MS) {
    lastSensorMs = now;
#if USE_RIGHT_SENSOR
    updateSonar(sonars[nextSonar]);     // alternate so one sensor never hears the other's echo
    nextSonar ^= 1;
#else
    updateSonar(sonars[0]);             // left sensor only
    sonars[1].value = sonars[0].value;  // mirror it, so all the logic below keeps working
#endif
  }

  now = millis();
  if (now - lastControlMs >= CONTROL_PERIOD_MS) {
    lastControlMs = now;
    controlTick(now);
  }
}
