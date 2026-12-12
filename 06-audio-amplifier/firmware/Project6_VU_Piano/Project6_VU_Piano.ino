/*
  CSAI 205 · Project 6 v2 — Arduino controller: VU meter + 8-key piano (one Arduino Uno)

  Wiring (see schematic sheet 2):
    D2..D8, A2..A5 : LED1..LED11 -> 330 ohm -> GND (6 green, 3 yellow, 2 red)
    D9             : tone() -> R14 10k -> SW1 "Piano" -> amplifier input
    A0             : VU sense node (2.5 V in silence)
    A1             : keypad ladder (10k pull-up to 5V, 7 x 1k chain, each key shorts its tap to GND)
    5V / GND       : B2 rails; one GND wire joins the amplifier board
  Volume = the phone's own volume. Piano level is fixed by R14.
*/
// ---------------- pins
const uint8_t PIN_TONE = 9;
const uint8_t PIN_VU = A0, PIN_KEYS = A1;
const uint8_t LED_PINS[11] = {2, 3, 4, 5, 6, 7, 8, A2, A3, A4, A5};

// ---------------- piano keypad (resistor ladder on A1; each key shorts its tap to GND)
// expected ADC per key: 0, 93, 171, 237, 293, 341, 384, 420 ; no key = 1023
const int KEY_UPPER[8] = {46, 132, 204, 265, 317, 362, 402, 520};
const unsigned int NOTE_HZ[8] = {262, 294, 330, 349, 392, 440, 494, 523};  // C4 D4 E4 F4 G4 A4 B4 C5
int8_t lastKey = -1, playingKey = -1;

int8_t readKey() {
  int a = analogRead(PIN_KEYS);
  if (a > 700) return -1;
  for (int8_t k = 0; k < 8; k++) if (a < KEY_UPPER[k]) return k;
  return -1;                         // between 520 and 700: treat as no key
}

void handleKeys() {
  int8_t k = readKey();
  if (k != lastKey) { lastKey = k; return; }   // must read the same key twice in a row (debounce)
  if (k == playingKey) return;
  playingKey = k;
  if (k < 0) noTone(PIN_TONE);
  else tone(PIN_TONE, NOTE_HZ[k]);
}

// ---------------- VU meter
const float VU_FULL = 245.0;        // ADC counts at full output (3.6 V peak at the speaker / 3 = 1.2 V)
const int8_t VU_DB[11] = {-30, -27, -24, -21, -18, -15, -12, -9, -6, -3, -1};
int vuCenter = 512;
float vuLevel = 0;                  // smoothed peak, in ADC counts

void calibrateVu() {
  long sum = 0;
  for (int i = 0; i < 256; i++) sum += analogRead(PIN_VU);
  vuCenter = sum / 256;             // measured in silence at power-up
}

void handleVu() {
  int peak = 0;
  for (uint8_t i = 0; i < 48; i++) {           // about 5.4 ms window
    int d = abs(analogRead(PIN_VU) - vuCenter);
    if (d > peak) peak = d;
  }
  if (peak > vuLevel) vuLevel = peak;          // instant attack
  else vuLevel *= 0.85;                        // smooth fall
  float db = (vuLevel < 1) ? -99 : 20.0 * log10(vuLevel / VU_FULL);
  for (uint8_t i = 0; i < 11; i++) digitalWrite(LED_PINS[i], db >= VU_DB[i] ? HIGH : LOW);
}

// ---------------- setup / loop
void setup() {
  for (uint8_t i = 0; i < 11; i++) pinMode(LED_PINS[i], OUTPUT);
  pinMode(PIN_TONE, OUTPUT); digitalWrite(PIN_TONE, LOW);

  Serial.begin(9600);

  // LED self-test (also shows the board is alive)
  for (uint8_t i = 0; i < 11; i++) { digitalWrite(LED_PINS[i], HIGH); delay(40); }
  for (int8_t i = 10; i >= 0; i--) { digitalWrite(LED_PINS[i], LOW); delay(40); }

  calibrateVu();
  Serial.println(F("Project 6 v2 ready: VU + piano"));
}

void loop() {
  handleKeys();
  handleVu();
  delay(5);
}
