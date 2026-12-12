# Project 6 — Transistor Audio Amplifier + VU Meter + Piano

A 2N2222 common-emitter audio amplifier driving an 8 Ω speaker from a phone. We first built the reference circuit and measured its limits, then added a class-AB push-pull output stage, and an Arduino that runs an 11-LED VU meter and an 8-key piano feeding the same amplifier.

**Team:** Omar Issam, Adham, Mahmoud Shaban

<p align="center">
  <img src="media/amplifier-breadboard.jpg" width="49%" alt="Amplifier on the breadboard with the speaker">
  <img src="media/piano-vu-arduino.jpg" width="49%" alt="Arduino piano keypad and speaker">
</p>

## Signal path

```mermaid
flowchart LR
  PH["Phone<br/>≈ 0.1 V"] --> SW{SW1}
  AR["Arduino D9<br/>tone() via R14 10 kΩ"] --> SW
  SW --> C2["C2 100 µF"] --> Q1["Q1 2N2222<br/>common emitter<br/>voltage gain ≈ 24"]
  Q1 --> PP["Q3 2N2222 + Q4 S8550<br/>push-pull<br/>current gain ≈ β"]
  PP --> C3["C3 470 µF"] --> SPK["Speaker 8 Ω"]
  SPK -. "C9 → R16 → A0" .-> VU["Arduino VU meter<br/>11 LEDs"]
```

## Stage 1 — The reference circuit (class A)

| Part | Value | Role |
| --- | --- | --- |
| Q1 | 2N2222 | NPN common emitter; output inverted 180° |
| RV1 + R2 | 10 kΩ trimmer + 470 Ω | Base divider (≈ 1.36 V), trimmed to set the collector to 6 V |
| R4 | 100 Ω, 1 W | Collector resistor; carries 60 mA DC (0.36 W), so it must be 1 W |
| R3 | 10 Ω | Emitter resistor; DC feedback stabilises the bias |
| C1 | 1000 µF | Emitter bypass; without it the gain falls to about 0.7 |
| C2 / C3 | 100 µF / 470 µF | Input and output coupling (block DC) |
| C4 | 100 nF | Supply decoupling |

**Bias, step by step (12 V supply):**

1. Target V<sub>C</sub> = 12 / 2 = 6 V for a symmetric swing.
2. I<sub>C</sub> = (12 − 6) / 100 Ω = 60 mA.
3. V<sub>E</sub> = 0.06 × 10 = 0.60 V, so V<sub>B</sub> ≈ 0.60 + 0.76 = 1.36 V.
4. r<sub>e</sub> = 26 mV / 60 mA ≈ 0.43 Ω; AC load = 100 ∥ 8 = 7.4 Ω, so |A<sub>v</sub>| ≈ 7.4 / 0.43 ≈ 17 (12 in simulation).

**Why it is weak.** In class A the collector current can only swing ±60 mA, and the speaker gets about 55 mA of it: roughly 12 mW of clean output. The circuit draws 12 V × 64 mA ≈ 0.77 W all the time, so the efficiency is about 1.6 %. At 100 mV input the output is already heavily distorted.

## Stage 2 — What we added

| Addition | Value | Why |
| --- | --- | --- |
| Push-pull Q3 / Q4 | 2N2222 / S8550 | Emitter followers: voltage gain ≈ 1, current gain ≈ β, so the 8 Ω speaker looks like ≈ 1 kΩ to Q1. S8550 replaced the 2N2907, which was not available |
| D1, D2 | 1N4148 | 2 × 0.7 V between the bases keeps both transistors slightly on (I<sub>q</sub> ≈ 16 mA), removing crossover distortion (class AB) |
| R5, R6 | 2.2 Ω, 1 W | Emitter ballast against thermal runaway; I<sub>q</sub> = V(R5) / 2.2 Ω |
| R7 | 10 ∥ 10 = 5 Ω in series with C1 | Fixes the AC emitter resistance at 3.3 Ω, so the gain is ≈ 24 and linear, and the bass corner drops from ≈ 350 Hz to ≈ 45 Hz |
| R1 | 2.2 kΩ | Protection: even with RV1 at 0 Ω the base never sees 12 V |
| C5 | 1000 µF | Local energy reservoir for current peaks |

**Simulated results (standard SPICE models, same input):**

| Input | Reference circuit | With push-pull |
| --- | --- | --- |
| 50 mV | 17 mW, 26 % THD | 51 mW, 1.9 % THD |
| 100 mV | 39 mW, 49 % THD | 196 mW, 2.7 % THD |
| 200 mV | 73 mW, 76 % THD | ≈ 0.7 W, 5.7 % THD |

Why exactly two diodes: with none the output has about 45 % THD at 50 mV (crossover); with three, I<sub>q</sub> rises to about 163 mA, about 1 W in each TO-92 transistor.

## Stage 3 — Arduino VU meter and piano

The Arduino is not in the audio path; it connects to the amplifier through four wires only: D9 (piano tone), A0 (VU sense), 5 V and a common GND.

- **VU meter:** the speaker signal passes through C9 and a ÷3 divider biased at 2.5 V, so A0 stays between 1.3 V and 3.7 V. The firmware takes the peak of 48 samples, converts it to dB and lights 11 LEDs from −30 dB to −1 dB, with instant attack and smooth fall.
- **Piano:** 8 keys on one analog pin through a resistor ladder (10 kΩ pull-up, 1 kΩ steps). Each key gives a different voltage; a key must read the same twice in a row (debounce) before `tone(9, f)` plays C4–C5. R14 (10 kΩ) and the amplifier's ≈ 240 Ω input scale the 5 V square wave down to ≈ 0.12 V, the same level as a phone.

Firmware: [`firmware/Project6_VU_Piano/Project6_VU_Piano.ino`](firmware/Project6_VU_Piano/Project6_VU_Piano.ino)

## Expected measurements (multimeter, black probe on GND)

| Stage | Point | Expected |
| --- | --- | --- |
| Supply | + rail | 12.0 V |
| Reference circuit | Q1 collector (set with RV1) / base / emitter | 6.0 V / ≈ 1.36 V / ≈ 0.60 V |
| With push-pull | Output node (set with RV1) | 6.0 V |
| With push-pull | Voltage across R5 | 20–80 mV (I<sub>q</sub> 9–36 mA), and not rising |
| Arduino | A0 in silence | 2.50 V |
| Supply current | 12 V rail in silence | ≈ 72 mA |

## Lessons

- A class-A stage spends most of its power as heat in the collector resistor; adding a current-gain stage is what lets the speaker get real power.
- Two diodes, not one or three: the bias voltage between the bases has to match two base-emitter drops.
- Thermal runaway is a loop (hotter → lower V<sub>BE</sub> → more current → hotter); emitter resistors and diodes in thermal contact with the transistors break it.
