# Project 4 — Obstacle-Avoidance Car

A 4WD Arduino car that either drives itself and avoids obstacles (AUTO) or is driven from a laptop over USB or Bluetooth (MANUAL). The laptop side is a Python desktop app with live telemetry, a sensor radar, live tuning and a built-in simulator.

**Team:** Omar Issam, Adham, Mahmoud Shaban

<p align="center">
  <img src="media/car-front.jpg" width="32%" alt="Car front view with the ultrasonic sensor">
  <img src="media/car-top.jpg" width="32%" alt="Car top view">
  <img src="media/car-shield-wiring.jpg" width="32%" alt="Motor shield wiring">
</p>

## Hardware

| Part | Qty | Role |
| --- | --- | --- |
| Arduino Uno | 1 | Controller |
| HW-130 motor shield (L293D, Adafruit Motor Shield v1 clone) | 1 | Drives the four DC motors |
| TT DC gear motors + wheels, 4WD chassis | 4 | M1, M2 = left side; M3, M4 = right side |
| HC-SR04 ultrasonic sensor | 1–2 | Distance ahead (the firmware supports one or two) |
| HC-05 Bluetooth module + 1 kΩ / 2 kΩ divider | 1 | Wireless serial link to the laptop |
| 2 × 18650 Li-ion cells (7.4 V) | 1 pack | Motors and Arduino through EXT_PWR |

## Pin map

The shield already uses D3–D8, D11 and D12, so every module goes on the free pins.

| Arduino pin | Connected to |
| --- | --- |
| D10 (SER1 header) | HC-05 TXD |
| D9 (SERVO_2 header) | HC-05 RXD through the 1 kΩ / 2 kΩ divider (5 V → 3.3 V) |
| A2 / A3 | Front (left) HC-SR04 TRIG / ECHO |
| A4 / A5 | Right HC-SR04 TRIG / ECHO (when two sensors are used) |
| EXT_PWR | Battery, PWR jumper on |

## Firmware

[`firmware/ObstacleCar/ObstacleCar.ino`](firmware/ObstacleCar/ObstacleCar.ino) is a non-blocking loop: a sensor ping every 30–40 ms, a 50 Hz control step, and one telemetry line in reply to every command.

**Motor output.** Each wheel command (−255…255) is slew-limited (soft start stops the current spike that resets the Arduino), shaped so any non-zero command maps to PWM 90–255 (TT motors only hum below that), and passed through per-motor side and inversion tables, so wiring mistakes are fixed in code.

**MANUAL mode.** A dead-man timer stops the car 500 ms after the last drive command, and a collision guard removes the forward part of the command when something is closer than 18 cm while still allowing turns.

**AUTO mode, one front sensor (`USE_RIGHT_SENSOR 0`, current default).** A stop, look, choose strategy where every move is short and timed, so the car never spins endlessly:

```mermaid
stateDiagram-v2
  direction LR
  Cruise --> Brake: obstacle < 25 cm
  Brake --> Cruise: path clear
  Brake --> Backup: obstacle very close
  Brake --> LookRight
  Backup --> LookRight
  LookRight --> Cruise: right is clear
  LookRight --> LookLeft: right blocked
  LookLeft --> Cruise: left is clear
  LookLeft --> UTurn: both blocked
  UTurn --> Brake
```

While cruising (speed 130, slower below 60 cm) the car weaves gently left and right, so the narrow ultrasonic beam sweeps a wider path and catches corners and chair legs. In the simulator this cut collisions by about 60 % against the first single-sensor version; with two sensors (`USE_RIGHT_SENSOR 1`) the simulated car had no collisions.

**AUTO mode, two sensors.** Steers toward the more open side, turns in place below the stop distance, backs up only when too close to spin (there is no rear sensor), and does a longer escape turn after three avoids in 4 s (a corner).

## Serial protocol

Text lines at 9600 baud, with an optional `*HH` XOR checksum so a corrupted byte is rejected instead of moving a motor.

| Direction | Message | Meaning |
| --- | --- | --- |
| PC → car | `D,<left>,<right>` | Wheel speeds −255…255 (MANUAL) |
| PC → car | `P` | Poll / keep-alive |
| PC → car | `MODE,M` / `MODE,A` | Switch mode |
| PC → car | `STOP` | Emergency stop (also forces MANUAL) |
| PC → car | `SET,<KEY>,<value>` | Live tuning: `CRUISE`, `STOP`, `SLOW`, `GUARD`, `TURN` |
| PC → car | `HELLO` | Identify |
| car → PC | `T,<mode>,<state>,<distL>,<distR>,<outL>,<outR>,<flags>,<errors>*HH` | One telemetry line per command |

The PC always speaks first and the car only answers. SoftwareSerial cannot receive while it transmits, so this keeps the two sides from talking over each other.

## Code walkthrough

`ObstacleCar.ino` is split into five sections, top to bottom:

| Section | Functions | What it does |
| --- | --- | --- |
| Config | `USE_RIGHT_SENSOR`, `MOTOR_SIDE`, `MOTOR_INVERT`, `Params P` | Every setting in one place: one or two sensors, wheel sides, reversed motors, and the AUTO parameters (cruise 130, stop 25 cm, slow 60 cm, guard 18 cm, turn 150) |
| Sensors | `pingCm()`, `median3()`, `updateSonar()` | One ping at a time with `pulseInLong()` (accurate while serial interrupts run); a median of the last 3 readings removes single-reading spikes |
| Motors | `shapePwm()`, `slew()`, `writeMotors()`, `hardStop()` | Deadband compensation, soft acceleration with fast braking, and a single place that writes all four motors |
| Auto mode | `autoStep()` (two sensors), `autoStepSingle()` (one sensor) | The state machines shown above; `controlTick()` picks one at compile time |
| Protocol | `pollReader()`, `handleLine()`, `sendTelemetry()` | Non-blocking line reading from USB and Bluetooth, checksum check, command parsing, one telemetry reply |

`loop()` never blocks: it reads incoming characters, pings a sensor every 30–40 ms and runs `controlTick()` every 20 ms.

## Desktop app

A Python app (Tkinter + pyserial) connects over the USB cable or the HC-05's Bluetooth COM port. It has drive buttons and W/A/S/D control, live tuning of the AUTO parameters without re-uploading, a telemetry panel, a top-view sensor radar, a dead-reckoning map and a log. A built-in simulator speaks the same protocol, so the logic was tested on a virtual car before touching hardware. The app's source is not included in this repository yet; the [report](docs/report.md) describes it in detail.

## Results

<p align="center"><img src="media/team-with-car.jpg" width="55%" alt="The team with the finished car"></p>

The full report is in [`docs/report.md`](docs/report.md). Highlights:

- 12 automated tests pass (checksum, telemetry parsing, PWM shaping, dead-man stop, collision guard, STOP, mapping).
- Testing in the simulator first found a real design flaw: the car reversed blindly into walls. Backing up only when too close to spin fixed it before it could damage the car.
- The real car is driven from the app over USB.

## Lessons

- Use the right library: the HW-130 needs the **V1** Adafruit Motor Shield library (`AFMotor.h`), not V2.
- The Arduino IDE inserts function prototypes above the first function, so a `struct` used as a parameter must be declared before any function.
- An L293D drops about 2 V, so 7.4 V in gives about 5.5 V at the motors; a 9 V PP3 battery cannot supply the current.
