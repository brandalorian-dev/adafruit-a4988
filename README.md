# A4988Stepper

Arduino library for driving a bipolar stepper motor through an
[Adafruit A4988 breakout](https://learn.adafruit.com/adafruit-a4988-stepper-motor-driver-breakout-board).
You set a speed in RPM and a direction (`CW` or `CCW`).

It was written for the Arduino Nano 33 BLE Rev2 and a 1.8° (200 steps/rev),
4-wire NEMA 17 pancake motor. The included example runs three motors at once.

## Wiring

> **Connect VDD to the Nano's 3.3V pin, never to 5V.** The Nano's pins are not
> 5V tolerant, and the breakout connects STEP and DIR to VDD through resistors.

Each motor needs its own breakout. Pins used by the example:

| Breakout pin | Motor_left (Motor1) | Motor_right (Motor2) | Motor_paper (Motor3) |
|---|---|---|---|
| STEP | D2 | D4 | D6 |
| DIR | D3 | D5 | D7 |
| VDD | 3.3V | 3.3V | 3.3V |
| GND | GND | GND | GND |

On each breakout's terminal block:

| Terminal | Connect to |
|---|---|
| + and − | Motor power supply, 8–35 V DC. Its ground must also connect to the Nano's GND. |
| 1A, 1B | The two wires of one motor coil |
| 2A, 2B | The two wires of the other motor coil |

To find the coil pairs, use a multimeter: two wires of the same coil show a few
ohms between them, and wires of different coils show no connection.

Leave MS1, MS2, MS3, EN, RST and SLP unconnected. The breakout then uses 1/16
microstepping and is always enabled, so the motors are energised whenever power
is on.

**Never connect or disconnect a motor while its driver is powered.** This can
destroy the driver.

### Set the current limit first

Do this on every breakout before running a motor. Find the rated current per
phase on the motor's datasheet. With power on and the motor stopped, measure the
voltage between the potentiometer's wiper and GND, and adjust it to:

```
Vref = 0.4 × rated current        for example 0.4 V for a 1 A motor
```

Pancake motors are often rated below 1 A, while the breakout can supply up to
about 2 A, so a wrong setting can overheat the motor.

## Install

1. In the Arduino IDE, open **Tools > Board > Boards Manager** and install
   **Arduino Mbed OS Nano Boards**.
2. Download this repository as a ZIP (**Code > Download ZIP** on GitHub), then
   choose **Sketch > Include Library > Add .ZIP Library**.
3. Select the board **Arduino Nano 33 BLE**. The Rev2 uses the same entry.

## Three-motor example

Open **File > Examples > A4988Stepper > ThreeMotorUseCases**, upload it, and open
the Serial Monitor at 115200 baud. Send `1`, `2` or `3` to start a use case, or
`s` to stop.

| Use case | Motor_right (CW) | Motor_left (CCW) | Motor_paper (CW) | Ends |
|---|---|---|---|---|
| 1 | 10 RPM | ratio 0.5 = 5 RPM | 1 RPM | when you send `s` |
| 2 | 10 RPM, losing 0.5 RPM per minute | ratio 0.5 = 5 RPM | 1 RPM | after 20 minutes |
| 3 | 15 RPM, losing 0.5 RPM per minute | ratio 0.25 = 3.75 RPM | 2 RPM | after 30 minutes |

- `Motor_left_speed_ratio` applies to the *starting* `Motor_right_speed`.
  Motor_left keeps that speed while Motor_right slows down.
- When Motor_right reaches 0 RPM, all three motors stop. Stopped motors stay
  energised and hold their position, so they stay warm.
- Directions are as seen facing the motor's shaft.

Speeds, ratios and directions are in the table at the top of `UseCases.h`.

**First-run check:** put a piece of tape on each shaft, start use case 1, and
send `s` after one minute. Motor_right should have turned 10 times clockwise,
Motor_left 5 times counterclockwise, and Motor_paper once clockwise.

## Using the library

```cpp
#include <A4988Stepper.h>

A4988Stepper motor(2, 3);  // STEP pin, DIR pin

void setup() {
  motor.begin();
  motor.setDirection(CW);
  motor.setSpeedRPM(10);
}

void loop() {
  motor.run();  // sends a step when one is due
}
```

Anything slow in `loop()` delays steps. The example avoids this by calling
`run()` from an `mbed::Ticker` timer interrupt. It changes the speeds from a
second one, because on the Nano 33 BLE `Serial.print()` can block `loop()` for as
long as the computer is asleep with the Serial Monitor open.

| Method | Purpose |
|---|---|
| `A4988Stepper(step, dir, microsteps = 16, stepsPerRev = 200, enablePin = NO_PIN)` | `microsteps` must match the MS1–MS3 wiring |
| `begin()` | Set up the pins; call once in `setup()` |
| `setSpeedRPM(rpm)`, `speedRPM()` | Set or read the speed; 0 stops the motor |
| `stop()` | Stop and hold position |
| `setDirection(CW or CCW)`, `direction()` | Set or read the direction |
| `setDirectionInverted(true)` | Correct a motor that turns the wrong way |
| `enable()`, `disable()` | Switch motor current on or off; needs `enablePin` wired to EN |
| `position()`, `stepsPerRev()` | Microsteps moved since `begin()`, and microsteps per turn |
| `run()` | Send a step if one is due |

Speed changes are immediate, with no acceleration ramp. That is fine at the
speeds used here, but a motor asked to jump to a high speed may stall.

## Troubleshooting

| Problem | Try |
|---|---|
| Motor turns the wrong way | Call `setDirectionInverted(true)` for it in `setup()`, or swap the wires on 1A and 1B with the power off |
| Motor vibrates but does not turn | Check the coil pairs; one wire from each coil is probably swapped |
| Motor turns at the wrong speed by a factor of 2, 4, 8 or 16 | MS1–MS3 do not match the `microsteps` setting |
| Uneven movement or missed steps at very low speed | The A4988 can do this when microstepping slowly. With the power off, close the lower ROSC jumper on the back of the breakout |
| Motor or driver gets very hot | Check the current limit; add a heatsink to the driver |

## Tests

`make -C tests` runs the library and the example sketch on a PC against a
simulated clock, including the full 20 and 30 minute runs. It needs `g++` and
`make`, but no Arduino hardware.

## License

[MIT](LICENSE)
