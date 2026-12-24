// The code behind the functions listed in A4988Stepper.h.
//
// Times are in microseconds (us). 1 second = 1,000,000 us.

#include "A4988Stepper.h"

// Everything inside this unnamed namespace is private to this file.
namespace {

// The A4988 needs STEP high and low for at least 1 us each, and DIR stable for
// 200 ns before a step. 2 us allows for the 1 us resolution of the delay.
constexpr unsigned int PULSE_US = 2;
constexpr unsigned int DIR_SETUP_US = 2;

// Shortest and longest time allowed between steps. "constexpr" marks a value that
// is fixed when the code is compiled.
constexpr float MIN_INTERVAL_US = 2 * PULSE_US;
constexpr float MAX_INTERVAL_US = 2.0e9f;  // fits uint32_t; about 33 min per step
constexpr float US_PER_MINUTE = 60.0e6f;

// Blocks interrupts while in scope, then restores their previous state. Needed
// around data shared with run(): 8-bit boards access it one byte at a time, so an
// interrupt could arrive when a number is only half read or half written.
//
// To use it, write "InterruptLock lock;". Interrupts are blocked from that line
// until the closing brace } of the surrounding block, where the lock is destroyed
// and the second function below (the one starting with ~) runs automatically.
class InterruptLock {
 public:
// Each chip family saves the interrupt state differently. The #if lines make the
// compiler keep only the version that fits the board you selected.
#if defined(__AVR__)  // 8-bit boards such as the Uno
  InterruptLock() : _saved(SREG) { noInterrupts(); }
  ~InterruptLock() { SREG = _saved; }

 private:
  const uint8_t _saved;
#elif defined(__ARM_ARCH_PROFILE) && __ARM_ARCH_PROFILE == 'M'
  // ARM boards such as the Nano 33 BLE. The first line reads the chip's setting.
  InterruptLock() {
    __asm__ volatile("mrs %0, primask" : "=r"(_saved));
    noInterrupts();
  }
  ~InterruptLock() {
    if (_saved == 0) interrupts();
  }

 private:
  uint32_t _saved;
#else
  // No portable way to read the state: assumes interrupts were on.
  InterruptLock() { noInterrupts(); }
  ~InterruptLock() { interrupts(); }
#endif
};
}  // namespace

// "A4988Stepper::" in front of a name means it belongs to that class. The list
// after the colon copies the given values into the object's own variables.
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
  _begun = true;  // from here on, writeDirection() may use the DIR pin
  writeDirection();
  enable();
}

void A4988Stepper::setSpeedRPM(float rpm) {
  if (!(rpm > 0) || _stepsPerRev == 0) {  // !(rpm > 0) also catches NaN
    InterruptLock lock;
    _rpm = 0;
    _intervalUs = 0;
    return;
  }

  // Time between steps = microseconds in a minute / steps needed per minute.
  // Example: 10 RPM x 3200 steps per turn = 32,000 steps per minute, and
  // 60,000,000 / 32,000 = one step every 1875 us.
  float interval = US_PER_MINUTE / (rpm * _stepsPerRev);
  if (interval < MIN_INTERVAL_US) interval = MIN_INTERVAL_US;
  if (interval > MAX_INTERVAL_US) interval = MAX_INTERVAL_US;

  InterruptLock lock;
  if (_intervalUs == 0) {
    // Starting from rest: first step after one interval.
    _lastDueUs = _lastPulseUs = micros();
  }
  _rpm = rpm;
  // Convert to a whole number. That drops the decimals, so adding 0.5 first
  // rounds to the nearest value.
  _intervalUs = static_cast<uint32_t>(interval + 0.5f);
}

void A4988Stepper::setDirection(RotationDirection direction) {
  // Keep run() from stepping between the pin change and the setup time.
  InterruptLock lock;
  _direction = direction;
  writeDirection();
}

void A4988Stepper::setDirectionInverted(bool inverted) {
  InterruptLock lock;
  _inverted = inverted;
  writeDirection();
}

int32_t A4988Stepper::position() const {
  InterruptLock lock;
  return static_cast<int32_t>(_position);
}

void A4988Stepper::writeDirection() {
  if (!_begun) return;
  // DIR high turns the motor clockwise with Adafruit's reference wiring.
  // "condition ? A : B" gives A if the condition is true, otherwise B. Here, the
  // "!= _inverted" part flips the answer when the direction is inverted.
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
  if (interval == 0) return;  // stopped, so nothing to do

  // Is it time for the next step? micros() is the time since the board started.
  const uint32_t now = micros();
  const uint32_t elapsed = now - _lastDueUs;  // correct across micros() rollover
  if (elapsed < interval) return;
  // After a late step the next one is due early. Limit that catching up to
  // twice the set speed, so the motor never gets two steps back to back.
  if (now - _lastPulseUs < interval / 2) return;

  // Schedule from the time this step was due, so lateness does not accumulate.
  // If a whole step was missed, start again from now instead of catching up.
  const bool missedStep = elapsed - interval >= interval;
  _lastDueUs = missedStep ? now : _lastDueUs + interval;
  _lastPulseUs = now;

  // Send one pulse on the STEP pin.
  digitalWrite(_stepPin, HIGH);  // the motor moves on this edge
  delayMicroseconds(PULSE_US);
  digitalWrite(_stepPin, LOW);

  // Count the step: add 1 for CW, take away 1 for CCW. Adding UINT32_MAX, the
  // largest 32-bit number, makes the count wrap around, which is the same as
  // taking away 1.
  // 32-bit constants: plain 1u and -1u are only 16 bits wide on AVR.
  _position = _position + (_direction == CW ? UINT32_C(1) : UINT32_MAX);
}
