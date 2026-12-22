// Fake mbed Ticker and nRF52840 clock registers. The test calls the tickers.
#pragma once

#include <chrono>
#include <cstdint>

namespace mbed {
struct Ticker {
  void (*callback)() = nullptr;
  std::chrono::microseconds period{0};
  void attach(void (*f)(), std::chrono::microseconds p) {
    callback = f;
    period = p;
  }
};
}  // namespace mbed

struct FakeClock {
  uint32_t HFCLKSTAT;
  uint32_t TASKS_HFCLKSTART;
};
extern FakeClock* NRF_CLOCK;
#define CLOCK_HFCLKSTAT_SRC_Msk 1u
