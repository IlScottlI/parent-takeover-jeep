// Feature 010 Steps 3-4: the propulsion core. See drive.h.
#include "drive.h"

namespace drive {

const char *gearName(Gear g) {
  switch (g) {
    case Gear::Neutral: return "N";
    case Gear::Forward: return "F";
    case Gear::Reverse: return "R";
    case Gear::Fault: return "X";
  }
  return "?";
}

const char *reasonName(Reason r) {
  switch (r) {
    case Reason::None: return "-";
    case Reason::NotArmed: return "NOT_ARMED";
    case Reason::Operator: return "OPERATOR";
    case Reason::StopButton: return "STOP_BUTTON";
    case Reason::ControllerLost: return "CONTROLLER_LOST";
    case Reason::NoEnableButton: return "NO_ENABLE_BUTTON";
    case Reason::LoopNotRunning: return "STEERING_NOT_RUNNING";
    case Reason::RoboClaw: return "ROBOCLAW_NOT_READY";
    case Reason::RoboClawError: return "ROBOCLAW_ERROR";
    case Reason::BatteryLow: return "BATTERY_LOW";
    case Reason::BatteryHigh: return "BATTERY_HIGH";
    case Reason::PedalInvalid: return "PEDAL_SIGNAL";
    case Reason::PedalUncalibrated: return "PEDAL_NOT_CALIBRATED";
    case Reason::ThrottleNotReleased: return "RELEASE_THROTTLE";
    case Reason::Test: return "TEST";
    case Reason::GearFault: return "SHIFTER_FAULT";
  }
  return "?";
}

int motorLimitForFuse(int fuseA) {
  int a = (fuseA - 2) / 2;
  return a < 4 ? 4 : a > 30 ? 30 : a;
}

bool Drive::pedalCalibrated() const {
  return set_.pedalHi - set_.pedalLo >= lim_.pedalMinSpan && set_.pedalLo >= lim_.pedalMinRaw &&
         set_.pedalHi <= lim_.pedalMaxRaw;
}

float Drive::throttle(const Inputs &in, bool &valid) const {
  valid = true;
  if (in.source == Source::Xbox) {
    if (!in.enableHeld) return 0;
    float s = in.stickPct > 100 ? 100 : in.stickPct < -100 ? -100 : in.stickPct;
    float mag = s < 0 ? -s : s;
    if (mag <= lim_.stickDeadbandPct) return 0;
    float pct = (mag - lim_.stickDeadbandPct) * 100.0f / (100.0f - lim_.stickDeadbandPct);
    return s < 0 ? -pct : pct;
  }
  // KID: the pedal, forward only.
  if (!pedalCalibrated() || in.pedalRaw < lim_.pedalMinRaw || in.pedalRaw > lim_.pedalMaxRaw) {
    valid = false;
    return 0;
  }
  float pct = (float)(in.pedalRaw - set_.pedalLo) * 100.0f / (float)(set_.pedalHi - set_.pedalLo);
  if (pct > 100) pct = 100;
  if (pct <= lim_.pedalDeadbandPct) return 0;
  pct = (pct - lim_.pedalDeadbandPct) * 100.0f / (100.0f - lim_.pedalDeadbandPct);
  if (!set_.shifter) return pct;  // no shifter: forward only (D9)
  return in.gear == Gear::Forward ? pct : in.gear == Gear::Reverse ? -pct : 0;  // neutral or fault: nothing (D17)
}

const char *Drive::armBlocker(const Inputs &in) const {
  if (!in.rcReady) return "the RoboClaw is not ready (offline, or its safety settings are not checked)";
  if (in.rcStatus & lim_.rcErrorMask) return "the RoboClaw reports an error";
  if (!in.battKnown) return "the battery voltage is not known yet";
  if (in.battDv < lim_.armMinBattDv) return "the battery is below 11.5 V";
  if (in.battDv > lim_.battMaxDv) return "the battery is above 15.0 V";
  if (!in.loopRunning) return "the steering loop is not running: START it first";
  if (in.source == Source::Xbox) {
    if (!in.controllerLinked) return "the Xbox controller is not connected";
    if (!in.enableMapped) return "no enable button is mapped: driving needs one held";
  } else {
    if (!pedalCalibrated()) return "the pedal is not calibrated (PEDAL tab: SET RELEASED and SET FULL)";
    bool valid;
    throttle(in, valid);
    if (!valid) return "the pedal's signal is out of range";
    if (set_.shifter && in.gear == Gear::Fault) return "the shifter reads forward and reverse at once: check its wiring";
  }
  bool valid;
  if (throttle(in, valid) != 0) return in.source == Source::Xbox ? "release the stick first" : "release the pedal first";
  return nullptr;
}

ArmResult Drive::arm(uint32_t nowMs, const Inputs &in) {
  ArmResult r;
  if (armed_) {
    r.ok = true;
    r.msg = "already armed";
    return r;
  }
  if (const char *why = armBlocker(in)) {
    r.msg = why;
    return r;
  }
  armed_ = true;
  reason_ = Reason::None;
  armedSource_ = in.source;
  lastGear_ = in.gear;
  needRelease_ = false;
  out_ = 0;
  lastMs_ = nowMs;
  haveLast_ = true;
  battLowTiming_ = false;
  r.ok = true;
  r.msg = in.source == Source::Xbox ? "ARMED: hold the enable button and push the stick" : "ARMED: the pedal drives";
  return r;
}

void Drive::disarm(Reason why) {
  armed_ = false;
  reason_ = why;
  out_ = 0;
  boosting_ = false;
  needRelease_ = false;
}

Reason Drive::fault(uint32_t nowMs, const Inputs &in) {
  if (!in.rcReady) return Reason::RoboClaw;
  if (in.rcStatus & lim_.rcErrorMask) return Reason::RoboClawError;
  if (in.battKnown && in.battDv > lim_.battMaxDv) return Reason::BatteryHigh;
  if (in.battKnown && in.battDv < lim_.battMinDv) {
    if (!battLowTiming_) {
      battLowTiming_ = true;
      battLowSince_ = nowMs;
    }
    if (nowMs - battLowSince_ >= lim_.battLowMs) return Reason::BatteryLow;
  } else {
    battLowTiming_ = false;
  }
  if (!in.loopRunning) return Reason::LoopNotRunning;
  if (in.stopPressed) return Reason::StopButton;  // in either source: the parent can always stop the kid
  if (in.source == Source::Xbox) {
    if (!in.controllerLinked) return Reason::ControllerLost;
    if (!in.enableMapped) return Reason::NoEnableButton;
  } else {
    bool valid;
    throttle(in, valid);
    if (!valid) return pedalCalibrated() ? Reason::PedalInvalid : Reason::PedalUncalibrated;
    if (set_.shifter && in.gear == Gear::Fault) return Reason::GearFault;
  }
  return Reason::None;
}

int16_t Drive::step(uint32_t nowMs, const Inputs &in) {
  float dt = haveLast_ ? (float)(nowMs - lastMs_) / 1000.0f : 0.0f;
  if (dt > 0.1f) dt = 0.1f;  // a stall in the caller never turns into a jump
  lastMs_ = nowMs;
  haveLast_ = true;
  bool valid;
  float req = throttle(in, valid);
  request_ = req;
  boosting_ = false;
  cap_ = (float)(in.source == Source::Kid ? set_.kidMaxPct : set_.maxPct);
  if (!armed_) {
    out_ = 0;
    return 0;
  }
  Reason f = fault(nowMs, in);
  if (f != Reason::None) {
    disarm(f);
    return 0;
  }
  if (in.source != armedSource_) {  // a change of source: zero until the new source's throttle is released
    armedSource_ = in.source;
    needRelease_ = true;
  }
  if (in.gear != lastGear_) {  // a shift (D17): zero until the pedal is released, so a shift never jerks the Jeep
    lastGear_ = in.gear;
    if (in.source == Source::Kid && set_.shifter) needRelease_ = true;
  }
  if (needRelease_) {
    if (req == 0) needRelease_ = false;
    out_ = 0;
    return 0;
  }
  if (in.source == Source::Xbox && in.boostHeld && in.boostAllowed && in.enableHeld && set_.boostPct > set_.maxPct) {
    boosting_ = true;
    cap_ = (float)set_.boostPct;
  }
  float target = req * cap_ / 100.0f;
  if (in.source == Source::Kid && target < 0 && !(set_.shifter && in.gear == Gear::Reverse)) target = 0;
  // Decreases (toward zero, or any change of direction) are immediate; increases are ramped.
  if ((out_ > 0 && target < out_) || (out_ < 0 && target > out_)) {
    out_ = ((out_ > 0 && target < 0) || (out_ < 0 && target > 0)) ? 0 : target;
  } else {
    float room = target - out_;
    float maxStep = lim_.risePctPerS * dt;
    if (room > maxStep) room = maxStep;
    if (room < -maxStep) room = -maxStep;
    out_ += room;
  }
  float duty = out_ * 32767.0f / 100.0f;
  if (duty > 32767) duty = 32767;
  if (duty < -32767) duty = -32767;
  return (int16_t)(duty < 0 ? duty - 0.5f : duty + 0.5f);
}

}  // namespace drive
