// Runs the real library and the real example sketch against a simulated clock.
//
// This runs on a PC, not on the Nano: type "make -C tests" in the project folder.
// The Arduino functions are replaced by the fakes below. They record what happens
// on each pin, and time only moves when the test moves it, so a 30 minute run
// takes less than a second.
#include <Arduino.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <vector>

// ---- Fake hardware -------------------------------------------------------
uint64_t nowUs = 0;
struct Pin {
  PinStatus level = HIGH;  // the breakout pulls STEP and DIR up
  bool output = false;
  uint64_t changedUs = 0;
  uint64_t shortestHighUs = UINT64_MAX;
  uint64_t shortestLowUs = UINT64_MAX;
  std::vector<uint64_t> rises;
};
Pin pins[256];

FakeSerial Serial;
#include <mbed.h>
FakeClock fakeClock;
FakeClock* NRF_CLOCK = &fakeClock;

void pinMode(uint8_t pin, PinMode mode) { pins[pin].output = mode == OUTPUT; }
void digitalWrite(uint8_t pin, PinStatus value) {
  Pin& p = pins[pin];
  if (p.level == value) return;
  uint64_t& shortest = value == LOW ? p.shortestHighUs : p.shortestLowUs;
  shortest = std::min(shortest, nowUs - p.changedUs);
  if (value == HIGH) p.rises.push_back(nowUs);
  p.level = value;
  p.changedUs = nowUs;
}
void delayMicroseconds(unsigned int us) { nowUs += us; }
uint32_t micros() { return static_cast<uint32_t>(nowUs); }
uint32_t millis() { return static_cast<uint32_t>(nowUs / 1000); }

// ---- Sketch under test ---------------------------------------------------
// The Arduino build generates this prototype; a plain compiler needs it here.
void printStatus();
#include "../examples/ThreeMotorUseCases/ThreeMotorUseCases.ino"

// ---- Helpers -------------------------------------------------------------
// CHECK reports a failure if its condition is false. CHECK_NEAR allows the value
// to differ from the expected one by up to the given tolerance.
int failures = 0;
#define CHECK(cond)                                         \
  do {                                                      \
    if (!(cond)) {                                          \
      std::printf("FAIL line %d: %s\n", __LINE__, #cond);   \
      ++failures;                                           \
    }                                                       \
  } while (0)
#define CHECK_NEAR(actual, expected, tolerance)                             \
  do {                                                                      \
    const double a = (actual), e = (expected);                              \
    if (!(std::fabs(a - e) <= (tolerance))) {                               \
      std::printf("FAIL line %d: %s = %f, expected %f\n", __LINE__,         \
                  #actual, a, e);                                           \
      ++failures;                                                           \
    }                                                                       \
  } while (0)

void resetPins() {
  for (Pin& p : pins) p = Pin();
}

// Polls one motor every microsecond.
void poll(A4988Stepper& motor, uint64_t durationUs) {
  for (const uint64_t end = nowUs + durationUs; nowUs < end; ++nowUs) motor.run();
}

double turns(const A4988Stepper& motor) {
  return static_cast<double>(motor.position()) / motor.stepsPerRev();
}

// Runs the sketch: each ticker at its own period, loop() every millisecond.
// With loopBlocked, loop() is stuck, as in a Serial.print() that never returns.
void runSketch(double seconds, bool loopBlocked = false) {
  static uint64_t nextSpeedUpdate = 0;
  const uint64_t speedPeriod =
      static_cast<uint64_t>(std::chrono::microseconds(speedTicker.period).count());
  const uint64_t period = static_cast<uint64_t>(stepTicker.period.count());
  const uint64_t end = nowUs + static_cast<uint64_t>(seconds * 1e6);
  uint64_t tick = nowUs, nextLoop = nowUs;
  while (tick < end) {
    nowUs = std::max(nowUs, tick);
    stepTicker.callback();
    if (tick >= nextSpeedUpdate) {
      speedTicker.callback();
      nextSpeedUpdate = tick + speedPeriod;
    }
    if (!loopBlocked && tick >= nextLoop) {
      loop();
      nextLoop += 1000;
    }
    tick += period;
  }
  nowUs = std::max(nowUs, end);
}

struct Turns {
  double right, left, paper;
};
Turns turnsNow() { return {turns(Motor_right), turns(Motor_left), turns(Motor_paper)}; }

// ---- Library tests -------------------------------------------------------
void testStepIntervals() {
  const struct { float rpm; uint32_t intervalUs; } cases[] = {
      {1, 18750}, {2, 9375}, {3.75f, 5000}, {5, 3750}, {10, 1875}, {15, 1250}};
  for (const auto& c : cases) {
    resetPins();
    A4988Stepper motor(20, 21);
    motor.begin();
    CHECK(pins[20].output && pins[21].output);
    CHECK(pins[20].rises.empty());  // begin() must not move the motor
    pins[20].shortestHighUs = UINT64_MAX;  // ignore the idle level before begin()
    motor.setSpeedRPM(c.rpm);
    poll(motor, 10 * c.intervalUs + 100);
    const auto& rises = pins[20].rises;
    CHECK(rises.size() == 10);
    for (size_t i = 1; i < rises.size(); ++i)
      CHECK_NEAR(static_cast<double>(rises[i] - rises[i - 1]), c.intervalUs, 3);
    CHECK(pins[20].shortestHighUs >= 1);
    CHECK(pins[20].shortestLowUs >= 1);
  }
}

void testDirection() {
  resetPins();
  A4988Stepper motor(20, 21);
  motor.setDirection(CCW);  // before begin(): remembered, pin untouched
  CHECK(pins[21].level == HIGH);
  motor.begin();
  CHECK(pins[21].level == LOW);
  motor.setSpeedRPM(10);
  poll(motor, 1875 * 4 + 100);
  CHECK(motor.position() == -4);

  const uint64_t before = nowUs;
  motor.setDirection(CW);
  CHECK(pins[21].level == HIGH);
  CHECK(nowUs - before >= 1);  // DIR setup time
  poll(motor, 1875 * 6);
  CHECK(motor.position() == 2);

  motor.setDirectionInverted(true);
  CHECK(pins[21].level == LOW);
  CHECK(motor.direction() == CW);
}

void testStopAndInvalidSpeeds() {
  resetPins();
  A4988Stepper motor(20, 21);
  motor.begin();
  for (const float rpm : {0.0f, -5.0f, NAN}) {
    motor.setSpeedRPM(10);
    motor.setSpeedRPM(rpm);
    CHECK(motor.speedRPM() == 0);
    poll(motor, 10000);
  }
  motor.setSpeedRPM(1e-9f);  // clamped, not overflowed into a fast speed
  poll(motor, 1000000);
  CHECK(motor.position() == 0);
}

void testEnablePin() {
  resetPins();
  A4988Stepper motor(20, 21, 16, 200, 22);
  motor.begin();
  CHECK(pins[22].output && pins[22].level == LOW);
  motor.disable();
  CHECK(pins[22].level == HIGH);
  motor.enable();
  CHECK(pins[22].level == LOW);
}

void testMicrosRollover() {
  resetPins();
  nowUs = (1ull << 32) - 10000;
  A4988Stepper motor(20, 21);
  motor.begin();
  motor.setSpeedRPM(10);
  poll(motor, 1875 * 20 + 100);
  CHECK(motor.position() == 20);
}

void testStallDoesNotBurst() {
  resetPins();
  A4988Stepper motor(20, 21);
  motor.begin();
  motor.setSpeedRPM(10);
  poll(motor, 5000);
  const int32_t before = motor.position();
  nowUs += 1000000;
  poll(motor, 1000);
  CHECK(motor.position() == before + 1);
}

// A delay of any length must not cause two steps in quick succession.
void testLateStepsKeepMinimumGap() {
  for (uint64_t delayUs = 100; delayUs < 8000; delayUs += 50) {
    resetPins();
    A4988Stepper motor(20, 21);
    motor.begin();
    motor.setSpeedRPM(10);
    poll(motor, 1875 * 2 + 10);
    nowUs += delayUs;
    poll(motor, 1875 * 6);
    const auto& rises = pins[20].rises;
    CHECK(rises.size() >= 7);
    for (size_t i = 1; i < rises.size(); ++i)
      CHECK(rises[i] - rises[i - 1] >= 1875 / 2);
  }
}

// Polling slowly makes single steps late but must not lower the average speed.
void testCoarsePollingKeepsAverageSpeed() {
  for (const uint64_t pollUs : {100, 400, 900, 1500, 1800}) {
    resetPins();
    A4988Stepper motor(20, 21);
    motor.begin();
    motor.setSpeedRPM(10);
    const uint64_t start = nowUs;
    for (uint64_t t = 0; t < 1875 * 1000; t += pollUs) {
      nowUs = start + t;
      motor.run();
    }
    CHECK_NEAR(motor.position(), 1000, 2);
  }
}

// ---- Sketch tests --------------------------------------------------------
void testUseCase(char key, double minutes, Turns expected, bool finishes) {
  const Turns start = turnsNow();
  Serial.output.clear();
  Serial.input.push_back(key);
  Serial.input.push_back('\n');
  runSketch(minutes * 60 + 0.2);
  const Turns end = turnsNow();
  std::printf("use case %c, %4.0f min: right %.3f  left %.3f  paper %.3f turns\n",
              key, minutes, end.right - start.right, end.left - start.left,
              end.paper - start.paper);
  // The extra 0.2 s is up to 0.034 turns at 10 RPM.
  CHECK_NEAR(end.right - start.right, expected.right, 0.05);
  CHECK_NEAR(end.left - start.left, expected.left, 0.05);
  CHECK_NEAR(end.paper - start.paper, expected.paper, 0.05);

  const bool finished = Serial.output.find("finished") != std::string::npos;
  CHECK(finished == finishes);
  if (!finishes) Serial.input.push_back('s');
  runSketch(0.01);
  const int32_t held = Motor_right.position() + Motor_left.position() + Motor_paper.position();
  runSketch(60);
  CHECK(Motor_right.position() + Motor_left.position() + Motor_paper.position() == held);
}

void testDecayIsLinearAndLeftIsConstant() {
  Serial.input.push_back('2');
  runSketch(0.01);
  for (int minute = 1; minute < 20; ++minute) {
    runSketch(60);
    CHECK_NEAR(Motor_right.speedRPM(), 10 - 0.5 * minute, 0.002);
    CHECK(Motor_left.speedRPM() == 5);
    CHECK(Motor_paper.speedRPM() == 1);
  }
  // Switching use case mid-run starts the new one from its own beginning.
  Serial.input.push_back('3');
  runSketch(0.01);
  CHECK_NEAR(Motor_right.speedRPM(), 15, 0.002);
  CHECK(Motor_left.speedRPM() == 3.75f);
  CHECK(Motor_paper.speedRPM() == 2);
  Serial.input.push_back('s');
  runSketch(0.01);
}

// The computer sleeps with the Serial Monitor open one minute into use case 2.
void testBlockedSerialDoesNotAffectMotors() {
  const Turns start = turnsNow();
  Serial.input.push_back('2');
  runSketch(60);
  runSketch(9 * 60, true);
  CHECK_NEAR(Motor_right.speedRPM(), 5, 0.002);
  runSketch(10 * 60 + 1, true);
  const Turns end = turnsNow();
  CHECK_NEAR(end.right - start.right, 100, 0.05);
  CHECK_NEAR(end.left - start.left, -100, 0.05);
  CHECK_NEAR(end.paper - start.paper, 20, 0.05);
  runSketch(60, true);
  CHECK(turnsNow().left == end.left && turnsNow().paper == end.paper);

  Serial.output.clear();
  runSketch(1);  // the computer wakes: the end of the run is reported once
  const size_t at = Serial.output.find("finished");
  CHECK(at != std::string::npos);
  CHECK(Serial.output.find("finished", at + 1) == std::string::npos);
}

int main() {
  testStepIntervals();
  testDirection();
  testStopAndInvalidSpeeds();
  testEnablePin();
  testMicrosRollover();
  testStallDoesNotBurst();
  testLateStepsKeepMinimumGap();
  testCoarsePollingKeepsAverageSpeed();

  resetPins();
  setup();
  runSketch(1);
  CHECK(Motor_right.position() == 0);  // nothing moves until a key is pressed
  CHECK(fakeClock.TASKS_HFCLKSTART == 1);
  testUseCase('1', 1, {10, -5, 1}, false);
  testUseCase('2', 20, {100, -100, 20}, true);
  testUseCase('3', 30, {225, -112.5, 60}, true);
  testDecayIsLinearAndLeftIsConstant();
  testBlockedSerialDoesNotAffectMotors();

  if (failures == 0) std::puts("All tests passed");
  else std::printf("%d check(s) FAILED\n", failures);
  return failures != 0;
}
