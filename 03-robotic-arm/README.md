# Project 3 — Potentiometer-Controlled Robotic Arm

A 4-DOF acrylic robot arm driven by SG90 servos. Each potentiometer sets the angle of one joint, and a push button records poses and plays them back as a smooth motion.

**Team:** Omar Issam, Rowan Ashraf

<p align="center"><img src="media/arm-hero.jpg" width="80%" alt="Robotic arm with its potentiometer control board and sensors"></p>
<p align="center">
  <img src="media/arm-top-view.jpg" width="38%" alt="Top view of the arm and wiring">
  <img src="media/arm-setup.jpg" width="50%" alt="Arm, potentiometer control board and sensors">
</p>

## Hardware

| Part | Qty | Role |
| --- | --- | --- |
| Arduino Uno | 1 | Controller |
| Acrylic 4-DOF arm kit with SG90 micro servos | 1 | Arm structure and joints |
| Rotary potentiometers | 3–4 | One knob per joint |
| Push button | 1 | Record / play / clear |
| Breadboard power module (HW-131) | 1 | Separate 5 V for the servos |
| HC-SR04 ultrasonic + IR obstacle sensor | 1 each | Bonus prototype: safety stop and object detection |

## Wiring

| Arduino pin | Connected to |
| --- | --- |
| D2 | Lower-joint servo signal |
| D3 | Middle-joint servo signal |
| D4 | Hand servo signal |
| A0 / A1 / A2 | Potentiometer wipers (lower / middle / hand) |
| D7 | Push button to GND (internal pull-up) |
| GND | Common ground with the servo supply |

## How it works

- **Direct control.** The Arduino reads each potentiometer (0–1023) and maps it to 0–180°. Each reading is the average of 8 samples, after one discarded sample, and the servo only moves when the knob changed by more than 2°. Together these remove the jitter caused by ADC noise.
- **Record & Play.** A short press (< 1 s) saves the current pose (up to 20 poses). A press of 1–3 s plays them back. Holding for more than 3 s clears the memory.
- **Smooth playback.** `glideTo()` moves all three servos together in 30 small steps of 20 ms, so the arm glides between poses instead of jumping, and the current peaks stay low.

Firmware: [`firmware/robotic_arm/robotic_arm.ino`](firmware/robotic_arm/robotic_arm.ino)

## Problems we hit and how we fixed them

| Problem | Cause | Fix |
| --- | --- | --- |
| Servos did not move although the signals were correct | The breadboard's power rails are split in the middle, so the servos' red and brown wires were not on 5 V and GND | Bridged the rail halves and moved the servo power wires onto the powered rail |
| Risk of resets when several servos move at once | USB gives about 500 mA, while one SG90 draws 100–250 mA moving and up to about 650 mA stalled | Separate 5 V servo supply with a common ground; playback moves the joints gradually |
| A servo ignored its pin | The servo-pin array had fewer entries than the number of servos | Matched the array to the real wiring, pin by pin |
| Ultrasonic sensor froze the arm | It was detecting the arm itself | Reduced the stop distance from 15 cm to 5 cm, and required several close readings in a row before stopping |
| A gripper link broke | Acrylic part cracked | Measured it, drew a DXF and had a replacement laser-cut |

## Lessons

- Servos need their own supply. The signal tells the servo where to go; the power wires decide whether it can get there.
- A shared ground is required: the PWM signal is a voltage measured against GND, so without a common reference the servos behave randomly.
- Test on real wiring, pin by pin, before trusting a pin map on paper.
