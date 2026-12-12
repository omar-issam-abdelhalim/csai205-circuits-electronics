// Direction A pins
const int A_RED = 2;
const int A_YELLOW = 3;
const int A_GREEN = 4;
// Direction B pins
const int B_RED = 5;
const int B_YELLOW = 6;
const int B_GREEN = 7;

void setup() {
  for (int pin = 2; pin <= 7; pin++) {
    pinMode(pin, OUTPUT);
  }
}

void setLights(int aR, int aY, int aG, int bR, int bY, int bG, int time) {
  digitalWrite(A_RED, aR);
  digitalWrite(A_YELLOW, aY);
  digitalWrite(A_GREEN, aG);
  digitalWrite(B_RED, bR);
  digitalWrite(B_YELLOW, bY);
  digitalWrite(B_GREEN, bG);
  delay(time);
}

void loop() {
  setLights(LOW, LOW, HIGH, HIGH, LOW, LOW, 5000);  // A Green, B Red
  setLights(LOW, HIGH, LOW, HIGH, LOW, LOW, 2000);  // A Yellow, B Red
  setLights(HIGH, LOW, LOW, HIGH, LOW, LOW, 1000);  // Both Red
  setLights(HIGH, LOW, LOW, LOW, LOW, HIGH, 5000);  // A Red, B Green
  setLights(HIGH, LOW, LOW, LOW, HIGH, LOW, 2000);  // A Red, B Yellow
  setLights(HIGH, LOW, LOW, HIGH, LOW, LOW, 1000);  // Both Red
}
