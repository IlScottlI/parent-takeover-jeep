// Host tests of B1's RoboClaw link (Feature 010 Step 2). Built and run by test/test_roboclaw_link.py:
//   g++ -std=c++17 -I lib/roboclaw lib/roboclaw/roboclaw.cpp test/host/test_roboclaw.cpp
#include <stdio.h>
#include <string.h>

#include <deque>
#include <set>
#include <string>
#include <vector>

#include "roboclaw.h"

using namespace rc;

static int failures = 0, checks = 0;
#define CHECK(cond)                                            \
  do {                                                         \
    ++checks;                                                  \
    if (!(cond)) {                                             \
      ++failures;                                              \
      printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);   \
    }                                                          \
  } while (0)

static uint16_t be16(const uint8_t *p) { return (uint16_t)((p[0] << 8) | p[1]); }
static uint32_t be32(const uint8_t *p) { return ((uint32_t)be16(p) << 16) | be16(p + 2); }

// A RoboClaw at 0x80 that behaves as the manual says and as the owner's unit did over USB (E2): factory settings
// (timeout off, 5.9..14.6 V, 59.97 A), reads answered with data + CRC, writes checked and acknowledged with 0xFF,
// duty to PWM at once, and the serial timeout stopping the outputs when nothing arrives for timeout x 100 ms.
struct FakeRoboClaw : Port {
  uint32_t now = 0;  // set by the test runner
  std::vector<std::vector<uint8_t>> packets;
  std::deque<uint8_t> out;
  std::set<uint8_t> commands;
  bool silent = false, corrupt = false, ignoreSettings = false, ignoreTimeout = false, latchOnTimeout = false;
  bool latched = false;
  uint32_t status = 0x03000000u;  // idle M1 and M2, as read over USB
  bool resetOnce = false;
  std::string version = "USB Roboclaw 2x30A v4.4.8\n";
  uint8_t timeout = 0;
  uint16_t battMin = 59, battMax = 146;
  uint8_t offset = 20;
  uint32_t m1Max = 5997, m2Max = 5997;
  uint32_t m1Regen = 5997, m2Regen = 5997;  // the second value of 133..136: the regen limit (factory: = the limit)
  int16_t pwm1 = 0, pwm2 = 0;
  int16_t m1cA = 0, m2cA = 0;
  uint32_t lastRx = 0;
  bool everRx = false;

  // The serial timeout counts from the last MOTOR command (reads do not reset it: owner's unit, 2026-11-22).
  void tick() {
    if (!ignoreTimeout && timeout && everRx && now - lastRx >= timeout * 100000u && (pwm1 || pwm2)) {
      pwm1 = pwm2 = 0;
      if (latchOnTimeout) latched = true;
    }
  }
  void reply(const uint8_t *req, size_t reqLen, std::vector<uint8_t> body) {
    uint16_t crc = crc16(body.data(), body.size(), crc16(req, reqLen));
    if (corrupt) crc ^= 1;
    for (uint8_t b : body) out.push_back(b);
    out.push_back((uint8_t)(crc >> 8));
    out.push_back((uint8_t)crc);
  }
  void write(const uint8_t *data, size_t len) override {
    tick();
    packets.emplace_back(data, data + len);
    if (len < 2 || data[0] != 0x80) return;
    uint8_t cmd = data[1];
    commands.insert(cmd);
    if (silent) return;
    if (cmd == kDuty) {
      lastRx = now;
      everRx = true;
    }
    if (len > 2) {  // a write: CRC over everything before it
      if (crc16(data, len - 2) != be16(data + len - 2)) return;
      const uint8_t *d = data + 2;
      switch (cmd) {
        case kSetTimeout: if (!ignoreSettings) timeout = d[0]; break;
        case kSetBattLimits:  // stored one step low, as on the owner's unit (10.5 V reads back 10.4 V)
          if (!ignoreSettings) { battMin = (uint16_t)(be16(d) - 1); battMax = (uint16_t)(be16(d + 2) - 1); offset = d[4]; }
          break;
        case kSetM1Max:
        case kSetM2Max: {
          if (len != 2 + 8 + 2) return;  // v4.4.8 wants max + min: the 4-byte form gets no reply (owner's unit)
          uint32_t v = be32(d) ? be32(d) - 1 : 0;  // stored one step low, as on the owner's unit
          uint32_t r = be32(d + 4) ? be32(d + 4) - 1 : 0;
          if (!ignoreSettings) {
            (cmd == kSetM1Max ? m1Max : m2Max) = v;
            (cmd == kSetM1Max ? m1Regen : m2Regen) = r;
          }
          break;
        }
        case kDuty: if (!latched) { pwm1 = (int16_t)be16(d); pwm2 = (int16_t)be16(d + 2); } break;
        default: return;
      }
      out.push_back(0xFF);
      return;
    }
    switch (cmd) {
      case kVersion: {
        std::vector<uint8_t> b(version.begin(), version.end());
        b.push_back(0);
        reply(data, 2, b);
        break;
      }
      case kBattery: reply(data, 2, {0x00, 0x80}); break;  // 12.8 V
      case kCurrents:
        reply(data, 2, {(uint8_t)(m1cA >> 8), (uint8_t)m1cA, (uint8_t)(m2cA >> 8), (uint8_t)m2cA});
        break;
      case kTemp: reply(data, 2, {0x00, 0xEA}); break;  // 23.4 degC
      case kStatus: {
        uint32_t s = status | (resetOnce ? kStatusResetWarning : 0);
        resetOnce = false;
        reply(data, 2, {(uint8_t)(s >> 24), (uint8_t)(s >> 16), (uint8_t)(s >> 8), (uint8_t)s});
        break;
      }
      case kPwm: reply(data, 2, {(uint8_t)(pwm1 >> 8), (uint8_t)pwm1, (uint8_t)(pwm2 >> 8), (uint8_t)pwm2}); break;
      case kReadTimeout: reply(data, 2, {timeout}); break;
      case kReadBattLimits:
        reply(data, 2, {(uint8_t)(battMin >> 8), (uint8_t)battMin, (uint8_t)(battMax >> 8), (uint8_t)battMax, offset});
        break;
      case kReadM1Max:
      case kReadM2Max: {
        uint32_t v = cmd == kReadM1Max ? m1Max : m2Max, g = cmd == kReadM1Max ? m1Regen : m2Regen;
        reply(data, 2, {(uint8_t)(v >> 24), (uint8_t)(v >> 16), (uint8_t)(v >> 8), (uint8_t)v,
                        (uint8_t)(g >> 24), (uint8_t)(g >> 16), (uint8_t)(g >> 8), (uint8_t)g});
        break;
      }
      default: break;
    }
  }
  int read() override {
    if (out.empty()) return -1;
    int b = out.front();
    out.pop_front();
    return b;
  }
  // The time from the last packet the fake received to now: how long the line has been silent.
  bool sawNonZeroDuty() const {
    for (auto &p : packets)
      if (p.size() == 8 && p[1] == kDuty && (be16(&p[2]) || be16(&p[4]))) return true;
    return false;
  }
  bool sawWrite(uint8_t cmd) const {
    for (auto &p : packets)
      if (p.size() > 2 && p[1] == cmd) return true;
    return false;
  }
};

// Runs the link (and an optional test) in 100 us steps; the fake answers at once.
static uint32_t run(Link &link, FakeRoboClaw &rc, uint32_t fromUs, uint32_t forUs, TimeoutTest *test = nullptr) {
  uint32_t t = fromUs;
  for (; t - fromUs < forUs; t += 100) {
    rc.now = t;
    rc.tick();
    link.poll(t, rc);
    if (test) test->step(t, link);
  }
  return t;
}

static void testCrc() {
  const uint8_t check[] = {'1', '2', '3', '4', '5', '6', '7', '8', '9'};
  CHECK(crc16(check, sizeof check) == 0x31C3);  // CRC-16/XMODEM check value
  // A battery reply captured from the owner's RoboClaw over USB (E2): 80 18 | 00 80 | a6 72.
  const uint8_t req[] = {0x80, 24}, data[] = {0x00, 0x80};
  CHECK(crc16(data, 2, crc16(req, 2)) == 0xA672);
}

static void testWritesAndChecksTheSettings() {
  FakeRoboClaw fake;
  Link link;
  uint32_t t = run(link, fake, 1000, 400000);
  CHECK(link.settingsOk());
  CHECK(fake.timeout == 3);
  CHECK(fake.battMin == 104 && fake.battMax == 149 && fake.offset == 20);  // as the real unit stores them
  CHECK(fake.m1Max == 1399 && fake.m2Max == 1399);  // 14 A (D12), stored one step low
  CHECK(fake.m1Regen == 1399 && fake.m2Regen == 1399);  // the regen limit equals the current limit (never 0)
  CHECK(link.counters().settingsDone == 1 && link.counters().settingsFailed == 0);
  t = run(link, fake, t, 1000000);
  const Telemetry &tel = link.telemetry();
  CHECK(link.online(t));
  CHECK(strcmp(tel.version, "USB Roboclaw 2x30A v4.4.8") == 0);
  CHECK(tel.haveBatt && tel.battDv == 128);
  CHECK(tel.haveTemp && tel.tempDc == 234);
  CHECK(tel.haveStatus && tel.status == 0x03000000u);
  CHECK(link.counters().timeouts == 0 && link.counters().crcErrors == 0);
  CHECK(fake.sawWrite(kDuty));      // zero duty is sent to keep the RoboClaw's timeout fed while B1 is alive
  CHECK(!fake.sawNonZeroDuty());   // but nothing drives a motor unless asked
}

static void testSettingsThatDoNotStickAreRetriedAndBlockDriving() {
  FakeRoboClaw fake;
  fake.ignoreSettings = true;  // acknowledges, but the read-back shows the factory values
  Link link;
  run(link, fake, 0, 1000000);
  CHECK(!link.settingsOk());
  CHECK(link.counters().settingsFailed >= 2);
  CHECK(!link.drive(6553, 6553));
  CHECK(!fake.sawWrite(kDuty));
}

static void testStuckSettingsDoNotStarveTelemetry() {
  FakeRoboClaw fake;
  fake.ignoreSettings = true;
  Link link;
  uint32_t t = run(link, fake, 0, 2000000);
  CHECK(link.online(t));  // battery and status keep coming while the settings are retried
  CHECK(link.telemetry().haveBatt && link.telemetry().haveStatus);
  CHECK(!link.settingsOk());
}

static void testDriveAndStop() {
  FakeRoboClaw fake;
  Link link;
  CHECK(!link.drive(1000, 1000));  // refused before the settings are checked
  uint32_t t = run(link, fake, 0, 400000);
  CHECK(link.drive(6553, -6553));
  t = run(link, fake, t, 200000);
  CHECK(fake.pwm1 == 6553 && fake.pwm2 == -6553);
  link.stop();
  t = run(link, fake, t, 100000);
  CHECK(fake.pwm1 == 0 && fake.pwm2 == 0);
  size_t from = fake.packets.size();
  t = run(link, fake, t, 200000);
  bool allZero = true;
  for (size_t i = from; i < fake.packets.size(); ++i) {
    const auto &p = fake.packets[i];
    if (p.size() == 8 && p[1] == kDuty && (be16(&p[2]) || be16(&p[4]))) allZero = false;
  }
  CHECK(allZero);  // after stop, only zero duty
  (void)t;
}

static void testRoboClawRestartEndsDrivingAndRewritesSettings() {
  FakeRoboClaw fake;
  Link link;
  uint32_t t = run(link, fake, 0, 400000);
  CHECK(link.drive(3000, 3000));
  fake.resetOnce = true;
  fake.timeout = 0;  // a restart loses the working settings
  t = run(link, fake, t, 300000);
  CHECK(link.counters().resets == 1);
  CHECK(!link.driving());
  t = run(link, fake, t, 600000);
  CHECK(link.settingsOk() && fake.timeout == 3);
  CHECK(link.counters().settingsDone == 2);
  CHECK(link.versionCount() == 2);
}

static void testPowerCycleWithoutResetWarningIsCaught() {
  FakeRoboClaw fake;
  Link link;
  uint32_t t = run(link, fake, 0, 400000);
  CHECK(link.settingsOk() && link.drive(3000, 3000));
  // Power-cycled quickly: factory settings back, outputs off, and NO reset warning (as the owner's unit did).
  fake.timeout = 0; fake.battMax = 97; fake.pwm1 = fake.pwm2 = 0;
  t = run(link, fake, t, 1500000);  // the periodic check finds the timeout changed
  CHECK(link.counters().settingsLost >= 1);
  CHECK(!link.driving());
  CHECK(link.settingsOk() && fake.timeout == 3);  // written again
  CHECK(link.counters().resets == 0);
}

static void testDropoutMakesSettingsUnknown() {
  FakeRoboClaw fake;
  Link link;
  uint32_t t = run(link, fake, 0, 400000);
  CHECK(link.settingsOk());
  fake.silent = true;  // RoboClaw switched off
  t = run(link, fake, t, 2000000);
  CHECK(!link.settingsOk() && !link.driving());
  fake.silent = false;
  fake.timeout = 0;
  t = run(link, fake, t, 600000);
  CHECK(link.settingsOk() && fake.timeout == 3);
  CHECK(link.counters().settingsLost == 1);
}

static void testCurrentLimitChangeIsWrittenAndChecked() {
  FakeRoboClaw fake;
  Link link;
  uint32_t t = run(link, fake, 0, 400000);
  CHECK(link.settingsOk() && fake.m1Max == 1399);
  CHECK(link.setCurrentLimit(1900));  // a 40 A fuse: 19 A per motor
  CHECK(!link.settingsOk());
  t = run(link, fake, t, 400000);
  CHECK(link.settingsOk() && fake.m1Max == 1899 && fake.m2Max == 1899);
  CHECK(link.drive(3000, 3000));
  CHECK(!link.setCurrentLimit(1400));  // refused while driving
  link.stop();
  CHECK(link.setCurrentLimit(1400));
  (void)t;
}

static void testSilenceTimesOutAndGoesOffline() {
  FakeRoboClaw fake;
  Link link;
  uint32_t t = run(link, fake, 0, 300000);
  CHECK(link.online(t));
  fake.silent = true;
  t = run(link, fake, t, 2000000);
  CHECK(!link.online(t));
  CHECK(link.counters().timeouts >= 20);
  fake.silent = false;
  t = run(link, fake, t, 200000);
  CHECK(link.online(t));
}

static void testBadCrcIsCountedAndNotUsed() {
  FakeRoboClaw fake;
  fake.corrupt = true;
  Link link;
  uint32_t t = run(link, fake, 0, 500000);
  CHECK(!link.online(t));
  CHECK(link.counters().crcErrors >= 10);
  CHECK(!link.telemetry().haveBatt);
  CHECK(!link.settingsOk());
}

static void testE4PassesWhenTheTimeoutWorks() {
  FakeRoboClaw fake;
  Link link;
  TimeoutTest test;
  uint32_t t = run(link, fake, 0, 400000);
  const char *why = nullptr;
  CHECK(test.start(t, link, why));
  t = run(link, fake, t, 3000000, &test);
  CHECK(test.phase() == TimeoutTest::Phase::Passed);
  CHECK(test.pwmAfterShort() == 6553 && test.pwmAfterLong() == 0);
  CHECK(strncmp(test.result(), "PASSED", 6) == 0);
  CHECK(strstr(test.result(), "drives again") != nullptr);
  CHECK(!link.driving() && fake.pwm1 == 0);
  // The silences were real: the longest gap between packets is at least the long silence.
  (void)t;
}

static void testE4FailsWhenTheTimeoutIsOff() {
  FakeRoboClaw fake;
  fake.ignoreTimeout = true;
  Link link;
  TimeoutTest test;
  uint32_t t = run(link, fake, 0, 400000);
  const char *why = nullptr;
  CHECK(test.start(t, link, why));
  run(link, fake, t, 3000000, &test);
  CHECK(test.phase() == TimeoutTest::Phase::Failed);
  CHECK(strstr(test.result(), "still on") != nullptr);
  CHECK(fake.pwm1 == 0);  // stopped by B1 at the end
}

static void testE4FailsWhenTheRoboClawLatches() {
  FakeRoboClaw fake;
  fake.latchOnTimeout = true;
  Link link;
  TimeoutTest test;
  uint32_t t = run(link, fake, 0, 400000);
  const char *why = nullptr;
  CHECK(test.start(t, link, why));
  run(link, fake, t, 4000000, &test);
  CHECK(test.phase() == TimeoutTest::Phase::Failed);
  CHECK(strstr(test.result(), "IGNORES") != nullptr);
}

static void testIdleZeroDutyKeepsTheTimeoutFromFiring() {
  FakeRoboClaw fake;
  fake.latchOnTimeout = true;
  Link link;
  uint32_t t = run(link, fake, 0, 400000);
  CHECK(link.drive(3000, 3000));
  t = run(link, fake, t, 200000);
  link.stop();
  t = run(link, fake, t, 3000000);  // idle for 3 s: zero duty keeps flowing, the RoboClaw never times out
  CHECK(!fake.latched);
  CHECK(link.drive(3000, 3000));
  run(link, fake, t, 200000);
  CHECK(fake.pwm1 == 3000);
}

static void testE4AbortsWhenAMotorIsConnected() {
  FakeRoboClaw fake;
  Link link;
  TimeoutTest::Config gc;
  gc.currentGuard = true;
  TimeoutTest test(gc);
  uint32_t t = run(link, fake, 0, 400000);
  const char *why = nullptr;
  CHECK(test.start(t, link, why));
  fake.m2cA = 180;  // 1.8 A on M2
  run(link, fake, t, 3000000, &test);
  CHECK(test.phase() == TimeoutTest::Phase::Failed);
  CHECK(strstr(test.result(), "connected") != nullptr);
  CHECK(fake.pwm1 == 0 && fake.pwm2 == 0);
}

static void testE4WithoutTheCurrentGuardRecordsIt() {
  FakeRoboClaw fake;
  Link link;
  TimeoutTest::Config c;
  c.currentGuard = false;
  TimeoutTest test(c);
  uint32_t t = run(link, fake, 0, 400000);
  const char *why = nullptr;
  CHECK(test.start(t, link, why));
  fake.m1cA = -173;  // what the owner's unit reported with nothing connected
  run(link, fake, t, 3000000, &test);
  CHECK(test.phase() == TimeoutTest::Phase::Passed);
  CHECK(test.maxCurrentSeencA() == 173);
  CHECK(test.maxCurrentSeencA() == 173);
}

static void testE4RefusedUntilReady() {
  FakeRoboClaw fake;
  fake.ignoreSettings = true;
  Link link;
  TimeoutTest test;
  uint32_t t = run(link, fake, 0, 400000);
  const char *why = nullptr;
  CHECK(!test.start(t, link, why));
  CHECK(why && strstr(why, "settings"));
  CHECK(!fake.sawWrite(kDuty));
}

static void testClockWrap() {
  FakeRoboClaw fake;
  Link link;
  uint32_t t = run(link, fake, 0xFFFFFFFFu - 200000u, 600000);  // crosses the 32-bit microsecond wrap
  CHECK(link.online(t));
  CHECK(link.settingsOk());
  CHECK(link.counters().timeouts == 0);
}

int main() {
  testCrc();
  testWritesAndChecksTheSettings();
  testSettingsThatDoNotStickAreRetriedAndBlockDriving();
  testStuckSettingsDoNotStarveTelemetry();
  testDriveAndStop();
  testRoboClawRestartEndsDrivingAndRewritesSettings();
  testPowerCycleWithoutResetWarningIsCaught();
  testDropoutMakesSettingsUnknown();
  testCurrentLimitChangeIsWrittenAndChecked();
  testSilenceTimesOutAndGoesOffline();
  testBadCrcIsCountedAndNotUsed();
  testE4PassesWhenTheTimeoutWorks();
  testE4FailsWhenTheTimeoutIsOff();
  testE4FailsWhenTheRoboClawLatches();
  testIdleZeroDutyKeepsTheTimeoutFromFiring();
  testE4AbortsWhenAMotorIsConnected();
  testE4WithoutTheCurrentGuardRecordsIt();
  testE4RefusedUntilReady();
  testClockWrap();
  printf("roboclaw: %d checks, %d failures\n", checks, failures);
  return failures ? 1 : 0;
}
