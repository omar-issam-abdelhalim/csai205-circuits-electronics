# Project 2 — Traffic Light Controller

An Arduino Uno runs the traffic lights of a two-way intersection (directions A and B) with six LEDs. The sequence always passes through an all-red phase, so the two directions are never green at the same time.

**Team:** Omar Issam, Rowan Ashraf · **Tools:** Proteus (simulation first), Arduino IDE

## Wiring

| Arduino pin | LED |
| --- | --- |
| D2 | Direction A — red |
| D3 | Direction A — yellow |
| D4 | Direction A — green |
| D5 | Direction B — red |
| D6 | Direction B — yellow |
| D7 | Direction B — green |

Each LED goes to GND through its own current-limiting resistor.

## Light sequence

The cycle lasts 16 s and repeats forever:

| Phase | Direction A | Direction B | Duration |
| --- | --- | --- | --- |
| 1 | Green | Red | 5 s |
| 2 | Yellow | Red | 2 s |
| 3 | Red | Red | 1 s (clearance) |
| 4 | Red | Green | 5 s |
| 5 | Red | Yellow | 2 s |
| 6 | Red | Red | 1 s (clearance) |

```mermaid
stateDiagram-v2
  direction LR
  AGreen: A green / B red (5 s)
  AYellow: A yellow / B red (2 s)
  Clear1: all red (1 s)
  BGreen: A red / B green (5 s)
  BYellow: A red / B yellow (2 s)
  Clear2: all red (1 s)
  AGreen --> AYellow
  AYellow --> Clear1
  Clear1 --> BGreen
  BGreen --> BYellow
  BYellow --> Clear2
  Clear2 --> AGreen
```

## Code

[`firmware/traffic_light/traffic_light.ino`](firmware/traffic_light/traffic_light.ino) uses a single helper, `setLights()`, that writes all six LEDs and holds them for the phase duration, so each phase of the table above is exactly one line of `loop()`.

## Ideas for a next version

- Replace `delay()` with `millis()` so the board can react to inputs during a phase.
- Add a pedestrian button on an interrupt with debouncing.
- Check a safety invariant in code: if both greens are ever on, drop to flashing yellow.
