// Runs three stepper motors through three use cases, chosen from the Serial
// Monitor (115200 baud). For the Arduino Nano 33 BLE Rev2 with three Adafruit
// A4988 breakouts. See the README for wiring and current-limit setup.
//
// Power each breakout's VDD from the Nano's 3.3V pin. 5V damages the Nano.

#include <A4988Stepper.h>
#include <mbed.h>

#include "UseCases.h"

//                       STEP DIR
A4988Stepper Motor_left (2,   3);  // Motor1
A4988Stepper Motor_right(4,   5);  // Motor2
A4988Stepper Motor_paper(6,   7);  // Motor3

const std::chrono::microseconds STEP_CHECK_PERIOD(100);
const std::chrono::milliseconds SPEED_UPDATE_PERIOD(100);
const uint32_t STATUS_MS = 10000;

// Timer interrupts step the motors, change their speeds and end the use case.
// None of that may depend on loop(): Serial.print() can block it for as long as
// the computer is asleep with the Serial Monitor open.
mbed::Ticker stepTicker;
mbed::Ticker speedTicker;

// Shared with updateSpeeds(), which does nothing while activeUseCase is nullptr.
const UseCase* volatile activeUseCase = nullptr;  // nullptr = stopped
volatile uint32_t startMs = 0;
volatile bool useCaseFinished = false;  // set by updateSpeeds(), for loop()

uint32_t lastStatusMs = 0;
bool serialWasConnected = false;

// Timer interrupt, every STEP_CHECK_PERIOD.
void stepMotors() {
  Motor_left.run();
  Motor_right.run();
  Motor_paper.run();
}

// Step timing is only as accurate as the Nano's main clock. Without this it can
// fall back to a less accurate internal oscillator when USB is unplugged.
void useCrystalClock() {
  const bool onCrystal = NRF_CLOCK->HFCLKSTAT & CLOCK_HFCLKSTAT_SRC_Msk;
  if (!onCrystal) {
    NRF_CLOCK->TASKS_HFCLKSTART = 1;
  }
}

void setSpeeds(const MotorSpeeds& speeds) {
  Motor_right.setSpeedRPM(speeds.right);
  Motor_left.setSpeedRPM(speeds.left);
  Motor_paper.setSpeedRPM(speeds.paper);
}

void stopMotors() {
  activeUseCase = nullptr;
  setSpeeds({0, 0, 0, true});  // stopped motors stay energised and hold position
}

// Timer interrupt, every SPEED_UPDATE_PERIOD. Must not print.
void updateSpeeds() {
  const UseCase* useCase = activeUseCase;
  if (useCase == nullptr) return;

  useCrystalClock();
  const MotorSpeeds speeds = speedsAt(*useCase, millis() - startMs);
  if (speeds.finished) {
    stopMotors();
    useCaseFinished = true;
  } else {
    setSpeeds(speeds);
  }
}

void startUseCase(int number) {
  stopMotors();
  useCaseFinished = false;
  const UseCase& useCase = USE_CASES[number - 1];
  Motor_right.setDirection(useCase.Motor_right_direction);
  Motor_left.setDirection(useCase.Motor_left_direction);
  Motor_paper.setDirection(useCase.Motor_paper_direction);

  startMs = lastStatusMs = millis();
  setSpeeds(speedsAt(useCase, 0));
  activeUseCase = &useCase;  // last, because updateSpeeds() takes over from here

  Serial.print("Started use case ");
  Serial.println(number);
  printStatus();
}

void printMenu() {
  Serial.println();
  Serial.println("1, 2, 3 = start that use case");
  Serial.println("s       = stop all motors and hold position");
}

void printMotor(const char* name, const A4988Stepper& motor) {
  Serial.print(name);
  Serial.print(motor.speedRPM(), 2);
  Serial.print(motor.direction() == CW ? " RPM CW" : " RPM CCW");
}

void printStatus() {
  Serial.print((millis() - startMs) / 1000);
  Serial.print(" s");
  printMotor("  right ", Motor_right);
  printMotor("  left ", Motor_left);
  printMotor("  paper ", Motor_paper);
  Serial.println();
}

void handleSerial() {
  const bool connected = Serial;
  if (connected && !serialWasConnected) {
    printMenu();
  }
  serialWasConnected = connected;

  while (Serial.available() > 0) {
    const char key = Serial.read();
    if (key >= '1' && key < '1' + USE_CASE_COUNT) {
      startUseCase(key - '0');
    } else if (key == 's' || key == 'S') {
      stopMotors();
      useCaseFinished = false;
      Serial.println("Stopped, holding position");
    } else if (key > ' ') {  // ignore line endings and spaces
      printMenu();
    }
  }
}

void reportProgress() {
  if (useCaseFinished) {
    useCaseFinished = false;
    Serial.println("Use case finished, holding position");
  }
  if (activeUseCase != nullptr && millis() - lastStatusMs >= STATUS_MS) {
    lastStatusMs = millis();
    printStatus();
  }
}

void setup() {
  Serial.begin(115200);
  useCrystalClock();

  Motor_left.begin();
  Motor_right.begin();
  Motor_paper.begin();
  // If a motor turns the wrong way, add for example:
  //   Motor_left.setDirectionInverted(true);

  stepTicker.attach(stepMotors, STEP_CHECK_PERIOD);
  speedTicker.attach(updateSpeeds, SPEED_UPDATE_PERIOD);
}

void loop() {
  handleSerial();
  reportProgress();
}
