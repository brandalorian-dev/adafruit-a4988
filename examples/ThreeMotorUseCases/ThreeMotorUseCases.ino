// Runs three stepper motors through three use cases, chosen from the Serial
// Monitor (115200 baud). For the Arduino Nano 33 BLE Rev2 with three Adafruit
// A4988 breakouts. See the README for wiring and current-limit setup.
//
// Power each breakout's VDD from the Nano's 3.3V pin. 5V damages the Nano.
//
// How this sketch is organised:
//   setup()         runs once at power-up and prepares the motors.
//   loop()          runs over and over: reads your keys and prints messages.
//   stepMotors()    is called by a timer 10,000 times a second to turn the motors.
//   updateSpeeds()  is called by a timer 10 times a second to adjust the speeds.
// The speeds and directions themselves are in UseCases.h.

#include <A4988Stepper.h>
#include <mbed.h>  // the Nano's operating system, which provides the timers

#include "UseCases.h"

// One object per motor. The numbers are the Nano pins wired to that breakout:
// 2 means pin D2. Change them here if you wire it differently.
//                       STEP DIR
A4988Stepper Motor_left (2,   3);  // Motor1
A4988Stepper Motor_right(4,   5);  // Motor2
A4988Stepper Motor_paper(6,   7);  // Motor3

// How often things happen. 1000 microseconds = 1 millisecond (ms).
const std::chrono::microseconds STEP_CHECK_PERIOD(100);    // look for due steps
const std::chrono::milliseconds SPEED_UPDATE_PERIOD(100);  // adjust the speeds
const uint32_t STATUS_MS = 10000;                          // print a status line

// A Ticker calls a function at regular intervals. It does so with a timer
// interrupt: the chip pauses loop(), runs the function, then carries on.
//
// Timer interrupts step the motors, change their speeds and end the use case.
// None of that may depend on loop(): Serial.print() can block it for as long as
// the computer is asleep with the Serial Monitor open.
mbed::Ticker stepTicker;
mbed::Ticker speedTicker;

// activeUseCase is a pointer: it points at the running row of USE_CASES, or at
// nothing (nullptr) when the motors are stopped. "volatile" is needed because an
// interrupt can change these variables at any moment.
//
// Shared with updateSpeeds(), which does nothing while activeUseCase is nullptr.
const UseCase* volatile activeUseCase = nullptr;  // nullptr = stopped
volatile uint32_t startMs = 0;
volatile bool useCaseFinished = false;  // set by updateSpeeds(), for loop()

uint32_t lastStatusMs = 0;        // when the last status line was printed
bool serialWasConnected = false;  // was the Serial Monitor open last time?

// Timer interrupt, every STEP_CHECK_PERIOD. Each run() sends a step only if that
// motor is due for one.
void stepMotors() {
  Motor_left.run();
  Motor_right.run();
  Motor_paper.run();
}

// Step timing is only as accurate as the Nano's main clock. Without this it can
// fall back to a less accurate internal oscillator when USB is unplugged.
void useCrystalClock() {
  // NRF_CLOCK gives direct access to the chip's clock settings.
  const bool onCrystal = NRF_CLOCK->HFCLKSTAT & CLOCK_HFCLKSTAT_SRC_Msk;
  if (!onCrystal) {
    NRF_CLOCK->TASKS_HFCLKSTART = 1;
  }
}

// Passes the three speeds on to the three motors.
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
  if (useCase == nullptr) return;  // no use case is running

  useCrystalClock();
  // millis() is the time since power-up, so subtracting the start time gives how
  // long this use case has been running. *useCase is the row it points at.
  const MotorSpeeds speeds = speedsAt(*useCase, millis() - startMs);
  if (speeds.finished) {
    stopMotors();
    useCaseFinished = true;
  } else {
    setSpeeds(speeds);
  }
}

// Starts use case 1, 2 or 3 from its beginning.
void startUseCase(int number) {
  stopMotors();
  useCaseFinished = false;
  // Lists are counted from 0, so use case 1 is entry 0.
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

// Prints one motor's speed and direction, for example "right 10.00 RPM CW".
void printMotor(const char* name, const A4988Stepper& motor) {
  Serial.print(name);
  Serial.print(motor.speedRPM(), 2);  // 2 decimals
  Serial.print(motor.direction() == CW ? " RPM CW" : " RPM CCW");
}

// Prints the running time and all three motors on one line.
void printStatus() {
  Serial.print((millis() - startMs) / 1000);
  Serial.print(" s");
  printMotor("  right ", Motor_right);
  printMotor("  left ", Motor_left);
  printMotor("  paper ", Motor_paper);
  Serial.println();
}

// Shows the menu when the Serial Monitor is opened, and acts on the keys you send.
void handleSerial() {
  const bool connected = Serial;
  if (connected && !serialWasConnected) {
    printMenu();
  }
  serialWasConnected = connected;

  while (Serial.available() > 0) {
    const char key = Serial.read();
    // Characters are stored as numbers in order, so '2' - '0' gives 2.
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

// Prints a message when a use case ends, and a status line while one is running.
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

// Runs once, when the Nano is powered up or reset.
void setup() {
  Serial.begin(115200);
  useCrystalClock();

  Motor_left.begin();
  Motor_right.begin();
  Motor_paper.begin();
  // If a motor turns the wrong way, add for example:
  //   Motor_left.setDirectionInverted(true);

  // Start the timers. The motors stay still until a use case is started.
  stepTicker.attach(stepMotors, STEP_CHECK_PERIOD);
  speedTicker.attach(updateSpeeds, SPEED_UPDATE_PERIOD);
}

// Runs over and over after setup(). The timers keep the motors going meanwhile.
void loop() {
  handleSerial();
  reportProgress();
}
