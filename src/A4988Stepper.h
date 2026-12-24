// Speed control for a bipolar stepper motor on an Adafruit A4988 breakout.
//
// How it works, in short:
//   - A stepper motor turns in small, equal steps. This library is written for
//     motors with 200 steps per turn (1.8 degrees each).
//   - The A4988 can split each step into smaller "microsteps" for smoother
//     movement. With 16 microsteps, one turn is 200 x 16 = 3200 microsteps.
//   - Each time the STEP pin goes from LOW to HIGH, the motor moves by one
//     microstep. The DIR pin sets which way it moves.
//   - So speed is just timing: the shorter the wait between STEP pulses, the
//     faster the motor turns. This library works out that wait from the RPM.
//
// This file (the "header") lists what the library can do. The code that does it
// is in A4988Stepper.cpp.

#pragma once  // include this file only once, even if several files ask for it

#include <Arduino.h>

// Rotation as seen when facing the motor's shaft. An enum is a list of named
// values, so a sketch can say CW or CCW instead of a number.
enum RotationDirection : uint8_t {
  CW,   // clockwise
  CCW,  // counterclockwise
};

// A class bundles data and functions together. Create one A4988Stepper object for
// each motor; each object remembers its own pins, speed and position.
class A4988Stepper {
 public:  // the part a sketch can use
  // Means "this pin is not connected".
  static constexpr uint8_t NO_PIN = 255;

  // The constructor: runs when you create a motor, for example
  //   A4988Stepper motor(2, 3);   // STEP on pin 2, DIR on pin 3
  // Values with "=" are optional, and the value shown is used if you leave it out.
  //
  // microsteps must match the breakout's MS1-MS3 pins (16 when unconnected).
  // enablePin is only needed if the breakout's EN pin is wired.
  A4988Stepper(uint8_t stepPin, uint8_t dirPin, uint16_t microsteps = 16,
               uint16_t fullStepsPerRev = 200, uint8_t enablePin = NO_PIN);

  // Configures the pins and enables the driver. Call once from setup().
  void begin();

  // Takes effect immediately, with no acceleration ramp. Zero, negative or NaN
  // stops the motor; use setDirection() to reverse.
  // RPM means revolutions (full turns) per minute.
  void setSpeedRPM(float rpm);

  // Returns the speed you set. "const" means calling it changes nothing.
  float speedRPM() const { return _rpm; }

  // Stops stepping. The motor stays energised and holds its position.
  void stop() { setSpeedRPM(0); }

  // Choose CW or CCW. This can be changed while the motor is running.
  void setDirection(RotationDirection direction);
  RotationDirection direction() const { return _direction; }

  // Set to true if the motor turns the wrong way because of its coil wiring.
  void setDirectionInverted(bool inverted);

  // Switch the motor current on or off. No effect without an enable pin.
  void enable();
  void disable();

  // Microsteps sent since begin(): CW counts up, CCW counts down.
  // To get turns, convert to float first, or CCW counts come out wrong:
  //   float turns = (float)motor.position() / motor.stepsPerRev();
  int32_t position() const;

  // Microsteps in one full turn, for example 200 x 16 = 3200.
  uint32_t stepsPerRev() const { return _stepsPerRev; }

  // Sends one step if one is due, and otherwise returns straight away. The motor
  // only turns while this is being called over and over. Call it more often than
  // the step rate, from either loop() or a timer interrupt, but not both. The
  // other methods can be used while run() is being called from an interrupt.
  void run();

 private:  // internal details that a sketch cannot use directly
  void writeDirection();  // sets the DIR pin to match _direction

  // Names starting with _ are the object's own variables.
  // uint8_t, uint16_t and uint32_t are whole numbers from 0 up, stored in 8, 16
  // or 32 bits. More bits allow bigger numbers.
  const uint8_t _stepPin;
  const uint8_t _dirPin;
  const uint8_t _enablePin;
  const uint32_t _stepsPerRev;

  bool _begun = false;     // has begin() been called?
  bool _inverted = false;  // swap the meaning of CW and CCW?
  float _rpm = 0;          // the speed that was asked for

  // Shared with run(), which may be executing in an interrupt: code that the chip
  // runs at once, pausing whatever it was doing. "volatile" tells the compiler
  // that these can change at any moment, so it must always read the latest value.
  volatile RotationDirection _direction = CW;
  volatile uint32_t _intervalUs = 0;   // microseconds between steps, 0 = stopped
  volatile uint32_t _lastDueUs = 0;    // when the last step was scheduled
  volatile uint32_t _lastPulseUs = 0;  // when the last step was sent
  volatile uint32_t _position = 0;     // unsigned so that wraparound is defined
};
