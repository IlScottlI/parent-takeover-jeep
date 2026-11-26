// Feature 007 bench steering loop core: the lower potentiometer closes the loop.
//
// Framework-free (no Arduino, ESP-IDF or FreeRTOS headers), so the host tests in
// experiments/steer-loop/test/host/ prove it on the workstation. B1's firmware feeds it
// the two potentiometer readings every control period and sends the pulse it asks for.
//
// The servo (DSServo DS51150) is a position servo: a pulse width is a horn position. The
// loop is an integrator around it: while requested (upper) and actual (lower) disagree by
// more than the tolerance, the pulse moves toward the side that reduces the error, faster
// for a larger error; once they agree within the tolerance, the pulse stops changing and
// the servo holds. A wider restart tolerance (hysteresis) keeps it from hunting.
//
// Every fault holds the last pulse (R13: never toward center). Nothing here starts on its
// own: the loop runs only after an explicit start, and a reset always comes up OFF.
//
// Stall protection (TP-010 R5, the servo on the Jeep's worn plastic linkage): while the loop
// pushes one way, it counts how far the pulse has advanced since the wheels last moved that
// way. The first slackUs after a new push direction is slack, never a stall. Beyond that, a
// further stallPushUs, or stallMs at the window end or after the slack, without the wheels
// moving stallMoveCounts toward the request (on the lower pot's reading smoothed over
// stallFilterMs, so that sensor noise neither fakes movement nor releases a stall: owner,
// 2026-11-21, a worn plastic linkage with play and a reading that wanders +-10 counts), is a
// stall: the pulse goes back reliefUs past where
// the wheels last moved, never past where the push began (relieving the force, not a move
// toward center: the wheels stay where they are held) and the loop stops pushing that
// way. It keeps running: steering the other way is free at once, and the block clears as
// soon as the request is on the other side of the wheels. The request itself is clamped to
// reqLimitPct, so the loop never aims at a lock.
//
// Manual jog (MANUAL state): the operator moves the servo in small steps instead of forcing
// the wheels by hand, to straighten them or to find the locks for calibration. The first jog
// from OFF starts the pulse where the servo already is, estimated from the lower pot's raw
// reading (straightRaw at centerUs, countsPerUs: the servo-to-sensor relation measured in R5.5,
// which does not move with a recalibration), so nothing jumps. START from OFF does the same
// (owner's calibration #10 put its center 92 counts from straightRaw). Jogging needs a
// calibration and stays jogLockMarginCounts inside its locks: the locks are found by hand with
// the servo's fuse out (it then turns freely), and the jog is for recentering and fine work
// (owner, 2026-11-21). When the wheels stop following the jogs (after the
// slack, only until the wheels first move that way, a further manualStallUs without
// manualMoveCounts of movement, checked once the servo has settled) that is a STOP: B1 eases
// off reliefUs past where the wheels last moved and refuses further full jogs that way
// (reason STALL). At a stop, 5 us NUDGES that way are allowed, up to manualNudgeUs past where
// the wheels last moved, each answered with a WARNING; if a nudge moves the wheels it was play
// and the stop clears; nudgeIdleMs after the last nudge without movement B1 eases off again,
// so nothing is left straining. Jogs the other way are always free. However fast the taps,
// the pulse never runs more than slack + manualStallUs + manualAheadUs past the wheels. The
// jog range, manualMarginUs past the loop's window, is the last backup (a jog past it is
// shortened to it). START from MANUAL continues from the current pulse, as from HOLD.
// (Owner, 2026-11-21: a warn-only build let the servo strain at the right lock for over a
// minute; back to stopping, with a bounded nudge.)
#pragma once

#include <stdint.h>

namespace steer {

static const int32_t kFullScale = 4095;
// The steering speed the operator may set (the pulse speed limit, D28): every value in this range was tried in
// simulation on the refitted horn with the measured and a worn play.
static const int32_t kSpeedMinUsPerS = 100, kSpeedMaxUsPerS = 2000;  // D30: 1200 with gain 16; D32: 2000
// The steering travel the operator may set (the request limit, % of the calibrated half range, D29).
static const int32_t kTravelMinPct = 20, kTravelMaxPct = 100;
// The pulse window's ends the operator may set (D33), each as us of pulse from centerUs toward that side, so a larger
// value is more travel that way. Re-set them after the suspension, the horn or the linkage changes.
static const int32_t kEndReachMinUs = 100, kEndReachMaxUs = 500;

// One potentiometer's left, center and right captures, raw ADC counts.
struct Cal {
  int32_t left = 0, center = 0, right = 0;
};

// Same rules as the bench calibration service (tools/bench/benchmath.py): strict order,
// span at least minSpanPct of full scale, center at least marginPct of the span from
// either end. Returns nullptr when valid, else the failed rule.
const char *calProblem(const Cal &c, float minSpanPct = 5.0f, float marginPct = 25.0f);

// Feature 010 D26: B1's supplies, each through a 2:1 divider (10 kOhm / 10 kOhm): 3.3 V on GPIO7 (the pots' supply),
// 5 V on GPIO5 (the pedal's). A reading outside -25 % / +15 % of nominal is not a supply (no divider fitted, or an
// unconnected pin floating): no correction and no guard, so a floating pin can never scale the pedal or the pots.
constexpr float kRailNominalMv = 3300.0f, kFiveNominalMv = 5000.0f;
constexpr float kRailLowMv = 3150.0f, kRailOkMv = 3200.0f;  // steering refused / held below; back above to start
inline bool supplyPlausible(float pinMv, float nominalMv) {
  float v = 2.0f * pinMv;
  return v >= 0.75f * nominalMv && v <= 1.15f * nominalMv;
}
// The factor that brings a reading taken on this supply to what it would be on the nominal supply (1 if implausible).
inline float supplyScale(float pinMv, float nominalMv) {
  return supplyPlausible(pinMv, nominalMv) ? nominalMv / (2.0f * pinMv) : 1.0f;
}

// Percent of the calibrated range: -100 at left, 0 at center, +100 at right, piecewise
// linear, unclamped beyond the captured ends.
float position(const Cal &c, float raw);

// Feature 010 D28: a reading is in band while it lies no further past either captured end than marginPct percent
// of the calibrated full span (left to right). Counted in raw counts, so the band is the same width on both sides
// and does not narrow when only the center is recaptured. Before D28 the margin was a percentage of each half range:
// on 2026-11-23 a center recapture shrank the left half to 259 counts, the margin to 52, and the wheels at the left
// lock (up to 2461 with left captured at 2340) tripped LOWER_INVALID four times.
bool inBand(const Cal &c, float raw, float marginPct);

struct Config {
  int32_t centerUs = 1500;        // pulse at start from OFF (bench: horn free)
  int32_t servoCenterUs = 1500;   // CENTER (fitting the horn): the servo's own center, from its listing
  int32_t minUs = 1100;           // bench window, inside any standard servo's range
  int32_t maxUs = 1900;
  int32_t dir = +1;               // +1: a longer pulse steers right
  // Percent of the calibrated half range. On the Jeep (Feature 007 D16) the wheels turn about
  // 13 degrees each way, so 1 percent is about 0.13 degree and about 2 ADC counts.
  float stopTolPct = 4.0f;        // |error| at or below this: ON TARGET, pulse stops changing (about 0.5 degree)
  float startTolPct = 8.0f;       // |error| above this: tracking again (about 1 degree)
  float settleRateUsPerS = 300.0f;  // after a recentering start: the speed limit until first on target (D23)
  float gainUsPerSPerPct = 8.0f;  // pulse speed per percent of error
  float minRateUsPerS = 20.0f;    // so a small error still finishes
  float maxRateUsPerS = 150.0f;
  float armCenterPct = 15.0f;     // starting from OFF: both pots within this of center (about 2 degrees)
  float bandMarginPct = 20.0f;    // D28: past a captured end by more than this % of the full span: sensor invalid
  float maxStepPts = 60.0f;       // position change between control periods, percent points (the range is 200)
  uint8_t medianOf = 5;           // D31: each pot reading is the median of the last this many control periods (1..5), so
                                  // a worn track's short spikes never reach the checks or the loop
  uint8_t invalidPeriods = 3;     // D31: the median must be beyond the band this many periods in a row to be a fault
                                  // (a broken wire: held about 50 ms after it breaks, the servo not moved meanwhile)
  uint32_t linkTimeoutMs = 1000;  // no line from the bench service this long: hold
  bool progressCheck = false;     // hold when tracking makes no progress (superseded by stallCheck on the linkage)
  uint32_t progressMs = 1500;
  float progressMinPct = 2.0f;
  float reqLimitPct = 100.0f;     // the request is clamped to this; below 100 the loop never aims at a lock
  bool stallCheck = false;        // sensor-based stall protection (see above)
  float slackUs = 60.0f;          // pulse travel after a new push direction that is slack, never a stall; only until
                                  // the wheels first move that way (then only stallPushUs applies)
  float stallPushUs = 60.0f;      // further pulse travel without wheel movement: a stall
  uint32_t stallMs = 1000;        // or this long past the slack, or at the window end, without movement
  float stallMovePct = 3.0f;      // (unused since D26; kept for older configs)
  float stallMoveCounts = 12.0f;  // smoothed lower-pot movement toward the request that counts as moving
  // Feature 010 D25, after two boards died with the servo pushing at a lock: guards that do not trust the sensors.
  uint32_t endHoldMs = 2000;      // tracking with the pulse at a window end this long, whatever the sensors say: ease off
  float noiseCounts = 150.0f;     // a pot's spread within one control period above this is noisy (healthy: about 40)
  uint8_t noiseMax = 10;          // noisy periods among the last 50 that make the sensor unreliable: ease off, HOLD
  uint32_t stallFilterMs = 100;   // the smoothing (first order) of the lower-pot reading for the stall check
  uint32_t servoLagMs = 150;      // the servo follows its pulse about this slowly: the stall check measures the push
                                  // from where the servo is (the pulse lagged by servoLagMs + stallFilterMs), not the
                                  // pulse, so a fast loop's lead is never counted as push (D27)
  float countsPerUs = 0.0f;       // lower-pot raw counts per us of pulse, signed (0: no manual jog)
  float straightRaw = 0.0f;       // lower-pot raw reading with the servo at centerUs (measured, R5.5)
  float jogLockMarginCounts = 25.0f;  // manual: jogs and nudges keep the wheels this far inside the calibrated locks
  float manualMoveCounts = 25.0f; // manual: smoothed raw movement toward the jog that counts as following (D36: 10 ->
                                  // 25; the pot's worn spot near the right lock jumps +-20 counts, about 30 us of motion)
  float maxRawStep = 600.0f;      // manual: a raw change this large in one period is a sensor fault
  float manualStallUs = 50.0f;    // manual: pulse past the last wheel movement (after the slack) that is a stop
                                  // (D35: 30 -> 50, more forgiving of a worn linkage that moves late)
  float manualAheadUs = 50.0f;    // manual: a jog is refused while the pulse is this far beyond that, unsettled
  uint32_t manualSettleMs = 600;  // manual: the stop check waits this long after the last jog
  float manualNudgeUs = 25.0f;    // manual: at a stop, 5 us nudges up to this far past where the wheels last moved
  uint32_t nudgeIdleMs = 2000;    // manual: this long after the last nudge without movement, ease off again
  uint32_t ctrlTimeoutMs = 500;   // XBOX: the controller's link not seen up this long while steering: hold (Feature
                                  // 008 D11, D20: the controller reports only on a change, so the link is the check)
  float stickDeadbandPct = 5.0f;  // XBOX: the right stick within this of center asks for straight ahead
  float pickupTolPct = 3.0f;      // View back to the steering wheel while driven (Feature 009 D7): it takes over only
                                  // once it is within this of where the wheels are (Q3's recommended 3 %)
  float manualMarginUs = 100.0f;  // manual jogs may go this far past the loop's window, to reach the locks; the
                                  // owner watches the stops; this is the backup
  float reliefUs = 30.0f;         // on a stall, back this far past where the wheels last moved (the pulse leads the
                                  // wheels by the servo's lag), never past where the push began
};

// The values measured on the Jeep with the servo on the tie rod (TP-010 R5.5, 2026-11-21,
// metal horn on the tooth fitted that day, lower calibration #9): a longer pulse turns the
// wheels left; about 0.85 counts per us; straight ahead at about 1360..1420 us; reversal
// slack 40..50 us; full locks extrapolated at about 1010 us (right) and 1820 us (left).
// Re-measure (R5.5) whenever the horn is refitted.
Config linkageConfig();

enum class State : uint8_t { Off, Tracking, OnTarget, Hold, Manual };
// The control source (Feature 008 S2, D3; Feature 009 D7, D8): Wheel is the kid (the steering wheel's upper pot, and the
// pedal once propulsion exists), Xbox is the parent's controller (its mapped stick). Changed on the fly, from the
// CrowPanel or the controller's View button, at any time but jogging; a change never moves the wheels by itself.
enum class Source : uint8_t { Wheel, Xbox };

// The Xbox controller as B1 last received it (Feature 008 D20). The controller sends a report only when something
// changes, so this is its current state for as long as the BLE link is up.
struct Pad {
  float lx = 0, rx = 0;  // the sticks, horizontal: -100 (left) .. +100 (right)
  float ly = 0, ry = 0;  // the sticks, vertical: -100 (pulled back) .. +100 (pushed forward); throttle (Feature 010)
  float lt = 0, rt = 0;  // the triggers: 0 .. 100
  bool a = false, b = false, x = false, y = false, lb = false, rb = false;
  bool menu = false;  // the Menu button (three lines)
  bool view = false;  // the View button (two squares, left of the Xbox button): toggles the source (Feature 009 D7)
};
// The button mapping (Feature 008 D20), a setting: which stick steers, which button must be held for the stick to
// steer (None: no enable button), which button stops (a latching HOLD), and which resumes from HOLD like START (None:
// only START), and which input drives forward and back (Feature 010 D16). Coded throttle*10000 + resume*1000 + stick*100
// + enable*10 + stop; the stop and resume buttons differ, the A / X throttle uses neither A nor X for stop or resume,
// and the trigger throttle needs an enable button other than LT or RT.
enum class SteerStick : uint8_t { Right, Left };
enum class EnableButton : uint8_t { None, LB, RB, LT, RT };
enum class StopButton : uint8_t { B, A, X, Y };
enum class ResumeButton : uint8_t { None, A, X, Y, Menu };
enum class ThrottleInput : uint8_t { LeftStick, RightStick, Triggers, AX };  // AX: A forward, X back (full cap)
struct Mapping {
  SteerStick stick = SteerStick::Right;
  EnableButton enable = EnableButton::LB;
  StopButton stop = StopButton::B;
  ResumeButton resume = ResumeButton::A;
  ThrottleInput throttle = ThrottleInput::LeftStick;
  int32_t code() const {
    return (int32_t)throttle * 10000 + (int32_t)resume * 1000 + (int32_t)stick * 100 + (int32_t)enable * 10 +
           (int32_t)stop;
  }
  // The throttle: -100 (back) .. +100 (forward).
  float throttlePct(const Pad &p) const;
  static bool fromCode(int32_t code, Mapping &m);
  float stickPct(const Pad &p) const { return stick == SteerStick::Left ? p.lx : p.rx; }
  bool enabled(const Pad &p) const;
  bool stopPressed(const Pad &p) const;
  bool resumePressed(const Pad &p) const;
};
const char *stopName(StopButton b);
const char *enableName(EnableButton b);
const char *resumeName(ResumeButton b);
const char *throttleName(ThrottleInput t);
enum class Reason : uint8_t { None, Operator, UpperInvalid, LowerInvalid, UpperStep, LowerStep, Link, NoProgress, Stall,
                              Controller, BStop , UpperNoisy, LowerNoisy, EndHeld, SupplyLow };

const char *stateName(State s);
const char *reasonName(Reason r);

struct Result {
  enum Code : uint8_t { Ok, Refused, Ignored } code = Ok;
  const char *msg = "";
};

class Loop {
 public:
  explicit Loop(const Config &cfg = Config()) : cfg_(cfg) {}

  // Calibration of both sensors, from the bench service. Refused unless the loop is OFF.
  // gen identifies it (shown on every interface); gen 0 clears it.
  Result loadCal(const Cal &upper, const Cal &lower, uint32_t gen);
  Result clearCal();
  bool hasCal() const { return gen_ != 0; }
  uint32_t gen() const { return gen_; }
  const Cal &upperCal() const { return upper_; }
  const Cal &lowerCal() const { return lower_; }

  // Operator commands.
  // recenter (Feature 010 D23, READY from the controller): from OFF the wheels may be anywhere; the loop then brings
  // them to the request no faster than settleRateUsPerS until it is first on target. The kid's steering wheel may be
  // anywhere too (D24); the Xbox stick must be near center (released).
  Result start(uint32_t nowMs, bool recenter = false);  // OFF -> running where the servo is (estimated; centerUs if it cannot be);
                                 // HOLD or MANUAL -> running from the current pulse
  Result hold();                 // running -> HOLD (pulse kept)
  Result off();                  // anything -> OFF (pulses stop)
  // Manual jog of rightUs toward the right (negative: left), 1..50 us. From OFF the pulse first
  // starts where the servo is (estimated from the lower pot); from HOLD or MANUAL it moves from
  // the current pulse. Refused while the loop runs.
  Result jog(int32_t rightUs, uint32_t nowMs);
  // Servo center for fitting the horn (Feature 007 D23): from OFF, HOLD or MANUAL, the pulse goes to
  // servoCenterUs at once (a jump: the horn must be off, which the CrowPanel asks before sending) and
  // B1 stays in MANUAL holding it. No calibration needed. Refused while the loop runs.
  Result centerServo(uint32_t nowMs);
  // The steering speed (the pulse speed limit), kSpeedMinUsPerS..kSpeedMaxUsPerS us/s; allowed at any time.
  Result setSpeed(int32_t usPerS);
  // The max steering travel (the request limit), kTravelMinPct..kTravelMaxPct % of the calibrated range; any time.
  Result setTravel(int32_t pct);
  // A pulse window end (D33): side +1 right, -1 left; reachUs kEndReachMinUs..kEndReachMaxUs from centerUs toward that
  // side. Any time, except that it is refused while the servo is driven beyond the new end (the pulse would jump).
  // The jog range follows (manualMarginUs past the window).
  Result setEnd(int side, int32_t reachUs);
  int32_t endReach(int side) const;  // the window end toward side, in us from centerUs
  // The control source, on the fly (Feature 009 D8): refused while jogging; to Xbox, refused with the servo driven and
  // no controller link; to Wheel, refused with the steering wheel's sensor invalid, and with the servo driven it is a
  // pickup (below). Selecting never starts anything. nowMs matters only with the servo driven.
  Result setSource(Source s, uint32_t nowMs = 0);
  Source source() const { return source_; }
  // The Xbox controller's state, given every control period while its link is up (Feature 008 D20). The stop button
  // pressed latches HOLD (reason B_STOP) whatever the source while the servo is driven (D14). With an enable button
  // mapped, the stick steers only while it is held; released, the request is where the wheels are (they stay put).
  void controllerInput(uint32_t nowMs, const Pad &p);
  // Tests' shorthand: the mapped stick at stickPct, the stop button as given, the enable button held.
  void controllerInput(uint32_t nowMs, float stickPct, bool stopPressed);
  bool controllerFresh(uint32_t nowMs) const { return ctrlSeen_ && nowMs - ctrlMs_ <= cfg_.ctrlTimeoutMs; }
  float stickPct() const { return mapping_.stickPct(pad_); }
  // The button mapping, by its code; only with the loop OFF.
  Result setMapping(int32_t code);
  const Mapping &mapping() const { return mapping_; }
  bool controllerEnabled() const { return mapping_.enabled(pad_); }
  // The resume button's last use (Feature 008 D21): how many times, and START's answer.
  uint32_t resumeCount() const { return resumes_; }
  const char *resumeResult() const { return resumeMsg_; }
  bool controllerSeen() const { return ctrlSeen_; }
  // The View button (Feature 009 D7): each press toggles the source, WHEEL <-> XBOX, refused while jogging (and to WHEEL
  // with the steering wheel's sensor invalid). Into XBOX the wheels stay where they are until the enable button is held
  // (D20). Back to WHEEL with the servo driven, the steering wheel takes over only once it matches where the wheels are
  // (pickup); until then the wheels stay put. Nothing ever slews them toward the steering wheel.
  Result toggleSource(uint32_t nowMs);
  uint32_t viewCount() const { return views_; }       // View presses handled (B1 logs and rumbles each)
  const char *viewResult() const { return viewMsg_; }
  bool pickupPending() const { return pickup_; }
  int pickupTurn() const;                              // pending: +1 turn the steering wheel right, -1 left; else 0
  uint32_t pickupCount() const { return pickups_; }    // the steering wheel took over after a View hand-back
  // The pulse that puts the servo where the lower pot now reads (raw, no calibration needed), or 0
  // when it cannot be estimated.
  float estimatedPulse() const;

  // The bench service was heard from (any valid line).
  void linkSeen(uint32_t nowMs) { lastLinkMs_ = nowMs; linkSeen_ = true; }

  // One control period with the mean raw readings of each potentiometer.
  void step(uint32_t nowMs, float upperRaw, float lowerRaw);
  // Each pot's spread (max - min of the raw samples) in the control period just measured, before step (D25).
  void sensorSpread(float upperCounts, float lowerCounts) { upSpread_ = upperCounts; loSpread_ = lowerCounts; }
  // The pots' supply is too low to trust their readings (D26): steering is refused, and a running loop eases off and
  // holds (SUPPLY_LOW).
  void supplyLow(bool low) { supplyLow_ = low; }
  bool supplyIsLow() const { return supplyLow_; }

  // Outputs.
  State state() const { return state_; }
  Reason reason() const { return reason_; }
  bool pulsing() const { return state_ != State::Off; }
  float pulseUs() const { return pulseUs_; }
  bool sensorsKnown() const { return known_; }
  bool upperOk() const { return upperOk_; }
  bool lowerOk() const { return lowerOk_; }
  float requested() const { return req_; }  // percent, clamped to +-100
  float actual() const { return act_; }     // percent, unclamped
  float error() const { return req_ - act_; }
  int moving() const { return moving_; }    // +1 steering right, -1 left, 0 still
  bool atLimit() const { return atLimit_; } // the pulse cannot go further: window end, or a stall
  int stalled() const { return blocked_; }  // +1 / -1: no pushing that way (a stall), 0: none
  uint32_t stallCount() const { return stalls_; }
  const Config &config() const { return cfg_; }

 private:
  bool running() const { return state_ == State::Tracking || state_ == State::OnTarget; }
  void latch(Reason r);

  Config cfg_;
  Cal upper_, lower_;
  uint32_t gen_ = 0;
  State state_ = State::Off;
  Reason reason_ = Reason::None;
  float pulseUs_ = 0;
  bool known_ = false, upperOk_ = false, lowerOk_ = false;
  float req_ = 0, act_ = 0, lastUpperPct_ = 0, lastLowerPct_ = 0;
  bool havePrev_ = false;
  int moving_ = 0;
  bool atLimit_ = false;
  uint32_t lastStepMs_ = 0, lastLinkMs_ = 0;
  bool linkSeen_ = false;
  uint32_t markMs_ = 0;
  float markAct_ = 0;
  int markSide_ = 0;
  // stall protection
  void resetPush() { pushSide_ = 0; blocked_ = 0; slackDoneMs_ = 0; limitMs_ = 0; endSinceMs_ = 0; slackTaken_ = false; }
  int pushSide_ = 0, blocked_ = 0;
  float refPulse_ = 0, refAct_ = 0, pushStartPulse_ = 0;
  float lowerSmooth_ = 0, refSmooth_ = 0;  // the smoothed lower-pot reading, and its value at the reference
  bool haveSmooth_ = false;
  bool loopSlackTaken_ = false;  // the wheels have moved in the current push direction: no more slack allowance
  float hornModel_ = 0;          // where the servo is (the pulse, lagged), for the stall check
  bool slackTaken_ = false;
  float lowerRaw_ = 0, refRaw_ = 0;
  float upHist_[5] = {0}, loHist_[5] = {0};
  uint8_t histN_ = 0, histI_ = 0, upBad_ = 0, loBad_ = 0;
  float lastUpRawPct_ = 0, lastLoRawPct_ = 0;
  float lowerMedPrev_ = 0;
  bool haveRaw_ = false, rawOk_ = false;
  int rawSign_ = 0;  // manual: the way the raw reading should move for the current jog direction
  uint32_t lastJogMs_ = 0;
  void manualStep(uint32_t nowMs);
  void ease();  // manual: back reliefUs past where the wheels last moved, never past where the push began
  char jogMsg_[120] = "";
  Source source_ = Source::Wheel;
  Pad pad_;
  Mapping mapping_;
  uint32_t ctrlMs_ = 0;
  bool ctrlSeen_ = false, stopHeld_ = false, resumeHeld_ = false;
  bool settling_ = false;  // started off center by READY: slow until first on target (D23)
  uint32_t resumes_ = 0;
  char resumeMsg_[96] = "";
  bool viewHeld_ = false, pickup_ = false;
  uint32_t views_ = 0, pickups_ = 0;
  float wheelReq_ = 0;  // the steering wheel's request (percent, travel-limited), for pickup
  char viewMsg_[112] = "";
  uint32_t slackDoneMs_ = 0, limitMs_ = 0, stalls_ = 0;
  uint32_t endSinceMs_ = 0;                  // D25: since when the pulse sits at a window end while tracking
  bool supplyLow_ = false;                   // D26
  float upSpread_ = 0, loSpread_ = 0;        // D25: the pots' spreads this period
  uint64_t upNoisyBits_ = 0, loNoisyBits_ = 0;  // D25: the last 50 periods, 1 = noisy
  void easeOffAndHold(Reason r);
};

// ---------------------------------------------------------------- line protocol
// Lines end with '*' and two hex digits: the XOR of every character before the '*'
// (the same framing as the bench display's lines).
uint8_t checksum(const char *body, int len);
// Writes body*XX into out (no newline). Returns the length, or -1 if it does not fit.
int frame(char *out, int outSize, const char *body);

// B1's report lines, framed, without the newline. Return the length, or -1.
//   L,boot,t_ms,state,reason,pulse_us,req_x10,act_x10,err_x10,moving,limit,gen,upper_ok,lower_ok,last_id,speed,travel,source,ctrl,
//     map,enable,right_end,left_end,pickup    map: the mapping code; enable: '-' (no enable button), 1 held, 0 released;
//                                      the window ends, us from the center (D33); pickup: '-' none, R or L the way to
//                                      turn the steering wheel to take over (Feature 009 D7)
//   R,boot,id,OK|REFUSED|IGNORED,message
int loopLine(char *out, int outSize, uint32_t boot, uint32_t tMs, const Loop &loop, uint32_t lastId);
int answerLine(char *out, int outSize, uint32_t boot, uint32_t id, const Result &r);

// A command from the bench service, checksum verified.
//   P,boot,id,gen,uL,uC,uR,lL,lC,lR   load calibration (gen 0: clear, no points)
//   S,boot,id                         start the loop
//   H,boot,id                         hold
//   X,boot,id                         servo off (pulses stop)
//   J,boot,id,us                      manual jog, us toward the right (negative: left), 1..50
//   C,boot,id                         servo center (fitting the horn)
//   V,boot,id,us_per_s                steering speed (the pulse speed limit), 100..400
//   T,boot,id,pct                     max steering travel (the request limit), 20..100 %
//   Y,boot,id,us                      right end of the pulse window, us from the center, 100..500 (D33)
//   Z,boot,id,us                      left end of the pulse window, us from the center, 100..500 (D33)
//   O,boot,id,WHEEL|XBOX              steering source (only with the loop OFF)
//   G,boot,id                         pair a new Xbox controller (handled by the firmware, not the loop)
//   M,boot,id,code                    the controller's button mapping (Mapping::code, 0..34143; only with the loop OFF)
//   A,boot,id,1|0                     ARM or DISARM propulsion (Feature 010), handled by the firmware, not the loop
//   N,boot,id,pct                     MAX POWER, 5..50 % (Feature 010 D9)
//   U,boot,id,pct                     BOOST POWER, 20..100 % (D11)
//   K,boot,id,raw                     the pedal's raw reading released (0: not calibrated)
//   Q,boot,id,raw                     the pedal's raw reading at full press (0: not calibrated)
//   F,boot,id,amps                    the RoboClaw feed's current budget, 10..60 A: the lower of the fuse and the
//                                     wire's rating (D13, D15); sets each motor's current limit
//   E,boot,id,pct                     KID MAX POWER, 5..50 % (D14)
//   D,boot,id,0|1                     the stock shifter is used (1) or not (0: pedal forward only) (D17)
//   W,boot,id,code                    RoboClaw test (Feature 010 E4: code 4, or 5 without the current guard), handled by the firmware, not the loop
//   B,n                               heartbeat
//   I                                 print identity
struct Command {
  char kind = 0;
  uint32_t boot = 0, id = 0, gen = 0;
  int32_t jogUs = 0;
  int32_t speed = 0, travel = 0, mapping = 0, endUs = 0, test = 0, value = 0;  // value: A, N, U, K, Q, F, E, D
  Source source = Source::Wheel;
  Cal upper, lower;
};
// Parses one line (without the newline). Returns false for a bad checksum or shape.
bool parseCommand(const char *line, Command &cmd);

// Request gate (R30): a command for another boot is refused, an id not above the last one
// executed is ignored, never executed twice.
class Gate {
 public:
  explicit Gate(uint32_t boot) : boot_(boot) {}
  Result admit(const Command &cmd);
  uint32_t lastId() const { return lastId_; }

 private:
  uint32_t boot_;
  uint32_t lastId_ = 0;
};

}  // namespace steer
