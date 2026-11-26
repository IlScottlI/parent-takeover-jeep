// Feature 010 Step 2: B1's packet serial link to the RoboClaw 2x30A. Pure C++ (no Arduino), host tested.
//
// Contracts from BasicMicro's RoboClaw user manual Rev 6.0 (E1), confirmed on the owner's unit over USB (E2, firmware
// v4.4.8): a request is [address, command, data..., CRC16 if it has data or is a write]; a read reply is its data then
// a CRC16 over the request and the data, big-endian; a write is acknowledged with one byte 0xFF.
//   21 version: a string ending "\n\0"     24 battery: 2 bytes, 0.1 V      49 currents: 2 x 2 bytes, 10 mA, signed
//   82 temperature: 2 bytes, 0.1 degC      90 status: 4 bytes (warnings clear on read)
//   48 PWM: 2 x 2 bytes, signed, +-32767   15 serial timeout: 1 byte, 100 ms   59 battery limits: 2 + 2 + 1 bytes
//   135/136 current limit: 4 bytes max + 4 bytes min, 10 mA
//   14 set serial timeout (1 byte)   57 set battery limits (min 2, max 2, auto offset 1)   133/134 set current limit
//   (max 4 bytes + min 4 bytes = 0; the manual's 4-byte form gets no reply on v4.4.8)   34 duty M1 and M2 (2 + 2, signed)
// The unit stores limits one step low (10.5 V -> 10.4 V, 20.00 A -> 19.99 A), so read-backs allow 0.2 V / 0.2 A.
// Factory values read on the owner's unit: serial timeout 0 (off), battery 5.9..14.6 V, offset 2.0 V, 59.97 A.
//
// Safety (Feature 010 D4): after B1 boots and after every RoboClaw restart (its reset warning) the link writes the
// serial timeout, battery limits and current limits, reads each back, and only then reports settingsOk(). A duty is
// refused until settingsOk(), and a restart of the RoboClaw ends driving. Settings go to the RoboClaw's working
// memory, not its flash.
#pragma once

#include <stddef.h>
#include <stdint.h>

namespace rc {

uint16_t crc16(const uint8_t *data, size_t len, uint16_t crc = 0);

enum Cmd : uint8_t {
  kSetTimeout = 14, kReadTimeout = 15, kVersion = 21, kBattery = 24, kDuty = 34, kPwm = 48, kCurrents = 49,
  kSetBattLimits = 57, kReadBattLimits = 59, kTemp = 82, kStatus = 90, kSetM1Max = 133, kSetM2Max = 134,
  kReadM1Max = 135, kReadM2Max = 136
};

constexpr uint32_t kStatusResetWarning = 0x20000000u;  // manual p. 76

// The serial port, as the link sees it. On B1 it wraps Serial1; in the host tests it is a fake RoboClaw.
struct Port {
  virtual ~Port() = default;
  virtual void write(const uint8_t *data, size_t len) = 0;
  virtual int read() = 0;  // one byte, or -1 when none is waiting
};

// Feature 010 Q3 to Q5, as accepted.
struct Settings {
  uint8_t timeout100ms = 3;       // 0.3 s
  uint16_t battMinDv = 105;       // 10.5 V
  uint16_t battMaxDv = 150;       // 15.0 V
  uint8_t battOffsetDv = 20;      // the RoboClaw's automatic offset, left at its factory 2.0 V
  uint32_t maxCurrent10mA = 1400; // 14 A per motor: both together (28 A) under the 30 A fuse on 12 AWG (D12);
                                  // changed at run time from the FUSE RATING setting (D13)
};

struct Telemetry {
  char version[49] = "";       // e.g. "USB Roboclaw 2x30A v4.4.8" (the trailing "\n" removed)
  uint16_t battDv = 0;         // main battery, 0.1 V
  int16_t m1cA = 0, m2cA = 0;  // motor currents, 10 mA
  int16_t tempDc = 0;          // board temperature, 0.1 degC
  uint32_t status = 0;         // the last status read
  uint32_t statusSeen = 0;     // every status bit seen since boot (warnings clear on read, so they are kept here)
  int16_t pwm1 = 0, pwm2 = 0;  // the RoboClaw's PWM outputs, read on request
  bool haveBatt = false, haveCurrents = false, haveTemp = false, haveStatus = false;
};

struct Counters {
  uint32_t reads = 0;          // good replies (reads and acknowledged writes)
  uint32_t timeouts = 0;       // no complete reply in time
  uint32_t crcErrors = 0;      // a complete reply whose CRC (or acknowledgement) was wrong
  uint32_t resets = 0;         // reset warnings seen (the RoboClaw restarted, or this is B1's first status read)
  uint32_t settingsDone = 0;   // settings written and read back
  uint32_t settingsFailed = 0; // a settings write not acknowledged, or a read-back that did not match
  uint32_t settingsLost = 0;   // checked settings found changed, or the link dropped out: written again
  uint32_t pwmReads = 0;
  uint32_t lastReplyUs = 0, maxReplyUs = 0;
};

struct LinkConfig {
  uint8_t address = 0x80;
  uint32_t slotUs = 20000;          // one request per 20 ms slot
  uint32_t replyTimeoutUs = 10000;  // 115200 baud: the longest reply (version, ~30 bytes) takes under 3 ms
  uint32_t quietUs = 10000;         // after any error: wait, then drop whatever arrived, so the next reply is clean
  uint32_t onlineUs = 1500000;      // online while the last good reply is this recent (E4 is silent up to 1.02 s)
  Settings settings;
};

class Link {
 public:
  explicit Link(const LinkConfig &cfg = LinkConfig()) : cfg_(cfg) {}

  // Call as often as possible. nowUs is a free-running microsecond clock (wraps are handled).
  void poll(uint32_t nowUs, Port &port);

  bool online(uint32_t nowUs) const { return everGood_ && nowUs - lastGoodUs_ < cfg_.onlineUs; }
  bool settingsOk() const { return settingsOk_; }
  const Telemetry &telemetry() const { return tel_; }
  const Counters &counters() const { return cnt_; }
  const Settings &settings() const { return cfg_.settings; }
  uint32_t versionCount() const { return versionCount_; }

  // Duty for both motors, -32767..32767, sent every other slot while driving. Refused (false) until settingsOk().
  bool drive(int16_t m1, int16_t m2);
  // Stop driving: one zero duty is sent at the next slot, then nothing more until drive() again.
  void stop();
  bool driving() const { return driving_; }
  int16_t duty1() const { return duty1_; }
  int16_t duty2() const { return duty2_; }

  // Test support (E4): send nothing at all until nowUs + forUs; then the first request is a PWM read.
  void silence(uint32_t nowUs, uint32_t forUs);
  bool silent(uint32_t nowUs) const { return silentUntilValid_ && (int32_t)(nowUs - silentUntilUs_) < 0; }
  // Read the PWM outputs at the next slot.
  void requestPwm() { pwmRequested_ = true; }

  // A new per-motor current limit (Feature 010 D13: derived from the owner's fuse rating). Refused while driving; the
  // safety settings are written and read back again, and settingsOk() is false until they are.
  bool setCurrentLimit(uint32_t limit10mA);

 private:
  enum class Reply : uint8_t { Fixed, Version, Ack };
  struct Txn {
    uint8_t cmd = 0;
    uint8_t data[8] = {};
    uint8_t dataLen = 0;
    Reply reply = Reply::Fixed;
    uint8_t replyLen = 0;
  };
  bool nextTxn(uint32_t nowUs, Txn &t);
  bool settingsTxn(Txn &t) const;
  void send(uint32_t nowUs, Port &port, const Txn &t);
  void fail(uint32_t nowUs, bool timeout);
  void accept(uint32_t nowUs);
  void settingsMismatch();
  void settingsLost();
  static constexpr uint8_t kVerifyEvery = 25;  // telemetry slots between timeout checks (~0.5..1 s)
  uint8_t verifyTick_ = 0;

  LinkConfig cfg_;
  Telemetry tel_;
  Counters cnt_;
  enum class State { Idle, Waiting, Quiet } state_ = State::Idle;
  Txn txn_;
  uint8_t buf_[56];
  size_t len_ = 0;
  uint32_t sentUs_ = 0, nextSlotUs_ = 0, quietUntilUs_ = 0, lastGoodUs_ = 0, silentUntilUs_ = 0;
  bool slotArmed_ = false, everGood_ = false, needVersion_ = true, silentUntilValid_ = false;
  uint8_t rr_ = 0;
  uint32_t versionCount_ = 0;
  // Settings: step 0..7 (four writes, four read-backs), 8 = done.
  uint8_t settingsStep_ = 0;
  bool settingsOk_ = false, settingsBackoff_ = false;
  bool driving_ = false, zeroPending_ = false, dutyTurn_ = false, pwmRequested_ = false;
  int16_t duty1_ = 0, duty2_ = 0;
};

// E4, the RoboClaw's serial timeout, run by B1 with the MOTORS CONNECTED and the wheels up (with open outputs the
// RoboClaw's current offset reads as regeneration and blocks every decrease, so an open-output E4 is meaningless):
// drive a test duty, go silent for less than the timeout (the output must still be on), drive again, go silent for
// longer (the output must be off), then drive again (the RoboClaw must take commands after a timeout). The current
// guard (abort above 0.5 A) is off by default: the current readings near zero are not trustworthy.
class TimeoutTest {
 public:
  struct Config {
    int16_t duty = 6553;             // 20 %
    uint32_t settleUs = 300000;      // drive this long before each check
    uint32_t shortSilenceUs = 250000;
    uint32_t longSilenceUs = 1000000;  // the timeout (0.3 s) plus the RoboClaw's regen-limited ramp-down
    int16_t onPwm = 3000;            // "on": |PWM| at least this
    int16_t offPwm = 300;            // "off": |PWM| at most this
    int16_t maxCurrentcA = 50;       // 0.5 A: more means a motor is connected (when currentGuard)
    bool currentGuard = false;       // false: record the current instead (the RoboClaw reports 1-2 A with its
                                     // outputs open at 20 %, E4 run 2026-11-22 11:52; the owner's checklist guards)
  };
  enum class Phase { Idle, Drive1, Check1, Silent1, Drive2, Silent2, Drive3, Check3, Passed, Failed };

  TimeoutTest() : TimeoutTest(Config()) {}
  explicit TimeoutTest(const Config &c) : c_(c) {}
  // Starts the test; false (with a reason) if the link is not ready.
  bool start(uint32_t nowUs, Link &link, const char *&why);
  // Call every loop pass. Returns true once when the test ends (passed or failed).
  bool step(uint32_t nowUs, Link &link);
  Phase phase() const { return phase_; }
  bool running() const { return phase_ != Phase::Idle && phase_ != Phase::Passed && phase_ != Phase::Failed; }
  const char *result() const { return result_; }
  int16_t pwmAfterShort() const { return pwmShort_; }
  int16_t pwmAfterLong() const { return pwmLong_; }
  int maxCurrentSeencA() const { return maxSeen_; }
  void configure(const Config &c) { if (!running()) c_ = c; }
  const Config &config() const { return c_; }

 private:
  void finish(Link &link, bool passed, const char *msg);
  Config c_;
  Phase phase_ = Phase::Idle;
  uint32_t at_ = 0, pwmSeen_ = 0;
  int16_t pwmShort_ = 0, pwmLong_ = 0, pwmLong2_ = 0;
  int maxSeen_ = 0;
  char result_[200] = "";
};

}  // namespace rc
