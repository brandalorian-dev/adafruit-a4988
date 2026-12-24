// The three use cases, and the motor speeds they call for at any moment.
//
// To change a speed, ratio or direction, edit the USE_CASES table below.
#pragma once

#include <A4988Stepper.h>

// A struct groups related values under one name. This one holds every setting of a
// single use case.
struct UseCase {
  float Motor_right_speed;        // starting speed, RPM
  float Motor_right_decay;        // RPM lost per minute, 0 = constant speed
  RotationDirection Motor_right_direction;

  float Motor_left_speed_ratio;   // fraction of the starting Motor_right_speed
  RotationDirection Motor_left_direction;

  float Motor_paper_speed;        // RPM
  RotationDirection Motor_paper_direction;
};

// The settings, one row per use case, in the same order as in the struct above.
// The f after a number marks it as a float (a number with decimals).
const UseCase USE_CASES[] = {
    // right: RPM, decay, dir   left: ratio, dir   paper: RPM, dir
    {10.0f, 0.0f, CW,           0.5f, CCW,         1.0f, CW},  // use case 1
    {10.0f, 0.5f, CW,           0.5f, CCW,         1.0f, CW},  // use case 2
    {15.0f, 0.5f, CW,           0.25f, CCW,        2.0f, CW},  // use case 3
};

// Number of rows in the table: its total size divided by the size of one row.
const int USE_CASE_COUNT = sizeof(USE_CASES) / sizeof(USE_CASES[0]);

// The speed of each motor at one moment, in RPM.
struct MotorSpeeds {
  float right;
  float left;
  float paper;
  bool finished;  // Motor_right has decayed to 0, so every motor stops
};

// Works out the speeds in RPM, elapsedMs milliseconds after the use case started.
// Example for use case 2 after 4 minutes: right = 10 - 0.5 x 4 = 8 RPM.
//
// "UseCase&" passes the original instead of a copy, and "const" promises not to
// change it.
inline MotorSpeeds speedsAt(const UseCase& useCase, uint32_t elapsedMs) {
  // 60,000 milliseconds = 1 minute.
  const float minutes = elapsedMs / 60000.0f;
  const float right =
      useCase.Motor_right_speed - useCase.Motor_right_decay * minutes;
  if (right <= 0) {
    return {0, 0, 0, true};  // same order as in MotorSpeeds
  }
  // Motor_left keeps its starting speed while Motor_right decays.
  const float left = useCase.Motor_right_speed * useCase.Motor_left_speed_ratio;
  return {right, left, useCase.Motor_paper_speed, false};
}
