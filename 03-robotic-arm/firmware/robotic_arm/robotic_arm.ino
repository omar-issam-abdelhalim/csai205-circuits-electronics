/*
  CSAI 205 · Project 3 — Potentiometer-controlled robotic arm with Record & Play

  Each potentiometer sets the angle of one SG90 servo. A push button records
  poses and plays them back.

  Wiring
    Servos : D2 lower joint, D3 middle joint, D4 hand
    Pots   : A0 -> lower, A1 -> middle, A2 -> hand
    Button : D7 to GND (internal pull-up)
    Servo power comes from a 5 V breadboard supply; its GND is shared with the Arduino.

  Button
    short press (< 1 s)  : save the current pose (up to 20 poses)
    long press  (1-3 s)  : play the saved poses back, gliding between them
    hold        (> 3 s)  : clear the memory
*/

#include <Servo.h>

Servo lservo;
Servo mservo;
Servo hservo;

#define lower A0
#define middle A1
#define hand A2
#define button 7

const int MAX_STEPS = 20;
int savedL[MAX_STEPS];
int savedM[MAX_STEPS];
int savedH[MAX_STEPS];
int count = 0;

int l, m, h;

// Reads a potentiometer 8 times and averages, so ADC noise does not make the servo jitter.
// The first reading is thrown away: the ADC needs a moment after switching channels.
int readAngle(int pin) {
  analogRead(pin);
  long sum = 0;
  for (int i = 0; i < 8; i++) {
    sum += analogRead(pin);
  }
  return map(sum / 8, 0, 1023, 0, 180);
}

void setup() {
  lservo.attach(2);
  mservo.attach(3);
  hservo.attach(4);

  pinMode(button, INPUT_PULLUP);
  Serial.begin(9600);

  l = readAngle(lower);
  m = readAngle(middle);
  h = readAngle(hand);
  lservo.write(l);
  mservo.write(m);
  hservo.write(h);

  Serial.println("Ready! Short press = save, Long press = play, 3 sec = clear");
}

void loop() {
  int newL = readAngle(lower);
  int newM = readAngle(middle);
  int newH = readAngle(hand);

  // 2 degree deadband: only move when the knob really moved
  if (abs(newL - l) > 2) { l = newL; lservo.write(l); }
  if (abs(newM - m) > 2) { m = newM; mservo.write(m); }
  if (abs(newH - h) > 2) { h = newH; hservo.write(h); }

  if (digitalRead(button) == LOW) {
    delay(30);                                  // debounce
    if (digitalRead(button) == LOW) {
      unsigned long start = millis();
      while (digitalRead(button) == LOW) {}
      unsigned long pressTime = millis() - start;

      if (pressTime > 3000) {
        count = 0;
        Serial.println("Memory cleared");
      } else if (pressTime > 1000) {
        playback();
      } else {
        saveStep();
      }
      delay(50);
    }
  }

  delay(15);
}

void saveStep() {
  if (count < MAX_STEPS) {
    savedL[count] = l;
    savedM[count] = m;
    savedH[count] = h;
    count++;
    Serial.print("Saved step ");
    Serial.println(count);
  } else {
    Serial.println("Memory full");
  }
}

void playback() {
  if (count == 0) {
    Serial.println("Nothing saved");
    return;
  }
  Serial.println("Playing...");

  for (int i = 0; i < count; i++) {
    glideTo(savedL[i], savedM[i], savedH[i]);
    delay(500);
  }
  Serial.println("Done");
}

// Moves all three servos together in 30 small steps (about 0.6 s),
// so the arm glides instead of jumping and the current draw stays low.
void glideTo(int tl, int tm, int th) {
  int sl = lservo.read();
  int sm = mservo.read();
  int sh = hservo.read();
  for (int s = 1; s <= 30; s++) {
    lservo.write(sl + (tl - sl) * s / 30);
    mservo.write(sm + (tm - sm) * s / 30);
    hservo.write(sh + (th - sh) * s / 30);
    delay(20);
  }
}
