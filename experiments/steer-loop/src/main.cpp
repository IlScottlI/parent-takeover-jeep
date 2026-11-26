// Feature 007 bench steering loop firmware for B1 (TP-010). Experiment code, bench only.
//
// Reads the upper potentiometer (requested, GPIO1) and the lower potentiometer (actual,
// GPIO2) at 1 kHz, runs the steering loop core every 10 ms, and drives the servo pulse on
// GPIO14 at 50 Hz only while the loop has been started by the operator. It comes up OFF
// after every reset (pin held low, no pulses) and never starts by itself. The loop and its
// rules are in lib/steerloop (host tested); this file is the board adapter.
//
// Output lines (to the bench bridge, 115200 baud on the CH340 port):
//   I,<key>,<value>                                     identity and events
//   D,<t_ms>,<n>,<raw_mean>,<raw_min>,<raw_max>,<mv_mean>,<rail_mv>   upper, 50 ms (as bench-adc)
//   E,<t_ms>,<n>,<raw_mean>,<raw_min>,<raw_max>,<mv_mean>,0          lower, 50 ms
//   L,boot,t_ms,state,reason,pulse_us,req_x10,act_x10,err_x10,moving,limit,gen,upper_ok,lower_ok,last_id,speed,travel,source,ctrl,
//     map,enable,right_end,left_end,pickup*CS   (see steerloop.h)
//   R,boot,id,OK|REFUSED|IGNORED,message*CS              the one answer to one command
//   M,boot,t_ms,link,batt_dv,m1_ca,m2_ca,temp_dc,status,seen,reads,timeouts,crc_errors,resets,reply_us,reply_us_max,
//     settings_ok,duty1,duty2,armed,reason,out_x10,req_x10,cap,boost,max_power,boost_power,pedal_lo,pedal_hi,
//     pedal_raw,stick_x10,source,budget_a,motor_limit_a,kid_max,gear,shifter,rail_mv,five_mv*CS   (gear N, F, R or X:
//     both = fault; rail_mv / five_mv: B1's 3.3 V and 5 V, 0 = no divider fitted, D26)   the RoboClaw link and propulsion, every 100 ms (Feature 010)
// Commands (checksummed, see steerloop.h): P load calibration, S start, H hold, X servo off,
// J manual jog, C servo center (fitting the horn), V steering speed, T max travel, Y/Z window ends (D33), O control source,
// G pair a new Xbox controller, W RoboClaw test (E4), A arm / disarm propulsion, N max power, U boost power,
// K / Q the pedal's released / full-press reading (Feature 010), B heartbeat, I identity.
//
// The loop's values are steer::linkageConfig(): the servo on the tie rod as measured in TP-010
// R5.5 (direction, start pulse, window, request limit, stall protection). Re-measure them
// whenever the horn is refitted.

#include <Arduino.h>
#include <esp_random.h>
#include <esp_system.h>

#include <Preferences.h>
#include <XboxSeriesXControllerESP32_asukiaaa.hpp>

#include "drive.h"
#include "roboclaw.h"
#include "steerloop.h"

#ifndef FW_REV
#define FW_REV "unknown"
#endif

static const int kUpperPin = 1;  // ADC1_CH0, upper potentiometer wiper (requested)
static const int kLowerPin = 2;  // ADC1_CH1, lower potentiometer wiper (actual)
static const int kRailPin = 7;   // ADC1_CH6, 3.3 V through a 2:1 divider (D26; optional: no divider, no correction)
// D27: the supply correction and SUPPLY_LOW only once the dividers are fitted; a floating GPIO7 read a believable
// 1.5 V on the ground (19:44:47), faked a 3.07 V rail and rescaled the wheel sensor for that period.
static const bool kRailDividerFitted = false, kFiveDividerFitted = false;
static const int kFivePin = 5;   // ADC1_CH4, 5 V through a 2:1 divider (D26; optional): the pedal's supply
static float railMv = 0, fiveMv = 0;  // the last control period's supplies, mV (0: no divider fitted)
static const int kPedalPin = 4;  // ADC1_CH3, accelerator pedal through its divider (read and reported only; moves nothing)
static const int kServoPin = 14; // servo pulse, external 10 kOhm pull-down
static const int kRcTxPin = 17;  // UART1 TX to the RoboClaw S1 signal pin (Feature 010)
static const int kGearFwdPin = 11;  // the stock shifter's forward switch to GND, internal pull-up (Feature 010 D17)
static const int kGearRevPin = 12;  // and its reverse switch
static const int kRcRxPin = 10;  // UART1 RX from the RoboClaw S2 signal pin (Feature 010 D7: no GPIO18 terminal)
static const int kPwmChannel = 0;
static const int kPwmBits = 14;
static const uint32_t kPwmHz = 50;
static const uint32_t kSamplePeriodUs = 1000;
static const uint32_t kControlSamples = 10;  // 10 ms
static const uint32_t kReportSamples = 50;   // 50 ms

static steer::Loop loop_(steer::linkageConfig());

// ---------------------------------------------------------------- RoboClaw link (Feature 010 Step 2)
// One request per 20 ms slot. After B1 boots and after every RoboClaw restart it writes and reads back the safety
// settings (0.3 s serial timeout, 10.5..15.0 V, 20 A per motor); then it reads version, battery, currents,
// temperature and status, and sends zero duty every other slot (the RoboClaw's timeout counts only motor commands).
// In this build the only thing that sends a non-zero duty is the E4 test (command W, code 4), run by
// tools/roboclaw/e4.py with the motors connected and the wheels up.
struct RcSerial : rc::Port {
  void write(const uint8_t *data, size_t len) override { Serial1.write(data, len); }
  int read() override { return Serial1.read(); }
};
static RcSerial rcPort;
static rc::Link rcLink;
static rc::TimeoutTest e4;

// ---------------------------------------------------------------- propulsion (Feature 010 Steps 3-4)
// The core is lib/drive (host tested). Every control period B1 gathers its inputs, steps it, and sends its duty to
// both motors while armed. Nothing drives until ARM (from the CrowPanel's MOTORS tab); any fault disarms.
static drive::Drive drv;

// Spin test (W 6; wheels up, run by tools/roboclaw/e4.py --spin): forward 20 %, coast, reverse 20 %, coast, forward
// 40 %, coast; each step's mean current per motor and the PWM read at its end, reported as I,spin lines.
struct SpinStep { int16_t duty; uint32_t ms; const char *name; };
static const SpinStep kSpin[] = {{6553, 2000, "forward 20 %"}, {0, 1500, "coast"}, {-6553, 2000, "reverse 20 %"},
                                 {0, 1500, "coast"}, {13107, 2000, "forward 40 %"}, {0, 2000, "coast"}};
static int spinStep = -1;  // -1: not running
static int spinMask = 3;   // which motors the spin test drives: 1 M1 only, 2 M2 only, 3 both (W 6, 7, 8)
static uint32_t spinStatusOr = 0;  // RoboClaw status bits seen during the current step
static uint32_t spinAt = 0, spinN = 0;
static int32_t spinSum1 = 0, spinSum2 = 0, spinMax1 = 0, spinMax2 = 0;
static void spinBegin(int k) {
  spinStep = k;
  spinAt = millis();
  spinN = 0;
  spinSum1 = spinSum2 = spinMax1 = spinMax2 = 0;
  spinStatusOr = 0;
  if (kSpin[k].duty) rcLink.drive(spinMask & 1 ? kSpin[k].duty : 0, spinMask & 2 ? kSpin[k].duty : 0);
  else rcLink.stop();
}
static void spinPoll() {
  if (spinStep < 0) return;
  static uint32_t lastReads = 0;
  const rc::Telemetry &t = rcLink.telemetry();
  if (rcLink.counters().reads != lastReads && t.haveCurrents) {  // sample the currents as they are read
    lastReads = rcLink.counters().reads;
    spinSum1 += t.m1cA; spinSum2 += t.m2cA; ++spinN;
    spinStatusOr |= t.status;
    if (abs(t.m1cA) > spinMax1) spinMax1 = abs(t.m1cA);
    if (abs(t.m2cA) > spinMax2) spinMax2 = abs(t.m2cA);
  }
  if (!rcLink.online(micros()) || !rcLink.settingsOk() || drv.armed()) {
    rcLink.stop();
    Serial.printf("I,spin,ABORTED at %s: the link or settings were lost\n", kSpin[spinStep].name);
    spinStep = -1;
    return;
  }
  if (millis() - spinAt >= kSpin[spinStep].ms) {
    Serial.printf("I,spin,%s (M%s): current mean %.2f / %.2f A, peak %.2f / %.2f A (%lu reads); status seen %08lx\n",
                  kSpin[spinStep].name, spinMask == 1 ? "1" : spinMask == 2 ? "2" : "1+2", spinN ? spinSum1 / 100.0 / spinN : 0.0,
                  spinN ? spinSum2 / 100.0 / spinN : 0.0, spinMax1 / 100.0, spinMax2 / 100.0, (unsigned long)spinN,
                  (unsigned long)spinStatusOr);
    rcLink.requestPwm();
    if (spinStep + 1 < (int)(sizeof kSpin / sizeof kSpin[0])) spinBegin(spinStep + 1);
    else {
      rcLink.stop();
      spinStep = -1;
      Serial.printf("I,spin,DONE\n");
    }
  }
}
static drive::Inputs driveIn;  // the inputs of the last control period, also used by ARM
// READY from the controller (D21): Menu held 2 s starts the steering loop, then arms. One long rumble: armed;
// three short: refused (the reason is in the event line and on MOTORS).
static uint32_t menuSince = 0, readyArmBy = 0;
static bool menuFired = false;
static int fuseA = 30;         // the feed's current budget: the lower of fuse and wire (D12, D13, D15); each motor is
                               // limited to motorLimitForFuse() of it

// ---------------------------------------------------------------- Xbox controller (Feature 008 steering slice)
// The library's onLoop() can block for seconds while it connects, so it runs in its own task on core 0; the
// control loop (Arduino loop(), core 1) only reads a snapshot: the sticks, triggers and buttons. The controller sends a
// report only when something changes, so the snapshot is its state while the link is up (Feature 008 D20); the task
// stamps xboxAliveAt every pass, so a stuck task also counts as no link.
// Pairing (Feature 008 D19): B1 keeps one paired controller (its address in NVS) and reconnects only to it. PAIR NEW
// forgets it and accepts the next controller in pairing mode (its logo flashing fast), which becomes the paired one.
// Every connection is acknowledged by two short buzzes on the controller.
static XboxSeriesXControllerESP32_asukiaaa::Core xbox;
static portMUX_TYPE xboxMux = portMUX_INITIALIZER_UNLOCKED;
static steer::Pad xboxPad;                // guarded by xboxMux
static volatile uint32_t xboxAliveAt = 0;  // millis() of the task's last pass with the link up
static volatile bool xboxLinked = false, xboxPairRequest = false;
static char xboxLinkInfo[80] = "";         // the connection's parameters, reported once per connection
static volatile bool xboxLinkInfoNew = false;
static char xboxStatus[64] = "UNPAIRED";  // reported as I,xbox_ctrl,<status> when it changes
static volatile bool xboxStatusChanged = true;
static Preferences xboxPrefs;
// A rumble the control loop asks for (Feature 009 D7, Q4's patterns), sent by the controller task: 0 none,
// 1 one long (Xbox drive), 2 two short (back to the steering wheel; also the connect buzz), 3 three short (picked up).
static volatile uint8_t xboxBuzzReq = 0;

static void xboxSetStatus(const char *s) {
  portENTER_CRITICAL(&xboxMux);
  if (strcmp(xboxStatus, s) != 0) {
    strlcpy(xboxStatus, s, sizeof xboxStatus);
    xboxStatusChanged = true;
  }
  portEXIT_CRITICAL(&xboxMux);
}

static void xboxTarget(const String &addr) {
  NimBLEAddress a(std::string(addr.c_str()), 0);  // as the library does: public address type
  xbox.setTargetAddress(*a.getBase());
}

static void xboxBuzz(uint8_t pattern = 2) {
  XboxSeriesXHIDReportBuilder_asukiaaa::ReportBase r;
  r.setAllOff();
  r.v.select.left = r.v.select.right = true;
  r.v.power.left = r.v.power.right = 40;
  if (pattern == 4) {  // two long: propulsion disarmed (D21)
    r.v.timeActive = 35;
    r.v.timeSilent = 20;
    r.v.countRepeat = 1;
  } else if (pattern == 1) {
    r.v.timeActive = 40;  // one long: 0.4 s
    r.v.timeSilent = 0;
    r.v.countRepeat = 0;
  } else {
    r.v.timeActive = pattern == 3 ? 12 : 18;  // short: 0.18 s on (0.12 s for three)
    r.v.timeSilent = pattern == 3 ? 10 : 12;
    r.v.countRepeat = pattern == 3 ? 2 : 1;   // twice, or three times
  }
  xbox.writeHIDReport(r);
}

static void xboxTask(void *) {
  xboxPrefs.begin("xbox", false);
  String paired = xboxPrefs.getString("addr", "");
  bool pairing = paired.length() == 0;  // nothing paired yet: accept the first controller in pairing mode
  if (!pairing) xboxTarget(paired);
  else {
    xboxTarget("00:00:00:00:00:00");  // a target nobody has, plus: accept a controller in pairing mode
    xbox.setIgnoreTargetAddressToConnectToUnkownSearchingDevice(true);
  }
  xbox.begin();
  unsigned long seen = 0;
  bool wasLinked = false;
  uint8_t battery = 255;
  char st[64];
  for (;;) {
    if (xboxPairRequest) {  // PAIR NEW: forget the paired controller and accept one in pairing mode
      xboxPairRequest = false;
      xboxPrefs.remove("addr");
      paired = "";
      pairing = true;
      for (NimBLEClient *c : NimBLEDevice::getConnectedClients()) c->disconnect();
      NimBLEDevice::deleteAllBonds();
      xboxTarget("00:00:00:00:00:00");
      xbox.setIgnoreTargetAddressToConnectToUnkownSearchingDevice(true);
    }
    xbox.onLoop();
    uint8_t buzz = xboxBuzzReq;
    if (buzz) {
      xboxBuzzReq = 0;
      if (xbox.isConnected()) xboxBuzz(buzz);
    }
    bool linked = xbox.isConnected() && !xbox.isWaitingForFirstNotification();
    unsigned long at = xbox.getReceiveNotificationAt();
    if (linked && at != seen) {
      seen = at;
      const auto &n = xbox.xboxNotif;
      steer::Pad pad;
      pad.lx = ((float)n.joyLHori - 32768.0f) * (100.0f / 32768.0f);
      pad.ly = (32768.0f - (float)n.joyLVert) * (100.0f / 32768.0f);  // up is 0 in the HID report: forward + (E5)
      pad.ry = (32768.0f - (float)n.joyRVert) * (100.0f / 32768.0f);
      pad.rx = ((float)n.joyRHori - 32768.0f) * (100.0f / 32768.0f);
      pad.lt = (float)n.trigLT * (100.0f / 1023.0f);
      pad.rt = (float)n.trigRT * (100.0f / 1023.0f);
      pad.a = n.btnA; pad.b = n.btnB; pad.x = n.btnX; pad.y = n.btnY; pad.lb = n.btnLB; pad.rb = n.btnRB;
      pad.menu = n.btnStart;  // the Menu button (three lines)
      pad.view = n.btnSelect;  // the View button (two squares): toggles the control source (Feature 009 D7)
      portENTER_CRITICAL(&xboxMux);
      xboxPad = pad;
      portEXIT_CRITICAL(&xboxMux);
    }
    if (linked) xboxAliveAt = millis();
    if (linked && !wasLinked) {  // a connection: remember it if pairing, and buzz
      std::vector<NimBLEClient *> cs = NimBLEDevice::getConnectedClients();
      if (!cs.empty()) {
        String addr = cs[0]->getPeerAddress().toString().c_str();
        if (pairing) {
          xboxPrefs.putString("addr", addr);
          paired = addr;
          pairing = false;
          xbox.setIgnoreTargetAddressToConnectToUnkownSearchingDevice(false);
          xboxTarget(addr);
        }
        NimBLEConnInfo ci = cs[0]->getConnInfo();  // how soon a lost link is noticed: the supervision timeout
        snprintf(xboxLinkInfo, sizeof xboxLinkInfo, "interval %.2f ms; latency %u; supervision timeout %u ms",
                 ci.getConnInterval() * 1.25f, (unsigned)ci.getConnLatency(), (unsigned)ci.getConnTimeout() * 10u);
        xboxLinkInfoNew = true;
      }
      xboxBuzz();
      battery = 255;
    }
    wasLinked = linked;
    xboxLinked = linked;
    if (linked && xbox.battery != battery) battery = xbox.battery;
    if (pairing) snprintf(st, sizeof st, "PAIRING");
    else if (linked) snprintf(st, sizeof st, "CONNECTED %s %u%%", paired.c_str(), battery == 255 ? 0 : battery);
    else snprintf(st, sizeof st, "NOT_CONNECTED %s", paired.c_str());
    xboxSetStatus(st);
    vTaskDelay(pdMS_TO_TICKS(5));
  }
}

static uint32_t bootId = 0;
static steer::Gate *gate = nullptr;

static const char *resetReason(esp_reset_reason_t r) {
  switch (r) {
    case ESP_RST_POWERON: return "POWERON";
    case ESP_RST_EXT: return "EXTERNAL";
    case ESP_RST_SW: return "SOFTWARE";
    case ESP_RST_PANIC: return "PANIC";
    case ESP_RST_INT_WDT: return "INT_WDT";
    case ESP_RST_TASK_WDT: return "TASK_WDT";
    case ESP_RST_WDT: return "OTHER_WDT";
    case ESP_RST_BROWNOUT: return "BROWNOUT";
    default: return "UNKNOWN";
  }
}

// The window and the jog range: printed again whenever an end changes (D33), so the bench service's copy follows.
static void printWindow() {
  const steer::Config &c = loop_.config();
  Serial.printf("I,servo,%lu Hz; start where the servo is (raw %.0f at %ld us, %.2f counts/us); window %ld..%ld us; "
                "dir %+ld; center %ld us\n", (unsigned long)kPwmHz, c.straightRaw, (long)c.centerUs, c.countsPerUs,
                (long)c.minUs, (long)c.maxUs, (long)c.dir, (long)c.servoCenterUs);
  Serial.printf("I,jog,needs calibration; %.0f counts inside its locks; %.2f counts/us; stop after %.0f us without "
                "movement; 5 us nudges to %.0f us past; ease after %lu ms; range %ld..%ld us\n", c.jogLockMarginCounts,
                c.countsPerUs, c.manualStallUs, c.manualNudgeUs, (unsigned long)c.nudgeIdleMs,
                (long)(c.minUs - c.manualMarginUs), (long)(c.maxUs + c.manualMarginUs));
}

static void printIdentity() {
  const steer::Config &c = loop_.config();
  Serial.printf("I,fw_rev,%s\n", FW_REV);
  Serial.printf("I,firmware,steer-loop (Feature 007 bench steering loop; servo GPIO%d)\n", kServoPin);
  Serial.printf("I,boot,%04lx\n", (unsigned long)bootId);
  Serial.printf("I,reset_reason,%s\n", resetReason(esp_reset_reason()));
  Serial.printf("I,psram_found,%s\n", psramFound() ? "yes" : "no");
  Serial.printf("I,adc,GPIO%d upper, GPIO%d lower, GPIO%d rail, GPIO%d pedal (F lines, report only), 12-bit, 11 dB, "
                "1000 Hz, 10 ms control, 50 ms reports\n", kUpperPin, kLowerPin, kRailPin, kPedalPin);
  const rc::Settings &rs = rcLink.settings();
  Serial.printf("I,roboclaw_link,UART1 TX GPIO%d RX GPIO%d 115200 8N1; address 0x80; one request per 20 ms; settings "
                "written and checked at boot: serial timeout %u ms, battery %.1f..%.1f V, %.1f A per motor; duty only "
                "from the E4 test\n", kRcTxPin, kRcRxPin, rs.timeout100ms * 100u, rs.battMinDv / 10.0, rs.battMaxDv / 10.0,
                rs.maxCurrent10mA / 100.0);
  if (rcLink.telemetry().version[0]) Serial.printf("I,roboclaw,%s\n", rcLink.telemetry().version);
  printWindow();
  Serial.printf("I,loop,stop %.1f %%; restart %.1f %%; rate %.0f us/s per %% (%.0f..%.0f); link %lu ms; progress check %s; "
                "request limit %.0f %%\n",
                c.stopTolPct, c.startTolPct, c.gainUsPerSPerPct, c.minRateUsPerS, c.maxRateUsPerS,
                (unsigned long)c.linkTimeoutMs, c.progressCheck ? "on" : "off", c.reqLimitPct);
  Serial.printf("I,xbox,Series controller over BLE; mapped stick steers in source XBOX while the enable button is held; "
                "link lost for %lu ms: hold; the stop button latches HOLD; View toggles WHEEL/XBOX (back to the wheel: "
                "it takes over within %.0f %% of the wheels)\n", (unsigned long)c.ctrlTimeoutMs, c.pickupTolPct);
  Serial.printf("I,ready,hold Menu on the controller 2 s: start steering, then arm (one long rumble: armed; three "
                "short: refused)\n");
  Serial.printf("I,drive,propulsion: ARM from the MOTORS tab; XBOX: hold the enable button and use the mapped throttle "
                "(RB boosts); KID: the pedal in the shifter's direction (GPIO%d forward, GPIO%d reverse; neutral: none);",
                kGearFwdPin, kGearRevPin);
  Serial.printf("I,drive_limits,parent max power %d %%, boost %d %%, rise %.0f %%/s, stick deadband "
                "%.0f %%; any fault disarms\n", drv.settings().maxPct, drv.settings().boostPct, drv.limits().risePctPerS,
                drv.limits().stickDeadbandPct);
  Serial.printf("I,stall,%s; slack %.0f us; then %.0f us or %lu ms without %.1f %% movement; relief %.0f us\n",
                c.stallCheck ? "on" : "off", c.slackUs, c.stallPushUs, (unsigned long)c.stallMs, c.stallMovePct, c.reliefUs);
}

static void writePulse() {
  uint32_t duty = 0;
  if (loop_.pulsing()) duty = (uint32_t)lroundf(loop_.pulseUs() * (float)(1u << kPwmBits) / 20000.0f);
  ledcWrite(kPwmChannel, duty);  // 0: the pin stays low, no pulses
}

static void answer(const steer::Command &cmd, const steer::Result &r) {
  char line[200];
  int n = steer::answerLine(line, sizeof line, cmd.boot, cmd.id, r);
  if (n > 0) {
    Serial.write((const uint8_t *)line, n);
    Serial.write('\n');
  }
}

static void handleLine(const char *line, uint32_t nowMs) {
  steer::Command cmd;
  if (!steer::parseCommand(line, cmd)) return;  // noise or a bad checksum: never acted on
  loop_.linkSeen(nowMs);
  if (cmd.kind == 'B') return;
  if (cmd.kind == 'I') { printIdentity(); return; }
  steer::Result g = gate->admit(cmd);
  if (g.code != steer::Result::Ok) { answer(cmd, g); return; }
  steer::Result r;
  switch (cmd.kind) {
    case 'P': r = cmd.gen ? loop_.loadCal(cmd.upper, cmd.lower, cmd.gen) : loop_.clearCal(); break;
    case 'S': r = loop_.start(nowMs); break;
    case 'H': r = loop_.hold(); break;
    case 'X': r = loop_.off(); break;
    case 'J': r = loop_.jog(cmd.jogUs, nowMs); break;
    case 'C': r = loop_.centerServo(nowMs); break;
    case 'V': r = loop_.setSpeed(cmd.speed); break;
    case 'O': r = loop_.setSource(cmd.source, millis()); break;
    case 'G':  // PAIR NEW controller: never while the Xbox controller is the steering source of a driven servo
      if (loop_.source() == steer::Source::Xbox && loop_.pulsing())
        r.code = steer::Result::Refused, r.msg = "the Xbox controller is steering: SERVO OFF first";
      else {
        xboxPairRequest = true;
        r.code = steer::Result::Ok, r.msg = "pairing: hold the controller's pair button until its logo flashes fast";
      }
      break;
    case 'A':  // Feature 010: ARM (1) or DISARM (0); B1 decides ARM against its own rules
      if (cmd.value == 0) {
        drv.disarm(drive::Reason::Operator);
        rcLink.stop();
        r.code = steer::Result::Ok, r.msg = "DISARMED";
      } else if (e4.running() || spinStep >= 0) {
        r.code = steer::Result::Refused, r.msg = "a RoboClaw test is running";
      } else {
        drive::ArmResult a = drv.arm(millis(), driveIn);
        r.code = a.ok ? steer::Result::Ok : steer::Result::Refused, r.msg = a.msg;
      }
      break;
    case 'N':
      if (cmd.value < 5 || cmd.value > 50) r.code = steer::Result::Refused, r.msg = "max power must be 5..50 %";
      else drv.settings().maxPct = cmd.value, r.code = steer::Result::Ok, r.msg = "max power set";
      break;
    case 'D':
      if (cmd.value != 0 && cmd.value != 1) r.code = steer::Result::Refused, r.msg = "shifter must be 0 or 1";
      else if (drv.armed() && driveIn.source == drive::Source::Kid)
        r.code = steer::Result::Refused, r.msg = "DISARM before changing the shifter setting";
      else drv.settings().shifter = cmd.value == 1, r.code = steer::Result::Ok, r.msg = cmd.value ? "shifter used" : "no shifter: pedal forward only";
      break;
    case 'E':
      if (cmd.value < 5 || cmd.value > 50) r.code = steer::Result::Refused, r.msg = "kid max power must be 5..50 %";
      else drv.settings().kidMaxPct = cmd.value, r.code = steer::Result::Ok, r.msg = "kid max power set";
      break;
    case 'U':
      if (cmd.value < 20 || cmd.value > 100) r.code = steer::Result::Refused, r.msg = "boost power must be 20..100 %";
      else drv.settings().boostPct = cmd.value, r.code = steer::Result::Ok, r.msg = "boost power set";
      break;
    case 'K':
    case 'Q':
      if (cmd.value < 0 || cmd.value > 4095) r.code = steer::Result::Refused, r.msg = "pedal reading must be 0..4095";
      else if (drv.armed() && driveIn.source == drive::Source::Kid)
        r.code = steer::Result::Refused, r.msg = "DISARM before calibrating the pedal";
      else {
        (cmd.kind == 'K' ? drv.settings().pedalLo : drv.settings().pedalHi) = cmd.value;
        r.code = steer::Result::Ok, r.msg = cmd.kind == 'K' ? "pedal released reading set" : "pedal full reading set";
      }
      break;
    case 'F': {  // D13: the fuse rating; each motor's current limit follows, written to the RoboClaw and checked
      int lim = drive::motorLimitForFuse(cmd.value);
      if (cmd.value < drive::kFuseMinA || cmd.value > drive::kFuseMaxA)
        r.code = steer::Result::Refused, r.msg = "current budget must be 10..60 A";
      else if (drv.armed() || e4.running() || spinStep >= 0)
        r.code = steer::Result::Refused, r.msg = "DISARM before changing the fuse or wire";
      else if (!rcLink.setCurrentLimit((uint32_t)lim * 100))
        r.code = steer::Result::Refused, r.msg = "the motors are being driven";
      else {
        fuseA = cmd.value;
        r.code = steer::Result::Ok, r.msg = "current budget set; motor current limit rewritten";
        Serial.printf("I,event,current budget %d A: each motor limited to %d A (both %d A); RoboClaw settings rewritten\n", fuseA,
                      lim, 2 * lim);
      }
      break;
    }
    case 'W': {  // Feature 010 E4: the RoboClaw's serial timeout, motors connected and the wheels up
      if (drv.armed()) {
        r.code = steer::Result::Refused, r.msg = "DISARM before the E4 test";
        break;
      }
      if (cmd.test >= 6 && cmd.test <= 8) {  // the spin test (wheels up): 6 both motors, 7 M1 only, 8 M2 only
        if (spinStep >= 0 || e4.running()) r.code = steer::Result::Refused, r.msg = "a test is running";
        else if (!rcLink.online(micros()) || !rcLink.settingsOk())
          r.code = steer::Result::Refused, r.msg = "the RoboClaw is not ready";
        else {
          spinMask = cmd.test == 7 ? 1 : cmd.test == 8 ? 2 : 3;
          spinBegin(0);
          r.code = steer::Result::Ok, r.msg = "spin test started: forward 20, reverse 20, forward 40 %";
        }
        break;
      }
      const char *why = "";
      rc::TimeoutTest::Config tc;
      tc.currentGuard = false;  // motors connected for E4 now (2026-11-22); codes 4 and 5 are the same test
      e4.configure(tc);
      if (cmd.test != 4 && cmd.test != 5) r.code = steer::Result::Refused, r.msg = "unknown RoboClaw test (E4 is 4 or 5)";
      else if (e4.start(micros(), rcLink, why)) r.code = steer::Result::Ok, r.msg = "E4 started: 20 % test duty, then two silences";
      else r.code = steer::Result::Refused, r.msg = why;
      break;
    }
    case 'T': r = loop_.setTravel(cmd.travel); break;
    case 'M': r = loop_.setMapping(cmd.mapping); break;
    case 'Y':
    case 'Z':
      r = loop_.setEnd(cmd.kind == 'Y' ? +1 : -1, cmd.endUs);
      if (r.code == steer::Result::Ok) printWindow();
      break;
  }
  writePulse();
  answer(cmd, r);
  Serial.printf("I,event,command %c id %lu -> %s; state %s\n", cmd.kind, (unsigned long)cmd.id, r.msg,
                steer::stateName(loop_.state()));
}

// The M line, and an event line when the link comes or goes, the RoboClaw restarts, or its version is read.
static void reportRoboClaw(uint32_t tMs) {
  const rc::Telemetry &v = rcLink.telemetry();
  const rc::Counters &c = rcLink.counters();
  bool online = rcLink.online(micros());
  static bool wasOnline = false;
  static uint32_t versionsSeen = 0, resetsSeen = 0, settingsSeen = 0, settingsFailSeen = 0, settingsLostSeen = 0;
  if (c.settingsLost != settingsLostSeen) {
    settingsLostSeen = c.settingsLost;
    Serial.printf("I,event,RoboClaw settings unknown (a dropout, or the timeout check found them changed); writing them again\n");
  }
  if (c.settingsDone != settingsSeen) {
    settingsSeen = c.settingsDone;
    Serial.printf("I,event,RoboClaw safety settings written and checked\n");
  }
  if (c.settingsFailed != settingsFailSeen) {
    settingsFailSeen = c.settingsFailed;
    Serial.printf("I,event,RoboClaw safety settings did not read back as written; writing them again\n");
  }
  if (online != wasOnline) {
    wasOnline = online;
    Serial.printf("I,event,RoboClaw %s\n", online ? "online" : "not answering");
  }
  if (rcLink.versionCount() != versionsSeen) {
    versionsSeen = rcLink.versionCount();
    Serial.printf("I,roboclaw,%s\n", v.version);
  }
  if (c.resets != resetsSeen) {
    resetsSeen = c.resets;
    Serial.printf("I,event,RoboClaw reset warning (it restarted, or this is B1's first status read)\n");
  }
  char f[5][12];
  auto num = [](char *o, bool have, long x) { have ? snprintf(o, 12, "%ld", x) : snprintf(o, 12, "-"); };
  num(f[0], v.haveBatt, v.battDv);
  num(f[1], v.haveCurrents, v.m1cA);
  num(f[2], v.haveCurrents, v.m2cA);
  num(f[3], v.haveTemp, v.tempDc);
  v.haveStatus ? snprintf(f[4], 12, "%08lx", (unsigned long)v.status) : snprintf(f[4], 12, "-");
  char body[200], line[220];
  snprintf(body, sizeof body, "M,%04lx,%lu,%d,%s,%s,%s,%s,%s,%08lx,%lu,%lu,%lu,%lu,%lu,%lu,%d,%d,%d,%d,%s,%ld,%ld,%ld,%d,"
           "%d,%d,%d,%d,%d,%ld,%s,%d,%lu,%d,%s,%d,%ld,%ld", (unsigned long)bootId,
           (unsigned long)tMs, online ? 1 : 0, f[0], f[1], f[2], f[3], f[4], (unsigned long)v.statusSeen,
           (unsigned long)c.reads, (unsigned long)c.timeouts, (unsigned long)c.crcErrors, (unsigned long)c.resets,
           (unsigned long)c.lastReplyUs, (unsigned long)c.maxReplyUs, rcLink.settingsOk() ? 1 : 0, rcLink.duty1(),
           rcLink.duty2(), drv.armed() ? 1 : 0, drive::reasonName(drv.reason()), lroundf(drv.outPct() * 10),
           lroundf(drv.requestPct() * 10), lroundf(drv.capPct()), drv.boosting() ? 1 : 0, drv.settings().maxPct,
           drv.settings().boostPct, drv.settings().pedalLo, drv.settings().pedalHi, driveIn.pedalRaw,
           lroundf(driveIn.stickPct * 10), driveIn.source == drive::Source::Xbox ? "XBOX" : "KID", fuseA,
           (unsigned long)(rcLink.settings().maxCurrent10mA / 100), drv.settings().kidMaxPct,
           drive::gearName(driveIn.gear), drv.settings().shifter ? 1 : 0, lroundf(railMv), lroundf(fiveMv));
  int n = steer::frame(line, sizeof line, body);
  if (n > 0) {
    Serial.write((const uint8_t *)line, n);
    Serial.write('\n');
  }
}

void setup() {
  // The servo pin first: driven low before anything else, so the servo sees no pulse.
  pinMode(kServoPin, OUTPUT);
  digitalWrite(kServoPin, LOW);
  ledcSetup(kPwmChannel, kPwmHz, kPwmBits);
  ledcAttachPin(kServoPin, kPwmChannel);
  ledcWrite(kPwmChannel, 0);

  Serial.begin(115200);
  delay(200);
  do bootId = esp_random() & 0xFFFF; while (bootId == 0);
  static steer::Gate g(bootId);
  gate = &g;
  analogReadResolution(12);
  analogSetPinAttenuation(kUpperPin, ADC_11db);
  analogSetPinAttenuation(kLowerPin, ADC_11db);
  analogSetPinAttenuation(kRailPin, ADC_11db);
  analogSetPinAttenuation(kFivePin, ADC_11db);
  analogSetPinAttenuation(kPedalPin, ADC_11db);
  Serial1.begin(115200, SERIAL_8N1, kRcRxPin, kRcTxPin);
  pinMode(kGearFwdPin, INPUT_PULLUP);  // a closed shifter switch pulls its pin to GND
  pinMode(kGearRevPin, INPUT_PULLUP);
  printIdentity();
  xTaskCreatePinnedToCore(xboxTask, "xbox", 8192, nullptr, 1, nullptr, 0);
}

void loop() {
  static char buf[128];
  static size_t len = 0;
  static uint32_t next = micros();
  static uint32_t nCtl = 0, nRep = 0;
  static uint32_t ctlUp = 0, ctlLo = 0;
  // This control period's spreads (D25), the lowest and highest sample left out (D27: one spike is not a jumping pot).
  static uint32_t cUp[2] = {4095, 4095}, cUpHi[2] = {0, 0}, cLo[2] = {4095, 4095}, cLoHi[2] = {0, 0};
  auto track = [](uint32_t v, uint32_t lo2[2], uint32_t hi2[2]) {
    if (v < lo2[0]) lo2[1] = lo2[0], lo2[0] = v; else if (v < lo2[1]) lo2[1] = v;
    if (v > hi2[0]) hi2[1] = hi2[0], hi2[0] = v; else if (v > hi2[1]) hi2[1] = v;
  };
  static uint32_t ctlRail = 0, ctlFive = 0;  // the supplies' pin mV, summed over the control period (D26)
  static uint32_t upMin = 4095, upMax = 0, loMin = 4095, loMax = 0;
  static uint64_t upSum = 0, loSum = 0, upMv = 0, loMv = 0, rail = 0;
  static uint32_t pdMin = 4095, pdMax = 0, ctlPd = 0;
  static uint64_t pdSum = 0, pdMv = 0;

  while (Serial.available()) {
    char c = (char)Serial.read();
    if (c == '\n' || c == '\r') {
      if (len) {
        buf[len] = 0;
        handleLine(buf, millis());
        len = 0;
      }
    } else if (len < sizeof buf - 1) {
      buf[len++] = c;
    } else {
      len = 0;  // overlong: drop
    }
  }

  rcLink.poll(micros(), rcPort);
  spinPoll();
  if (e4.step(micros(), rcLink)) Serial.printf("I,event,E4 %s\nI,e4,%s\n", e4.result(), e4.result());
  if ((int32_t)(micros() - next) < 0) return;
  next += kSamplePeriodUs;

  uint32_t up = analogRead(kUpperPin);
  uint32_t lo = analogRead(kLowerPin);
  ctlUp += up;
  ctlLo += lo;
  track(up, cUp, cUpHi);
  track(lo, cLo, cLoHi);
  upSum += up;
  loSum += lo;
  if (up < upMin) upMin = up;
  if (up > upMax) upMax = up;
  if (lo < loMin) loMin = lo;
  if (lo > loMax) loMax = lo;
  upMv += analogReadMilliVolts(kUpperPin);
  loMv += analogReadMilliVolts(kLowerPin);
  uint32_t railPin = analogReadMilliVolts(kRailPin), fivePin = analogReadMilliVolts(kFivePin);
  rail += railPin;
  ctlRail += railPin;
  ctlFive += fivePin;
  uint32_t pd = analogRead(kPedalPin);
  pdSum += pd;
  ctlPd += pd;
  if (pd < pdMin) pdMin = pd;
  if (pd > pdMax) pdMax = pd;
  pdMv += analogReadMilliVolts(kPedalPin);

  if (++nCtl == kControlSamples) {
    static bool wasLinked = false;
    uint32_t nowCtl = millis();
    bool ctrlFresh = xboxLinked && nowCtl - xboxAliveAt <= 100;
    steer::Pad pad;  // all released unless the link is up
    if (ctrlFresh) {  // the link is up: the snapshot is the controller's state
      portENTER_CRITICAL(&xboxMux);
      pad = xboxPad;
      portEXIT_CRITICAL(&xboxMux);
      static uint32_t resumesSeen = 0;
      loop_.controllerInput(nowCtl, pad);
      if (loop_.resumeCount() != resumesSeen) {  // the resume button was used (Feature 008 D21)
        resumesSeen = loop_.resumeCount();
        Serial.printf("I,event,controller resume -> %s; state %s\n", loop_.resumeResult(), steer::stateName(loop_.state()));
      }
      static uint32_t viewsSeen = 0, pickupsSeen = 0;
      if (loop_.viewCount() != viewsSeen) {  // View pressed (Feature 009 D7)
        viewsSeen = loop_.viewCount();
        bool okView = strncmp(loop_.viewResult(), "OK", 2) == 0;
        Serial.printf("I,event,View -> %s; source %s; state %s\n", loop_.viewResult(),
                      loop_.source() == steer::Source::Xbox ? "XBOX" : "WHEEL", steer::stateName(loop_.state()));
        if (okView) xboxBuzzReq = loop_.source() == steer::Source::Xbox ? 1 : 2;
      }
      if (loop_.pickupCount() != pickupsSeen) {  // the steering wheel took over after a View hand-back
        pickupsSeen = loop_.pickupCount();
        Serial.printf("I,event,steering wheel picked up the steering\n");
        xboxBuzzReq = 3;
      }
    }
    if (xboxLinkInfoNew) {
      xboxLinkInfoNew = false;
      Serial.printf("I,xbox_link,%s\n", xboxLinkInfo);
    }
    if (xboxLinked != wasLinked) {
      wasLinked = xboxLinked;
      Serial.printf("I,event,Xbox controller %s\n", wasLinked ? "connected" : "not connected");
    }
    static uint32_t statusAt = 0;
    if (xboxStatusChanged || millis() - statusAt >= 2000) {  // repeated, so a bridge started later still sees it
      statusAt = millis();
      char st[64];
      portENTER_CRITICAL(&xboxMux);
      strlcpy(st, xboxStatus, sizeof st);
      xboxStatusChanged = false;
      portEXIT_CRITICAL(&xboxMux);
      Serial.printf("I,xbox_ctrl,%s\n", st);
    }
    // D26: the pots run on B1's 3.3 V and the ADC reads absolute volts, so a sagging rail shrinks every reading;
    // with the divider fitted the readings are scaled back to a nominal 3.30 V and a low rail holds the steering.
    float railPin = (float)ctlRail / nCtl, fivePin = (float)ctlFive / nCtl;
    railMv = kRailDividerFitted && steer::supplyPlausible(railPin, steer::kRailNominalMv) ? 2.0f * railPin : 0;
    fiveMv = kFiveDividerFitted && steer::supplyPlausible(fivePin, steer::kFiveNominalMv) ? 2.0f * fivePin : 0;
    float k = kRailDividerFitted ? steer::supplyScale(railPin, steer::kRailNominalMv) : 1.0f;
    if (railMv > 0 && railMv < steer::kRailLowMv && !loop_.supplyIsLow()) {
      loop_.supplyLow(true);
      Serial.printf("I,event,B1 3.3 V supply low: %.0f mV; steering refused / held\n", railMv);
    } else if (loop_.supplyIsLow() && (railMv == 0 || railMv >= steer::kRailOkMv)) {
      loop_.supplyLow(false);
      Serial.printf("I,event,B1 3.3 V supply back: %.0f mV\n", railMv);
    }
    float upSpread = cUpHi[1] > cUp[1] ? (float)(cUpHi[1] - cUp[1]) : 0.0f;
    float loSpread = cLoHi[1] > cLo[1] ? (float)(cLoHi[1] - cLo[1]) : 0.0f;
    loop_.sensorSpread(upSpread * k, loSpread * k);  // D25: a jumping pot holds the loop
    {  // D27: say how noisy when the noise guard trips
      static steer::Reason lastReason = steer::Reason::None;
      static float upPeak = 0, loPeak = 0;
      upPeak = upSpread > upPeak ? upSpread : upPeak * 0.98f;
      loPeak = loSpread > loPeak ? loSpread : loPeak * 0.98f;
      steer::Reason r = loop_.reason();
      if (r != lastReason && (r == steer::Reason::LowerNoisy || r == steer::Reason::UpperNoisy))
        Serial.printf("I,event,%s: recent spread peaks upper %.0f lower %.0f counts (limit %.0f)\n", steer::reasonName(r),
                      upPeak, loPeak, loop_.config().noiseCounts);
      lastReason = r;
    }
    cUp[0] = cUp[1] = cLo[0] = cLo[1] = 4095;
    cUpHi[0] = cUpHi[1] = cLoHi[0] = cLoHi[1] = 0;
    ctlRail = ctlFive = 0;
    loop_.step(millis(), (float)ctlUp / nCtl * k, (float)ctlLo / nCtl * k);
    writePulse();

    // Propulsion (Feature 010): the inputs, one step of the core, and the duty to both motors while armed.
    const steer::Mapping &map = loop_.mapping();
    const rc::Telemetry &rt = rcLink.telemetry();
    drive::Inputs in;
    in.source = loop_.source() == steer::Source::Xbox ? drive::Source::Xbox : drive::Source::Kid;
    in.controllerLinked = ctrlFresh;
    in.enableMapped = map.enable != steer::EnableButton::None;
    in.enableHeld = ctrlFresh && in.enableMapped && map.enabled(pad);
    in.stopPressed = ctrlFresh && map.stopPressed(pad);
    in.boostHeld = ctrlFresh && pad.rb;
    in.boostAllowed = map.enable != steer::EnableButton::RB;
    in.stickPct = ctrlFresh ? map.throttlePct(pad) : 0;  // the mapped throttle (D16): a stick, the triggers or A / X
    in.pedalRaw = (int)((float)ctlPd / nCtl * steer::supplyScale(fivePin, steer::kFiveNominalMv));  // the pedal runs on 5 V (D26)
    {  // the shifter (D17): a reading must hold for 3 control periods (30 ms) before it counts
      bool fw = digitalRead(kGearFwdPin) == LOW, rv = digitalRead(kGearRevPin) == LOW;
      drive::Gear raw = fw && rv ? drive::Gear::Fault : fw ? drive::Gear::Forward : rv ? drive::Gear::Reverse
                                                                                      : drive::Gear::Neutral;
      static drive::Gear seen = drive::Gear::Neutral, stable = drive::Gear::Neutral;
      static uint8_t same = 0;
      if (raw == seen) {
        if (same < 3) ++same;
      } else {
        seen = raw;
        same = 1;
      }
      if (same >= 3 && stable != seen) {
        stable = seen;
        Serial.printf("I,event,shifter %s\n", stable == drive::Gear::Forward ? "FORWARD" : stable == drive::Gear::Reverse
                      ? "REVERSE" : stable == drive::Gear::Neutral ? "NEUTRAL" : "FAULT (forward and reverse both closed)");
      }
      in.gear = stable;
    }
    in.loopRunning = loop_.state() == steer::State::Tracking || loop_.state() == steer::State::OnTarget;
    in.rcReady = rcLink.online(micros()) && rcLink.settingsOk();
    in.battKnown = rt.haveBatt;
    in.battDv = rt.battDv;
    in.rcStatus = rt.haveStatus ? rt.status : 0;
    driveIn = in;
    // READY (D21): Menu held 2 s.
    if (ctrlFresh && pad.menu) {
      if (!menuSince) menuSince = nowCtl, menuFired = false;
      if (!menuFired && nowCtl - menuSince >= 2000) {
        menuFired = true;
        if (drv.armed()) {
          Serial.printf("I,event,READY: already armed\n");
        } else if (e4.running() || spinStep >= 0) {
          Serial.printf("I,event,READY refused: a RoboClaw test is running\n");
          xboxBuzzReq = 3;
        } else {
          steer::Result s = loop_.start(nowCtl, true);  // START's checks, but the wheels may be off center (D23)
          writePulse();
          Serial.printf("I,event,READY: steering %s (%s)\n", s.code == steer::Result::Ok ? "started" : "refused", s.msg);
          if (s.code == steer::Result::Ok) readyArmBy = nowCtl + 1000;  // arm once the loop is tracking
          else xboxBuzzReq = 3;
        }
      }
    } else {
      menuSince = 0;
    }
    if (readyArmBy) {
      if (in.loopRunning) {
        drive::ArmResult a = drv.arm(nowCtl, in);
        Serial.printf("I,event,READY: %s\n", a.msg);
        if (!a.ok) xboxBuzzReq = 3;  // armed: the arming rumble below
        readyArmBy = 0;
      } else if ((int32_t)(nowCtl - readyArmBy) >= 0) {
        Serial.printf("I,event,READY: the steering loop did not start tracking; not armed\n");
        xboxBuzzReq = 3;
        readyArmBy = 0;
      }
    }
    if (!e4.running() && spinStep < 0) {
      static bool wasArmed = false, wasBoosting = false;
      int16_t duty = drv.step(nowCtl, in);
      if (drv.armed()) {
        if (!rcLink.drive(duty, duty)) drv.disarm(drive::Reason::RoboClaw);
      } else if (rcLink.driving()) {
        rcLink.stop();
      }
      if (drv.armed() != wasArmed) {
        wasArmed = drv.armed();
        if (wasArmed) Serial.printf("I,event,propulsion ARMED\n");
        else Serial.printf("I,event,propulsion DISARMED: %s\n", drive::reasonName(drv.reason()));
        xboxBuzzReq = wasArmed ? 1 : 4;  // every arm: one long; every disarm: two long (D21)
      }
      if (drv.boosting() != wasBoosting) {
        wasBoosting = drv.boosting();
        Serial.printf("I,event,boost %s\n", wasBoosting ? "ON" : "OFF");
      }
    }
    nCtl = 0;
    ctlUp = ctlLo = 0;
    ctlPd = 0;
  }

  if (++nRep == kReportSamples) {
    uint32_t t = millis();
    Serial.printf("D,%lu,%lu,%lu,%lu,%lu,%lu,%lu\n", (unsigned long)t, (unsigned long)nRep, (unsigned long)(upSum / nRep),
                  (unsigned long)upMin, (unsigned long)upMax, (unsigned long)(upMv / nRep), (unsigned long)(rail / nRep));
    Serial.printf("E,%lu,%lu,%lu,%lu,%lu,%lu,0\n", (unsigned long)t, (unsigned long)nRep, (unsigned long)(loSum / nRep),
                  (unsigned long)loMin, (unsigned long)loMax, (unsigned long)(loMv / nRep));
    Serial.printf("F,%lu,%lu,%lu,%lu,%lu,%lu,0\n", (unsigned long)t, (unsigned long)nRep, (unsigned long)(pdSum / nRep),
                  (unsigned long)pdMin, (unsigned long)pdMax, (unsigned long)(pdMv / nRep));
    char line[200];
    int n = steer::loopLine(line, sizeof line, bootId, t, loop_, gate->lastId());
    if (n > 0) {
      Serial.write((const uint8_t *)line, n);
      Serial.write('\n');
    }
    static bool rcReport = false;
    if ((rcReport = !rcReport)) reportRoboClaw(t);
    nRep = 0;
    upSum = loSum = upMv = loMv = rail = 0;
    upMin = loMin = pdMin = 4095;
    upMax = loMax = pdMax = 0;
    pdSum = pdMv = 0;
  }
}
