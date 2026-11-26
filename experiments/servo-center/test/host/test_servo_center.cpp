// Host tests of servo-center's own limits: src/main.cpp unchanged, the Arduino layer replaced by Arduino.h here.
// What they prove: the pulses stop by themselves 20 s after the last ENABLE CENTER or MOVE when nothing more
// arrives on the serial port (the PC bridge died or the cable dropped), and a MOVE never restarts pulses that are OFF.

#include <Arduino.h>

namespace host {
uint32_t nowMs = 0, duty = 0;
int pinLevel = -1, shaftRaw = 2040;
std::string rx, tx;
}  // namespace host
HostSerial Serial;

void setup();
void loop();

static int failures = 0, checks = 0;
#define CHECK(cond, what)                                              \
  do {                                                                 \
    ++checks;                                                          \
    if (!(cond)) {                                                     \
      ++failures;                                                      \
      std::printf("FAIL line %d: %s\n", __LINE__, what);               \
    }                                                                  \
  } while (0)

static const uint32_t kDuty1500 = (uint32_t)(1500ull * (1u << 14) / 20000u);
static const uint32_t kDuty1550 = (uint32_t)(1550ull * (1u << 14) / 20000u);

static void runFor(uint32_t ms) {  // the main loop, 1 ms at a time
  for (uint32_t i = 0; i < ms; ++i) {
    loop();
    host::nowMs += 1;
  }
}

static void send(const char *line) {
  host::rx += line;
  host::rx += "\n";
  loop();
}

static bool printed(const char *text) { return host::tx.find(text) != std::string::npos; }

static void boot() {  // once per process: main.cpp's statics are not reset as a real reboot would
  host::nowMs = 1000;
  host::duty = 12345;  // anything: setup must write 0
  host::rx.clear();
  host::tx.clear();
  setup();
}

int main() {
  boot();
  CHECK(host::duty == 0 && host::pinLevel == 0, "pulses OFF and the pin low at boot");
  CHECK(printed("I,moves,MOVE <us>: up to 50 us from the last pulse, 500..2500 us, only while pulses are ON"),
        "identity states the MOVE rule");
  send("MOVE 1550");  // first, while this process's statics are still those of a fresh boot
  CHECK(host::duty == 0 && printed("I,refused,no center since boot"), "MOVE before a center refused");

  // 1. The PC goes silent after a center: the board stops the pulses on its own at 20 s.
  send("ENABLE CENTER");
  CHECK(host::duty == kDuty1500, "center: 1500 us");
  runFor(19990);
  CHECK(host::duty == kDuty1500, "still ON just before 20 s");
  runFor(20);
  CHECK(host::duty == 0, "OFF by itself at 20 s with no further input");
  CHECK(printed("I,event,pulses OFF by the 20000 ms limit"), "auto-off reported");
  runFor(60000);
  CHECK(host::duty == 0, "stays OFF: nothing restarts pulses without a command");

  // 2. The PC goes silent after a test move: the 20 s run from the move, then OFF.
  host::tx.clear();
  send("ENABLE CENTER");
  runFor(5000);
  send("MOVE 1550");
  CHECK(host::duty == kDuty1550, "move: 1550 us");
  runFor(19990);
  CHECK(host::duty == kDuty1550, "still ON 19.99 s after the move");
  runFor(20);
  CHECK(host::duty == 0, "OFF by itself 20 s after the move");

  // 3. The link drops in the middle of a line: the half line is never acted on, and the limit still applies.
  host::tx.clear();
  send("ENABLE CENTER");
  host::rx += "MOVE 15";  // the rest never arrives
  runFor(20010);
  CHECK(host::duty == 0, "OFF by itself with half a command left in the buffer");
  CHECK(!printed("pulses ON at 1550"), "the half command moved nothing");

  // 4. A MOVE never restarts pulses that are OFF (after OFF, after the 20 s limit).
  host::rx.clear();
  host::tx.clear();
  send("ENABLE CENTER");
  send("OFF");
  CHECK(host::duty == 0, "OFF by command");
  send("MOVE 1550");
  CHECK(host::duty == 0, "MOVE after OFF refused");
  CHECK(printed("I,refused,pulses are OFF; ENABLE CENTER first"), "MOVE after OFF reports why");
  host::tx.clear();
  send("ENABLE CENTER");
  runFor(20010);
  send("MOVE 1450");
  CHECK(host::duty == 0, "MOVE after the 20 s limit refused");
  CHECK(printed("I,refused,pulses are OFF"), "MOVE after the limit reports why");

  // 5. The limits while ON: one step only, 500..2500 us, three or four digits.
  host::tx.clear();
  send("ENABLE CENTER");
  send("MOVE 1600");
  CHECK(host::duty == kDuty1500 && printed("I,refused,not a step of 1..50 us"), "a 100 us step refused");
  send("MOVE 1500");
  CHECK(printed("I,refused,not a step of 1..50 us"), "a zero step refused");
  send("MOVE 1551");
  CHECK(host::duty == kDuty1500 && printed("I,refused,not a step of 1..50 us"), "a 51 us step refused");
  send("MOVE 1510");
  CHECK(host::duty == (uint32_t)(1510ull * (1u << 14) / 20000u), "a 10 us step accepted");
  send("MOVE 1500");
  CHECK(host::duty == kDuty1500, "and back");
  char line[16];
  for (int us = 1550; us <= 2500; us += 50) { snprintf(line, sizeof line, "MOVE %d", us); send(line); }
  CHECK(host::duty == (uint32_t)(2500ull * (1u << 14) / 20000u), "stepped up to 2500");
  send("MOVE 2550");
  CHECK(printed("I,refused,outside 500..2500 us"), "beyond 2500 refused");
  CHECK(host::duty == (uint32_t)(2500ull * (1u << 14) / 20000u), "stays at 2500");
  for (int us = 2450; us >= 500; us -= 50) { snprintf(line, sizeof line, "MOVE %d", us); send(line); }
  CHECK(host::duty == (uint32_t)(500ull * (1u << 14) / 20000u), "stepped down to 500 (three digits)");
  host::tx.clear();
  send("MOVE 450");
  CHECK(printed("I,refused,outside 500..2500 us"), "below 500 refused");
  host::tx.clear();
  send("MOVE 55");
  send("MOVE 12345");
  send("MOVE 5x0");
  CHECK(host::tx.find("I,refused,MOVE needs three or four digits") != std::string::npos, "bad digit counts refused");
  CHECK(host::duty == (uint32_t)(500ull * (1u << 14) / 20000u), "bad lines changed nothing");

  std::printf("%d checks, %d failures\n", checks, failures);
  return failures ? 1 : 0;
}
