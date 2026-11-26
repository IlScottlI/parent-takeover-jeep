// Feature 010 Step 2: B1's packet serial link to the RoboClaw. See roboclaw.h.
#include "roboclaw.h"

#include <stdio.h>
#include <string.h>

namespace rc {

uint16_t crc16(const uint8_t *data, size_t len, uint16_t crc) {
  for (size_t i = 0; i < len; ++i) {
    crc ^= (uint16_t)((uint16_t)data[i] << 8);
    for (int b = 0; b < 8; ++b) crc = (crc & 0x8000) ? (uint16_t)((crc << 1) ^ 0x1021) : (uint16_t)(crc << 1);
  }
  return crc;
}

static uint16_t be16(const uint8_t *p) { return (uint16_t)((p[0] << 8) | p[1]); }
static uint32_t be32(const uint8_t *p) {
  return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) | ((uint32_t)p[2] << 8) | p[3];
}
static uint8_t *put16(uint8_t *p, uint16_t v) { p[0] = (uint8_t)(v >> 8); p[1] = (uint8_t)v; return p + 2; }
static uint8_t *put32(uint8_t *p, uint32_t v) { return put16(put16(p, (uint16_t)(v >> 16)), (uint16_t)v); }
static int abs16(int16_t v) { return v < 0 ? -(int)v : (int)v; }
static bool near(uint32_t got, uint32_t want, uint32_t tol) { return got + tol >= want && got <= want + tol; }

// ---------------------------------------------------------------- Link

bool Link::drive(int16_t m1, int16_t m2) {
  if (!settingsOk_) return false;
  duty1_ = m1;
  duty2_ = m2;
  driving_ = true;
  zeroPending_ = false;
  return true;
}

bool Link::setCurrentLimit(uint32_t limit10mA) {
  if (driving_) return false;
  if (limit10mA == cfg_.settings.maxCurrent10mA) return true;
  cfg_.settings.maxCurrent10mA = limit10mA;
  settingsStep_ = 0;  // write all the settings again, then read them back
  settingsOk_ = false;
  return true;
}

void Link::stop() {
  if (driving_ || duty1_ || duty2_) zeroPending_ = true;
  driving_ = false;
  duty1_ = duty2_ = 0;
}

void Link::silence(uint32_t nowUs, uint32_t forUs) {
  silentUntilUs_ = nowUs + forUs;
  silentUntilValid_ = true;
  pwmRequested_ = true;  // the first request after the silence reads the outputs
}

bool Link::settingsTxn(Txn &t) const {
  const Settings &s = cfg_.settings;
  t = Txn();
  switch (settingsStep_) {
    case 0: t.cmd = kSetTimeout; t.data[0] = s.timeout100ms; t.dataLen = 1; t.reply = Reply::Ack; return true;
    case 1: {
      uint8_t *p = put16(put16(t.data, s.battMinDv), s.battMaxDv);
      *p = s.battOffsetDv;
      t.cmd = kSetBattLimits; t.dataLen = 5; t.reply = Reply::Ack;
      return true;
    }
    // 133/134 take the maximum AND a second value (8 bytes) on firmware v4.4.8: the 4-byte form in manual Rev 6.0
    // gets no reply (found on the owner's unit over USB, 2026-11-22). The second value is the regen limit ("Max Regen",
    // manual p. 23): 0 allowed no regenerative current at all, so any negative reading raised over-regen and the
    // RoboClaw clamped the output on and off (the jerking of 2026-11-22 15:00). The factory sets it equal to the
    // current limit, and so does B1 now.
    case 2: put32(put32(t.data, s.maxCurrent10mA), s.maxCurrent10mA); t.cmd = kSetM1Max; t.dataLen = 8; t.reply = Reply::Ack; return true;
    case 3: put32(put32(t.data, s.maxCurrent10mA), s.maxCurrent10mA); t.cmd = kSetM2Max; t.dataLen = 8; t.reply = Reply::Ack; return true;
    case 4: t.cmd = kReadTimeout; t.replyLen = 1; return true;
    case 5: t.cmd = kReadBattLimits; t.replyLen = 5; return true;
    case 6: t.cmd = kReadM1Max; t.replyLen = 8; return true;
    case 7: t.cmd = kReadM2Max; t.replyLen = 8; return true;
    default: return false;
  }
}

bool Link::nextTxn(uint32_t nowUs, Txn &t) {
  if (silent(nowUs)) return false;
  silentUntilValid_ = false;
  t = Txn();
  if (pwmRequested_) {
    t.cmd = kPwm; t.replyLen = 4;
    return true;
  }
  if (needVersion_) {
    t.cmd = kVersion; t.reply = Reply::Version;
    return true;
  }
  if (settingsStep_ < 8 && !settingsBackoff_) return settingsTxn(t);
  settingsBackoff_ = false;  // a settings request failed: one telemetry read, then try it again
  // Every other slot is a duty command once the settings are checked: the duty while driving, otherwise zero. The
  // RoboClaw's serial timeout counts only motor commands (reads do not reset it, found 2026-11-22), so B1 keeps
  // sending zero while it is alive; the timeout then fires only when B1 stops talking.
  if (zeroPending_ || (settingsOk_ && (dutyTurn_ = !dutyTurn_))) {
    put16(put16(t.data, (uint16_t)duty1_), (uint16_t)duty2_);
    t.cmd = kDuty; t.dataLen = 4; t.reply = Reply::Ack;
    return true;
  }
  if (settingsOk_ && ++verifyTick_ >= kVerifyEvery) {
    // Re-check the serial timeout about once a second: a power-cycled RoboClaw came back with factory settings and
    // no reset warning (owner's unit, 2026-11-22 12:00), so the reset bit alone cannot be trusted.
    verifyTick_ = 0;
    t.cmd = kReadTimeout; t.replyLen = 1;
    return true;
  }
  static const uint8_t order[] = {kBattery, kCurrents, kTemp, kStatus};
  static const uint8_t lens[] = {2, 4, 2, 4};
  t.cmd = order[rr_];
  t.replyLen = lens[rr_];
  rr_ = (uint8_t)((rr_ + 1) % 4);
  return true;
}

void Link::send(uint32_t nowUs, Port &port, const Txn &t) {
  uint8_t pkt[2 + sizeof t.data + 2] = {cfg_.address, t.cmd};
  size_t n = 2;
  memcpy(pkt + 2, t.data, t.dataLen);
  n += t.dataLen;
  if (t.reply == Reply::Ack) {  // writes carry a CRC; reads are [address, command] (manual p. 64)
    put16(pkt + n, crc16(pkt, n));
    n += 2;
  }
  txn_ = t;
  len_ = 0;
  port.write(pkt, n);
  sentUs_ = nowUs;
  state_ = State::Waiting;
}

void Link::fail(uint32_t nowUs, bool timeout) {
  if (timeout) ++cnt_.timeouts;
  else ++cnt_.crcErrors;
  if (settingsStep_ < 8 && txn_.cmd != kPwm && txn_.cmd != kVersion) {
    bool settingsTxn = txn_.cmd == kSetTimeout || txn_.cmd == kSetBattLimits || txn_.cmd == kSetM1Max ||
                       txn_.cmd == kSetM2Max || txn_.cmd == kReadTimeout || txn_.cmd == kReadBattLimits ||
                       txn_.cmd == kReadM1Max || txn_.cmd == kReadM2Max;
    if (settingsTxn) {
      ++cnt_.settingsFailed;
      settingsBackoff_ = true;
    }
  }
  state_ = State::Quiet;
  quietUntilUs_ = nowUs + cfg_.quietUs;
}

void Link::settingsMismatch() {
  ++cnt_.settingsFailed;
  settingsStep_ = 0;  // write them all again, after one telemetry read
  settingsOk_ = false;
  settingsBackoff_ = true;
}

void Link::settingsLost() {
  ++cnt_.settingsLost;
  settingsStep_ = 0;
  settingsOk_ = false;
  needVersion_ = true;
  if (driving_ || duty1_ || duty2_) zeroPending_ = true;
  driving_ = false;
  duty1_ = duty2_ = 0;
}

void Link::accept(uint32_t nowUs) {
  const uint8_t *d = buf_;
  const Settings &s = cfg_.settings;
  switch (txn_.cmd) {
    case kVersion: {
      size_t n = len_ - 2;
      size_t k = 0;
      for (; k < n && k < sizeof tel_.version - 1 && d[k] != '\n' && d[k] != '\0'; ++k) tel_.version[k] = (char)d[k];
      tel_.version[k] = '\0';
      needVersion_ = false;
      ++versionCount_;
      break;
    }
    case kBattery: tel_.battDv = be16(d); tel_.haveBatt = true; break;
    case kCurrents:
      tel_.m1cA = (int16_t)be16(d);
      tel_.m2cA = (int16_t)be16(d + 2);
      tel_.haveCurrents = true;
      break;
    case kTemp: tel_.tempDc = (int16_t)be16(d); tel_.haveTemp = true; break;
    case kPwm:
      tel_.pwm1 = (int16_t)be16(d);
      tel_.pwm2 = (int16_t)be16(d + 2);
      pwmRequested_ = false;
      ++cnt_.pwmReads;
      break;
    case kStatus:
      tel_.status = be32(d);
      tel_.statusSeen |= tel_.status;
      tel_.haveStatus = true;
      if (tel_.status & kStatusResetWarning) {  // the RoboClaw restarted: its working settings are gone
        ++cnt_.resets;
        needVersion_ = true;
        settingsStep_ = 0;
        settingsOk_ = false;
        driving_ = false;
        duty1_ = duty2_ = 0;
      }
      break;
    case kSetTimeout:
    case kSetBattLimits:
    case kSetM1Max:
    case kSetM2Max: ++settingsStep_; break;
    case kReadTimeout:
      if (settingsStep_ >= 8) {  // the periodic check
        if (d[0] != s.timeout100ms) settingsLost();
      } else if (d[0] == s.timeout100ms) {
        ++settingsStep_;
      } else {
        settingsMismatch();
      }
      break;
    case kReadBattLimits:
      // The RoboClaw stores the limits one step low (10.5 V reads back 10.4 V on the owner's unit): within 0.2 V.
      if (near(be16(d), s.battMinDv, 2) && near(be16(d + 2), s.battMaxDv, 2) && d[4] == s.battOffsetDv) ++settingsStep_;
      else settingsMismatch();
      break;
    case kReadM1Max:
    case kReadM2Max:
      if (near(be32(d), s.maxCurrent10mA, 20) && near(be32(d + 4), s.maxCurrent10mA, 20)) {  // limit and regen limit
        if (++settingsStep_ == 8) {
          settingsOk_ = true;
          ++cnt_.settingsDone;
        }
      } else {
        settingsMismatch();
      }
      break;
    case kDuty:
      if (!driving_ && be16(txn_.data) == 0 && be16(txn_.data + 2) == 0) zeroPending_ = false;
      break;
  }
  ++cnt_.reads;
  cnt_.lastReplyUs = nowUs - sentUs_;
  if (cnt_.lastReplyUs > cnt_.maxReplyUs) cnt_.maxReplyUs = cnt_.lastReplyUs;
  lastGoodUs_ = nowUs;
  everGood_ = true;
  state_ = State::Idle;
}

void Link::poll(uint32_t nowUs, Port &port) {
  if (!slotArmed_) {
    nextSlotUs_ = nowUs;
    slotArmed_ = true;
  }
  // A dropout may be a RoboClaw power cycle (factory settings, maybe no reset warning): settings are unknown.
  if (settingsOk_ && !online(nowUs)) settingsLost();
  switch (state_) {
    case State::Quiet:
      if ((int32_t)(nowUs - quietUntilUs_) < 0) return;
      while (port.read() >= 0) {
      }  // drop a late or broken reply
      state_ = State::Idle;
      [[fallthrough]];
    case State::Idle: {
      if ((int32_t)(nowUs - nextSlotUs_) < 0) return;
      Txn t;
      if (!nextTxn(nowUs, t)) return;  // silent (E4)
      while (port.read() >= 0) {
      }  // nothing is owed to us: anything waiting is noise
      nextSlotUs_ += cfg_.slotUs;
      if ((int32_t)(nowUs - nextSlotUs_) >= 0) nextSlotUs_ = nowUs + cfg_.slotUs;  // fell behind: don't burst
      send(nowUs, port, t);
      return;
    }
    case State::Waiting:
      break;
  }
  int b;
  while ((b = port.read()) >= 0) {
    if (len_ < sizeof buf_) buf_[len_++] = (uint8_t)b;
    bool complete = false;
    if (txn_.reply == Reply::Ack) {
      if (buf_[0] == 0xFF) accept(nowUs);
      else fail(nowUs, false);
      return;
    }
    if (txn_.reply == Reply::Fixed) {
      complete = len_ == (size_t)txn_.replyLen + 2;
    } else {  // version: the string ends with "\0", then two CRC bytes
      const void *z = memchr(buf_, 0, len_ > 2 ? len_ - 2 : 0);
      complete = z != nullptr && len_ == (size_t)((const uint8_t *)z - buf_) + 3;
      if (!complete && len_ >= 48 + 2) {
        fail(nowUs, false);  // longer than the manual allows
        return;
      }
    }
    if (complete) {
      const uint8_t req[2] = {cfg_.address, txn_.cmd};
      uint16_t crc = crc16(buf_, len_ - 2, crc16(req, 2));
      if (crc == be16(buf_ + len_ - 2)) accept(nowUs);
      else fail(nowUs, false);
      return;
    }
  }
  if (nowUs - sentUs_ >= cfg_.replyTimeoutUs) fail(nowUs, true);
}

// ---------------------------------------------------------------- TimeoutTest (E4)

bool TimeoutTest::start(uint32_t nowUs, Link &link, const char *&why) {
  if (running()) { why = "the E4 test is already running"; return false; }
  if (!link.online(nowUs)) { why = "the RoboClaw is not answering"; return false; }
  if (!link.settingsOk()) { why = "the RoboClaw's safety settings are not written and checked yet"; return false; }
  if (link.driving()) { why = "the motors are already being driven"; return false; }
  if (!link.drive(c_.duty, c_.duty)) { why = "the link refused the test duty"; return false; }
  pwmShort_ = pwmLong_ = pwmLong2_ = 0;
  maxSeen_ = 0;
  result_[0] = 0;
  phase_ = Phase::Drive1;
  at_ = nowUs;
  return true;
}

void TimeoutTest::finish(Link &link, bool passed, const char *msg) {
  link.stop();
  snprintf(result_, sizeof result_, "%s", msg);
  phase_ = passed ? Phase::Passed : Phase::Failed;
}

bool TimeoutTest::step(uint32_t nowUs, Link &link) {
  if (!running()) return false;
  const Telemetry &tel = link.telemetry();
  bool driveCheck = phase_ == Phase::Drive1 || phase_ == Phase::Check1 || phase_ == Phase::Drive2;
  if (driveCheck) {
    if (!link.online(nowUs) || !link.settingsOk() || !link.driving()) {
      finish(link, false, "FAILED: the link or the RoboClaw's settings were lost during the test");
      return true;
    }
    if (tel.haveCurrents) {
      if (abs16(tel.m1cA) > maxSeen_) maxSeen_ = abs16(tel.m1cA);
      if (abs16(tel.m2cA) > maxSeen_) maxSeen_ = abs16(tel.m2cA);
    }
    if (c_.currentGuard && tel.haveCurrents && (abs16(tel.m1cA) > c_.maxCurrentcA || abs16(tel.m2cA) > c_.maxCurrentcA)) {
      char m[200];
      snprintf(m, sizeof m, "ABORTED: motor current %.2f / %.2f A, so a motor is connected; E4 runs with them off",
               tel.m1cA / 100.0, tel.m2cA / 100.0);
      finish(link, false, m);
      return true;
    }
  }
  switch (phase_) {
    case Phase::Drive1:
      if (nowUs - at_ >= c_.settleUs) {
        pwmSeen_ = link.counters().pwmReads;
        link.requestPwm();
        phase_ = Phase::Check1;
      }
      return false;
    case Phase::Check1:
      if (link.counters().pwmReads == pwmSeen_) return false;
      if (abs16(tel.pwm1) < c_.onPwm || abs16(tel.pwm2) < c_.onPwm) {
        finish(link, false, "FAILED: the test duty did not reach the RoboClaw's outputs");
        return true;
      }
      pwmSeen_ = link.counters().pwmReads;
      link.silence(nowUs, c_.shortSilenceUs);
      phase_ = Phase::Silent1;
      return false;
    case Phase::Silent1:
    case Phase::Silent2:
      if (link.counters().pwmReads == pwmSeen_) return false;  // the first read after the silence
      if (phase_ == Phase::Silent1) {
        pwmShort_ = tel.pwm1;
        if (abs16(tel.pwm1) < c_.onPwm || abs16(tel.pwm2) < c_.onPwm) {
          finish(link, false, "FAILED: the outputs stopped during the short silence (timeout shorter than set?)");
          return true;
        }
        phase_ = Phase::Drive2;
        at_ = nowUs;
        return false;
      }
      pwmLong_ = tel.pwm1;
      pwmLong2_ = tel.pwm2;
      if (abs16(tel.pwm1) <= c_.offPwm && abs16(tel.pwm2) <= c_.offPwm) {
        phase_ = Phase::Drive3;  // stopped by the timeout: does the RoboClaw take commands again?
        at_ = nowUs;
        return false;
      } else {
        char m[200];
        snprintf(m, sizeof m, "FAILED: the outputs were still on after %lu ms silent (PWM %d / %d; after %lu ms: %d); the "
                 "serial timeout did not stop them", (unsigned long)(c_.longSilenceUs / 1000), tel.pwm1, tel.pwm2,
                 (unsigned long)(c_.shortSilenceUs / 1000), pwmShort_);
        finish(link, false, m);
      }
      return true;
    case Phase::Drive2:
      if (nowUs - at_ >= c_.settleUs) {
        pwmSeen_ = link.counters().pwmReads;
        link.silence(nowUs, c_.longSilenceUs);
        phase_ = Phase::Silent2;
      }
      return false;
    case Phase::Drive3:
      if (!link.online(nowUs) || !link.settingsOk() || !link.driving()) {
        finish(link, false, "FAILED: the link or the settings were lost after the timeout");
        return true;
      }
      if (nowUs - at_ >= c_.settleUs) {
        pwmSeen_ = link.counters().pwmReads;
        link.requestPwm();
        phase_ = Phase::Check3;
      }
      return false;
    case Phase::Check3: {
      if (link.counters().pwmReads == pwmSeen_) return false;
      char m[200];
      bool recovered = abs16(tel.pwm1) >= c_.onPwm && abs16(tel.pwm2) >= c_.onPwm;
      snprintf(m, sizeof m, "%s: on after %lu ms silent (PWM %d), stopped by the timeout after %lu ms silent (PWM %d / %d), "
               "%s (PWM %d / %d)", recovered ? "PASSED" : "FAILED", (unsigned long)(c_.shortSilenceUs / 1000), pwmShort_,
               (unsigned long)(c_.longSilenceUs / 1000), pwmLong_, pwmLong2_,
               recovered ? "drives again afterwards" : "but IGNORES commands afterwards (latched)", tel.pwm1, tel.pwm2);
      finish(link, recovered, m);
      return true;
    }
    default:
      return false;
  }
}

}  // namespace rc
