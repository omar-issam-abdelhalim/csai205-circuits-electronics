# Project 1B — Regulated Multi-Output DC Power Supply

A linear power supply that turns the 12 V AC output of a step-down transformer into three regulated DC rails: 12 V, 9 V and 5 V.

**Team:** Omar Issam, Rowan Ashraf

## Signal chain

```mermaid
flowchart LR
  T["Transformer<br/>6-0-6 V (12 V end to end)"] --> B["Bridge rectifier<br/>4 x 1N4007"]
  B --> C["Filter capacitor<br/>1000 µF"]
  C --> R12["7812 → 12 V"]
  C --> R9["7809 → 9 V"]
  C --> R5["7805 → 5 V"]
```

1. **Transformer** steps the mains down to 12 V AC across the full winding. Mains voltage never touches the breadboard.
2. **Bridge rectifier** flips the negative half-cycles, giving full-wave pulsing DC at 100 Hz.
3. **Filter capacitor** charges to the peak and fills in the gaps between peaks, leaving a small ripple.
4. **Regulators** hold each rail fixed, with small decoupling capacitors on their inputs and outputs.

## Design numbers

| Quantity | Calculation | Value |
| --- | --- | --- |
| Peak of 12 V AC | 12 × √2 | ≈ 17 V |
| After the bridge | 17 − 2 × 0.7 | ≈ 15.6 V |
| Ripple at 100 mA, 1000 µF | I / (f · C) = 0.1 / (100 × 0.001) | ≈ 1 V |
| Lowest point of the ripple | 15.6 − 1 | ≈ 14.6 V |
| Minimum input of the 7812 | 12 + ≈ 2 V dropout | ≈ 14 V |

**The margin for the 12 V rail is narrow** (≈ 14.6 V against ≈ 14 V needed). If the mains sags by 10 %, the 7812 drops out of regulation, so its input is worth checking on an oscilloscope under load. The transformer's 300 mA rating is an AC figure; with a capacitor-input filter only about 60 % of it is available as DC.

The 78xx datasheets recommend about 0.33 µF on the input and 0.1 µF on the output of each regulator.

## Debugging log

| Symptom | Cause | Fix |
| --- | --- | --- |
| No output at all, LED stays off | One diode in the bridge was inserted backwards | Re-seated it: the striped (cathode) ends of two diodes meet at the + output, the plain ends of the other two meet at the − output |

How the fault was found: measure stage by stage with the multimeter (AC at the bridge input, DC across the first capacitor, then IN / GND / OUT on each regulator). The stage where the voltage disappears points to the fault.

## Lessons

- A linear regulator turns the dropped voltage into heat: P = (V<sub>in</sub> − V<sub>out</sub>) × I. Feeding a 5 V, 1 A load from ≈ 15.6 V would waste about 10 W in a 7805, which is why Project 3 moved to a switching (buck) supply for its servos.
- Check regulator pinouts before powering up: the 7805 is IN / GND / OUT, while the LM317 is ADJ / OUT / IN.
