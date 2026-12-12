# CSAI 205 — Circuits & Electronics Projects

Six hardware projects built for **CSAI 205: Fundamentals of Circuits and Electronics** at Zewail City of Science, Technology and Innovation (Fall 2026). They go from diode logic and power supplies up to Arduino robots and a transistor audio amplifier, each with its circuit, firmware, design notes and photos of the real build.

<p align="center">
  <img src="03-robotic-arm/media/arm-with-sensors.jpg" width="32%" alt="Robotic arm">
  <img src="05-line-follower/media/robot-angle.jpg" width="32%" alt="Line follower robot">
  <img src="06-audio-amplifier/media/piano-vu-arduino.jpg" width="32%" alt="Arduino piano and VU meter">
</p>

## Projects

| # | Project | What it does | Key parts | Code |
| --- | --- | --- | --- | --- |
| 1A | [Diode logic gates](01a-diode-logic-gates) | OR, AND, NOR and NAND gates built from diodes and resistors only | 1N4001 diodes, push buttons, LEDs | — |
| 1B | [Regulated DC power supply](01b-dc-power-supply) | Turns 12 V AC into regulated 12 V, 9 V and 5 V rails | Bridge rectifier, filter capacitor, 7812 / 7809 / 7805 | — |
| 2 | [Traffic light controller](02-traffic-light) | Two-way intersection with a safe all-red phase | Arduino Uno, 6 LEDs | [`traffic_light.ino`](02-traffic-light/firmware/traffic_light/traffic_light.ino) |
| 3 | [Robotic arm](03-robotic-arm) | Potentiometer-controlled arm that records and replays poses | SG90 servos, potentiometers, acrylic arm kit | [`robotic_arm.ino`](03-robotic-arm/firmware/robotic_arm/robotic_arm.ino) |
| 4 | [Obstacle-avoidance car](04-obstacle-avoidance-car) | 4WD car that drives itself around obstacles or is driven from a laptop | HW-130 (L293D) shield, HC-SR04, HC-05 | [`ObstacleCar.ino`](04-obstacle-avoidance-car/firmware/ObstacleCar/ObstacleCar.ino) |
| 5 | [Line follower](05-line-follower) | Follows a black line, takes 90° corners, drives around obstacles, measures its trip | 3 IR sensors, wheel encoders, servo-mounted HC-SR04 | [`LineCar.ino`](05-line-follower/firmware/LineCar/LineCar.ino) |
| 6 | [Audio amplifier + VU meter + piano](06-audio-amplifier) | 2N2222 common-emitter amplifier with a push-pull output stage, an 11-LED VU meter and an 8-key piano | 2N2222, S8550, 1N4148, Arduino Uno | [`Project6_VU_Piano.ino`](06-audio-amplifier/firmware/Project6_VU_Piano/Project6_VU_Piano.ino) |

## How the work was done

Every project followed the same loop: **calculate → simulate → build → measure → explain the gap.**

1. Work out the expected voltages and currents by hand.
2. Simulate the circuit (Proteus, Tinkercad, or a custom simulator where a library part was missing).
3. Build it on a breadboard and measure with a multimeter.
4. Compare the three numbers and explain any difference before the discussion.

The later projects reuse one platform: the same Arduino Uno, HW-130 motor shield and 4WD chassis carry Project 4 and Project 5, and the bonus features of one project became the starting point for the next.

## Repository layout

```
├── 01a-diode-logic-gates/      design notes and simulated node voltages
├── 01b-dc-power-supply/        design notes and debugging log
├── 02-traffic-light/firmware/  Arduino sketch
├── 03-robotic-arm/             firmware + photos
├── 04-obstacle-avoidance-car/  firmware + report + photos
├── 05-line-follower/           firmware + report + photos
└── 06-audio-amplifier/         firmware + design notes + photos
```

Each project folder has its own README with the circuit, pin map, how it works, results and lessons learned.

## Running the firmware

1. Install the [Arduino IDE](https://www.arduino.cc/en/software) and select **Arduino Uno**.
2. Install the libraries a sketch needs from **Tools → Manage Libraries**:
   - Projects 4 and 5: **Adafruit Motor Shield library** (the V1 library, `AFMotor.h`), not the V2 library.
   - Projects 3 and 5: **Servo** (bundled with the IDE).
3. Open the `.ino` file inside its folder and upload.
4. Open the Serial Monitor at **9600 baud** for status messages and commands.

On the motor-shield projects, unplug the Bluetooth module's TX wire from D0 before every upload.

## Team

| Projects | Team |
| --- | --- |
| 1A, 1B, 2, 3 | Omar Issam, Rowan Ashraf |
| 4, 5, 6 | Omar Issam, Adham, Mahmoud Shaban |

Course instructor: Assoc. Prof. Mohamed Maher Ata.

## License

Code is released under the [MIT License](LICENSE).
