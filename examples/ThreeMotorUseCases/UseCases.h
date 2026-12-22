// The three use cases, and the motor speeds they call for at any moment.
#pragma once

#include <A4988Stepper.h>

struct UseCase {
  float Motor_right_speed;        // starting speed, RPM
  float Motor_right_decay;        // RPM lost per minute, 0 = constant speed
  RotationDirection Motor_right_direction;

  float Motor_left_speed_ratio;   // fraction of the starting Motor_right_speed
  RotationDirection Motor_left_direction;

  float Motor_paper_speed;        // RPM
  RotationDirection Motor_paper_direction;
};

const UseCase USE_CASES[] = {
    // right: RPM, decay, dir   left: ratio, dir   paper: RPM, dir
    {10.0f, 0.0f, CW,           0.5f, CCW,         1.0f, CW},  // use case 1
    {10.0f, 0.5f, CW,           0.5f, CCW,         1.0f, CW},  // use case 2
    {15.0f, 0.5f, CW,           0.25f, CCW,        2.0f, CW},  // use case 3
};
const int USE_CASE_COUNT = sizeof(USE_CASES) / sizeof(USE_CASES[0]);

struct MotorSpeeds {
  float right;
  float left;
  float paper;
  bool finished;  // Motor_right has decayed to 0, so every motor stops
};

// Speeds in RPM, elapsedMs after the use case started.
inline MotorSpeeds speedsAt(const UseCase& useCase, uint32_t elapsedMs) {
  const float minutes = elapsedMs / 60000.0f;
  const float right =
      useCase.Motor_right_speed - useCase.Motor_right_decay * minutes;
  if (right <= 0) {
    return {0, 0, 0, true};
  }
  // Motor_left keeps its starting speed while Motor_right decays.
  const float left = useCase.Motor_right_speed * useCase.Motor_left_speed_ratio;
  return {right, left, useCase.Motor_paper_speed, false};
}
