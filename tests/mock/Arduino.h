// Just enough of the Arduino API to run the library on a PC with a fake clock.
#pragma once

#include <cstdint>
#include <deque>
#include <string>

enum PinStatus { LOW, HIGH };
enum PinMode { INPUT, OUTPUT };

void pinMode(uint8_t pin, PinMode mode);
void digitalWrite(uint8_t pin, PinStatus value);
void delayMicroseconds(unsigned int us);
uint32_t micros();
uint32_t millis();
inline void noInterrupts() {}
inline void interrupts() {}

struct FakeSerial {
  std::deque<char> input;
  std::string output;

  void begin(long) {}
  operator bool() const { return true; }
  int available() const { return static_cast<int>(input.size()); }
  int read() {
    const char c = input.front();
    input.pop_front();
    return c;
  }
  void print(const char* text) { output += text; }
  void print(uint32_t value) { output += std::to_string(value); }
  void print(int value) { output += std::to_string(value); }
  void print(float value, int) { output += std::to_string(value); }
  template <typename T>
  void println(T value) {
    print(value);
    println();
  }
  void println() { output += '\n'; }
};
extern FakeSerial Serial;
