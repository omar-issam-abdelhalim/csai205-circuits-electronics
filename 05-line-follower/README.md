# Project 5 — Line Follower Robot

A 4WD robot that follows a black line with three IR sensors and takes 90° corners. On top of the course requirement it drives around obstacles and rejoins the line, measures its own trip with wheel encoders, sounds an alarm, and can be driven from a phone over Bluetooth. Everything runs in one non-blocking firmware.

**Team:** Omar Issam, Adham, Mahmoud Shaban

<p align="center">
  <img src="media/robot-angle.jpg" width="49%" alt="Line follower robot, side view">
  <img src="media/robot-ir-sensors.jpg" width="49%" alt="IR sensors and ultrasonic sensor at the front">
</p>

## Features

| Feature | How |
| --- | --- |
| Line following | 3 IR sensors (left, centre, right) read 1 over black; the 3-bit pattern picks the action |
| 90° corners | A `110` or `011` pattern commits to a pivot for at least 150 ms, until the centre sensor is back on the line |
| End of track | Line lost for 1.5 s → stop and siren |
| Obstacle stop | HC-SR04 on an SG90 servo; closer than 20 cm → stop and fast beeps |
| Obstacle bypass | Still there after 2 s → look left and right, drive around the more open side, find the line again |
| Trip measurement | LM393 encoders with 20-slot discs: distance, displacement, time, speed, peak acceleration |
| Alarm | Active buzzer + LED on one pin |
| Bluetooth control | HC-05 / HC-06 at 9600 baud: start, stop, manual driving from a phone RC-car app |

## Pin map

The motor shield uses D3–D8, D11 and D12, so the sensors take the remaining pins.

| Arduino pin | Connected to |
| --- | --- |
| A0 / A1 / A2 | IR sensors: left / centre / right |
| A3 / A4 | HC-SR04 TRIG / ECHO |
| A5 | Active buzzer + LED (through 1 kΩ) |
| D2 | Left encoder (INT0) |
| D10 | Right encoder (pin-change interrupt) |
| D9 | SG90 servo |
| D0 / D1 | Bluetooth TXD / RXD (RXD through a 1 kΩ / 2 kΩ divider) |
| M1–M4 | Left front, left back, right back, right front motors |

## Line-following logic

| L C R | Meaning | Action |
| --- | --- | --- |
| 0 1 0 | Centred | Drive straight |
| 1 0 0 | Line drifted left | Correct left |
| 0 0 1 | Line drifted right | Correct right |
| 1 1 0 / 0 1 1 | Sharp corner | Commit to a pivot until centred |
| 1 1 1 | Crossing line | Drive straight over it |
| 0 0 0 | Line lost | Turn toward the last correction; after 1.5 s it is the end of the track |

Odometry: one encoder pulse ≈ π × 6.5 cm / 20 ≈ 1.02 cm. Every 50 ms the pose is updated from the left and right distances; speed is computed over 250 ms windows and smoothed before differentiating for acceleration, because differentiating amplifies noise.

## Code walkthrough

`LineCar.ino` is one non-blocking loop (no `delay()`), so sensors, encoders, buzzer and Bluetooth are all served every few milliseconds.

| Part | Functions | What it does |
| --- | --- | --- |
| Motion | `drive()`, `pivot()`, `setSide()` | `drive(left, right)` is the only function that moves the car; it also records each side's direction, which the single-channel encoders cannot sense |
| Sensing | `readLine()`, `pingCm()`, `updateFront()`, `lookTo()` | IR bits, front distance every 60 ms, and the servo that turns the ultrasonic sensor |
| Encoders | `isrEncL()`, `encodersBegin()`, `readEncoders()` | Left encoder on interrupt INT0 (D2), right encoder on a pin-change interrupt (D10); pulses closer than 2 ms are ignored as noise |
| Odometry | `odomTick()`, `tripStart()`, `tripStop()`, `printTrip()` | Pose update every 50 ms, speed every 250 ms, trip summary on stop |
| Line mode | `followStep()`, `obstacleStep()`, `enter()` | The state machine: follow, corner, search, obstacle, look, bypass, rejoin, align |
| Manual and commands | `manualStep()`, `handleChar()`, `driveKey()` | Bluetooth and Serial commands, dead-man stop, forward guard |
| Alarm | `setBuzz()`, `buzzerTick()` | Fast beeps for an obstacle, siren for end of track |

`loop()` runs, in order: read commands → read IR → ping → odometry → one step of the active mode → buzzer.

## Bluetooth commands

| Key | Action |
| --- | --- |
| `X` / `x` | Start line following / stop and print the trip summary |
| `M` | Manual mode |
| `F B L R`, `G I H J`, `S` | Drive, diagonals, stop |
| `0`–`9`, `q` | Manual speed |
| `?` / `T` | Status / telemetry on-off |

Firmware: [`firmware/LineCar/LineCar.ino`](firmware/LineCar/LineCar.ino) (compiles to about 13.5 KB of flash). Set `AUTO_START_LINE = true` to start following 3 s after power-on without a phone.

## Report

The full report, with the power analysis, state machine, odometry equations and calibration table, is in [`docs/report.md`](docs/report.md).

## Lessons

- **D0 / D1 need care.** They carry both the USB upload and the Bluetooth link. Our first Arduino's TX pin was damaged during Bluetooth wiring; the fault was isolated by uploading a bare Blink sketch with everything removed. Unplug the module's TX before every upload.
- **The 5 V regulator is the bottleneck.** On 11.1 V the Uno's linear regulator already dissipates about 1.4 W, so the servo only moves when the robot needs to look around an obstacle.
- **Commit to corners.** Deciding from scratch every loop overshoots 90° corners; holding the pivot until the centre sensor returns fixes it.
