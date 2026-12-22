// Speed control for a bipolar stepper motor on an Adafruit A4988 breakout.
#pragma once

#include <Arduino.h>

// Rotation as seen when facing the motor's shaft.
enum RotationDirection : uint8_t {
  CW,   // clockwise
  CCW,  // counterclockwise
};

class A4988Stepper {
 public:
  static constexpr uint8_t NO_PIN = 255;

  // microsteps must match the breakout's MS1-MS3 pins (16 when unconnected).
  // enablePin is only needed if the breakout's EN pin is wired.
  A4988Stepper(uint8_t stepPin, uint8_t dirPin, uint16_t microsteps = 16,
               uint16_t fullStepsPerRev = 200, uint8_t enablePin = NO_PIN);

  // Configures the pins and enables the driver. Call once from setup().
  void begin();

  // Takes effect immediately, with no acceleration ramp. Zero, negative or NaN
  // stops the motor; use setDirection() to reverse.
  void setSpeedRPM(float rpm);
  float speedRPM() const { return _rpm; }

  // Stops stepping. The motor stays energised and holds its position.
  void stop() { setSpeedRPM(0); }

  void setDirection(RotationDirection direction);
  RotationDirection direction() const { return _direction; }

  // Set to true if the motor turns the wrong way because of its coil wiring.
  void setDirectionInverted(bool inverted);

  // Switch the motor current on or off. No effect without an enable pin.
  void enable();
  void disable();

  // Microsteps sent since begin(): CW counts up, CCW counts down.
  int32_t position() const;
  uint32_t stepsPerRev() const { return _stepsPerRev; }

  // Sends one step if one is due. Call it more often than the step rate, from
  // either loop() or a timer interrupt, but not both. The other methods can be
  // used while run() is being called from an interrupt.
  void run();

 private:
  void writeDirection();

  const uint8_t _stepPin;
  const uint8_t _dirPin;
  const uint8_t _enablePin;
  const uint32_t _stepsPerRev;

  bool _begun = false;
  bool _inverted = false;
  float _rpm = 0;

  // Shared with run(), which may be executing in an interrupt.
  volatile RotationDirection _direction = CW;
  volatile uint32_t _intervalUs = 0;  // 0 = stopped
  volatile uint32_t _lastDueUs = 0;    // when the last step was scheduled
  volatile uint32_t _lastPulseUs = 0;  // when the last step was sent
  volatile uint32_t _position = 0;  // unsigned so that wraparound is defined
};
