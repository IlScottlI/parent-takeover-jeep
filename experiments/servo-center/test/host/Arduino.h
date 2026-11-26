// Host stand-in for the few Arduino-ESP32 calls servo-center uses, so its unchanged src/main.cpp runs on the PC
// (test/test_servo_center_host.py). The clock, the serial input and the LEDC duty are under the test's control.
#pragma once

#include <cstdarg>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>

#define OUTPUT 1
#define LOW 0
#define ADC_11db 3

namespace host {
extern uint32_t nowMs;        // millis()
extern uint32_t duty;         // last ledcWrite value on channel 0
extern int pinLevel;          // last digitalWrite on the servo pin
extern std::string rx;        // bytes waiting in the serial receive buffer
extern std::string tx;        // everything the firmware printed
extern int shaftRaw;          // analogRead(8)
}  // namespace host

inline uint32_t millis() { return host::nowMs; }
inline void delay(uint32_t ms) { host::nowMs += ms; }
inline void pinMode(int, int) {}
inline void digitalWrite(int, int level) { host::pinLevel = level; }
inline void ledcSetup(int, uint32_t, int) {}
inline void ledcAttachPin(int, int) {}
inline void ledcWrite(int, uint32_t duty) { host::duty = duty; }
inline void analogReadResolution(int) {}
inline void analogSetPinAttenuation(int, int) {}
inline int analogRead(int pin) { return pin == 8 ? host::shaftRaw : 2000; }

struct HostSerial {
  void begin(unsigned long) {}
  int available() { return (int)host::rx.size(); }
  int read() {
    if (host::rx.empty()) return -1;
    int c = (unsigned char)host::rx[0];
    host::rx.erase(0, 1);
    return c;
  }
  int printf(const char *fmt, ...) __attribute__((format(printf, 2, 3))) {
    char buf[256];
    va_list ap;
    va_start(ap, fmt);
    int n = vsnprintf(buf, sizeof buf, fmt, ap);
    va_end(ap);
    host::tx += buf;
    return n;
  }
};
extern HostSerial Serial;
