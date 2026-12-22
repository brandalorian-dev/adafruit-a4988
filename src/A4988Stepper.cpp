#include "A4988Stepper.h"

namespace {
// The A4988 needs STEP high and low for at least 1 us each, and DIR stable for
// 200 ns before a step. 2 us allows for the 1 us resolution of the delay.
constexpr unsigned int PULSE_US = 2;
constexpr unsigned int DIR_SETUP_US = 2;

constexpr float MIN_INTERVAL_US = 2 * PULSE_US;
constexpr float MAX_INTERVAL_US = 2.0e9f;  // fits uint32_t; about 33 min per step
constexpr float US_PER_MINUTE = 60.0e6f;
}  // namespace

A4988Stepper::A4988Stepper(uint8_t stepPin, uint8_t dirPin, uint16_t microsteps,
                           uint16_t fullStepsPerRev, uint8_t enablePin)
    : _stepPin(stepPin),
      _dirPin(dirPin),
      _enablePin(enablePin),
      _stepsPerRev(static_cast<uint32_t>(microsteps) * fullStepsPerRev) {}

void A4988Stepper::begin() {
  pinMode(_stepPin, OUTPUT);
  digitalWrite(_stepPin, LOW);
  pinMode(_dirPin, OUTPUT);
  if (_enablePin != NO_PIN) {
    pinMode(_enablePin, OUTPUT);
  }
  _begun = true;
  writeDirection();
  enable();
}

void A4988Stepper::setSpeedRPM(float rpm) {
  if (!(rpm > 0) || _stepsPerRev == 0) {  // !(rpm > 0) also catches NaN
    _rpm = 0;
    _intervalUs = 0;
    return;
  }

  float interval = US_PER_MINUTE / (rpm * _stepsPerRev);
  if (interval < MIN_INTERVAL_US) interval = MIN_INTERVAL_US;
  if (interval > MAX_INTERVAL_US) interval = MAX_INTERVAL_US;

  if (_intervalUs == 0) {
    _lastStepUs = micros();  // starting from rest: first step after one interval
  }
  _rpm = rpm;
  _intervalUs = static_cast<uint32_t>(interval + 0.5f);
}

void A4988Stepper::setDirection(RotationDirection direction) {
  // Keep run() from stepping between the pin change and the setup time.
  noInterrupts();
  _direction = direction;
  writeDirection();
  interrupts();
}

void A4988Stepper::setDirectionInverted(bool inverted) {
  noInterrupts();
  _inverted = inverted;
  writeDirection();
  interrupts();
}

void A4988Stepper::writeDirection() {
  if (!_begun) return;
  // DIR high turns the motor clockwise with Adafruit's reference wiring.
  digitalWrite(_dirPin, ((_direction == CW) != _inverted) ? HIGH : LOW);
  delayMicroseconds(DIR_SETUP_US);
}

void A4988Stepper::enable() {
  if (_enablePin != NO_PIN) digitalWrite(_enablePin, LOW);  // EN is active low
}

void A4988Stepper::disable() {
  if (_enablePin != NO_PIN) digitalWrite(_enablePin, HIGH);
}

void A4988Stepper::run() {
  const uint32_t interval = _intervalUs;
  if (interval == 0) return;

  const uint32_t now = micros();
  const uint32_t elapsed = now - _lastStepUs;  // correct across micros() rollover
  if (elapsed < interval) return;

  // Schedule from the time this step was due, so lateness does not accumulate.
  // If a whole step was missed, start again from now instead of catching up.
  const bool missedStep = elapsed - interval >= interval;
  _lastStepUs = missedStep ? now : _lastStepUs + interval;

  digitalWrite(_stepPin, HIGH);  // the motor moves on this edge
  delayMicroseconds(PULSE_US);
  digitalWrite(_stepPin, LOW);
  _position = _position + (_direction == CW ? 1u : -1u);
}
