// Feature 010 Steps 3-4: the propulsion core. Pure C++ (no Arduino), host tested.
//
// Turns the driver's input into one duty for both rear motors, under the stop rules of Feature 010 S7 and the
// owner's decisions D9 (the pedal drives in source KID, forward only; the stick in source XBOX), D14 (KID MAX POWER
// caps the pedal, PARENT MAX POWER the stick, both default 20 %) and D11 (RB boosts to BOOST POWER in source XBOX only, while the enable button is held).
//
//   * Nothing drives until ARM, and ARM is refused unless everything below is fine and the throttle is released.
//   * Armed, any fault DISARMS (latched, with the reason): the stop button (in either source, so the parent can stop
//     the kid), the controller link lost (XBOX), the
//     steering loop not running, the RoboClaw not ready (offline or settings unchecked) or reporting an error, the
//     battery out of range, the pedal's signal out of range (KID).
//   * Armed, releasing the enable button (XBOX) or the pedal (KID) gives zero but stays armed.
//   * After ARM and after a source change the output stays zero until the throttle has been released once.
//   * Increases are ramped (risePctPerS); decreases are immediate (the RoboClaw then ramps down by itself).
#pragma once

#include <stdint.h>

namespace drive {

enum class Source : uint8_t { Kid, Xbox };
// The stock shifter (D17): two switches, forward and reverse; neither is neutral, both is a wiring fault.
enum class Gear : uint8_t { Neutral, Forward, Reverse, Fault };
const char *gearName(Gear g);

enum class Reason : uint8_t {
  None, NotArmed, Operator, StopButton, ControllerLost, NoEnableButton, LoopNotRunning, RoboClaw, RoboClawError,
  BatteryLow, BatteryHigh, PedalInvalid, PedalUncalibrated, ThrottleNotReleased, Test, GearFault
};
const char *reasonName(Reason r);

// Feature 010 D13: the per-motor current limit, in amps, for the fuse in the RoboClaw's battery feed. Both motors
// together stay just under the fuse: (fuse - 2) / 2, rounded down, kept within 4..30 A (the 2x30A's continuous rating).
constexpr int kFuseMinA = 10, kFuseMaxA = 60;
int motorLimitForFuse(int fuseA);

struct Settings {
  int maxPct = 20;        // PARENT MAX POWER: caps the stick (XBOX), 5..50 (D9, D14)
  int kidMaxPct = 20;     // KID MAX POWER: caps the pedal (KID), 5..50; a toddler gets less than the parent (D14)
  int boostPct = 100;     // BOOST POWER, 20..100 (D11)
  int pedalLo = 0;        // pedal raw when released (0 and 0: not calibrated)
  int pedalHi = 0;        // pedal raw at full press
  bool shifter = false;   // KID: the stock shifter picks forward / neutral / reverse (D17); false: pedal forward only
                          // (the default until the shifter is wired: phase one runs without it)
};

struct Limits {
  float stickDeadbandPct = 10.0f;   // Q7
  float pedalDeadbandPct = 5.0f;
  float risePctPerS = 40.0f;        // 0 to 20 % in 0.5 s (Q8); 20 to 100 % in 2 s (D11)
  int armMinBattDv = 115;           // Q4: no ARM below 11.5 V
  int battMinDv = 105, battMaxDv = 150;
  uint32_t battLowMs = 1000;        // below the minimum this long (a sag under load is not a stop)
  int pedalMinRaw = 100, pedalMaxRaw = 3995;  // outside: the pedal's wire is open or shorted
  int pedalMinSpan = 300;           // hi - lo at least this, or the pedal counts as not calibrated
  uint32_t rcErrorMask = 0x0000FFFFu;  // RoboClaw status error bits (manual p. 76); warnings are above
};

struct Inputs {
  Source source = Source::Kid;
  bool controllerLinked = false;  // XBOX: the link is up and fresh
  bool enableMapped = true;       // an enable button is mapped (a deadman for driving)
  bool enableHeld = false;
  bool stopPressed = false;       // the mapped stop button, from a fresh controller report (either source)
  bool boostHeld = false;         // RB
  bool boostAllowed = true;       // false when RB is the enable button
  float stickPct = 0;             // the throttle stick, -100 (back) .. +100 (forward)
  int pedalRaw = -1;              // -1: not read yet
  Gear gear = Gear::Neutral;      // the stock shifter, debounced (KID, when Settings::shifter)
  bool loopRunning = false;       // the steering loop is tracking (Tracking or OnTarget)
  bool rcReady = false;           // the RoboClaw is online with its safety settings checked
  bool battKnown = false;
  int battDv = 0;
  uint32_t rcStatus = 0;
};

struct ArmResult {
  bool ok = false;
  const char *msg = "";
};

class Drive {
 public:
  Drive() = default;
  explicit Drive(const Limits &l) : lim_(l) {}

  Settings &settings() { return set_; }
  const Settings &settings() const { return set_; }
  const Limits &limits() const { return lim_; }

  ArmResult arm(uint32_t nowMs, const Inputs &in);
  void disarm(Reason why);

  // Call every control period. Returns the duty for both motors, -32767..32767.
  int16_t step(uint32_t nowMs, const Inputs &in);

  bool armed() const { return armed_; }
  Reason reason() const { return reason_; }
  float outPct() const { return out_; }          // the output, % of full
  float requestPct() const { return request_; }  // what the throttle asks for, % of its travel (after the deadband)
  float capPct() const { return cap_; }
  bool boosting() const { return boosting_; }
  bool waitingForRelease() const { return needRelease_; }

  // The throttle in % of travel (sign: forward +) for a source, after its deadband; pedal -1 when invalid.
  float throttle(const Inputs &in, bool &valid) const;
  bool pedalCalibrated() const;

 private:
  const char *armBlocker(const Inputs &in) const;
  Reason fault(uint32_t nowMs, const Inputs &in);

  Settings set_;
  Limits lim_;
  bool armed_ = false;
  Reason reason_ = Reason::NotArmed;
  float out_ = 0, request_ = 0, cap_ = 0;
  bool boosting_ = false, needRelease_ = false;
  Source armedSource_ = Source::Kid;
  Gear lastGear_ = Gear::Neutral;
  uint32_t lastMs_ = 0, battLowSince_ = 0;
  bool haveLast_ = false, battLowTiming_ = false;
};

}  // namespace drive
