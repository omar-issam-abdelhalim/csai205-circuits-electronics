# Project 1A — Diode Logic Gates

Four logic gates (OR, AND, NOR, NAND) built only from diodes, resistors, push buttons and LEDs on a 5 V supply. Each button is one input (pressed = 1) and each LED shows the output.

**Team:** Omar Issam, Rowan Ashraf · **Tools:** Proteus (simulation), Tinkercad (breadboard layout), multimeter

## How each gate works

| Gate | Core | Output LED | Idea |
| --- | --- | --- | --- |
| OR | Diodes point from the inputs to the output node, 1 kΩ pull-down | LED + 100 Ω from the node to GND | Any HIGH input pulls the node up through its diode |
| AND | Diodes point from the output node to the inputs, 220 Ω pull-up to 5 V | LED from the node to GND | Any LOW input pulls the node down through its diode |
| NOR | Same OR core, 220 Ω pull-down | LED from +5 V to the node | The node is still OR; the LED lights when the node is LOW |
| NAND | Same AND core, 1 kΩ pull-up | LED + resistor from +5 V to the node | The node is still AND; the LED lights when the node is LOW |

Every input has a 100 Ω pull-down so a released button reads a clean 0 instead of floating.

**The key insight:** NOR and NAND are not new circuits. The node is still OR or AND; only the LED moves to the +5 V side, so it lights when the node is LOW. Diodes and resistors have no gain, so they cannot invert a signal on their own. That is why these outputs cannot drive another gate, and why logic moved to transistors (DTL, then TTL and CMOS).

## Design change: R13 removed from the NAND gate

The reference schematic puts R13 = 1 kΩ from the NAND node to ground. With both inputs HIGH, R13 and the 1 kΩ pull-up form a divider that holds the node near 2.5–2.8 V, so the LED sees about 2.2–2.5 V and can glow faintly when it should be off. Without R13 the node rises to the full 5 V and the LED is fully off.

NAND node voltage (Y2), computed with the 1N4001 model used by Proteus:

| Inputs | Y2 with R13 | Y2 without R13 | LED |
| --- | --- | --- | --- |
| 00 | 1.45 V | ≈ 1.49 V | On |
| One button | 1.81 V | ≈ 1.89 V | On |
| 11 | 2.78 V (faint glow) | 5.00 V | Off |

The model was checked first against the original circuit: it gave 1.44 / 1.80 / 2.75 V against Proteus' 1.45 / 1.81 / 2.78 V.

## Simulation results (Proteus)

| Gate | Node voltage in the captured state | LED | Check |
| --- | --- | --- | --- |
| OR | 4.29 V | On | ✓ |
| AND | 2.24 V (clamped by the LED's forward voltage) | On | ✓ |
| NOR | 4.30 V | Off | ✓ |
| NAND | 5.00 V | Off | ✓ |

The Tinkercad build drew 44.8 mA from the supply with no buttons pressed, which matches the sum of the expected branch currents (about 45 mA), so no current was leaking through a wrong connection.

## Limits worth knowing

- **LOW is not 0 V.** A diode drop plus the resistor drop leaves the AND node around 1.3–2 V when it should be LOW.
- **No cascading.** Each diode stage loses about 0.7 V, so outputs cannot feed further gates.
- **LED colour matters on real hardware.** A modern green (InGaN) LED needs about 3 V, so in the NAND it can be dim when it should be on. Proteus models every LED with the same 2.2 V, so the simulation hides this.
- **Run it at 5 V, not 12 V.** At 12 V the OR LED would draw about 90 mA and burn out, and each 100 Ω pull-down would dissipate about 1.4 W.
