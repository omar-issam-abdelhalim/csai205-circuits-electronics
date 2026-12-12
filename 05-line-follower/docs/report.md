# CSAI 205 Project 5 Report: Line Follower Robot

**Line following with obstacle bypass, odometry and Bluetooth control** · Fundamentals of Circuits and Electronics · Assoc. Prof. Mohamed Maher Ata

Nov 30, 2026

## Abstract

We built a 4WD line follower robot on an Arduino Uno that tracks a black line with three IR sensors, takes 90° corners, and stops with an alarm at the end of the track. On top of the course requirement we added five features: obstacle detection with an ultrasonic sensor on a servo, an automatic bypass that drives around the obstacle and rejoins the line, wheel-encoder odometry (distance, displacement, time, speed and acceleration), an audible and visual alarm, and Bluetooth control from a phone. All features run together in one non-blocking firmware (about 13.5 KB of the Uno's 32 KB flash). The report also documents a hardware failure we hit during integration, a damaged serial pin on the first Arduino, and how we diagnosed it.

## Objectives

The base objective comes from the course brief: a robot that follows a black line on a light surface using three IR sensor modules, an Arduino Uno and a motor driver. The bonus objectives were set by the team:

1. **Obstacle handling:** stop and warn when something blocks the line, then drive around it and return to the same line.
2. **Motion measurement:** report distance travelled, displacement, trip time, speed and acceleration.
3. **Alarm:** a buzzer and LED that signal an obstacle and the end of the track.
4. **Remote control:** start, stop and drive the robot from a phone over Bluetooth, and read the measurements there.
5. **Corner handling:** follow square paths with 90° turns, not only gentle curves.

## Components

| Component | Qty | Role |
| --- | --- | --- |
| Arduino Uno | 1 | Main controller |
| HW-130 motor shield (L293D, Adafruit Motor Shield v1 clone) | 1 | Drives the four DC motors in both directions with PWM speed control |
| DC gear motors (TT) + wheels, 4WD chassis | 4 | Differential (skid-steer) drive |
| TCRT5000 IR line sensor modules | 3 | Detect the black line: left, centre, right |
| HC-SR04 ultrasonic sensor | 1 | Measures the distance to obstacles ahead |
| SG90 servo | 1 | Turns the ultrasonic sensor to look left and right |
| LM393 speed sensor + 20-slot encoder disc | 2 | Count wheel rotations on each side |
| Active buzzer + red LED + 1 kΩ resistor | 1 set | Obstacle and end-of-line alarm |
| HC-05 / HC-06 Bluetooth module + 1 kΩ and 2 kΩ resistors | 1 set | Phone control; the resistors form a 5 V to 3.3 V divider |
| 18650 Li-ion cells (3.7 V) in series + rocker switch | 3 | 11.1 V nominal supply |
| Breadboard, jumper wires | — | 5 V and GND distribution |

**Deviations from the suggested design.** The brief allows either an L293D or an L298N driver; we used the HW-130 L293D shield because it plugs directly onto the Uno and drives four motors. We used a 4WD chassis instead of 2WD for more traction. A skid-steer 4WD car turns by slipping its wheels, so its turns need more torque and its encoder distance is slightly overestimated while turning.

## System architecture

The robot is a sense, decide, act loop: three kinds of sensors feed the Arduino, which drives the motors, the servo and the alarm, and takes commands from a phone.

```mermaid
flowchart LR
  subgraph Sensing
    IR[3 x IR line sensors<br/>A0 A1 A2]
    US[HC-SR04 on SG90 servo<br/>A3 A4 / D9]
    ENC[2 x LM393 wheel encoders<br/>D2 D10]
  end
  BT[Phone via HC-05<br/>D0 D1] <--> MCU
  IR --> MCU[Arduino Uno<br/>LineCar firmware]
  US --> MCU
  ENC --> MCU
  MCU --> SH[HW-130 L293D shield] --> M[4 x TT motors]
  MCU --> SV[SG90 servo]
  MCU --> AL[Buzzer + LED<br/>A5]
  BAT[3 x 18650, 11.1 V] --> SH
  BAT --> REG[Uno 5 V regulator] --> IR & US & ENC & BT
```

The battery powers the motors through the shield directly, while every sensor and module runs on 5 V from the Arduino's regulator, which is why the power budget matters (see Power analysis).

## Working principle of the line follower

Each IR module shines infrared light at the floor and measures how much comes back. A white surface reflects most of it; black tape absorbs it. An on-board LM393 comparator turns the analog reading into a digital output, and its potentiometer sets the threshold, so the Arduino reads 1 over black and 0 over white.

The three sensors sit in a row 1 to 1.5 cm above the floor, ahead of the front wheels. The centre sensor sits over the 19 mm tape and the side sensors just outside its edges. Their three bits tell the robot where the line is:

| L C R | Meaning | Action |
| --- | --- | --- |
| 0 1 0 | Centred on the line | Drive straight |
| 1 0 0 | Line drifted left | Correct left: right wheels forward, left wheels slowly back |
| 0 0 1 | Line drifted right | Correct right |
| 1 1 0 | Sharp left corner | Commit to a left pivot until the pattern is 0 1 0 again |
| 0 1 1 | Sharp right corner | Commit to a right pivot |
| 1 1 1 | Crossing line | Drive straight over it |
| 0 0 0 | Line lost | Keep turning toward the last correction; after 1.5 s it is the end of the track |

**Differential drive.** The car has no steering wheel. It turns by running the left and right sides at different speeds, and pivots in place when they run in opposite directions.

**Corners.** A reactive rule that decides from scratch every loop overshoots 90° corners: the centre sensor leaves the tape and only one side sensor sees it for a moment. The firmware therefore treats a 1 1 0 or 0 1 1 pattern as a corner and commits to the pivot for at least 150 ms, until the centre sensor is back on the line.

**End of the track.** When all three sensors read 0, the car does not stop at once; it searches by turning toward the side it last corrected to. Only if the line is still missing after 1.5 s does it stop and sound the siren.

## Bonus features

### Obstacle stop and bypass

While following the line, the servo holds the ultrasonic sensor straight ahead and pings every 60 ms. The sensor sends a 40 kHz burst and times the echo; distance in cm is the echo time in µs divided by 58. To ignore single missed echoes, each value is the smaller of the last two readings.

If an obstacle is closer than 20 cm, the robot stops and beeps fast. If it moves away, line following resumes. If it is still there after 2 s, the robot runs a bypass:

1. The servo looks 70° left and 70° right and the robot picks the side with more free space.
2. It pivots 90° toward that side, drives 25 cm, pivots back, and drives 40 cm past the obstacle.
3. It pivots toward the line and drives until any IR sensor sees black (at most 70 cm).
4. It pivots in the original direction until the centre sensor is on the line, then resumes following.

Turn angles and leg lengths are measured with the wheel encoders, not with timers, so they do not change as the battery drains. Every driving leg checks the front distance; if anything blocks the way, or both sides are blocked, the robot stops and sounds the siren.

### Distance, displacement, time, speed and acceleration

Each wheel has a 20-slot disc that passes through an LM393 slot sensor, which produces one pulse per slot. With a 6.5 cm wheel, one pulse is about 1 cm of travel:

```math
d_{pulse} = \frac{\pi D}{N} = \frac{\pi \times 6.5}{20} \approx 1.02\ \text{cm}
```

Every 50 ms the firmware turns the new pulses of each side into distances d\_L and d\_R (signed by the commanded direction) and updates the robot's pose, where W is the distance between the left and right wheels:

```math
\Delta s = \frac{d_L + d_R}{2}, \quad \Delta\theta = \frac{d_R - d_L}{W}, \quad x \mathrel{+}= \Delta s \cos\theta, \quad y \mathrel{+}= \Delta s \sin\theta
```

- **Distance** is the sum of |Δs|, the path length of the car's centre. A pivot in place adds almost nothing, because the centre does not travel.
- **Displacement** is the straight-line distance from the start, the square root of x² + y².
- **Time** is measured with millis() from the start command to the stop.
- **Speed** is computed over 250 ms windows, then smoothed (v = 0.6 v\_old + 0.4 v\_new). At 30 cm/s a 100 ms window holds only 3 pulses, so one miscounted pulse would be a 33% error.
- **Acceleration** is the change in smoothed speed per window. Differentiating amplifies noise, which is why the speed is smoothed first.

The trip summary reports maximum acceleration, not average. A trip that starts and ends at rest has an average acceleration of exactly zero, (v\_final − v\_initial) / t, so the average says nothing about the motion.

### Alarm

An active buzzer and an LED share pin A5. Fast beeps (120 ms on, 120 ms off) mean an obstacle is ahead; a siren pattern (450 ms on, 250 ms off, for 5 s) means the end of the line or a blocked path. An active buzzer only needs a HIGH level, so it does not use Timer2, which the motor shield needs for PWM on M1 and M2.

### Bluetooth control

The HC-05/HC-06 module appears to the phone as a serial port at 9600 baud. Single-character commands start line following (X), stop it and print the trip (x), switch to manual driving (M) and print status (?). Manual driving accepts the characters most phone RC-car apps send (F, B, L, R and diagonals). A dead-man timer stops the car 600 ms after the last key, and forward motion is blocked when an obstacle is closer than 15 cm.

## Wiring and pin map

The motor shield occupies D3 to D8, D11 and D12, so every sensor uses the pins left free. All grounds are common, and every module takes 5 V and GND from the breadboard rails, fed from the shield's 5 V and GND.

| Arduino pin | Connected to | Notes |
| --- | --- | --- |
| A0 | Left IR sensor OUT | Digital input, 1 = black |
| A1 | Centre IR sensor OUT |  |
| A2 | Right IR sensor OUT |  |
| A3 | HC-SR04 TRIG |  |
| A4 | HC-SR04 ECHO |  |
| A5 | Active buzzer (+) and LED through 1 kΩ | Both share one output pin |
| D2 | Left encoder D0 | External interrupt INT0 |
| D10 | Right encoder D0 | SERVO\_2 header, pin-change interrupt |
| D9 | SG90 servo signal | SER1 header |
| D0 (RX) | Bluetooth TXD | Unplugged during every upload |
| D1 (TX) | Bluetooth RXD through a 1 kΩ / 2 kΩ divider |  |
| M1, M2 | Left front, left back motors |  |
| M3, M4 | Right back, right front motors |  |
| EXT\_PWR | Battery (+) through the switch, battery (−) | PWR jumper on |

**Bluetooth level shifting.** The HC-05 RX pin is a 3.3 V input, while the Arduino TX pin outputs 5 V. A divider brings it down:

```math
V_{RX} = 5\ \text{V} \times \frac{2\ \text{k}\Omega}{1\ \text{k}\Omega + 2\ \text{k}\Omega} \approx 3.3\ \text{V}
```

The module's TXD already outputs 3.3 V, which the Arduino reads as HIGH, so that direction needs no divider.

## Power analysis

The 11.1 V battery is safe for every part, but the Arduino's on-board 5 V regulator is the bottleneck, so the firmware keeps the servo still most of the time. Three 3.7 V cells in series give 12.6 V fully charged, 11.1 V nominal and about 9.6 V when empty. The L293D accepts up to 25 V for the motors and the Uno accepts 7 to 12 V on Vin, so the voltage itself is within limits.

With the PWR jumper on, the Arduino's linear regulator steps the battery down to 5 V for the board and all sensors. Approximate currents on the 5 V rail (typical datasheet values, not measured):

| Load on 5 V | Current (mA) |
| --- | --- |
| Arduino Uno | 50 |
| 3 IR sensors, 2 encoders, ultrasonic | 110 |
| Bluetooth module | 40 |
| Buzzer and LED (while sounding) | 30 |
| SG90 servo | about 10 still, 150 to 500 moving |

A linear regulator turns the voltage it drops into heat:

```math
P = (V_{in} - 5\ \text{V}) \times I \approx (11.1 - 5) \times 0.23\ \text{A} \approx 1.4\ \text{W}
```

That is already warm for the Uno's small regulator, and a moving servo pushes it to 3 W or more, enough for its thermal protection to cut out and reset the board. The firmware avoids this by keeping the servo pointed ahead and moving it only to look around an obstacle. The planned fix is an LM2596 buck converter set to 5 V to feed the sensors and servo directly, or powering the Arduino from a USB power bank with the PWR jumper removed.

The TT motors are rated 3 to 6 V. The L293D drops about 2 V, so a full 255 PWM would put about 9 V across them. The firmware keeps the straight-line speed at 140 of 255 and the pivot speed at 170 to stay close to their rating.

## Software design

The firmware is one non-blocking loop: it never calls delay(), so the sensors, encoders, buzzer and Bluetooth are all served every few milliseconds. Each pass of the loop:

1. Reads any Bluetooth or USB characters and acts on them.
2. Reads the three IR sensors.
3. Pings the ultrasonic sensor if 60 ms have passed and the servo faces ahead.
4. Updates the odometry every 50 ms and the speed every 250 ms.
5. Runs one step of the active mode's state machine.
6. Updates the buzzer pattern.

**Modes.** STOP, LINE and MANUAL. LINE mode is a state machine with nine states:

| State | What the robot does | Leaves when |
| --- | --- | --- |
| Follow | Steers by the IR pattern | Corner, line lost, or obstacle under 20 cm |
| Corner left / right | Pivots for at least 150 ms | Centre sensor back on the line |
| Search | Turns toward the last correction | Line found, or 1.5 s pass (end of track) |
| Obstacle | Stands still and beeps | Obstacle gone, or 2 s pass |
| Looking | Servo looks left, then right | Free side chosen |
| Bypass | Five encoder-measured legs | All legs done |
| Rejoin | Drives toward the line | Any IR sensor sees black |
| Align | Pivots back to the original direction | Centre sensor on the line |

**Encoders.** The left encoder uses external interrupt INT0 on D2. The right encoder on D10 uses a pin-change interrupt, because the Uno's only other external interrupt pin, D3, is taken by the shield. Both interrupt routines ignore pulses closer than 2 ms apart to filter contact noise.

**One motion function.** Every feature moves the car through a single drive(left, right) function. It also records each side's direction, which the odometry needs because a single-channel encoder cannot tell forward from backward.

**Libraries.** AFMotor (Adafruit Motor Shield v1) for the shield, and Servo, which uses Timer1. The motor PWM uses Timer0 and Timer2, so the two never clash.

## Testing and results

The firmware compiles for the Arduino Uno with no errors or warnings (13,510 bytes of flash, 511 bytes of RAM). The hardware tests below follow the order we run them, from a lifted car on the bench to the full track; record the result and any measured value in the last two columns.

| # | Test | Expected behaviour | Result | Measured / notes |
| --- | --- | --- | --- | --- |
| 1 | Power-on | Short beep, servo centres | Not tested |  |
| 2 | IR sensors (status command ?) | Each sensor reads 1 over black tape and 0 over white | Not tested |  |
| 3 | Encoders | Counts rise by about 20 per wheel turn on both sides | Not tested |  |
| 4 | Motors (M then F) | All four wheels turn forward, stop within 0.6 s | Not tested |  |
| 5 | Straight line and curves | Stays on the line for 3 laps | Not tested |  |
| 6 | 90° corners (square track) | Turns at every corner without leaving the line | Not tested |  |
| 7 | Obstacle on the line | Stops and beeps under 20 cm; resumes if removed | Not tested |  |
| 8 | Obstacle left for 2 s | Drives around it and rejoins the line | Not tested |  |
| 9 | Odometry check | Trip distance within about 5% of a tape-measured 1 m run | Not tested |  |

The end-of-line alarm and Bluetooth control are checked during tests 5 and 8.

## Challenges and solutions

| Problem | How we found the cause | Solution |
| --- | --- | --- |
| Code would not upload: "not in sync: resp=0x00" on every attempt | Same error with the Bluetooth module removed and with the shield off. A bare Blink sketch also failed. The L LED blinked on reset (bootloader alive) but the TX LED stayed on: the ATmega328P's TX pin (D1) was stuck low, so the PC received only zero bytes | The first Arduino's serial TX pin was damaged, most likely during the D0/D1 Bluetooth wiring. We replaced the board; the new one uploaded at once |
| Compile error: "variable or field 'pollReader' declared void" | The Arduino IDE adds function prototypes above the first function in the sketch, before a struct that was declared lower down | Moved the struct declaration above all functions |
| No working 5 V buck converter | The Uno's regulator would overheat with the servo moving | Servo held straight ahead during line following; it only scans before a bypass |
| Not enough free pins on the HW-130 shield | The shield takes 8 digital pins and its servo headers sit on D9 and D10 | Sensors moved to A0–A5 (usable as digital pins), right encoder on the SERVO\_2 header with a pin-change interrupt |
| Overshooting 90° corners | A one-loop decision lost the line at the corner | Committed corner pivot (see Working principle) |

**Lesson on D0 and D1.** These pins carry both the USB upload and the Bluetooth link. A module's TX must go to the Arduino's RX (D0), never TX to TX, its RX line needs the voltage divider, and the TX wire must be unplugged before every upload.

## Limitations and future work

- **Power:** a 5 V buck converter would remove the regulator limit and let the servo scan continuously.
- **Smoother following:** with three digital sensors the robot zig-zags. A 5-sensor analog array with PID control would follow faster and more smoothly.
- **Look-ahead:** the IR sensors only see the line under the car. A phone camera streaming to a laptop running OpenCV could see where the line ends about 50 cm ahead and stop before reaching it.
- **Odometry drift:** single-channel encoders cannot sense direction, and skid-steer turns slip. A gyroscope would correct the heading, and quadrature encoders the direction.
- **Bypass geometry:** the bypass legs are fixed lengths, so a wide obstacle can still be hit. A side-facing range reading during the pass would let the robot follow the obstacle's edge.
- **Dashboard:** a desktop app that plots speed and acceleration live from the Bluetooth telemetry.

## Conclusion

The robot meets the course requirement with three IR sensors and a committed-turn state machine for sharp corners, and adds obstacle bypass, encoder odometry, an alarm and Bluetooth control in a single firmware. The main engineering lessons came from integration rather than from any single feature: the shield's limited pins shaped the whole pin map, the regulator's heat limit shaped how the servo is used, and a damaged serial pin taught us to treat D0 and D1 with care and to isolate faults one component at a time.

## Appendix: commands and calibration

| Command | Action |
| --- | --- |
| X | Start line following (new trip) |
| x | Stop and print the trip summary |
| M | Manual mode (new trip) |
| ? | Print mode, IR bits, front distance, encoder counts and trip |
| T | Telemetry on or off (one line per second) |
| F B L R / G I H J / S | Drive forward, back, spin left, spin right / diagonals / stop |
| 0–9, q | Manual speed level |
| V / v | Horn on / off |

| Constant in LineCar.ino | Default | Adjust when |
| --- | --- | --- |
| BLACK | HIGH | The IR sensors read 0 over the tape |
| BASE\_SPEED / PIVOT | 140 / 170 | The car wobbles (lower) or cannot turn (higher) |
| OBST\_STOP\_CM | 20 cm | Stopping too late or too early |
| TURN90\_PULSES | 14 | The bypass turns are more or less than 90° |
| WHEEL\_DIAMETER\_CM / TRACK\_CM | 6.5 / 15.0 | Measured values of your car |
| AUTO\_START\_LINE | false | Set true to start following 3 s after power-on without a phone |
