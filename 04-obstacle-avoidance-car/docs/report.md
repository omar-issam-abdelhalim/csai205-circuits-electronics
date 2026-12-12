# ObstacleCar: Project Report

> Report as submitted on 23 Nov 2026. The firmware in this repository was updated afterwards: it now runs with one front sensor and a stop, look right, look left, choose strategy (see the project README).

Nov 23, 2026 · Omar Issam, Adham, Mahmoud Shaban

## Summary

ObstacleCar is a 4-wheel Arduino car that avoids obstacles on its own (AUTO mode) or is driven from a laptop (MANUAL mode), with a Python desktop app for control, live sensor view and tuning.

As of today, the car is controlled from the desktop app over a USB cable: firmware, protocol and app work end to end. Three items are still open: one of the four motors does not turn, the Bluetooth link is paired but not yet tested with the app, and the ultrasonic sensors are being mounted on the analog header.

## Objectives

1. Drive a 4WD car from a laptop, wirelessly, with keyboard control.
2. Detect obstacles in front of the car with two ultrasonic sensors.
3. Let the car drive itself and avoid obstacles without crashing.
4. Show live sensor data, wheel speeds and a rough map of the room in a desktop app.
5. Keep the car safe: stop when the link drops, block forward motion near obstacles, and stop instantly on command.

## Hardware and wiring

Everything sits on an Arduino Uno with the HW-130 shield on top; the shield already uses D3–D8, D11 and D12 for the motors, so the other modules use the servo headers and the analog header.

| Part | Qty | Role |
| --- | --- | --- |
| Arduino Uno | 1 | Main controller |
| HW-130 motor shield (L293D, Adafruit Motor Shield v1 clone) | 1 | Drives the 4 DC motors |
| DC gear motors (TT) | 4 | M1, M2 = left side; M3, M4 = right side |
| HC-05 Bluetooth module | 1 | Wireless serial link to the laptop |
| HC-SR04 ultrasonic sensor | 2 | Front-left and front-right, angled about 20° outward |
| 2 × 18650 Li-ion battery (7.4 V) | 1 pack | Powers motors and Arduino through EXT\_PWR |
| Resistors 1 kΩ + 2 kΩ | 1 each | Divider: 5 V Arduino TX to 3.3 V HC-05 RXD |

**Pin map**

| Arduino pin | Connected to | Note |
| --- | --- | --- |
| D10 (SER1 signal) | HC-05 TXD | Arduino receives |
| D9 (SERVO\_2 signal) | HC-05 RXD | Through the 1 kΩ / 2 kΩ divider |
| Servo header + / − | HC-05 VCC / GND | STATE and EN left unconnected |
| A2 / A3 | Left HC-SR04 Trig / Echo |  |
| A4 / A5 | Right HC-SR04 Trig / Echo |  |
| +5V / GND rows | Both HC-SR04 VCC / GND |  |

The PWR jumper stays on so the battery also powers the Arduino. The L293D drops about 2 V, so 7.4 V in gives about 5.5 V at the motors; a 9 V PP3 battery cannot supply the current.

## System architecture

```mermaid
flowchart LR
  APP[Desktop app<br/>Python + Tkinter] -- "D / P / MODE / SET / STOP<br/>XOR checksum" --> LINK{USB serial<br/>or HC-05 Bluetooth}
  LINK -- "one telemetry line per command" --> APP
  SIM[Built-in simulator] -. same protocol .- APP
  LINK <--> FW[Arduino Uno<br/>ObstacleCar firmware]
  US[HC-SR04 sensors] --> FW
  FW --> SH[HW-130 L293D shield] --> M[4 x DC motors]
```

Every command gets exactly one reply, so the two sides of the half-duplex Bluetooth link never talk at once. Each line carries an XOR checksum, so a corrupted byte is rejected instead of moving a motor. The simulator speaks the same protocol, so the app treats it like the real car.

## Firmware and control logic

The firmware (`ObstacleCar.ino`, Adafruit Motor Shield V1 library) runs a non-blocking loop: it pings one sensor every 30 ms, runs the control step every 20 ms (50 Hz), and answers each command from the laptop with one telemetry line.

**Sensors.** The two HC-SR04s ping in turn, so one never hears the other's echo. Each reading uses `pulseInLong()`, which stays accurate while serial interrupts run. A median of the last 3 readings removes single spikes; no echo counts as 300 cm (clear).

**Motors.** Each wheel command (−255 to 255) passes through three stages:

1. Slew limiting: speed rises by at most 25 per tick and falls 3× faster. Soft starts stop the current spike that resets the Arduino.
2. Deadband compensation: any non-zero command maps to PWM 90–255, since TT motors only hum below about 90.
3. Per-motor side and inversion tables, so wiring mistakes are fixed in code.

**MANUAL mode.** The laptop sends wheel speeds 10 times a second.

- Dead-man timer: no drive command for 500 ms stops the car.
- Collision guard: when an obstacle is closer than 18 cm, the forward part of the command is removed and turning is still allowed.

**AUTO mode** follows four rules:

- Cruise at speed 170. Below 55 cm, slow down and steer toward the more open side.
- Below 22 cm, turn in place toward the more open side until both sensors read clear.
- Reverse for 250 ms only when the obstacle is closer than about 14 cm. There is no rear sensor, so reversing is blind.
- Three avoids within 4 s mean a corner: do a longer escape turn.

**STOP** works from any mode: it zeroes the motors at once, bypassing the slew limit, and returns to MANUAL.

## Desktop control app

The app (`app.py`, Python + Tkinter + pyserial) drives the car over any serial port: the USB cable for bench tests, or the HC-05's Bluetooth COM port for wireless control.

| Panel | What it does |
| --- | --- |
| Connection bar | Pick a port and baud rate (9600); connect runs in the background so the window never freezes |
| Drive | Manual / Auto / STOP buttons and a speed slider; W/A/S/D or arrows drive, Space stops, 1 and 2 switch mode |
| Tuning | Sends cruise speed, stop distance, slow-down distance, guard distance and turn speed to the car live, with no re-upload |
| Telemetry | Mode, state, both distances, wheel outputs, telemetry rate and error counts |
| Sensor radar | Top view of the two sensor cones, coloured green, amber or red by distance |
| Map | Estimated path and obstacle hits from dead reckoning, with zoom |
| Log | Connection events and diagnostics, e.g. a missing pyserial or no ports found |

Pressing any drive key in AUTO switches back to MANUAL, so the driver can always take over. A built-in simulator (SIM port) runs a Python copy of the firmware in a virtual room, so the app can be used and tested without hardware.

## Testing and results

All automated tests pass, the simulated car drove 60 minutes in AUTO with zero collisions, and the real car is driven from the app over USB.

| Test | Result |
| --- | --- |
| 12 automated tests (pytest): checksum, telemetry parsing, PWM shaping, dead-man stop, collision guard, STOP, mapping | 12 / 12 pass |
| AUTO mode in the simulator, 5 runs × 3 min in a furnished 4 × 3 m room | 0 collisions (after one fix, see next section) |
| Stress run, 20 runs × 3 min | 0 collisions; 68% of time cruising, 25% turning, 7% escaping corners |
| Firmware compile in Arduino IDE | Uses 17,132 bytes (53%) of flash and 1,170 bytes (57%) of RAM |
| USB control of the real car | Works: app connects on COM15, telemetry arrives, the car responds to W/A/S/D |
| Motor check on the real car | 3 of 4 motors turn |
| Bluetooth | HC-05 pairs with Windows (PIN 1234); app link not yet tested |

The simulator models sensors as narrow cones with noise and missed echoes, but not soft surfaces or wheel slip on a real floor. AUTO mode still needs testing on the real car.

## Problems faced and how they were solved

| Problem | Cause | Fix |
| --- | --- | --- |
| Car reversed blindly into walls in AUTO (found by the simulator: 7 collisions in 15 simulated minutes) | It always backed up before turning, and there is no rear sensor | Back up only when too close to spin, and for 250 ms instead of 350 ms: 0 collisions |
| Commands and replies collided on Bluetooth | SoftwareSerial cannot receive while it transmits (half-duplex) | The laptop talks and the car only answers, plus a checksum on every line |
| `AFMotor.h: No such file or directory` | The R4 and V2 motor libraries were installed instead of V1 | Removed both, installed "Adafruit Motor Shield library" (V1) |
| `'LineReader' was not declared in this scope` | The Arduino IDE adds function prototypes at the top of the file, before the struct was defined | Moved the struct above the first function |
| `pip install pyserial` failed | The university network blocks pypi.org | Installed from a downloaded .whl file |
| App showed only the SIM port | pyserial was not installed for the Python that ran the app | Installed it into that Python; the app now writes the reason in its log |
| Upload failed: cannot open COM15 | The Arduino was unplugged and reconnected | Re-selected the port under Tools → Port |
| No place on the shield for the HC-05 | The analog header holes were needed for the sensors | Moved Bluetooth to the two servo headers (D9 / D10), which have their own 5 V and GND pins |

## Current status and next steps

Wired control works; wireless control and AUTO mode on the real car are the next two milestones.

- [ ] Find the dead motor: swap it onto a working terminal to tell a bad motor from a bad L293D channel
- [ ] Finish the HC-05 wiring with the 1 kΩ / 2 kΩ divider and connect the app on the Outgoing Bluetooth COM port
- [ ] Mount both HC-SR04s about 20° outward and check each one in the radar view
- [ ] Run AUTO on the floor at low speed and tune stop and slow-down distances live from the app
- [ ] Copy the tuned values into the firmware defaults

Later upgrades, in order of value: an MPU-6050 gyro for heading (removes most map drift), wheel encoders for distance, and a servo-mounted sensor that scans ±90° for a real map.

## Conclusion

The project delivered a working control system: firmware, a checked wire protocol and a desktop app that drive the real car over USB today. Testing in a simulator first found a real design flaw, blind reversing, before it could damage the car. The remaining work is hardware: one motor, the Bluetooth wiring and the sensor mounting. After that, AUTO mode can be tuned on the real floor.
