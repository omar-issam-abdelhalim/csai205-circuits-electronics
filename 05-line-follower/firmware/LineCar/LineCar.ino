/*
  LineCar firmware v1.0  -  CSAI 205 Project 5 (Line Follower) + bonus features
  ---------------------------------------------------------------------------
  Arduino Uno + HW-130 shield (L293D, Adafruit Motor Shield v1 clone) + 4 DC motors
  3 IR line sensors, 1 HC-SR04 on an SG90 servo, 2 LM393 wheel encoders,
  active buzzer + LED, HC-05/HC-06 Bluetooth.

  Libraries (Arduino IDE -> Library Manager):
    "Adafruit Motor Shield library" (the V1 library, AFMotor.h)   +   "Servo"

  PIN MAP  (never use D3-D8, D11, D12: the motor shield uses them)
    A0 IR left OUT     A1 IR centre OUT     A2 IR right OUT
    A3 HC-SR04 TRIG    A4 HC-SR04 ECHO      A5 buzzer (+ LED through 1k)
    D2  left encoder D0          (small "2" pad on the shield)
    D10 right encoder D0         (SERVO_2 header, signal pin)
    D9  servo                    (SER1 header)
    D0  Bluetooth TXD            D1 -> 1k -> Bluetooth RXD, RXD -> 2k -> GND
        !! Unplug the Bluetooth TXD wire from D0 before every upload !!

  COMMANDS (phone Bluetooth app or Serial Monitor at 9600, one character each)
    X        start LINE mode (new trip)           x   stop everything, print trip summary
    M        MANUAL mode (new trip)               ?   print sensors + trip now
    T        telemetry on/off (one line per second)
    Manual driving (RC-car apps send these):  F B L R  G I H J  S(stop)  0-9 q (speed)
                                              V / v  horn on / off
    In LINE mode, any drive key (F B L R G I H J) takes over and switches to MANUAL.

  WHAT IT DOES
    LINE mode : follows the black line (3 IR), takes 90 deg corners, keeps the servo
                looking straight ahead. Obstacle closer than OBST_STOP_CM -> stops and
                beeps. If it is still there after OBST_WAIT_MS, looks left and right,
                drives around it on the more open side and finds the line again.
                Line lost for LOST_TIMEOUT_MS (end of the track) -> stops + siren.
    MANUAL    : drive from the phone. Dead-man stop if no key for DEADMAN_MS, and
                forward motion is blocked when something is closer than MANUAL_GUARD_CM.
    TRIP      : encoders measure distance (cm), displacement (straight line from the
                start), time, speed and acceleration. Summary is printed on stop.
*/
#include <AFMotor.h>
#include <Servo.h>
#include <math.h>

// =========================== PINS ===========================
const uint8_t IR_L = A0, IR_C = A1, IR_R = A2;
const uint8_t US_TRIG = A3, US_ECHO = A4;
const uint8_t BUZZER = A5;
const uint8_t ENC_L_PIN = 2;      // INT0
const uint8_t ENC_R_PIN = 10;     // pin-change interrupt. If SER1 on your shield is D10, swap with SERVO_PIN
const uint8_t SERVO_PIN = 9;

// =========================== MOTORS ===========================
AF_DCMotor LF(1), LB(2), RB(3), RF(4);   // M1 left-front, M2 left-back, M3 right-back, M4 right-front

// =========================== TUNING ===========================
const int BLACK = HIGH;                 // IR output over black. If yours read LOW on black, set LOW
const int BASE_SPEED = 140;             // line following straight speed (0-255)
const int TURN_FAST  = 170;             // outer side while correcting
const int TURN_SLOW  = 70;              // inner side goes backwards at this speed while correcting
const int PIVOT      = 170;             // corner / search spin speed
const unsigned long CORNER_MIN_MS = 150, CORNER_TIMEOUT_MS = 2000;
const unsigned long LOST_TIMEOUT_MS = 1500;   // no line for this long = end of track

const uint16_t OBST_STOP_CM = 20;       // LINE: obstacle closer than this -> stop + beep
const unsigned long OBST_WAIT_MS = 2000;// then wait this long before driving around it
const bool ENABLE_BYPASS = true;        // false = only stop and beep until it is removed
const uint16_t MANUAL_GUARD_CM = 15;    // MANUAL: block forward motion closer than this
const unsigned long DEADMAN_MS = 600;

// Servo
const uint8_t SERVO_CENTER = 90;        // angle where the sensor looks straight ahead
const uint8_t LOOK_OFFSET = 70;         // how far it looks left / right before a bypass
const bool SERVO_REVERSED = false;      // true if "left" makes it look right

// Encoders + geometry (measure your car)
const float WHEEL_DIAMETER_CM = 6.5;
const uint8_t ENC_SLOTS = 20;           // slots in the encoder disc
const float TRACK_CM = 15.0;            // distance between the left and right wheels
const uint16_t TURN90_PULSES = 14;      // encoder pulses for a ~90 deg spin (calibrate, see guide)
const uint16_t BYPASS_OUT_CM = 25;      // bypass: sideways leg
const uint16_t BYPASS_PASS_CM = 40;     // bypass: leg that passes the obstacle
const uint16_t REJOIN_MAX_CM = 70;      // bypass: give up if the line is not found within this
const int BYPASS_SPEED = 130;
const unsigned long BYPASS_STEP_TIMEOUT_MS = 4000;

const bool AUTO_START_LINE = false;     // true = start LINE mode 3 s after power-on (no phone needed)

const float CM_PER_PULSE = 3.14159265f * WHEEL_DIAMETER_CM / ENC_SLOTS;

// =========================== STATE ===========================
enum Mode : uint8_t { MODE_STOP, MODE_LINE, MODE_MANUAL };
enum LineState : uint8_t { FOLLOW, CORNER_LEFT, CORNER_RIGHT, SEARCH,
                           OBST_WAIT, LOOK, BYPASS, REJOIN, ALIGN };
const char* const LS_NAMES[] = {"follow", "corner-left", "corner-right", "search",
                                "obstacle", "looking", "bypass", "rejoin", "align"};

Mode mode = MODE_STOP;
LineState ls = FOLLOW;
unsigned long stateSince = 0;
int lastSide = 1;                 // -1 left, +1 right: last line correction
bool sL, sC, sR;                  // true = sensor sees black

int cmdL = 999, cmdR = 999;       // last motor command
int8_t signL = 1, signR = 1;      // direction of each side (for the odometry)

// Manual
int manualSpeed = 180;
unsigned long lastDriveKeyMs = 0;
int manL = 0, manR = 0;

// Ultrasonic (servo looking ahead)
uint16_t frontCm = 300, frontLast = 300;
unsigned long lastPingMs = 0;

// Servo
Servo servo;
bool servoCentered = true;

// Bypass
int8_t bypassSide = 1;            // -1 = go around on the left, +1 = right
uint8_t bypassStep = 0, lookStep = 0;
uint16_t lookLeftCm = 0, lookRightCm = 0;
uint32_t stepStartL = 0, stepStartR = 0;
float stepStartDist = 0;

// Buzzer
enum Buzz : uint8_t { BZ_OFF, BZ_FAST, BZ_SIREN, BZ_ON };
Buzz buzz = BZ_OFF;
unsigned long buzzUntil = 0;

// Encoders
volatile uint32_t encL = 0, encR = 0;
volatile unsigned long encLus = 0, encRus = 0;
volatile uint8_t encRprev = 0;

// Odometry + trip
struct Trip {
  bool active;
  unsigned long startMs, endMs;
  float dist, x, y, th;           // cm, cm, cm, rad
  float v, vMax, a, aMax;         // cm/s, cm/s^2
};
Trip trip = {false, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0};
uint32_t odomL = 0, odomR = 0;
unsigned long lastOdomMs = 0, lastSpeedMs = 0, lastTelemetryMs = 0;
float speedWinDist = 0, vPrev = 0;
bool telemetryOn = false;

// =========================== ENCODERS ===========================
void isrEncL() {
  unsigned long t = micros();
  if (t - encLus > 2000UL) { encL++; encLus = t; }      // 2 ms filter against contact noise
}

ISR(PCINT0_vect) {                                     // D8..D13 -> right encoder on D10 (or D9)
  uint8_t s = digitalRead(ENC_R_PIN);
  if (s && !encRprev) {
    unsigned long t = micros();
    if (t - encRus > 2000UL) { encR++; encRus = t; }
  }
  encRprev = s;
}

void encodersBegin() {
  pinMode(ENC_L_PIN, INPUT_PULLUP);
  pinMode(ENC_R_PIN, INPUT_PULLUP);
  attachInterrupt(digitalPinToInterrupt(ENC_L_PIN), isrEncL, RISING);
  encRprev = digitalRead(ENC_R_PIN);
  *digitalPinToPCMSK(ENC_R_PIN) |= bit(digitalPinToPCMSKbit(ENC_R_PIN));
  PCIFR |= bit(digitalPinToPCICRbit(ENC_R_PIN));
  PCICR |= bit(digitalPinToPCICRbit(ENC_R_PIN));
}

void readEncoders(uint32_t &l, uint32_t &r) {
  noInterrupts();
  l = encL;
  r = encR;
  interrupts();
}

// =========================== MOTORS ===========================
void setSide(AF_DCMotor &a, AF_DCMotor &b, int sp) {
  sp = constrain(sp, -255, 255);
  uint8_t dir = (sp > 0) ? FORWARD : (sp < 0 ? BACKWARD : RELEASE);
  a.setSpeed(abs(sp));  b.setSpeed(abs(sp));
  a.run(dir);           b.run(dir);
}

void drive(int left, int right) {               // the ONLY function that moves the car
  if (left == cmdL && right == cmdR) return;
  cmdL = left;  cmdR = right;
  if (left)  signL = left > 0 ? 1 : -1;         // keep the last direction while coasting
  if (right) signR = right > 0 ? 1 : -1;
  setSide(LF, LB, left);
  setSide(RF, RB, right);
}

void pivot(int side, int sp) {                  // side -1 = spin left, +1 = spin right
  drive(side < 0 ? -sp : sp, side < 0 ? sp : -sp);
}

// =========================== SENSORS ===========================
void readLine() {
  sL = digitalRead(IR_L) == BLACK;
  sC = digitalRead(IR_C) == BLACK;
  sR = digitalRead(IR_R) == BLACK;
}

uint16_t pingCm() {
  digitalWrite(US_TRIG, LOW);  delayMicroseconds(3);
  digitalWrite(US_TRIG, HIGH); delayMicroseconds(10);
  digitalWrite(US_TRIG, LOW);
  unsigned long us = pulseInLong(US_ECHO, HIGH, 15000UL);   // ~2.5 m max, blocks <= 15 ms
  if (us == 0) return 300;
  unsigned long cm = us / 58UL;
  return cm > 300 ? 300 : (uint16_t)cm;
}

void updateFront(unsigned long now) {
  if (!servoCentered || now - lastPingMs < 60) return;
  lastPingMs = now;
  uint16_t cm = pingCm();
  frontCm = min(cm, frontLast);                 // one missed echo is ignored, a real obstacle is not
  frontLast = cm;
}

uint8_t servoAngle(int side) {                  // side -1 left, 0 centre, +1 right
  int off = side * -(int)LOOK_OFFSET;           // left = bigger angle on a normally mounted SG90
  if (SERVO_REVERSED) off = -off;
  return (uint8_t)constrain((int)SERVO_CENTER + off, 0, 180);
}

void lookTo(int side) {
  servo.write(servoAngle(side));
  servoCentered = (side == 0);
  if (!servoCentered) frontLast = frontCm = 300; // the next centre reading starts fresh
}

// =========================== BUZZER ===========================
void setBuzz(Buzz b, unsigned long forMs) {   // forMs = 0: until changed
  buzz = b;
  buzzUntil = forMs ? millis() + forMs : 0;
}

void buzzerTick(unsigned long now) {
  if (buzzUntil && (long)(now - buzzUntil) >= 0) { buzz = BZ_OFF; buzzUntil = 0; }
  bool on = false;
  switch (buzz) {
    case BZ_OFF:   on = false; break;
    case BZ_ON:    on = true;  break;
    case BZ_FAST:  on = (now / 120) % 2 == 0; break;          // obstacle: fast beeps
    case BZ_SIREN: on = (now % 700) < 450; break;             // end of line / blocked: alarm
  }
  digitalWrite(BUZZER, on ? HIGH : LOW);
}

// =========================== TRIP / ODOMETRY ===========================
void tripStart() {
  trip = {true, millis(), 0, 0, 0, 0, 0, 0, 0, 0, 0};
  speedWinDist = 0; vPrev = 0;
  lastSpeedMs = millis();
}

void odomTick(unsigned long now) {
  if (now - lastOdomMs < 50) return;
  lastOdomMs = now;
  uint32_t l, r;
  readEncoders(l, r);
  float dl = (float)(l - odomL) * CM_PER_PULSE * signL;
  float dr = (float)(r - odomR) * CM_PER_PULSE * signR;
  odomL = l; odomR = r;
  if (!trip.active) return;
  float dc = (dl + dr) / 2.0f;                  // how far the centre of the car moved
  trip.th += (dr - dl) / TRACK_CM;
  trip.x += dc * cos(trip.th);
  trip.y += dc * sin(trip.th);
  trip.dist += fabs(dc);                        // spinning in place adds ~0: the car did not travel

  if (now - lastSpeedMs >= 250) {               // speed over 250 ms windows (1 pulse = ~1 cm)
    float dt = (now - lastSpeedMs) / 1000.0f;
    float vRaw = (trip.dist - speedWinDist) / dt;
    speedWinDist = trip.dist;
    lastSpeedMs = now;
    trip.v = 0.6f * trip.v + 0.4f * vRaw;       // smoothing: derivatives amplify noise
    trip.a = (trip.v - vPrev) / dt;
    vPrev = trip.v;
    if (trip.v > trip.vMax) trip.vMax = trip.v;
    if (trip.a > trip.aMax) trip.aMax = trip.a;
  }
}

float tripSeconds() {
  if (!trip.startMs) return 0;
  unsigned long end = trip.active ? millis() : trip.endMs;
  return (end - trip.startMs) / 1000.0f;
}

void printTrip() {
  float t = tripSeconds();
  float disp = sqrt(trip.x * trip.x + trip.y * trip.y);
  Serial.println(F("----- TRIP -----"));
  Serial.print(F("time          ")); Serial.print(t, 1);         Serial.println(F(" s"));
  Serial.print(F("distance      ")); Serial.print(trip.dist, 0); Serial.println(F(" cm"));
  Serial.print(F("displacement  ")); Serial.print(disp, 0);      Serial.println(F(" cm"));
  Serial.print(F("avg speed     ")); Serial.print(t > 0 ? trip.dist / t : 0, 1); Serial.println(F(" cm/s"));
  Serial.print(F("max speed     ")); Serial.print(trip.vMax, 1); Serial.println(F(" cm/s"));
  Serial.print(F("max accel     ")); Serial.print(trip.aMax, 1); Serial.println(F(" cm/s^2"));
  Serial.println(F("----------------"));
}

void tripStop() {
  if (!trip.active) return;
  trip.active = false;
  trip.endMs = millis();
  printTrip();
}

// =========================== MODES ===========================
void enter(LineState s) { ls = s; stateSince = millis(); }

void stopAll(bool alarm, const __FlashStringHelper *why) {
  drive(0, 0);
  lookTo(0);
  mode = MODE_STOP;
  manL = manR = 0;
  if (alarm) setBuzz(BZ_SIREN, 5000); else setBuzz(BZ_OFF, 0);
  Serial.print(F("STOP: ")); Serial.println(why);
  tripStop();
}

void startLine() {
  mode = MODE_LINE;
  lookTo(0);
  enter(FOLLOW);
  setBuzz(BZ_OFF, 0);
  tripStart();
  Serial.println(F("LINE mode"));
}

void startManual() {
  if (mode != MODE_MANUAL) {
    mode = MODE_MANUAL;
    lookTo(0);
    setBuzz(BZ_OFF, 0);
    tripStart();
    Serial.println(F("MANUAL mode"));
  }
  lastDriveKeyMs = millis();
}

void markStep() {
  readEncoders(stepStartL, stepStartR);
  stepStartDist = trip.dist;
  stateSince = millis();
}

uint16_t stepPulses() {
  uint32_t l, r;
  readEncoders(l, r);
  return (uint16_t)(((l - stepStartL) + (r - stepStartR)) / 2);
}

float stepCm() { return stepPulses() * CM_PER_PULSE; }

// Follow / corners / search (the base project)
void followStep(unsigned long now) {
  switch (ls) {
    case FOLLOW:
      if (frontCm < OBST_STOP_CM) { drive(0, 0); enter(OBST_WAIT); setBuzz(BZ_FAST, 0); return; }
      if (sC && !sL && !sR)       drive(BASE_SPEED, BASE_SPEED);              // 0 1 0
      else if (sL && sC && sR)    drive(BASE_SPEED, BASE_SPEED);              // 1 1 1 crossing
      else if (sL && sC)          enter(CORNER_LEFT);                         // 1 1 0
      else if (sR && sC)          enter(CORNER_RIGHT);                        // 0 1 1
      else if (sL && !sR)       { drive(-TURN_SLOW, TURN_FAST); lastSide = -1; }   // 1 0 0
      else if (sR && !sL)       { drive(TURN_FAST, -TURN_SLOW); lastSide = 1; }    // 0 0 1
      else if (!sL && !sC && !sR) enter(SEARCH);                              // 0 0 0
      break;

    case CORNER_LEFT:
    case CORNER_RIGHT: {
      int side = (ls == CORNER_LEFT) ? -1 : 1;
      lastSide = side;
      pivot(side, PIVOT);
      if (now - stateSince > CORNER_MIN_MS && sC && !sL && !sR) enter(FOLLOW);
      else if (now - stateSince > CORNER_TIMEOUT_MS)            enter(SEARCH);
      break;
    }

    case SEARCH:
      pivot(lastSide, PIVOT);
      if (sL || sC || sR)                          enter(FOLLOW);
      else if (now - stateSince > LOST_TIMEOUT_MS) stopAll(true, F("end of line"));
      break;

    default: break;
  }
}

// Obstacle: wait, look, go around, find the line again (bonus)
void obstacleStep(unsigned long now) {
  switch (ls) {
    case OBST_WAIT:
      drive(0, 0);
      if (frontCm > OBST_STOP_CM + 5) { setBuzz(BZ_OFF, 0); enter(FOLLOW); }
      else if (now - stateSince > OBST_WAIT_MS) {
        if (ENABLE_BYPASS) { setBuzz(BZ_OFF, 0); lookStep = 0; enter(LOOK); lookTo(-1); }
      }
      break;

    case LOOK:                                  // left -> right -> centre, one ping each
      drive(0, 0);
      if (lookStep == 0 && now - stateSince > 400) {
        lookLeftCm = pingCm();  lookTo(1);  lookStep = 1; stateSince = now;
      } else if (lookStep == 1 && now - stateSince > 600) {
        lookRightCm = pingCm(); lookTo(0);  lookStep = 2; stateSince = now;
      } else if (lookStep == 2 && now - stateSince > 400) {
        if (max(lookLeftCm, lookRightCm) < BYPASS_OUT_CM + 15) {
          stopAll(true, F("blocked on both sides"));
          return;
        }
        bypassSide = (lookRightCm >= lookLeftCm) ? 1 : -1;
        Serial.print(F("bypass on the ")); Serial.println(bypassSide > 0 ? F("right") : F("left"));
        bypassStep = 0;
        enter(BYPASS);
        markStep();
      }
      break;

    case BYPASS: {
      if (now - stateSince > BYPASS_STEP_TIMEOUT_MS) { stopAll(true, F("bypass timeout")); return; }
      bool turning = (bypassStep % 2 == 0);       // steps 0, 2, 4 turn; 1, 3 drive
      if (!turning && frontCm < OBST_STOP_CM) { stopAll(true, F("blocked during bypass")); return; }
      int side = (bypassStep == 0) ? bypassSide : -bypassSide;
      if (turning) {
        pivot(side, PIVOT);
        if (stepPulses() >= TURN90_PULSES) { drive(0, 0); bypassStep++; markStep(); }
      } else {
        drive(BYPASS_SPEED, BYPASS_SPEED);
        uint16_t target = (bypassStep == 1) ? BYPASS_OUT_CM : BYPASS_PASS_CM;
        if (stepCm() >= target) { drive(0, 0); bypassStep++; markStep(); }
      }
      if (bypassStep == 5) { enter(REJOIN); markStep(); }
      break;
    }

    case REJOIN:                                // drive back toward the line
      if (frontCm < OBST_STOP_CM) { stopAll(true, F("blocked while rejoining")); return; }
      drive(BYPASS_SPEED, BYPASS_SPEED);
      if (sL || sC || sR)                 { drive(0, 0); enter(ALIGN); }
      else if (stepCm() > REJOIN_MAX_CM)  stopAll(true, F("line not found after bypass"));
      break;

    case ALIGN:                                 // turn back onto the original direction
      pivot(bypassSide, PIVOT);
      lastSide = bypassSide;
      if (now - stateSince > CORNER_MIN_MS && sC && !sL && !sR) enter(FOLLOW);
      else if (now - stateSince > CORNER_TIMEOUT_MS)            enter(SEARCH);
      break;

    default: break;
  }
}

void manualStep(unsigned long now) {
  if (now - lastDriveKeyMs > DEADMAN_MS) { manL = manR = 0; }
  int l = manL, r = manR;
  if (frontCm < MANUAL_GUARD_CM) {              // keep turning, remove the forward part
    int fwd = (l + r) / 2;
    if (fwd > 0) { l -= fwd; r -= fwd; }
  }
  drive(l, r);
}

// =========================== COMMANDS ===========================
void printStatus() {
  uint32_t l, r;
  readEncoders(l, r);
  Serial.print(F("mode "));
  Serial.print(mode == MODE_LINE ? F("LINE") : mode == MODE_MANUAL ? F("MANUAL") : F("STOP"));
  if (mode == MODE_LINE) { Serial.print(F(" / ")); Serial.print(LS_NAMES[ls]); }
  Serial.print(F(" | IR ")); Serial.print(sL); Serial.print(sC); Serial.print(sR);
  Serial.print(F(" | front ")); Serial.print(frontCm); Serial.print(F("cm"));
  Serial.print(F(" | enc L ")); Serial.print(l); Serial.print(F(" R ")); Serial.println(r);
  if (trip.startMs) printTripLine();
}

void printTripLine() {
  Serial.print(F("t ")); Serial.print(tripSeconds(), 1);
  Serial.print(F("s | d ")); Serial.print(trip.dist, 0);
  Serial.print(F("cm | v ")); Serial.print(trip.v, 1);
  Serial.print(F("cm/s | a ")); Serial.print(trip.a, 1);
  Serial.print(F("cm/s2 | disp ")); Serial.print(sqrt(trip.x * trip.x + trip.y * trip.y), 0);
  Serial.println(F("cm"));
}

void driveKey(char c) {
  int s = manualSpeed, k = manualSpeed * 2 / 5;
  switch (c) {
    case 'F': manL = s;  manR = s;  break;
    case 'B': manL = -s; manR = -s; break;
    case 'L': manL = -s; manR = s;  break;
    case 'R': manL = s;  manR = -s; break;
    case 'G': manL = k;  manR = s;  break;      // forward-left
    case 'I': manL = s;  manR = k;  break;      // forward-right
    case 'H': manL = -k; manR = -s; break;      // back-left
    case 'J': manL = -s; manR = -k; break;      // back-right
  }
}

void handleChar(char c) {
  if (c == '\r' || c == '\n' || c == ' ') return;
  switch (c) {
    case 'X': startLine(); return;
    case 'x': stopAll(false, F("command")); return;
    case 'M': startManual(); return;
    case '?': printStatus(); return;
    case 'T': telemetryOn = !telemetryOn; return;
    case 'F': case 'B': case 'L': case 'R': case 'G': case 'I': case 'H': case 'J':
      startManual();                            // also takes over from LINE mode
      driveKey(c);
      return;
    case 'S':                                   // RC apps send S when no key is pressed
      if (mode == MODE_MANUAL) { manL = manR = 0; lastDriveKeyMs = millis(); }
      return;
    case 'V': if (mode == MODE_MANUAL) setBuzz(BZ_ON, 0);  return;
    case 'v': if (buzz == BZ_ON) setBuzz(BZ_OFF, 0);       return;
    case 'q': manualSpeed = 255; return;
    default:
      if (c >= '0' && c <= '9') manualSpeed = 100 + (c - '0') * 15;   // 100..235
      return;                                   // unknown keys (lights etc.) are ignored
  }
}

// =========================== MAIN ===========================
unsigned long autoStartAt = 0;

void setup() {
  Serial.begin(9600);                           // USB and Bluetooth (pins 0/1)
  pinMode(IR_L, INPUT); pinMode(IR_C, INPUT); pinMode(IR_R, INPUT);
  pinMode(US_TRIG, OUTPUT); pinMode(US_ECHO, INPUT);
  digitalWrite(US_TRIG, LOW);
  pinMode(BUZZER, OUTPUT); digitalWrite(BUZZER, LOW);
  encodersBegin();
  drive(0, 0);
  servo.attach(SERVO_PIN);
  lookTo(0);
  Serial.println(F("LineCar 1.0 ready. X = line, M = manual, x = stop, ? = status"));
  setBuzz(BZ_ON, 150);                          // short beep = booted
  if (AUTO_START_LINE) autoStartAt = millis() + 3000;
}

void loop() {
  unsigned long now = millis();
  while (Serial.available()) handleChar((char)Serial.read());
  if (autoStartAt && (long)(now - autoStartAt) >= 0) { autoStartAt = 0; startLine(); }

  readLine();
  updateFront(now);
  odomTick(now);

  if (mode == MODE_LINE) {
    if (ls <= SEARCH) followStep(now);
    else              obstacleStep(now);
  } else if (mode == MODE_MANUAL) {
    manualStep(now);
  } else {
    drive(0, 0);
  }

  buzzerTick(now);

  if (telemetryOn && now - lastTelemetryMs >= 1000) {
    lastTelemetryMs = now;
    printStatus();
  }
}
