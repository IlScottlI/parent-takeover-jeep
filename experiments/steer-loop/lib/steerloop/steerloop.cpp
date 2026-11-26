// Feature 007 bench steering loop core. See steerloop.h.
#include "steerloop.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

namespace steer {

const char *calProblem(const Cal &c, float minSpanPct, float marginPct) {
  bool inc = c.left < c.center && c.center < c.right;
  bool dec = c.left > c.center && c.center > c.right;
  if (!inc && !dec) return "points out of order";
  float span = (float)labs((long)(c.right - c.left));
  if (100.0f * span / kFullScale < minSpanPct) return "span too small";
  float fromLeft = 100.0f * (float)labs((long)(c.center - c.left)) / span;
  float fromRight = 100.0f * (float)labs((long)(c.right - c.center)) / span;
  if (fromLeft < marginPct || fromRight < marginPct) return "center too close to an end";
  return nullptr;
}

float position(const Cal &c, float raw) {
  if ((raw - c.center) * (float)(c.left - c.center) > 0) return -100.0f * (raw - c.center) / (float)(c.left - c.center);
  return 100.0f * (raw - c.center) / (float)(c.right - c.center);
}

bool inBand(const Cal &c, float raw, float marginPct) {
  float lo = (float)(c.left < c.right ? c.left : c.right), hi = (float)(c.left < c.right ? c.right : c.left);
  float m = marginPct / 100.0f * (hi - lo);
  return raw >= lo - m && raw <= hi + m;
}

const char *stateName(State s) {
  switch (s) {
    case State::Off: return "OFF";
    case State::Tracking: return "TRACKING";
    case State::OnTarget: return "ON_TARGET";
    case State::Hold: return "HOLD";
    case State::Manual: return "MANUAL";
  }
  return "?";
}

const char *reasonName(Reason r) {
  switch (r) {
    case Reason::None: return "-";
    case Reason::Operator: return "OPERATOR";
    case Reason::UpperInvalid: return "UPPER_INVALID";
    case Reason::LowerInvalid: return "LOWER_INVALID";
    case Reason::UpperStep: return "UPPER_STEP";
    case Reason::LowerStep: return "LOWER_STEP";
    case Reason::Link: return "LINK";
    case Reason::NoProgress: return "NO_PROGRESS";
    case Reason::Stall: return "STALL";
    case Reason::Controller: return "CONTROLLER";
    case Reason::BStop: return "B_STOP";
    case Reason::UpperNoisy: return "UPPER_NOISY";
    case Reason::LowerNoisy: return "LOWER_NOISY";
    case Reason::EndHeld: return "END_HELD";
    case Reason::SupplyLow: return "SUPPLY_LOW";
  }
  return "?";
}

Config linkageConfig() {
  // Remeasured 2026-11-21 18:55 (TP-010 R5.5 after the horn was refitted centered, R7; lower calibration #14):
  // straight ahead (2305) at the servo's own center; left 0.69 and right 0.96 counts per us; clean response from
  // 1220 to 1670 us; reversal slack about 60 us; hand-measured locks extrapolated at about 1045 and 1920 us.
  Config c;
  c.dir = -1;          // a longer pulse turns the wheels left
  c.centerUs = 1500;   // straight ahead (the horn fitted with the servo centered)
  c.minUs = 1120;      // right: 380 us from center, the owner's proven end (D37; was 1150: measured to 1220 us + 70)
  c.maxUs = 1880;      // left: 380 us, even with the right (D37; was 1800: measured to 1670 us + 130). The bench
                       // service's kept RIGHT_END / LEFT_END replace both at every B1 boot (D33)
  c.reqLimitPct = 60;  // inside the window both ways with the play: 60 % left needs about 1780 us, right 1195 us
  c.stallCheck = true; // play 100 us after a reversal (measured about 60; worn linkage), then 60 us or 1 s
  c.slackUs = 100;     // without 12 counts of (smoothed) movement
  c.maxRateUsPerS = 300;  // D27: the default steering speed (the operator sets 100..1200, D28, D30)
  c.gainUsPerSPerPct = 16; // D30: 16 us/s per % so speeds above about 800 are reached (8 never asked for more)
  c.reliefUs = 70;         // D30: at 1200 us/s an ease-off of 30 us left the servo pushing; 70 relaxes it
  c.countsPerUs = 0.85f;  // raw counts per us (0.69 left, 0.96 right); a longer pulse raises the reading
  c.straightRaw = 2150;   // the raw reading at centerUs: R5.5 measured 2305; re-measured 2026-11-22 on the ground (straight
                          // wheels held at 1415..1506 us reading 2119..2160, D27): the linkage had moved 155 counts
  c.progressCheck = false;
  return c;
}

static Result ok(const char *m) { Result r; r.code = Result::Ok; r.msg = m; return r; }
static Result refused(const char *m) { Result r; r.code = Result::Refused; r.msg = m; return r; }
static Result ignored(const char *m) { Result r; r.code = Result::Ignored; r.msg = m; return r; }

Result Loop::loadCal(const Cal &upper, const Cal &lower, uint32_t gen) {
  if (state_ != State::Off) return refused("servo loop is running; turn the servo OFF before changing calibration");
  if (gen == 0) return clearCal();
  if (calProblem(upper)) return refused("upper calibration invalid");
  if (calProblem(lower)) return refused("lower calibration invalid");
  upper_ = upper;
  lower_ = lower;
  gen_ = gen;
  havePrev_ = false;
  return ok("calibration loaded");
}

Result Loop::clearCal() {
  if (state_ != State::Off) return refused("servo loop is running; turn the servo OFF before changing calibration");
  gen_ = 0;
  upper_ = Cal();
  lower_ = Cal();
  known_ = upperOk_ = lowerOk_ = false;
  return ok("calibration cleared");
}

// The control source (Feature 009 D7, D8): changed on the fly, from the CrowPanel or the View button, by one rule.
Result Loop::setSource(Source s, uint32_t nowMs) {
  if (s == source_) return ok(s == Source::Xbox ? "control source: already Xbox" : "control source: already the kid");
  if (state_ == State::Manual) return refused("jogging: START or SERVO OFF first");
  if (s == Source::Xbox) {
    if (pulsing() && !controllerFresh(nowMs)) return refused("the Xbox controller is not connected");
    source_ = Source::Xbox;
    pickup_ = false;
    static char msg[72];
    if (mapping_.enable == EnableButton::None) snprintf(msg, sizeof msg, "control source: Xbox (the stick steers)");
    else snprintf(msg, sizeof msg, "control source: Xbox (hold %s to steer)", enableName(mapping_.enable));
    return ok(msg);
  }
  if (known_ && !upperOk_) return refused("steering wheel sensor invalid: staying on Xbox");
  source_ = Source::Wheel;
  pickup_ = pulsing();  // OFF: START from OFF already needs both centered
  return ok(pickup_ ? "control source: kid (turn the steering wheel to match the wheels)"
                    : "control source: kid (steering wheel and pedal)");
}

Result Loop::toggleSource(uint32_t nowMs) {
  if (source_ == Source::Wheel && !controllerFresh(nowMs)) return refused("the Xbox controller is not connected");
  return setSource(source_ == Source::Wheel ? Source::Xbox : Source::Wheel, nowMs);
}

int Loop::pickupTurn() const {
  if (!pickup_) return 0;
  return wheelReq_ < act_ ? +1 : -1;  // the steering wheel is left of the wheels: turn it right
}

bool Mapping::fromCode(int32_t code, Mapping &m) {
  if (code < 0 || code > 34143) return false;
  int32_t th = code / 10000, rs = (code / 1000) % 10, st = (code / 100) % 10, en = (code / 10) % 10, sp = code % 10;
  if (th > 3 || rs > 4 || st > 1 || en > 4 || sp > 3) return false;
  static const int stopLetter[4] = {0, 1, 2, 3};    // B A X Y
  static const int resumeLetter[5] = {-1, 1, 2, 3, -1};  // none A X Y Menu
  if (resumeLetter[rs] == stopLetter[sp]) return false;  // one button cannot both stop and resume
  const ThrottleInput t = (ThrottleInput)th;
  if (t == ThrottleInput::AX && (sp == 1 || sp == 2 || resumeLetter[rs] == 1 || resumeLetter[rs] == 2))
    return false;  // A and X drive: neither may stop or resume
  if (t == ThrottleInput::Triggers && (en == (int32_t)EnableButton::LT || en == (int32_t)EnableButton::RT))
    return false;  // the triggers drive: neither may be the enable button
  m.throttle = t;
  m.resume = (ResumeButton)rs;
  m.stick = (SteerStick)st;
  m.enable = (EnableButton)en;
  m.stop = (StopButton)sp;
  return true;
}

float Mapping::throttlePct(const Pad &p) const {
  switch (throttle) {
    case ThrottleInput::LeftStick: return p.ly;
    case ThrottleInput::RightStick: return p.ry;
    case ThrottleInput::Triggers: return p.rt - p.lt;
    case ThrottleInput::AX: return p.a == p.x ? 0.0f : p.a ? 100.0f : -100.0f;
  }
  return 0;
}

const char *throttleName(ThrottleInput t) {
  switch (t) {
    case ThrottleInput::LeftStick: return "left stick";
    case ThrottleInput::RightStick: return "right stick";
    case ThrottleInput::Triggers: return "triggers (RT forward, LT back)";
    case ThrottleInput::AX: return "A forward, X back";
  }
  return "?";
}

bool Mapping::enabled(const Pad &p) const {
  switch (enable) {
    case EnableButton::None: return true;
    case EnableButton::LB: return p.lb;
    case EnableButton::RB: return p.rb;
    case EnableButton::LT: return p.lt >= 50.0f;
    case EnableButton::RT: return p.rt >= 50.0f;
  }
  return false;
}

bool Mapping::stopPressed(const Pad &p) const {
  switch (stop) {
    case StopButton::B: return p.b;
    case StopButton::A: return p.a;
    case StopButton::X: return p.x;
    case StopButton::Y: return p.y;
  }
  return false;
}

bool Mapping::resumePressed(const Pad &p) const {
  switch (resume) {
    case ResumeButton::None: return false;
    case ResumeButton::A: return p.a;
    case ResumeButton::X: return p.x;
    case ResumeButton::Y: return p.y;
    case ResumeButton::Menu: return p.menu;
  }
  return false;
}

const char *resumeName(ResumeButton b) {
  static const char *n[5] = {"none", "A", "X", "Y", "Menu"};
  return (int)b < 5 ? n[(int)b] : "?";
}

const char *stopName(StopButton b) {
  static const char *n[4] = {"B", "A", "X", "Y"};
  return n[(int)b & 3];
}

const char *enableName(EnableButton b) {
  static const char *n[5] = {"none", "LB", "RB", "LT", "RT"};
  return (int)b < 5 ? n[(int)b] : "?";
}

static float clampPct(float v) { return v > 100.0f ? 100.0f : v < -100.0f ? -100.0f : v; }

void Loop::controllerInput(uint32_t nowMs, const Pad &p) {
  pad_ = p;
  pad_.lx = clampPct(p.lx);
  pad_.rx = clampPct(p.rx);
  ctrlMs_ = nowMs;
  ctrlSeen_ = true;
  bool stop = mapping_.stopPressed(p);
  if (stop && !stopHeld_ && state_ != State::Off && state_ != State::Hold) latch(Reason::BStop);  // a latching stop
  stopHeld_ = stop;
  // The resume button (D21): from HOLD only, as START does (from where the servo is, never toward center); not while
  // the stop button is held, and only with the enable button held (when one is mapped).
  bool resume = mapping_.resumePressed(p);
  if (resume && !resumeHeld_ && state_ == State::Hold) {
    Result r = !stop && mapping_.enabled(p) ? start(nowMs)
               : refused(stop ? "release the stop button first" : "hold the enable button to resume");
    ++resumes_;
    snprintf(resumeMsg_, sizeof resumeMsg_, "%s: %s", r.code == Result::Ok ? "OK" : "REFUSED", r.msg);
  }
  resumeHeld_ = resume;
  // The View button (Feature 009 D7): one toggle per press.
  if (p.view && !viewHeld_) {
    Result r = toggleSource(nowMs);
    ++views_;
    snprintf(viewMsg_, sizeof viewMsg_, "%s: %s", r.code == Result::Ok ? "OK" : "REFUSED", r.msg);
  }
  viewHeld_ = p.view;
}

void Loop::controllerInput(uint32_t nowMs, float stickPct, bool stopPressed) {
  Pad p;
  p.lx = p.rx = stickPct;
  p.a = p.b = p.x = p.y = stopPressed;
  p.lb = p.rb = true;
  p.lt = p.rt = 100.0f;
  controllerInput(nowMs, p);
}

Result Loop::setMapping(int32_t code) {
  Mapping m;
  if (!Mapping::fromCode(code, m)) return refused("unknown button mapping");
  if (state_ != State::Off && m.code() != mapping_.code()) return refused("turn the steering OFF before changing the buttons");
  mapping_ = m;
  static char msg[160];
  snprintf(msg, sizeof msg, "controller: %s stick steers; enable %s; %s stops; resume %s; throttle %s",
           m.stick == SteerStick::Left ? "left" : "right", enableName(m.enable), stopName(m.stop), resumeName(m.resume),
           throttleName(m.throttle));
  return ok(msg);
}

Result Loop::start(uint32_t nowMs, bool recenter) {
  if (running()) return ok("already running");
  if (supplyLow_) return refused("B1's 3.3 V supply is low: the sensor readings cannot be trusted (D26)");
  if (source_ == Source::Xbox && !controllerFresh(nowMs)) return refused("the Xbox controller is not connected");
  if (source_ == Source::Xbox && stopHeld_) {
    static char msg[40];
    snprintf(msg, sizeof msg, "release %s first", stopName(mapping_.stop));
    return refused(msg);
  }
  if (!hasCal()) return refused("no calibration of both sensors from the bench service");
  if (!known_) return refused("no reading yet");
  if (source_ == Source::Wheel && !upperOk_) return refused("upper sensor reading invalid");
  if (!lowerOk_) return refused("lower sensor reading invalid");
  if (!linkSeen_ || nowMs - lastLinkMs_ > cfg_.linkTimeoutMs) return refused("bench service not heard from");
  settling_ = false;
  upNoisyBits_ = loNoisyBits_ = 0;  // D27: a new start judges the pots afresh (a stale history refused every restart)
  if (state_ == State::Off) {
    // READY (recenter, D23, D24): the kid's steering wheel may be anywhere and the wheels follow it slowly; the
    // Xbox stick must be released (a READY is never started with someone pushing it).
    if (fabsf(req_) > cfg_.armCenterPct && (!recenter || source_ == Source::Xbox))
      return refused(source_ == Source::Xbox ? "center the stick first (within 15 %)"
                                             : "center the steering wheel first (within 15 %)");
    if (fabsf(act_) > cfg_.armCenterPct || fabsf(req_) > cfg_.armCenterPct) {
      if (!recenter)
        return refused(source_ == Source::Xbox ? "center the stick and the wheels first (within 15 %)"
                                               : "center both pots first (within 15 %)");
      settling_ = true;  // READY: bring the wheels back slowly (D23)
    }
    float est = estimatedPulse();
    pulseUs_ = est > 0 ? est : (float)cfg_.centerUs;  // where the servo already is: no jump at START
  }
  // From HOLD or MANUAL the loop continues from the current pulse: no jump.
  resetPush();
  hornModel_ = pulseUs_;
  state_ = State::OnTarget;
  reason_ = Reason::None;
  moving_ = 0;
  atLimit_ = false;
  if (fabsf(error()) > cfg_.stopTolPct) {
    state_ = State::Tracking;
    markMs_ = nowMs;
    markAct_ = act_;
    markSide_ = error() > 0 ? 1 : -1;
  }
  return ok("servo loop started");
}

Result Loop::hold() {
  if (state_ == State::Off) return ok("servo is off; nothing to hold");
  if (state_ == State::Manual) return ok("manual: the pulse is already held");
  if (state_ == State::Hold) return ok("already holding");
  latch(Reason::Operator);
  return ok("holding the current pulse");
}

Result Loop::off() {
  resetPush();
  pickup_ = false;  // START from OFF needs both centered anyway
  state_ = State::Off;
  reason_ = Reason::None;
  moving_ = 0;
  atLimit_ = false;
  return ok("servo pulses stopped");
}

// D25: back the pulse off reliefUs from where it pushes (toward the window's inside, never more than reliefUs: this
// is an ease-off, not a move to center), then HOLD.
void Loop::easeOffAndHold(Reason r) {
  float mid = 0.5f * ((float)cfg_.minUs + (float)cfg_.maxUs);
  if (pulseUs_ > mid + cfg_.reliefUs) pulseUs_ -= cfg_.reliefUs;
  else if (pulseUs_ < mid - cfg_.reliefUs) pulseUs_ += cfg_.reliefUs;
  latch(r);
}

void Loop::latch(Reason r) {
  resetPush();
  state_ = State::Hold;
  reason_ = r;
  moving_ = 0;
}

static float median(const float *v, uint8_t n) {
  float a[5];
  for (uint8_t i = 0; i < n; ++i) a[i] = v[i];
  for (uint8_t i = 1; i < n; ++i)
    for (uint8_t j = i; j > 0 && a[j - 1] > a[j]; --j) {
      float t = a[j];
      a[j] = a[j - 1];
      a[j - 1] = t;
    }
  return a[n / 2];
}

void Loop::step(uint32_t nowMs, float upperRaw, float lowerRaw) {
  // D31: the median of the last few periods, so a worn pot track's spikes do not trip a fault or move the servo.
  uint8_t m = cfg_.medianOf < 1 ? 1 : cfg_.medianOf > 5 ? 5 : cfg_.medianOf;
  upHist_[histI_] = upperRaw;
  loHist_[histI_] = lowerRaw;
  histI_ = (uint8_t)((histI_ + 1) % m);
  if (histN_ < m) ++histN_;
  // The fault checks use the medians; the loop itself uses the fresh readings (no delay at high steering speeds).
  float upperMed = median(upHist_, histN_), lowerMed = median(loHist_, histN_);
  float dtS = lastStepMs_ ? (float)(nowMs - lastStepMs_) / 1000.0f : 0.0f;
  if (dtS > 0.05f) dtS = 0.05f;  // a late period never becomes a large jump
  lastStepMs_ = nowMs;
  // The raw lower reading: all that manual jog needs, calibrated or not.
  bool medOk = lowerMed >= 30.0f && lowerMed <= 4065.0f;  // not at either rail (a lost wiper or supply)
  // Jog's sensor checks use the median too (D31); a jump to a rail is the rail check's to judge.
  bool rawJump = haveRaw_ && medOk && fabsf(lowerMed - lowerMedPrev_) > cfg_.maxRawStep;
  lowerMedPrev_ = lowerMed;
  lowerRaw_ = lowerRaw;
  // The smoothed reading for the stall check (first order, stallFilterMs).
  if (!haveSmooth_ || rawJump) {
    lowerSmooth_ = lowerRaw;
    haveSmooth_ = true;
  } else {
    float a = cfg_.stallFilterMs ? dtS * 1000.0f / (float)cfg_.stallFilterMs : 1.0f;
    lowerSmooth_ += (a > 1.0f ? 1.0f : a) * (lowerRaw - lowerSmooth_);
  }
  haveRaw_ = true;
  rawOk_ = medOk;
  if (state_ == State::Manual) {
    if (hasCal()) {  // percentages only for the display while jogging
      act_ = position(lower_, lowerRaw);
      float up = position(upper_, upperRaw);
      req_ = up > 100.0f ? 100.0f : up < -100.0f ? -100.0f : up;
      known_ = true;
      lowerOk_ = inBand(lower_, lowerRaw, cfg_.bandMarginPct);
      upperOk_ = inBand(upper_, upperRaw, cfg_.bandMarginPct);
    } else {
      known_ = false;
    }
    if (!rawOk_) return latch(Reason::LowerInvalid);
    if (rawJump) return latch(Reason::LowerStep);
    if (!linkSeen_ || nowMs - lastLinkMs_ > cfg_.linkTimeoutMs) return latch(Reason::Link);
    manualStep(nowMs);
    return;
  }
  if (!hasCal()) {
    known_ = false;
    moving_ = 0;
    return;
  }
  float up = position(upper_, upperRaw);
  float lo = position(lower_, lowerRaw);
  float upM = position(upper_, upperMed), loM = position(lower_, lowerMed);
  // The band in counts from the full span (D28), judged on the medians for faults and on the fresh readings for
  // whether the loop acts on this period.
  bool upMIn = inBand(upper_, upperMed, cfg_.bandMarginPct), loMIn = inBand(lower_, lowerMed, cfg_.bandMarginPct);
  // Beyond the band for invalidPeriods in a row (D31): a broken wire stays there, a spike does not.
  upBad_ = upMIn ? 0 : (uint8_t)(upBad_ < 255 ? upBad_ + 1 : 255);
  loBad_ = loMIn ? 0 : (uint8_t)(loBad_ < 255 ? loBad_ + 1 : 255);
  upperOk_ = upBad_ < cfg_.invalidPeriods;
  lowerOk_ = loBad_ < cfg_.invalidPeriods;
  // A jump to an out-of-band reading is the band check's to judge (a broken wire is INVALID, not a STEP).
  bool upperJump = havePrev_ && upMIn && fabsf(upM - lastUpperPct_) > cfg_.maxStepPts;
  bool lowerJump = havePrev_ && loMIn && fabsf(loM - lastLowerPct_) > cfg_.maxStepPts;
  // A reading that is out of band or jumped this period is suspect: the loop does not act on it (D31).
  bool suspect = !inBand(lower_, lowerRaw, cfg_.bandMarginPct) || (havePrev_ && fabsf(lo - lastLoRawPct_) > cfg_.maxStepPts);
  if (source_ == Source::Wheel)
    suspect = suspect || !inBand(upper_, upperRaw, cfg_.bandMarginPct) || (havePrev_ && fabsf(up - lastUpRawPct_) > cfg_.maxStepPts);
  lastUpRawPct_ = up;
  lastLoRawPct_ = lo;
  lastUpperPct_ = upM;
  lastLowerPct_ = loM;
  havePrev_ = true;
  known_ = true;
  float reqMax = cfg_.reqLimitPct < 100.0f ? cfg_.reqLimitPct : 100.0f;
  float want = up;
  if (source_ == Source::Xbox) {  // the mapped stick: deadband, then the full stick is the full travel
    float stick = mapping_.stickPct(pad_);
    want = fabsf(stick) <= cfg_.stickDeadbandPct ? 0.0f : stick;
  }
  req_ = want > reqMax ? reqMax : want < -reqMax ? -reqMax : want;
  if (source_ == Source::Xbox && !mapping_.enabled(pad_)) req_ = lo;  // enable released: wheels stay where they are (D20)
  act_ = lo;
  if (source_ == Source::Wheel && pickup_) {  // handed back by View (Feature 009 D7): the wheels stay put until it matches
    wheelReq_ = req_;
    // Only while running: picked up in HOLD, the steering wheel could be turned away before the resume.
    if (running() && upperOk_ && !upperJump && fabsf(wheelReq_ - lo) <= cfg_.pickupTolPct) {
      pickup_ = false;
      ++pickups_;
    } else {
      req_ = lo;
    }
  }

  if (!running()) {
    moving_ = 0;
    return;
  }
  bool wheel = source_ == Source::Wheel;  // in XBOX the upper pot is shown only (Feature 008 S2)
  if (supplyLow_) return easeOffAndHold(Reason::SupplyLow);  // D26: the pots read low on a sagging rail
  {  // D25: a pot that keeps jumping cannot be steered on (it also hides a stall): ease off and HOLD
    auto noisy = [](uint64_t &bits, float spread, float limit) {
      bits = ((bits << 1) | (spread > limit ? 1u : 0u)) & ((1ull << 50) - 1);
      return (uint8_t)__builtin_popcountll(bits);
    };
    uint8_t un = noisy(upNoisyBits_, upSpread_, cfg_.noiseCounts), ln = noisy(loNoisyBits_, loSpread_, cfg_.noiseCounts);
    if (ln > cfg_.noiseMax) return easeOffAndHold(Reason::LowerNoisy);
    if (wheel && un > cfg_.noiseMax) return easeOffAndHold(Reason::UpperNoisy);
  }
  if (wheel && !upperOk_) return latch(Reason::UpperInvalid);
  if (!lowerOk_) return latch(Reason::LowerInvalid);
  if (!wheel && !controllerFresh(nowMs)) return latch(Reason::Controller);  // never toward center: the pulse is held
  if (wheel && upperJump) return latch(Reason::UpperStep);
  if (lowerJump) return latch(Reason::LowerStep);
  if (!linkSeen_ || nowMs - lastLinkMs_ > cfg_.linkTimeoutMs) return latch(Reason::Link);

  if (suspect) {  // hold the pulse this period; a real fault latches once the medians show it
    moving_ = 0;
    return;
  }
  float e = error();
  float ae = fabsf(e);
  if (state_ == State::OnTarget && ae > cfg_.startTolPct) {
    state_ = State::Tracking;
    markMs_ = nowMs;
    markAct_ = act_;
    markSide_ = e > 0 ? 1 : -1;
  } else if (state_ == State::Tracking && ae <= cfg_.stopTolPct) {
    state_ = State::OnTarget;
    settling_ = false;  // first on target: normal speed again (D23)
    if (blocked_) reason_ = Reason::None;
    resetPush();  // the next move starts with a fresh slack allowance
  }
  if (state_ != State::Tracking) {
    moving_ = 0;
    atLimit_ = false;
    return;
  }
  int side = e > 0 ? 1 : -1;  // +1: actual must move right
  if (cfg_.stallCheck) {
    // Where the servo is: the pulse lagged by the servo and by the reading's smoothing.
    float lagS = (float)(cfg_.servoLagMs + cfg_.stallFilterMs) / 1000.0f;
    float k = lagS > 0 ? dtS / lagS : 1.0f;
    hornModel_ += (k > 1.0f ? 1.0f : k) * (pulseUs_ - hornModel_);
    if (blocked_ != 0 && side != blocked_) {  // the request is now on the other side: free that way
      blocked_ = 0;
      reason_ = Reason::None;
      pushSide_ = 0;
    }
    // Raw counts move toward the request's side this way (right is the lower or the higher reading).
    float rawSide = (float)side * (lower_.right > lower_.left ? 1.0f : -1.0f);
    if (side != pushSide_) {  // a new push direction: the slack allowance starts here
      pushSide_ = side;
      refPulse_ = pushStartPulse_ = hornModel_;
      refAct_ = act_;
      refSmooth_ = lowerSmooth_;
      slackDoneMs_ = limitMs_ = 0;
      loopSlackTaken_ = false;
    } else if (rawSide * (lowerSmooth_ - refSmooth_) >= cfg_.stallMoveCounts) {  // the wheels moved toward the request
      refPulse_ = hornModel_;
      refAct_ = act_;
      refSmooth_ = lowerSmooth_;
      loopSlackTaken_ = true;
      slackDoneMs_ = limitMs_ = 0;
      if (blocked_) {  // moved on by themselves (an obstacle gone): free again
        blocked_ = 0;
        reason_ = Reason::None;
      }
    }
    if (blocked_ == side) {  // stalled this way: no further force, the relieved pulse stays
      moving_ = 0;
      atLimit_ = true;
      return;
    }
    float pushed = fabsf(hornModel_ - refPulse_);  // from where the servo is, not the pulse (D27)
    int pulseDir = cfg_.dir * side;
    bool atEnd = (pulseDir > 0 && pulseUs_ >= (float)cfg_.maxUs) || (pulseDir < 0 && pulseUs_ <= (float)cfg_.minUs);
    uint32_t stamp = nowMs ? nowMs : 1;
    // D25: at a window end too long while tracking, whatever the sensors say (noise can fake movement): ease off.
    if (atEnd) {
      if (!endSinceMs_) endSinceMs_ = stamp;
      if (nowMs - endSinceMs_ >= cfg_.endHoldMs) {
        endSinceMs_ = 0;
        return easeOffAndHold(Reason::EndHeld);
      }
    } else {
      endSinceMs_ = 0;
    }
    float slack = loopSlackTaken_ ? 0.0f : cfg_.slackUs;  // play only until the wheels first move this way
    if (pushed >= slack && !slackDoneMs_) slackDoneMs_ = stamp;
    if (atEnd && !limitMs_) limitMs_ = stamp;
    bool stall = pushed >= slack + cfg_.stallPushUs ||
                 (slackDoneMs_ && nowMs - slackDoneMs_ >= cfg_.stallMs) ||
                 (limitMs_ && nowMs - limitMs_ >= cfg_.stallMs);
    if (stall) {
      blocked_ = side;
      ++stalls_;
      reason_ = Reason::Stall;
      // Back past where the wheels last moved by reliefUs, but never past where this push began.
      float relieved = refPulse_ - (float)pulseDir * cfg_.reliefUs;
      if ((float)pulseDir * (relieved - pushStartPulse_) < 0) relieved = pushStartPulse_;
      if (relieved > (float)cfg_.maxUs) relieved = (float)cfg_.maxUs;
      if (relieved < (float)cfg_.minUs) relieved = (float)cfg_.minUs;
      pulseUs_ = relieved;
      moving_ = 0;
      atLimit_ = true;
      return;
    }
  }
  if (cfg_.progressCheck) {
    // Progress: the actual position moved toward the request by progressMinPct since the mark.
    if (side != markSide_ || side * (act_ - markAct_) >= cfg_.progressMinPct) {
      markAct_ = act_;
      markSide_ = side;
      markMs_ = nowMs;
    } else if (nowMs - markMs_ > cfg_.progressMs) {
      return latch(Reason::NoProgress);
    }
  }
  float rate = cfg_.gainUsPerSPerPct * ae;
  if (rate < cfg_.minRateUsPerS) rate = cfg_.minRateUsPerS;
  if (rate > cfg_.maxRateUsPerS) rate = cfg_.maxRateUsPerS;
  if (settling_ && rate > cfg_.settleRateUsPerS) rate = cfg_.settleRateUsPerS;  // recentering after READY (D23)
  float next = pulseUs_ + (float)(cfg_.dir * side) * rate * dtS;
  atLimit_ = false;
  if (next > (float)cfg_.maxUs) { next = (float)cfg_.maxUs; atLimit_ = true; }
  if (next < (float)cfg_.minUs) { next = (float)cfg_.minUs; atLimit_ = true; }
  pulseUs_ = next;
  moving_ = atLimit_ ? 0 : side;
}

float Loop::estimatedPulse() const {
  if (!haveRaw_ || cfg_.countsPerUs == 0.0f) return 0;
  // The servo-to-sensor relation (R5.5), not the calibration: a recalibrated center does not move the servo.
  float us = (float)cfg_.centerUs + (lowerRaw_ - cfg_.straightRaw) / cfg_.countsPerUs;
  float lo = (float)cfg_.minUs - cfg_.manualMarginUs, hi = (float)cfg_.maxUs + cfg_.manualMarginUs;
  if (us < lo) us = lo;
  if (us > hi) us = hi;
  return us;
}

void Loop::ease() {
  int pulseDir = cfg_.dir * pushSide_;
  float eased = refPulse_ - (float)pulseDir * cfg_.reliefUs;
  if ((float)pulseDir * (eased - pushStartPulse_) < 0) eased = pushStartPulse_;
  float lo = (float)cfg_.minUs - cfg_.manualMarginUs, hi = (float)cfg_.maxUs + cfg_.manualMarginUs;
  pulseUs_ = eased < lo ? lo : eased > hi ? hi : eased;
}

void Loop::manualStep(uint32_t nowMs) {
  moving_ = 0;
  if (pushSide_ == 0) return;
  // D35: judged on the smoothed reading, like the loop's stall check: one noisy 10 ms period (the pot wanders by about
  // 10 counts) had counted as the wheels following, so the slop was taken as already gone and 30 us later the jog
  // stopped with the wheels never moved.
  if ((float)rawSign_ * (lowerSmooth_ - refRaw_) >= cfg_.manualMoveCounts) {  // the wheels followed the jogs
    refPulse_ = pulseUs_;
    refRaw_ = lowerSmooth_;
    slackTaken_ = true;
    if (blocked_ == pushSide_) {  // a nudge moved them: it was play, not the stop
      blocked_ = 0;
      reason_ = Reason::None;
      atLimit_ = false;
    }
  }
  int pulseDir = cfg_.dir * pushSide_;
  if (blocked_ == pushSide_) {  // at a stop: never left pushing past it
    if (nowMs - lastJogMs_ >= cfg_.nudgeIdleMs && (float)pulseDir * (pulseUs_ - refPulse_) > -cfg_.reliefUs + 0.5f) ease();
    return;
  }
  if (nowMs - lastJogMs_ < cfg_.manualSettleMs) return;
  float pushed = fabsf(pulseUs_ - refPulse_);
  if (pushed >= (slackTaken_ ? 0.0f : cfg_.slackUs) + cfg_.manualStallUs) {  // a stop
    ease();
    blocked_ = pushSide_;
    ++stalls_;
    reason_ = Reason::Stall;
    atLimit_ = true;
  }
}

Result Loop::setSpeed(int32_t usPerS) {
  if (usPerS < kSpeedMinUsPerS || usPerS > kSpeedMaxUsPerS) return refused("steering speed must be 100..2000 us/s");
  cfg_.maxRateUsPerS = (float)usPerS;
  snprintf(jogMsg_, sizeof jogMsg_, "steering speed %ld us/s", (long)usPerS);
  return ok(jogMsg_);
}

Result Loop::setTravel(int32_t pct) {
  if (pct < kTravelMinPct || pct > kTravelMaxPct) return refused("max steering travel must be 20..100 %");
  cfg_.reqLimitPct = (float)pct;
  snprintf(jogMsg_, sizeof jogMsg_, "max steering travel %ld %%", (long)pct);
  return ok(jogMsg_);
}

int32_t Loop::endReach(int side) const {
  return side * cfg_.dir > 0 ? cfg_.maxUs - cfg_.centerUs : cfg_.centerUs - cfg_.minUs;
}

Result Loop::setEnd(int side, int32_t reachUs) {
  const char *name = side > 0 ? "right" : "left";
  if (reachUs < kEndReachMinUs || reachUs > kEndReachMaxUs) {
    snprintf(jogMsg_, sizeof jogMsg_, "%s end must be %ld..%ld us from the center", name, (long)kEndReachMinUs,
             (long)kEndReachMaxUs);
    return refused(jogMsg_);
  }
  bool upper = side * cfg_.dir > 0;  // this side's end is the window's longer-pulse end
  int32_t end = upper ? cfg_.centerUs + reachUs : cfg_.centerUs - reachUs;
  if (pulsing() && (upper ? pulseUs_ > (float)end : pulseUs_ < (float)end)) {
    snprintf(jogMsg_, sizeof jogMsg_, "the servo is beyond that %s end now (%ld us): steer it inward or SERVO OFF first",
             name, lroundf(pulseUs_));
    return refused(jogMsg_);
  }
  if (upper) cfg_.maxUs = end;
  else cfg_.minUs = end;
  snprintf(jogMsg_, sizeof jogMsg_, "%s end %ld us from the center (%ld us); window %ld..%ld us", name, (long)reachUs,
           (long)end, (long)cfg_.minUs, (long)cfg_.maxUs);
  return ok(jogMsg_);
}

Result Loop::centerServo(uint32_t nowMs) {
  if (running()) return refused("the steering loop is running; HOLD or SERVO OFF first");
  if (!linkSeen_ || nowMs - lastLinkMs_ > cfg_.linkTimeoutMs) return refused("bench service not heard from");
  resetPush();
  state_ = State::Manual;
  reason_ = Reason::None;
  atLimit_ = false;
  moving_ = 0;
  pulseUs_ = (float)cfg_.servoCenterUs;
  lastJogMs_ = nowMs;
  snprintf(jogMsg_, sizeof jogMsg_, "servo at its center %ld us: SERVO OFF; pull the fuse; then fit the horn",
           (long)cfg_.servoCenterUs);
  return ok(jogMsg_);
}

Result Loop::jog(int32_t rightUs, uint32_t nowMs) {
  if (running()) return refused("the steering loop is running; HOLD or SERVO OFF first");
  if (rightUs == 0 || rightUs > 50 || rightUs < -50) return refused("a jog is 1..50 us");
  if (!hasCal()) return refused("calibrate first: servo fuse out, wheels lock to lock by hand, SAVE");
  if (!haveRaw_ || !rawOk_) return refused("lower sensor reading invalid");
  if (!linkSeen_ || nowMs - lastLinkMs_ > cfg_.linkTimeoutMs) return refused("bench service not heard from");
  int side = rightUs > 0 ? 1 : -1;
  // Work out the move first; change nothing until it is allowed.
  bool fresh = state_ != State::Manual;  // from OFF or HOLD: a new manual session
  float base = pulseUs_;
  if (state_ == State::Off) {
    base = estimatedPulse();
    if (base <= 0) return refused("the servo position cannot be estimated (no countsPerUs)");
  }
  int pushSide = fresh ? 0 : pushSide_, blocked = fresh ? 0 : blocked_;
  bool slackTaken = fresh ? false : slackTaken_;
  float ref = refPulse_;
  if (side != pushSide) {
    ref = base;
    slackTaken = false;
  }
  float next = base + (float)(cfg_.dir * rightUs);
  int pulseDir = cfg_.dir * side;
  bool nudge = blocked == side;
  if (nudge) {
    if (rightUs > 5 || rightUs < -5)
      return refused("at a stop: tap 5 us to nudge a little further, or jog the other way");
    if ((float)pulseDir * (next - ref) > cfg_.manualNudgeUs + 0.5f)
      return refused("nudged as far as allowed past the stop (25 us); jog the other way");
  } else {
    float allowance = (slackTaken ? 0.0f : cfg_.slackUs) + cfg_.manualStallUs + cfg_.manualAheadUs;
    if (fabsf(next - ref) > allowance) return refused("the wheels have not followed the last jogs yet; wait, or jog the other way");
  }
  float lo = (float)cfg_.minUs - cfg_.manualMarginUs, hi = (float)cfg_.maxUs + cfg_.manualMarginUs;
  if ((next > hi && base >= hi) || (next < lo && base <= lo)) return refused("at the jog range limit");
  if (next > hi) next = hi;  // shortened to the limit
  if (next < lo) next = lo;
  // The calibrated range: where this jog would take the wheels, from where they read now.
  float rawLo = (float)(lower_.left < lower_.right ? lower_.left : lower_.right) + cfg_.jogLockMarginCounts;
  float rawHi = (float)(lower_.left > lower_.right ? lower_.left : lower_.right) - cfg_.jogLockMarginCounts;
  float toward = cfg_.countsPerUs * (next - base);  // the raw change this jog asks for
  float predicted = lowerRaw_ + toward;
  if ((toward > 0 && predicted > rawHi) || (toward < 0 && predicted < rawLo))
    return refused("at the calibrated lock: the wheels stay 25 counts inside it; jog the other way");
  // Allowed: commit.
  if (fresh) {
    resetPush();
    state_ = State::Manual;
  }
  if (blocked_ && blocked_ != side) {  // jogging away from a stop: free
    blocked_ = 0;
    atLimit_ = false;
  }
  if (!nudge) reason_ = Reason::None;
  if (side != pushSide_) {
    pushSide_ = side;
    refPulse_ = pushStartPulse_ = base;
    refRaw_ = lowerSmooth_;  // D35: smoothed, as manualStep compares it
    rawSign_ = (cfg_.countsPerUs > 0 ? 1 : -1) * cfg_.dir * side;  // the raw reading should move this way
    slackTaken_ = false;
  }
  pulseUs_ = next;
  lastJogMs_ = nowMs;
  moving_ = 0;
  if (nudge) {
    snprintf(jogMsg_, sizeof jogMsg_, "nudged to %ld us, %ld of 25 us past the stop; WARNING: eases off after 2 s",
             lroundf(pulseUs_), lroundf((float)pulseDir * (pulseUs_ - refPulse_)) > 0 ? lroundf((float)pulseDir * (pulseUs_ - refPulse_)) : 0L);
  } else {
    atLimit_ = next == hi || next == lo;
    snprintf(jogMsg_, sizeof jogMsg_, "jogged to %ld us%s", lroundf(pulseUs_),
             atLimit_ ? " (the jog range limit)" : fresh ? " (pulses on where the servo was)" : "");
  }
  return ok(jogMsg_);
}

// ---------------------------------------------------------------- protocol
uint8_t checksum(const char *body, int len) {
  uint8_t x = 0;
  for (int i = 0; i < len; ++i) x ^= (uint8_t)body[i];
  return x;
}

int frame(char *out, int outSize, const char *body) {
  int len = (int)strlen(body);
  int n = snprintf(out, (size_t)outSize, "%s*%02X", body, checksum(body, len));
  return (n > 0 && n < outSize) ? n : -1;
}

int loopLine(char *out, int outSize, uint32_t boot, uint32_t tMs, const Loop &l, uint32_t lastId) {
  char pulse[12] = "-", req[12] = "-", act[12] = "-", err[12] = "-";
  if (l.pulsing()) snprintf(pulse, sizeof pulse, "%ld", lroundf(l.pulseUs()));
  if (l.sensorsKnown()) {
    snprintf(req, sizeof req, "%ld", lroundf(l.requested() * 10));
    snprintf(act, sizeof act, "%ld", lroundf(l.actual() * 10));
    snprintf(err, sizeof err, "%ld", lroundf(l.error() * 10));
  }
  char body[184];
  int turn = l.pickupTurn();
  snprintf(body, sizeof body, "L,%04lx,%lu,%s,%s,%s,%s,%s,%s,%d,%d,%lu,%d,%d,%lu,%ld,%ld,%s,%s,%ld,%s,%ld,%ld,%s", (unsigned long)boot,
           (unsigned long)tMs, stateName(l.state()), reasonName(l.reason()), pulse, req, act, err, l.moving(),
           l.atLimit() ? 1 : 0, (unsigned long)l.gen(), l.upperOk() ? 1 : 0, l.lowerOk() ? 1 : 0, (unsigned long)lastId,
           lroundf(l.config().maxRateUsPerS), lroundf(l.config().reqLimitPct),
           l.source() == Source::Xbox ? "XBOX" : "WHEEL", !l.controllerSeen() ? "NONE" : l.controllerFresh(tMs) ? "OK" : "STALE",
           (long)l.mapping().code(), l.mapping().enable == EnableButton::None ? "-" : l.controllerEnabled() ? "1" : "0",
           (long)l.endReach(+1), (long)l.endReach(-1), turn > 0 ? "R" : turn < 0 ? "L" : "-");
  return frame(out, outSize, body);
}

int answerLine(char *out, int outSize, uint32_t boot, uint32_t id, const Result &r) {
  const char *code = r.code == Result::Ok ? "OK" : r.code == Result::Refused ? "REFUSED" : "IGNORED";
  char body[160];
  snprintf(body, sizeof body, "R,%04lx,%lu,%s,%s", (unsigned long)boot, (unsigned long)id, code, r.msg);
  return frame(out, outSize, body);
}

static bool parseU32(const char *s, uint32_t &v) {
  if (!s || !*s) return false;
  char *end = nullptr;
  unsigned long x = strtoul(s, &end, 10);
  if (*end) return false;
  v = (uint32_t)x;
  return true;
}

static bool parseHex(const char *s, uint32_t &v) {
  if (!s || !*s) return false;
  char *end = nullptr;
  unsigned long x = strtoul(s, &end, 16);
  if (*end) return false;
  v = (uint32_t)x;
  return true;
}

static bool parseI32(const char *s, int32_t &v) {
  if (!s || !*s) return false;
  char *end = nullptr;
  long x = strtol(s, &end, 10);
  if (*end) return false;
  v = (int32_t)x;
  return true;
}

bool parseCommand(const char *line, Command &cmd) {
  char buf[128];
  size_t len = strlen(line);
  if (len >= sizeof buf) return false;
  memcpy(buf, line, len + 1);
  char *star = strrchr(buf, '*');
  if (!star || strlen(star) != 3) return false;
  uint32_t cs;
  if (!parseHex(star + 1, cs) || cs != checksum(buf, (int)(star - buf))) return false;
  *star = 0;
  char *f[12];
  int n = 0;
  for (char *p = buf; n < 12;) {
    f[n++] = p;
    char *c = strchr(p, ',');
    if (!c) break;
    *c = 0;
    p = c + 1;
  }
  if (strlen(f[0]) != 1) return false;
  cmd = Command();
  cmd.kind = f[0][0];
  switch (cmd.kind) {
    case 'I':
      return n == 1;
    case 'B':
      return n == 2 && parseU32(f[1], cmd.id);
    case 'S':
    case 'H':
    case 'X':
    case 'C':
    case 'G':
      return n == 3 && parseHex(f[1], cmd.boot) && parseU32(f[2], cmd.id);
    case 'J':
      return n == 4 && parseHex(f[1], cmd.boot) && parseU32(f[2], cmd.id) && parseI32(f[3], cmd.jogUs);
    case 'V':
      return n == 4 && parseHex(f[1], cmd.boot) && parseU32(f[2], cmd.id) && parseI32(f[3], cmd.speed);
    case 'T':
      return n == 4 && parseHex(f[1], cmd.boot) && parseU32(f[2], cmd.id) && parseI32(f[3], cmd.travel);
    case 'M':
      return n == 4 && parseHex(f[1], cmd.boot) && parseU32(f[2], cmd.id) && parseI32(f[3], cmd.mapping);
    case 'W':
      return n == 4 && parseHex(f[1], cmd.boot) && parseU32(f[2], cmd.id) && parseI32(f[3], cmd.test);
    case 'A':
    case 'N':
    case 'U':
    case 'K':
    case 'Q':
    case 'F':
    case 'E':
    case 'D':
      return n == 4 && parseHex(f[1], cmd.boot) && parseU32(f[2], cmd.id) && parseI32(f[3], cmd.value);
    case 'Y':
    case 'Z':
      return n == 4 && parseHex(f[1], cmd.boot) && parseU32(f[2], cmd.id) && parseI32(f[3], cmd.endUs);
    case 'O':
      if (n != 4 || !parseHex(f[1], cmd.boot) || !parseU32(f[2], cmd.id)) return false;
      if (strcmp(f[3], "XBOX") == 0) cmd.source = Source::Xbox;
      else if (strcmp(f[3], "WHEEL") == 0) cmd.source = Source::Wheel;
      else return false;
      return true;
    case 'P': {
      if (n < 4 || !parseHex(f[1], cmd.boot) || !parseU32(f[2], cmd.id) || !parseU32(f[3], cmd.gen)) return false;
      if (cmd.gen == 0) return n == 4;
      if (n != 10) return false;
      int32_t *dst[6] = {&cmd.upper.left, &cmd.upper.center, &cmd.upper.right,
                         &cmd.lower.left, &cmd.lower.center, &cmd.lower.right};
      for (int k = 0; k < 6; ++k)
        if (!parseI32(f[4 + k], *dst[k])) return false;
      return true;
    }
    default:
      return false;
  }
}

Result Gate::admit(const Command &cmd) {
  if (cmd.boot != boot_) return refused("for an earlier B1 boot; not executed");
  if (cmd.id <= lastId_) return ignored("repeated or old request id; not executed");
  lastId_ = cmd.id;
  return ok("");
}

}  // namespace steer
