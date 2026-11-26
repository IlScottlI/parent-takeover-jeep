// Bench display for the CrowPanel 7.0-inch (DIS08070H, hardware V3.0): touchscreen steering
// sensor calibration (Feature 005, TP-008), the bench steering loop (Feature 007, TP-010) and the servo shaft test
// (TP-010 R4, served by tools/bench/servo_bench.py instead of the bench service).
//
// Talks only to the workstation bench bridge over UART0 (the panel's CH340 USB port).
// It receives checksummed lines (S sensor signal, C sensor calibration state, A answer,
// T sensor parts, M module, Q steering loop) and sends two kinds back: H, a heartbeat once
// a second, and K, a request made by a touch (capture a point, save, start over, cancel,
// clear, replace sensor; START, HOLD or OFF for the steering loop). Requests carry this
// boot's id and a request id that only increases (R30); the bridge executes each at most
// once and answers it. The bridge passes only START, HOLD and OFF on to B1, which runs the
// loop and checks every start itself. Bench only.
//
// Display and reset settings are Elecrow's (V3.0 examples in
// github.com/Elecrow-RD/CrowPanel-7.0-HMI-ESP32-Display-800x480): RGB pins, porches,
// backlight on GPIO2, PCA9557 expander (I2C 0x18 on GPIO19/20) releasing the panel and
// touch reset; 15 MHz pixel clock, internal-RAM draw buffer, pushImageDMA (TP-003 run 1).
// Touch is Elecrow's: GT911 on I2C GPIO19/20, no INT or RST pin, read with TAMC_GT911 in
// ROTATION_NORMAL and mapped 800..0 -> 0..799 (example/V3.0/Arduino/Course touch.h).
//
// Lines received ('*' then two hex digits of the XOR of the characters before it):
//   S,seq,sensor,state,age_ms,raw,rmin,rmax,mv,filtered,stable,means_pp_x100,raw_pp_x100,band,pos_x10,pos_src
//   C,sensor,installed,channel,part_id,part_label,status,dL,dC,dR,sL,sC,sR,rules_src,order,span_x10,span_ok,
//     margin_left,margin_right,margin_ok,valid,profile_id,saved_at,note
//   A,boot,request_id,OK|REFUSED|IGNORED,message
//   T,part_id,label[,part_id,label...]
//   M,id,state,fw,uptime_s,age_ms,rate_x10,errors,restarts,reset
//   Q,link,state,reason,pulse_us,req_x10,act_x10,err_x10,moving,limit,b1_cal,saved_cal,startable,note,
//     held_us,win_min,win_max,jog_min,jog_max,dir,center_us      (servo position and limits, Feature 007 D24)
//     ,speed,speed_set,travel,travel_set                  (steering speed in B1 and as set, us/s, D28; max travel, %, D29)
//     ,source,controller                                  (WHEEL|XBOX; the Xbox controller NONE|OK|STALE; Feature 008)
//     ,pairing,map,map_set,enable                          (Feature 008 D19, D20)
//     ,right_end,right_end_set,left_end,left_end_set       (the window's ends, us from the center, used and set; D33)
//   G,state,side,pulse_us,text                          (the end sweep: IDLE|RIGHT|LEFT|FOUND|STOPPED; D34)
//   V,link,ON|OFF,pulse_us,off_in_s,last_us,upper,lower,shaft,shaft_state,steady,spread,baseline,baseline_us,measuring,
//     summary                                         (servo test: B1's servo-center report and the test's state)
//   W,slot,index,prev_us,new_us,before,after,delta,settled,rotation   (servo test: one test move, slot 0 newest)
//   Z,PINRESET                                        (clear the parent PIN; sent by `bench.sh pin-reset` over this
//                                                      USB port only, so it needs the cable; Feature 010 D19)
//   P,link,online,settings_ok,armed,reason,out_x10,req_x10,cap,boost,source,batt_dv,m1_ca,m2_ca,temp_dc,status,
//     max_b1,max_set,boost_b1,boost_set,pedal_lo,pedal_hi,pedal_lo_set,pedal_hi_set,pedal_raw,stick_x10
//     ,fuse_b1,fuse_set,motor_limit_a,kid_b1,kid_set,wire_awg_set,budget_set
//                                                       (propulsion and the RoboClaw, as B1 reports them; Feature 010;
//                                                        fuse_b1 is the current budget B1 uses, D13 to D15)
//     ,gear,shifter_b1,shifter_set                      (the stock shifter: N, F, R or X = both closed; D17)
// Lines sent:
//   H,boot,fw,touch_addr,screen,selected_sensor,uptime_s,bad_lines
//   K,boot,request_id,CAP|SAVE|RESTART|CANCEL|CLEAR|PART,sensor,arg
//   K,boot,request_id,START|HOLD|OFF,loop,-
//   K,boot,request_id,JOG,loop,-25|-5|+5|+25          (manual jog, us toward the right; Feature 007 D20)
//   K,boot,request_id,CENTER,loop,-                   (servo center for fitting the horn; Feature 007 D23)
//   K,boot,request_id,SPEED,loop,+|-                  (steering speed one step up or down; Feature 007 D28)
//   K,boot,request_id,TRAVEL,loop,+|-                 (max steering travel one step up or down; D29)
//   K,boot,request_id,RIGHT_END|LEFT_END,loop,+|-     (a pulse window end 10 us out (+) or in (-); D33)
//   K,boot,request_id,SWEEP,loop,RIGHT|LEFT|STOP      (the controlled end sweep; D34)
//   K,boot,request_id,SETEND,loop,RIGHT|LEFT          (that side's end where the servo is now; D34)
//   K,boot,request_id,SOURCE,loop,WHEEL|XBOX          (control source, on the fly but not while jogging; Feature 009 D8)
//   K,boot,request_id,ARM|DISARM,loop,-               (propulsion; B1 decides ARM against its own rules; Feature 010)
//   K,boot,request_id,MAX_POWER|BOOST_POWER,loop,+|-  (the caps, 5 % / 10 % steps; Feature 010 D9, D11)
//   K,boot,request_id,FUSE,loop,+|-                   (the fuse in the RoboClaw's feed, 5 A steps; sets the motors'
//                                                      current limit; D13)
//   K,boot,request_id,WIRE_AWG,loop,+|-               (the feed's wire gauge, 2 AWG steps; D15)
//   K,boot,request_id,KID_MAX_POWER,loop,+|-          (the pedal's cap, 5 % steps; D14)
//   K,boot,request_id,SHIFTER,loop,+|-                (the stock shifter used (+) or not (-); D17)
//   K,boot,request_id,PEDAL_LO|PEDAL_HI,loop,HERE|CLEAR  (the pedal's reading released / full press, taken now)
//   K,boot,request_id,SCENTER|SOFF|SBASE|SMOVE|SROT,servo,-|+50|-50|CW|CCW|NONE
// Choosing which reading the SERVO TEST screen shows (steering wheel, front wheels, servo shaft) stays on this
// display; it is never sent, and the steering loop's feedback (the lower pot, in B1) does not change.

#include <Arduino.h>
#include <Preferences.h>
#include <Wire.h>
#include <TAMC_GT911.h>
#define LGFX_USE_V1
#include <LovyanGFX.hpp>
#include <lgfx/v1/platforms/esp32s3/Bus_RGB.hpp>
#include <lgfx/v1/platforms/esp32s3/Panel_RGB.hpp>
#include <lvgl.h>

#ifndef FW_REV
#define FW_REV "unknown"
#endif

// ---------------------------------------------------------------- display
class LGFX : public lgfx::LGFX_Device {
 public:
  lgfx::Bus_RGB bus;
  lgfx::Panel_RGB panel;
  LGFX() {
    auto pc = panel.config();
    pc.memory_width = 800;
    pc.memory_height = 480;
    pc.panel_width = 800;
    pc.panel_height = 480;
    pc.offset_x = 0;
    pc.offset_y = 0;
    panel.config(pc);

    auto bc = bus.config();
    bc.panel = &panel;
    // Elecrow V3.0 data pin order: B0..B4, G0..G5, R0..R4
    bc.pin_d0 = 15; bc.pin_d1 = 7;  bc.pin_d2 = 6;   bc.pin_d3 = 5;  bc.pin_d4 = 4;
    bc.pin_d5 = 9;  bc.pin_d6 = 46; bc.pin_d7 = 3;   bc.pin_d8 = 8;  bc.pin_d9 = 16; bc.pin_d10 = 1;
    bc.pin_d11 = 14; bc.pin_d12 = 21; bc.pin_d13 = 47; bc.pin_d14 = 48; bc.pin_d15 = 45;
    bc.pin_henable = 41;
    bc.pin_vsync = 40;
    bc.pin_hsync = 39;
    bc.pin_pclk = 0;
    bc.freq_write = 15000000;
    bc.hsync_polarity = 0;
    bc.hsync_front_porch = 40;
    bc.hsync_pulse_width = 48;
    bc.hsync_back_porch = 40;
    bc.vsync_polarity = 0;
    bc.vsync_front_porch = 1;
    bc.vsync_pulse_width = 31;
    bc.vsync_back_porch = 13;
    bc.pclk_active_neg = 1;
    bc.de_idle_high = 0;
    bc.pclk_idle_high = 0;
    bus.config(bc);
    panel.setBus(&bus);
    setPanel(&panel);
  }
};
static LGFX lcd;

static const int kBacklight = 2;
static const uint8_t kExpander = 0x18;  // PCA9557

static void expanderWrite(uint8_t reg, uint8_t value) {
  Wire.beginTransmission(kExpander);
  Wire.write(reg);
  Wire.write(value);
  Wire.endTransmission();
}

// Elecrow's sequence: all outputs, IO0 and IO1 low, 20 ms, IO0 high, 100 ms, IO1 to input.
static void releasePanelReset() {
  Wire.begin(19, 20);
  expanderWrite(0x03, 0x00);  // configuration: all outputs
  expanderWrite(0x01, 0x00);  // IO0, IO1 low
  delay(20);
  expanderWrite(0x01, 0x01);  // IO0 high
  delay(100);
  expanderWrite(0x03, 0x02);  // IO1 input
}

static void flush(lv_display_t *disp, const lv_area_t *a, uint8_t *px) {
  lcd.pushImageDMA(a->x1, a->y1, a->x2 - a->x1 + 1, a->y2 - a->y1 + 1, (lgfx::rgb565_t *)px);
  lv_display_flush_ready(disp);
}

static uint32_t tick() { return millis(); }

// ---------------------------------------------------------------- touch (Elecrow's GT911 settings)
static TAMC_GT911 ts(19, 20, -1, -1, 800, 480);
static char touchAddr[6] = "none";
static bool touchOk = false;
static uint32_t lastTouchMs = 0;  // the parent screens lock after 5 minutes without a touch (D19)

static bool i2cPresent(uint8_t addr) {
  Wire.beginTransmission(addr);
  return Wire.endTransmission() == 0;
}

static void touchInit() {
  if (i2cPresent(0x5D)) {
    strcpy(touchAddr, "5D");
    ts.begin(GT911_ADDR1);
    touchOk = true;
  } else if (i2cPresent(0x14)) {
    strcpy(touchAddr, "14");
    ts.begin(GT911_ADDR2);
    touchOk = true;
  }
  if (touchOk) ts.setRotation(ROTATION_NORMAL);
}

static void touchRead(lv_indev_t *, lv_indev_data_t *data) {
  data->state = LV_INDEV_STATE_RELEASED;
  if (!touchOk) return;
  ts.read();
  if (ts.isTouched) {
    long x = map(ts.points[0].x, 800, 0, 0, 799);
    long y = map(ts.points[0].y, 480, 0, 0, 479);
    data->point.x = x < 0 ? 0 : x > 799 ? 799 : x;
    data->point.y = y < 0 ? 0 : y > 479 ? 479 : y;
    data->state = LV_INDEV_STATE_PRESSED;
    lastTouchMs = millis();
  }
}

// ---------------------------------------------------------------- data
static const int32_t NONE = INT32_MIN;

struct SensorView {
  char id[8] = "";
  // S line
  uint32_t sMs = 0;
  char state[16] = "UNKNOWN";
  int32_t age = NONE, raw = NONE, rmin = NONE, rmax = NONE, mv = NONE, filt = NONE;
  int stable = -1;
  int32_t mppX100 = NONE, rppX100 = NONE;
  char band[18] = "-";
  int32_t posX10 = NONE;
  char posSrc[10] = "NONE";
  // C line
  uint32_t cMs = 0;
  bool installed = false;
  char channel[16] = "-", partId[16] = "-", partLabel[36] = "-", status[16] = "UNKNOWN";
  int32_t d[3] = {NONE, NONE, NONE}, s[3] = {NONE, NONE, NONE};
  char rulesSrc[8] = "NONE";
  int order = -1, spanOk = -1, marginOk = -1, valid = 0;
  int32_t spanX10 = NONE, mL = NONE, mR = NONE, profile = NONE;
  char savedAt[20] = "-", note[56] = "-";
};

struct Module {
  char id[8] = "";
  char state[16] = "UNKNOWN";
  char fw[16] = "-";
  char uptime[12] = "-", age[12] = "-", rate[12] = "-", errors[12] = "-", restarts[12] = "-", reset[16] = "-";
  uint32_t receivedMs = 0;
};

struct Part {
  char id[16] = "";
  char label[36] = "";
};

struct LoopView {  // Q line: B1's steering loop, as B1 reports it
  uint32_t ms = 0;
  char link[14] = "UNKNOWN", state[12] = "-", reason[16] = "-";
  int32_t pulse = NONE, req = NONE, act = NONE, err = NONE;
  int moving = 0, limit = 0, startable = 0;
  char b1Cal[16] = "-", savedCal[16] = "-", note[92] = "";
  int32_t held = NONE, winMin = NONE, winMax = NONE, jogMin = NONE, jogMax = NONE, dir = NONE, center = NONE;
  int32_t speed = NONE, speedSet = NONE, travel = NONE, travelSet = NONE;
  int32_t rightEnd = NONE, rightEndSet = NONE, leftEnd = NONE, leftEndSet = NONE;  // us from the center (D33)
  char source[8] = "-", ctrl[8] = "-";
  char pairing[44] = "-";  // B1's I,xbox_ctrl: PAIRING, CONNECTED <address> <battery>%, NOT_CONNECTED <address>
  int32_t map = NONE, mapSet = NONE;  // the button mapping B1 uses and the one set (Feature 008 D20)
  char enable[4] = "-";               // the enable button: '-' none mapped, 1 held, 0 released
  char pickup[4] = "-";               // after View hands back: R or L, the way to turn the steering wheel (009 D7)
};
static LoopView loopView;

struct SweepView {  // G line: the end sweep (D34)
  uint32_t ms = 0;
  char state[10] = "-", text[152] = "";
  int side = 0;
  int32_t pulse = NONE;
};
static SweepView sweepView;

struct PedalView {  // N line: the accelerator pedal's pin as B1 reads it (Feature 009 S10; report only)
  uint32_t ms = 0;
  int32_t age = NONE, raw = NONE, rmin = NONE, rmax = NONE, mv = NONE;
};
static PedalView pedalView;

struct MotorsView {  // P line: propulsion and the RoboClaw link as B1 reports them (Feature 010)
  char link[8] = "NONE", reason[28] = "-", source[6] = "-", status[10] = "-";
  int online = -1, settingsOk = -1, armed = -1, boost = -1;
  int32_t out = NONE, req = NONE, cap = NONE, batt = NONE, m1 = NONE, m2 = NONE, temp = NONE;
  int32_t maxB1 = NONE, maxSet = NONE, boostB1 = NONE, boostSet = NONE;
  int32_t pedLo = NONE, pedHi = NONE, pedLoSet = NONE, pedHiSet = NONE, pedRaw = NONE, stick = NONE;
  int32_t fuseB1 = NONE, fuseSet = NONE, limitA = NONE;  // D13
  int32_t kidB1 = NONE, kidSet = NONE, wireSet = NONE, budgetSet = NONE;  // D14, D15
  char gear[3] = "-";
  int32_t shifterB1 = NONE, shifterSet = NONE;  // D17
  int32_t railMv = NONE, fiveMv = NONE;          // D26: B1's 3.3 V and 5 V (0: no divider fitted)
  uint32_t ms = 0;
};
static MotorsView motorsView;
static int32_t pedalSeenMin = NONE, pedalSeenMax = NONE;  // since RESET, kept on the display only

struct ServoView {  // V line: B1's servo-center report and the shaft test's state (TP-010 R4)
  uint32_t ms = 0;
  char link[12] = "UNKNOWN", state[6] = "-", shaftState[10] = "-";
  int32_t pulse = NONE, offIn = NONE, last = NONE, upper = NONE, lower = NONE, shaft = NONE, spread = NONE;
  int32_t baseline = NONE, baseUs = NONE;
  int steady = 0, measuring = 0;
  char summary[124] = "";
};
static ServoView servoView;

struct MoveRow {  // W line: one test move
  int32_t index = NONE, prev = NONE, next = NONE, before = NONE, after = NONE, delta = NONE;
  int settled = -1;
  char rot[6] = "-";
};
static MoveRow moveRows[4];

static SensorView sensors[2];  // 0 upper, 1 lower
static Module modules[3];      // B1, WSB, B2
static Part parts[4];
static int partCount = 0;
static uint32_t linesOk = 0, linesBad = 0;
static uint32_t lastUpperS = 0;
static const uint32_t kStaleMs = 500;

static char bootId[8];
static uint32_t nextRequestId = 1;
struct Pending {
  bool active = false;
  uint32_t id = 0, sentMs = 0;
  int sensor = 0;
  int point = -1;  // capture button index, or -1
  char what[40] = "";
};
static Pending pending;

// Last answer, shown in the feedback strip
static char feedback[200] = "Touch a sensor on the left to select it. Calibration is done here; no terminal is needed.";
static lv_color_t feedbackColor;
static int flashPoint = -1;
static bool flashOk = false;
static uint32_t flashUntil = 0;

static bool checksumOk(const char *line) {
  const char *star = strrchr(line, '*');
  if (!star || strlen(star) < 3) return false;
  uint8_t x = 0;
  for (const char *p = line; p < star; ++p) x ^= (uint8_t)*p;
  return x == (uint8_t)strtoul(star + 1, nullptr, 16);
}

// Splits on commas, keeping empty fields.
static int split(char *s, char **out, int max) {
  int n = 0;
  char *star = strrchr(s, '*');
  if (star) *star = 0;
  char *p = s;
  while (n < max) {
    out[n++] = p;
    char *c = strchr(p, ',');
    if (!c) break;
    *c = 0;
    p = c + 1;
  }
  return n;
}

static int32_t num(const char *s) { return (s && *s && strcmp(s, "-") != 0) ? strtol(s, nullptr, 10) : NONE; }
static void copy(char *dst, size_t n, const char *src) { strlcpy(dst, src && *src ? src : "-", n); }
static int sensorIndex(const char *id) { return !strcmp(id, "upper") ? 0 : !strcmp(id, "lower") ? 1 : -1; }

static void sendLine(const char *body) {
  uint8_t x = 0;
  for (const char *p = body; *p; ++p) x ^= (uint8_t)*p;
  char line[160];
  int n = snprintf(line, sizeof line, "%s*%02X\n", body, x);
  if (n > 0 && n < (int)sizeof line) Serial.write((const uint8_t *)line, n);
}

static void handleLine(char *line) {
  if (!checksumOk(line)) { linesBad++; return; }
  char *f[48];  // the Q line has 35 fields since D33 (32 cut the window ends off)
  int n = split(line, f, 48);
  if (n >= 16 && !strcmp(f[0], "S")) {
    int i = sensorIndex(f[2]);
    if (i < 0) { linesBad++; return; }
    SensorView &v = sensors[i];
    copy(v.state, sizeof v.state, f[3]);
    v.age = num(f[4]); v.raw = num(f[5]); v.rmin = num(f[6]); v.rmax = num(f[7]); v.mv = num(f[8]); v.filt = num(f[9]);
    v.stable = !strcmp(f[10], "1") ? 1 : !strcmp(f[10], "0") ? 0 : -1;
    v.mppX100 = num(f[11]); v.rppX100 = num(f[12]);
    copy(v.band, sizeof v.band, f[13]);
    for (char *c = v.band; *c; ++c) if (*c == '_') *c = ' ';
    v.posX10 = num(f[14]);
    copy(v.posSrc, sizeof v.posSrc, f[15]);
    v.sMs = millis();
    if (i == 0) lastUpperS = v.sMs;
  } else if (n >= 24 && !strcmp(f[0], "C")) {
    int i = sensorIndex(f[1]);
    if (i < 0) { linesBad++; return; }
    SensorView &v = sensors[i];
    v.installed = !strcmp(f[2], "1");
    copy(v.channel, sizeof v.channel, f[3]); copy(v.partId, sizeof v.partId, f[4]);
    copy(v.partLabel, sizeof v.partLabel, f[5]); copy(v.status, sizeof v.status, f[6]);
    for (int k = 0; k < 3; ++k) { v.d[k] = num(f[7 + k]); v.s[k] = num(f[10 + k]); }
    copy(v.rulesSrc, sizeof v.rulesSrc, f[13]);
    v.order = num(f[14]) == NONE ? -1 : num(f[14]);
    v.spanX10 = num(f[15]);
    v.spanOk = num(f[16]) == NONE ? -1 : num(f[16]);
    v.mL = num(f[17]); v.mR = num(f[18]);
    v.marginOk = num(f[19]) == NONE ? -1 : num(f[19]);
    v.valid = num(f[20]) == 1;
    v.profile = num(f[21]);
    copy(v.savedAt, sizeof v.savedAt, f[22]);
    copy(v.note, sizeof v.note, f[23]);
    v.cMs = millis();
  } else if (n >= 5 && !strcmp(f[0], "A")) {
    if (strcmp(f[1], bootId) != 0) return;  // an answer to an earlier boot's request
    uint32_t id = strtoul(f[2], nullptr, 10);
    if (!pending.active || id != pending.id) return;  // late or unknown: the pending request already timed out
    bool ok = !strcmp(f[3], "OK");
    snprintf(feedback, sizeof feedback, "%s: %s", ok ? "Done" : !strcmp(f[3], "REFUSED") ? "REFUSED" : f[3], f[4]);
    feedbackColor = ok ? lv_color_hex(0x3DD68C) : lv_color_hex(0xF5A623);
    if (pending.point >= 0) {
      flashPoint = pending.point;
      flashOk = ok;
      flashUntil = millis() + 1500;
    }
    pending.active = false;
  } else if (n >= 3 && !strcmp(f[0], "T")) {
    partCount = 0;
    for (int k = 1; k + 1 < n && partCount < 4; k += 2) {
      copy(parts[partCount].id, sizeof parts[partCount].id, f[k]);
      copy(parts[partCount].label, sizeof parts[partCount].label, f[k + 1]);
      partCount++;
    }
  } else if (n >= 14 && !strcmp(f[0], "Q")) {
    LoopView &q = loopView;
    copy(q.link, sizeof q.link, f[1]); copy(q.state, sizeof q.state, f[2]); copy(q.reason, sizeof q.reason, f[3]);
    q.pulse = num(f[4]); q.req = num(f[5]); q.act = num(f[6]); q.err = num(f[7]);
    q.moving = num(f[8]) == NONE ? 0 : num(f[8]);
    q.limit = num(f[9]) == 1;
    copy(q.b1Cal, sizeof q.b1Cal, f[10]); copy(q.savedCal, sizeof q.savedCal, f[11]);
    q.startable = num(f[12]) == 1;
    strlcpy(q.note, f[13], sizeof q.note);
    if (n >= 21) {
      q.held = num(f[14]); q.winMin = num(f[15]); q.winMax = num(f[16]); q.jogMin = num(f[17]); q.jogMax = num(f[18]);
      q.dir = num(f[19]); q.center = num(f[20]);
    }
    if (n >= 23) {
      q.speed = num(f[21]); q.speedSet = num(f[22]);
    }
    if (n >= 25) {
      q.travel = num(f[23]); q.travelSet = num(f[24]);
    }
    if (n >= 27) {
      copy(q.source, sizeof q.source, f[25]); copy(q.ctrl, sizeof q.ctrl, f[26]);
    }
    if (n >= 28) copy(q.pairing, sizeof q.pairing, f[27]);
    if (n >= 31) {
      q.map = num(f[28]); q.mapSet = num(f[29]); copy(q.enable, sizeof q.enable, f[30]);
    }
    if (n >= 35) {
      q.rightEnd = num(f[31]); q.rightEndSet = num(f[32]); q.leftEnd = num(f[33]); q.leftEndSet = num(f[34]);
    }
    if (n >= 36) copy(q.pickup, sizeof q.pickup, f[35]);
    else copy(q.pickup, sizeof q.pickup, "-");
    q.ms = millis();
  } else if (n >= 5 && !strcmp(f[0], "G")) {
    SweepView &g = sweepView;
    copy(g.state, sizeof g.state, f[1]);
    g.side = (int)num(f[2]);
    g.pulse = num(f[3]);
    strlcpy(g.text, f[4], sizeof g.text);
    g.ms = millis();
  } else if (n >= 6 && !strcmp(f[0], "N")) {
    PedalView &v = pedalView;
    v.age = num(f[1]); v.raw = num(f[2]); v.rmin = num(f[3]); v.rmax = num(f[4]); v.mv = num(f[5]);
    v.ms = millis();
    if (v.mv != NONE && v.age != NONE) {
      if (pedalSeenMin == NONE || v.mv < pedalSeenMin) pedalSeenMin = v.mv;
      if (pedalSeenMax == NONE || v.mv > pedalSeenMax) pedalSeenMax = v.mv;
    }
  } else if (n >= 16 && !strcmp(f[0], "V")) {
    ServoView &v = servoView;
    copy(v.link, sizeof v.link, f[1]); copy(v.state, sizeof v.state, f[2]);
    v.pulse = num(f[3]); v.offIn = num(f[4]); v.last = num(f[5]);
    v.upper = num(f[6]); v.lower = num(f[7]); v.shaft = num(f[8]);
    copy(v.shaftState, sizeof v.shaftState, f[9]);
    v.steady = num(f[10]) == 1; v.spread = num(f[11]);
    v.baseline = num(f[12]); v.baseUs = num(f[13]); v.measuring = num(f[14]) == 1;
    strlcpy(v.summary, f[15], sizeof v.summary);
    v.ms = millis();
  } else if (n >= 10 && !strcmp(f[0], "W")) {
    int slot = num(f[1]);
    if (slot < 0 || slot > 3) { linesBad++; return; }
    MoveRow &m = moveRows[slot];
    m.index = num(f[2]); m.prev = num(f[3]); m.next = num(f[4]); m.before = num(f[5]); m.after = num(f[6]);
    m.delta = num(f[7]);
    m.settled = !strcmp(f[8], "1") ? 1 : !strcmp(f[8], "0") ? 0 : -1;
    copy(m.rot, sizeof m.rot, f[9]);
  } else if (n >= 27 && !strcmp(f[0], "P")) {
    MotorsView &m = motorsView;
    auto flag = [](const char *s) { return !strcmp(s, "1") ? 1 : !strcmp(s, "0") ? 0 : -1; };
    copy(m.link, sizeof m.link, f[1]);
    m.online = flag(f[2]); m.settingsOk = flag(f[3]); m.armed = flag(f[4]);
    copy(m.reason, sizeof m.reason, f[5]);
    m.out = num(f[6]); m.req = num(f[7]); m.cap = num(f[8]); m.boost = flag(f[9]);
    copy(m.source, sizeof m.source, f[10]);
    m.batt = num(f[11]); m.m1 = num(f[12]); m.m2 = num(f[13]); m.temp = num(f[14]);
    copy(m.status, sizeof m.status, f[15]);
    m.maxB1 = num(f[16]); m.maxSet = num(f[17]); m.boostB1 = num(f[18]); m.boostSet = num(f[19]);
    m.pedLo = num(f[20]); m.pedHi = num(f[21]); m.pedLoSet = num(f[22]); m.pedHiSet = num(f[23]);
    m.pedRaw = num(f[24]); m.stick = num(f[25]);
    if (n >= 29) { m.fuseB1 = num(f[26]); m.fuseSet = num(f[27]); m.limitA = num(f[28]); }
    if (n >= 33) { m.kidB1 = num(f[29]); m.kidSet = num(f[30]); m.wireSet = num(f[31]); m.budgetSet = num(f[32]); }
    if (n >= 36) { copy(m.gear, sizeof m.gear, f[33]); m.shifterB1 = num(f[34]); m.shifterSet = num(f[35]); }
    if (n >= 38) { m.railMv = num(f[36]); m.fiveMv = num(f[37]); }
    m.ms = millis();
  } else if (n >= 2 && !strcmp(f[0], "Z") && !strcmp(f[1], "PINRESET")) {
    void pinReset();
    pinReset();
  } else if (n >= 10 && !strcmp(f[0], "M")) {
    for (auto &m : modules) {
      if (strcmp(m.id, f[1]) == 0) {
        copy(m.state, sizeof m.state, f[2]); copy(m.fw, sizeof m.fw, f[3]); copy(m.uptime, sizeof m.uptime, f[4]);
        copy(m.age, sizeof m.age, f[5]); copy(m.rate, sizeof m.rate, f[6]); copy(m.errors, sizeof m.errors, f[7]);
        copy(m.restarts, sizeof m.restarts, f[8]); copy(m.reset, sizeof m.reset, f[9]);
        m.receivedMs = millis();
      }
    }
  } else {
    linesBad++;
    return;
  }
  linesOk++;
}

// ---------------------------------------------------------------- UI
static const lv_color_t kBg = lv_color_hex(0x0B0F14), kPanel = lv_color_hex(0x161D26), kPanel2 = lv_color_hex(0x202A36),
                        kText = lv_color_hex(0xE8EEF4), kDim = lv_color_hex(0x7A8796), kBlue = lv_color_hex(0x35B6F2),
                        kAmber = lv_color_hex(0xF5A623), kRed = lv_color_hex(0xE5484D), kGreen = lv_color_hex(0x3DD68C),
                        kDarkBlue = lv_color_hex(0x13405A), kDarkGreen = lv_color_hex(0x154A33);

static const char *kSensorTitle[2] = {"UPPER STEERING SENSOR", "LOWER STEERING SENSOR"};
static const char *kSensorRole[2] = {"Steering wheel - requested", "Tie rod / linkage - actual"};
static const char *kSensorId[4] = {"upper", "lower", "loop", "servo"};  // 2: steering loop, 3: servo test request
static const char *kPointName[3] = {"FULL LEFT", "CENTER", "FULL RIGHT"};
static const char *kPointCode[3] = {"L", "C", "R"};
static const int kScreens = 7;
static const char *kScreenName[kScreens] = {"CAL", "LOOP", "MODULES", "SERVO", "SETTINGS", "PEDAL", "MOTORS"};

static int screen = 0;    // 0 calibrate, 1 compare, 2 modules, 3 servo maintenance/test, 4 settings, 5 pedal, 6 motors
static int selected = 0;  // sensor shown in the detail panel
static lv_obj_t *pages[kScreens], *tabs[kScreens];
static lv_obj_t *linkChip, *linkLabel, *strip, *stripLabel;
// calibrate page
static lv_obj_t *cards[2], *cardStatus[2], *cardPos[2], *cardSignal[2], *cardIdent[2];
static lv_obj_t *dTitle, *dIdent, *dRaw, *dMv, *dFilt, *dStab, *dSig, *dPos, *posBar, *posBarLabel, *guide;
static lv_obj_t *capBtn[3], *capName[3], *capValue[3];
static lv_obj_t *rulesLabel, *btnSave, *btnRestart, *btnCancel, *btnClear, *btnReplace, *feedbackLabel;
// steering loop page
static lv_obj_t *cmpVal[3], *cmpNote[3], *cmpBar[2], *cmpBarVal[2];
static lv_obj_t *loopState, *loopDetail, *btnStart, *btnHold, *btnOff, *loopFeedback;
static lv_obj_t *jogLoop[4], *jogCal[4], *btnCalOff;  // manual jog, on the STEERING LOOP and CALIBRATION tabs
static const char *kJogArg[4] = {"-25", "-5", "+5", "+25"};
static const char *kJogWhat[4] = {"jog left 25 us", "jog left 5 us", "jog right 5 us", "jog right 25 us"};
static const char *kJogText[4] = {LV_SYMBOL_LEFT " LEFT\n25 us", LV_SYMBOL_LEFT " LEFT\n5 us", "RIGHT " LV_SYMBOL_RIGHT "\n5 us",
                                  "RIGHT " LV_SYMBOL_RIGHT "\n25 us"};
static int jogPending = 0;
// modules page
static lv_obj_t *modRows[4];
// servo test page
static int shaftView = 2;  // the reading shown large: 0 steering wheel, 1 front wheels, 2 servo shaft (display only)
static lv_obj_t *viewBtn[3], *svTitle, *svValue, *svNote, *svSummary, *svState, *svDetail, *svFeedback;
static lv_obj_t *btnCenter, *btnBase, *btnMinus, *btnPlus, *btnSOff, *btnRot[3];
static lv_obj_t *mvCell[4][5];
static lv_obj_t *dialog = nullptr;

static lv_obj_t *box(lv_obj_t *parent, int x, int y, int w, int h, lv_color_t color = kPanel) {
  lv_obj_t *o = lv_obj_create(parent);
  lv_obj_set_pos(o, x, y);
  lv_obj_set_size(o, w, h);
  lv_obj_set_style_bg_color(o, color, 0);
  lv_obj_set_style_border_width(o, 0, 0);
  lv_obj_set_style_radius(o, 10, 0);
  lv_obj_set_style_pad_all(o, 8, 0);
  lv_obj_clear_flag(o, LV_OBJ_FLAG_SCROLLABLE);
  return o;
}

static lv_obj_t *text(lv_obj_t *parent, const lv_font_t *font, lv_color_t color, int x, int y, const char *s, int w = 0) {
  lv_obj_t *l = lv_label_create(parent);
  lv_obj_set_style_text_font(l, font, 0);
  lv_obj_set_style_text_color(l, color, 0);
  lv_obj_set_pos(l, x, y);
  if (w) {
    lv_obj_set_width(l, w);
    lv_label_set_long_mode(l, LV_LABEL_LONG_CLIP);
  }
  lv_label_set_text(l, s);
  return l;
}

static lv_obj_t *button(lv_obj_t *parent, int x, int y, int w, int h, const char *label, lv_color_t color,
                        lv_event_cb_t cb, intptr_t data) {
  lv_obj_t *b = lv_button_create(parent);
  lv_obj_set_pos(b, x, y);
  lv_obj_set_size(b, w, h);
  lv_obj_set_style_bg_color(b, color, 0);
  lv_obj_set_style_radius(b, 8, 0);
  lv_obj_set_style_shadow_width(b, 0, 0);
  lv_obj_set_style_border_color(b, kText, LV_STATE_PRESSED);
  lv_obj_set_style_border_width(b, 3, LV_STATE_PRESSED);
  lv_obj_add_event_cb(b, cb, LV_EVENT_CLICKED, (void *)data);
  if (label) {
    lv_obj_t *l = lv_label_create(b);
    lv_obj_set_style_text_font(l, &lv_font_montserrat_14, 0);
    lv_obj_set_style_text_color(l, kText, 0);
    lv_label_set_text(l, label);
    lv_obj_center(l);
  }
  return b;
}

static lv_obj_t *cell(lv_obj_t *parent, int x, int y, const char *name) {
  text(parent, &lv_font_montserrat_14, kDim, x, y, name);
  return text(parent, &lv_font_montserrat_20, kText, x, y + 17, "--", 165);
}

static void setFeedback(const char *msg, lv_color_t color) {
  strlcpy(feedback, msg, sizeof feedback);
  feedbackColor = color;
}

static void sendRequest(int sensor, const char *cmd, const char *arg, const char *what, int point) {
  if (pending.active) {
    setFeedback("Still waiting for the answer to the previous request.", kAmber);
    return;
  }
  pending.active = true;
  pending.id = nextRequestId++;
  pending.sentMs = millis();
  pending.sensor = sensor;
  pending.point = point;
  strlcpy(pending.what, what, sizeof pending.what);
  char body[96];
  snprintf(body, sizeof body, "K,%s,%lu,%s,%s,%s", bootId, (unsigned long)pending.id, cmd, kSensorId[sensor], arg);
  sendLine(body);
  char msg[96];
  if (sensor >= 2) snprintf(msg, sizeof msg, "Sent: %s. Waiting for B1...", what);
  else snprintf(msg, sizeof msg, "Sent: %s (%s sensor). Waiting for the bench service...", what, kSensorId[sensor]);
  setFeedback(msg, kBlue);
}

static void onTab(lv_event_t *e) {
  screen = (int)(intptr_t)lv_event_get_user_data(e);
  for (int i = 0; i < kScreens; ++i) {
    if (i == screen) lv_obj_clear_flag(pages[i], LV_OBJ_FLAG_HIDDEN);
    else lv_obj_add_flag(pages[i], LV_OBJ_FLAG_HIDDEN);
    lv_obj_set_style_bg_color(tabs[i], i == screen ? kBlue : kPanel2, 0);
  }
}

static void onCard(lv_event_t *e) { selected = (int)(intptr_t)lv_event_get_user_data(e); }

static void onCapture(lv_event_t *e) {
  int p = (int)(intptr_t)lv_event_get_user_data(e);
  char what[40];
  snprintf(what, sizeof what, "capture %s", kPointName[p]);
  sendRequest(selected, "CAP", kPointCode[p], what, p);
}

static void onAction(lv_event_t *e) {
  const char *cmd = (const char *)lv_event_get_user_data(e);
  const char *what = !strcmp(cmd, "SAVE") ? "save calibration" : !strcmp(cmd, "RESTART") ? "start over" : "cancel draft";
  sendRequest(selected, cmd, "-", what, -1);
}

static void closeDialog() {
  if (dialog) lv_msgbox_close_async(dialog);
  dialog = nullptr;
}

static void onDialogCancel(lv_event_t *) { closeDialog(); }

static void onClearConfirmed(lv_event_t *) {
  closeDialog();
  sendRequest(selected, "CLEAR", "-", "clear saved calibration", -1);
}

static void onPartChosen(lv_event_t *e) {
  int k = (int)(intptr_t)lv_event_get_user_data(e);
  closeDialog();
  if (k < 0 || k >= partCount) return;
  char what[40];
  snprintf(what, sizeof what, "replace sensor: %.24s", parts[k].label);
  sendRequest(selected, "PART", parts[k].id, what, -1);
}

static lv_obj_t *openDialog(const char *title, const char *body) {
  if (dialog) lv_msgbox_close(dialog);
  dialog = lv_msgbox_create(NULL);
  lv_obj_set_width(dialog, 600);
  lv_msgbox_add_title(dialog, title);
  lv_msgbox_add_text(dialog, body);
  return dialog;
}

static void onClear(lv_event_t *) {
  char t[64], b[220];
  snprintf(t, sizeof t, "Clear the %s's saved calibration?", kSensorTitle[selected]);
  snprintf(b, sizeof b, "Its position will show as NOT CALIBRATED until a new calibration is captured and saved. "
           "The other sensor is not affected.");
  lv_obj_t *d = openDialog(t, b);
  lv_obj_t *y = lv_msgbox_add_footer_button(d, "CLEAR CALIBRATION");
  lv_obj_set_style_bg_color(y, kRed, 0);
  lv_obj_add_event_cb(y, onClearConfirmed, LV_EVENT_CLICKED, nullptr);
  lv_obj_add_event_cb(lv_msgbox_add_footer_button(d, "Keep it"), onDialogCancel, LV_EVENT_CLICKED, nullptr);
}

static void onReplace(lv_event_t *) {
  char t[64];
  snprintf(t, sizeof t, "Replace the %s?", kSensorTitle[selected]);
  lv_obj_t *d = openDialog(t,
                           "Choose the part now fitted. This clears this sensor's saved calibration; calibrate it again "
                           "afterwards. The system cannot tell by itself that a potentiometer was replaced.");
  if (partCount == 0) lv_msgbox_add_text(d, "No part list received from the bench service yet.");
  for (int k = 0; k < partCount; ++k) {
    lv_obj_t *b = lv_msgbox_add_footer_button(d, parts[k].label);
    lv_obj_add_event_cb(b, onPartChosen, LV_EVENT_CLICKED, (void *)(intptr_t)k);
  }
  lv_obj_add_event_cb(lv_msgbox_add_footer_button(d, "Cancel"), onDialogCancel, LV_EVENT_CLICKED, nullptr);
}

// ---------------------------------------------------------------- servo position bar (Feature 007 D24)
// Where the servo is, between the jog range's ends, drawn the way the wheels turn (LEFT on the left), with the
// loop's window and the servo's center marked. With pulses OFF it shows the last pulse: the servo holds there.
struct ServoBar {
  lv_obj_t *track, *fill, *mark, *winLo, *winHi, *mid, *value;
  int w;
};

static lv_obj_t *rect(lv_obj_t *parent, int x, int y, int w, int h, lv_color_t c) {
  lv_obj_t *o = lv_obj_create(parent);
  lv_obj_set_pos(o, x, y);
  lv_obj_set_size(o, w, h);
  lv_obj_set_style_bg_color(o, c, 0);
  lv_obj_set_style_border_width(o, 0, 0);
  lv_obj_set_style_radius(o, 2, 0);
  lv_obj_set_style_pad_all(o, 0, 0);
  lv_obj_clear_flag(o, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_clear_flag(o, LV_OBJ_FLAG_CLICKABLE);
  return o;
}

static void servoBarBuild(ServoBar &b, lv_obj_t *parent, int x, int y, int w) {
  b.w = w;
  text(parent, &lv_font_montserrat_14, kDim, x, y, "LEFT");
  text(parent, &lv_font_montserrat_14, kDim, x + w - 44, y, "RIGHT");
  b.value = text(parent, &lv_font_montserrat_14, kText, x + 50, y, "servo --", w - 100);
  lv_obj_set_style_text_align(b.value, LV_TEXT_ALIGN_CENTER, 0);
  b.track = rect(parent, x, y + 20, w, 10, kPanel2);
  b.fill = rect(b.track, 0, 0, 0, 10, kDarkBlue);   // the loop's window
  b.winLo = rect(parent, x, y + 17, 2, 16, kAmber);
  b.winHi = rect(parent, x, y + 17, 2, 16, kAmber);
  b.mid = rect(parent, x, y + 17, 2, 16, kDim);     // the servo's center (1500 us)
  b.mark = rect(parent, x, y + 14, 8, 22, kGreen);  // the servo
  lv_obj_set_user_data(b.track, (void *)(intptr_t)x);
}

static int servoBarX(const ServoBar &b, const LoopView &q, int32_t us) {
  int32_t lo = q.jogMin != NONE ? q.jogMin : 900, hi = q.jogMax != NONE ? q.jogMax : 2100;
  float f = (float)(us - lo) / (float)(hi - lo);
  if (f < 0) f = 0;
  if (f > 1) f = 1;
  if (q.dir != NONE && q.dir < 0) f = 1 - f;  // a longer pulse turns left: the left end of the bar
  return (int)(f * (b.w - 1));
}

static void servoBarRefresh(ServoBar &b, const LoopView &q, bool live) {
  int x0 = (int)(intptr_t)lv_obj_get_user_data(b.track);
  int y = lv_obj_get_y(b.track);
  bool pulsing = live && q.pulse != NONE;
  int32_t at = pulsing ? q.pulse : q.held;
  if (q.winMin != NONE && q.winMax != NONE) {
    int a = servoBarX(b, q, q.winMin), c = servoBarX(b, q, q.winMax);
    int l = a < c ? a : c, r = a < c ? c : a;
    lv_obj_set_pos(b.fill, l, 0);
    lv_obj_set_width(b.fill, r - l);
    lv_obj_set_pos(b.winLo, x0 + l, y - 3);
    lv_obj_set_pos(b.winHi, x0 + r, y - 3);
  }
  lv_obj_set_pos(b.mid, x0 + servoBarX(b, q, q.center != NONE ? q.center : 1500), y - 3);
  if (at == NONE || !live) {
    lv_obj_add_flag(b.mark, LV_OBJ_FLAG_HIDDEN);
    lv_label_set_text(b.value, live ? "servo position unknown (B1 restarted)" : "servo --");
    return;
  }
  lv_obj_clear_flag(b.mark, LV_OBJ_FLAG_HIDDEN);
  lv_obj_set_pos(b.mark, x0 + servoBarX(b, q, at) - 4, y - 6);
  bool outside = q.winMin != NONE && (at < q.winMin || at > q.winMax);
  lv_obj_set_style_bg_color(b.mark, !pulsing ? kDim : outside ? kAmber : kGreen, 0);
  lv_label_set_text_fmt(b.value, pulsing ? "servo %ld us%s" : "servo %ld us (held, pulses OFF)", (long)at,
                        pulsing && outside ? " - outside the loop window" : "");
}

static ServoBar loopBar, maintBar;

static void onOff(lv_event_t *);

static void onJogConfirmed(lv_event_t *) {
  closeDialog();
  sendRequest(2, "JOG", kJogArg[jogPending], kJogWhat[jogPending], -1);
}

// A jog from OFF powers the servo, where it already is: confirmed once. Further jogs act at once.
static void onJog(lv_event_t *e) {
  int i = (int)(intptr_t)lv_event_get_user_data(e);
  if (strcmp(loopView.state, "OFF") != 0) {
    sendRequest(2, "JOG", kJogArg[i], kJogWhat[i], -1);
    return;
  }
  jogPending = i;
  lv_obj_t *d = openDialog("Jog the steering servo?",
                           "The servo takes hold where it is now (from the front-wheel sensor) and then moves only on "
                           "these buttons: 5 us is about 0.15 degrees at the wheels, 25 us about 0.75. Front wheels "
                           "lifted; hands clear of the wheels, tie rod and horn. When the wheels stop following, B1 "
                           "eases off and stops that way: a stop. There, 5 us taps nudge up to 25 us further (WARN), "
                           "and it eases off again 2 s after the last nudge. SERVO OFF stops the pulses.");
  lv_obj_t *y = lv_msgbox_add_footer_button(d, "JOG");
  lv_obj_set_style_bg_color(y, kGreen, 0);
  lv_obj_add_event_cb(y, onJogConfirmed, LV_EVENT_CLICKED, nullptr);
  lv_obj_add_event_cb(lv_msgbox_add_footer_button(d, "Cancel"), onDialogCancel, LV_EVENT_CLICKED, nullptr);
}

static void buildCalibrate(lv_obj_t *page) {
  for (int i = 0; i < 2; ++i) {
    lv_obj_t *c = box(page, 0, i * 206, 250, 200);
    lv_obj_add_flag(c, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(c, onCard, LV_EVENT_CLICKED, (void *)(intptr_t)i);
    lv_obj_set_style_border_color(c, kBlue, 0);
    cards[i] = c;
    text(c, &lv_font_montserrat_14, kAmber, 0, 0, kSensorTitle[i]);
    text(c, &lv_font_montserrat_14, kDim, 0, 18, kSensorRole[i]);
    cardIdent[i] = text(c, &lv_font_montserrat_14, kDim, 0, 36, "-", 232);
    cardStatus[i] = text(c, &lv_font_montserrat_20, kDim, 0, 60, "WAITING", 232);
    cardPos[i] = text(c, &lv_font_montserrat_40, kText, 0, 90, "--", 232);
    cardSignal[i] = text(c, &lv_font_montserrat_14, kDim, 0, 140, "", 232);
    lv_obj_set_height(cardSignal[i], 36);
    lv_label_set_long_mode(cardSignal[i], LV_LABEL_LONG_WRAP);
  }

  lv_obj_t *d = box(page, 258, 0, 526, 406);
  dTitle = text(d, &lv_font_montserrat_20, kText, 0, 0, "", 380);
  dIdent = text(d, &lv_font_montserrat_14, kDim, 0, 25, "", 380);
  btnReplace = button(d, 396, 0, 114, 40, "REPLACE\nSENSOR", kPanel2, onReplace, 0);
  dRaw = cell(d, 0, 46, "RAW ADC");
  dMv = cell(d, 172, 46, "VOLTAGE");
  dFilt = cell(d, 344, 46, "FILTERED (0.5 s)");
  dStab = cell(d, 0, 88, "STABILITY");
  dSig = cell(d, 172, 88, "SIGNAL");
  dPos = cell(d, 344, 88, "POSITION");
  text(d, &lv_font_montserrat_14, kDim, 0, 134, "L");
  posBar = lv_bar_create(d);
  lv_obj_set_pos(posBar, 14, 134);
  lv_obj_set_size(posBar, 380, 16);
  lv_bar_set_mode(posBar, LV_BAR_MODE_SYMMETRICAL);
  lv_bar_set_range(posBar, -1000, 1000);
  lv_obj_set_style_bg_color(posBar, kPanel2, LV_PART_MAIN);
  lv_obj_set_style_bg_color(posBar, kBlue, LV_PART_INDICATOR);
  text(d, &lv_font_montserrat_14, kDim, 400, 134, "R");
  posBarLabel = text(d, &lv_font_montserrat_14, kDim, 416, 134, "", 94);
  guide = text(d, &lv_font_montserrat_14, kAmber, 0, 156, "", 510);
  lv_obj_set_height(guide, 36);
  lv_label_set_long_mode(guide, LV_LABEL_LONG_WRAP);

  for (int p = 0; p < 3; ++p) {
    capBtn[p] = button(d, p * 175, 194, 160, 52, nullptr, kPanel2, onCapture, p);
    capName[p] = lv_label_create(capBtn[p]);
    lv_obj_set_style_text_font(capName[p], &lv_font_montserrat_20, 0);
    lv_obj_set_style_text_color(capName[p], kText, 0);
    lv_label_set_text(capName[p], kPointName[p]);
    lv_obj_align(capName[p], LV_ALIGN_TOP_MID, 0, 4);
    capValue[p] = lv_label_create(capBtn[p]);
    lv_obj_set_style_text_font(capValue[p], &lv_font_montserrat_14, 0);
    lv_obj_set_style_text_color(capValue[p], kText, 0);
    lv_label_set_text(capValue[p], "not captured");
    lv_obj_align(capValue[p], LV_ALIGN_BOTTOM_MID, 0, -4);
  }
  // Jog the servo to bring the wheels to a point (Feature 007 D20); at a stop, 5 us nudges (WARN), bounded.
  for (int k = 0; k < 4; ++k) jogCal[k] = button(d, k * 102, 250, 96, 40, kJogText[k], kDarkBlue, onJog, k);
  btnCalOff = button(d, 408, 250, 102, 40, "SERVO OFF", lv_color_hex(0x5A1E22), onOff, 0);
  rulesLabel = text(d, &lv_font_montserrat_14, kDim, 0, 294, "", 510);

  btnSave = button(d, 0, 314, 140, 40, "SAVE\nCALIBRATION", kDarkGreen, onAction, (intptr_t) "SAVE");
  btnRestart = button(d, 148, 314, 116, 40, "START OVER", kPanel2, onAction, (intptr_t) "RESTART");
  btnCancel = button(d, 272, 314, 116, 40, "CANCEL\nDRAFT", kPanel2, onAction, (intptr_t) "CANCEL");
  btnClear = button(d, 396, 314, 114, 40, "CLEAR\nSAVED", lv_color_hex(0x5A1E22), onClear, 0);

  feedbackLabel = text(d, &lv_font_montserrat_14, kText, 0, 358, "", 510);
  lv_obj_set_height(feedbackLabel, 32);
  lv_label_set_long_mode(feedbackLabel, LV_LABEL_LONG_WRAP);
}

static void onStartConfirmed(lv_event_t *) {
  closeDialog();
  sendRequest(2, "START", "-", "start the servo loop", -1);
}

static void onStart(lv_event_t *) {
  if (!loopView.startable && strcmp(loopView.state, "HOLD") != 0 && strcmp(loopView.state, "MANUAL") != 0) {
    char msg[120];
    snprintf(msg, sizeof msg, "Cannot start: %s", loopView.note);
    setFeedback(msg, kAmber);
    return;
  }
  lv_obj_t *d = openDialog("Start the steering servo loop?",
                           "BENCH ONLY. Front wheels lifted; hands clear of the wheels, tie rod and horn. From OFF "
                           "both pots must be near center and the servo starts at its straight-ahead pulse; from HOLD "
                           "or JOG it continues from where it is. It then follows the steering wheel until the front "
                           "wheels match. HOLD stops it moving; SERVO OFF stops the pulses; the servo supply switch is "
                           "the emergency stop.");
  lv_obj_t *y = lv_msgbox_add_footer_button(d, "START");
  lv_obj_set_style_bg_color(y, kGreen, 0);
  lv_obj_add_event_cb(y, onStartConfirmed, LV_EVENT_CLICKED, nullptr);
  lv_obj_add_event_cb(lv_msgbox_add_footer_button(d, "Cancel"), onDialogCancel, LV_EVENT_CLICKED, nullptr);
}

// HOLD and SERVO OFF act at once: a stop never asks for confirmation.
static void onHold(lv_event_t *) { sendRequest(2, "HOLD", "-", "hold", -1); }
static void onOff(lv_event_t *) { sendRequest(2, "OFF", "-", "servo off", -1); }

// Steering speed (D28): one step up or down; the bench service keeps it and sends it to B1.
static lv_obj_t *speedValue, *btnSpeedDown, *btnSpeedUp, *cmpSrc;
static void onSpeed(lv_event_t *e) {
  bool up = (intptr_t)lv_event_get_user_data(e) > 0;
  sendRequest(2, "SPEED", up ? "+" : "-", up ? "steering speed up" : "steering speed down", -1);
}

static void buildCompare(lv_obj_t *page) {
  const char *titles[3] = {"REQUESTED ANGLE", "ACTUAL ANGLE", "ERROR"};
  const char *sources[3] = {"Upper pot - steering wheel", "Lower pot - tie rod / linkage", "Requested - actual"};
  const int bx[3] = {0, 304, 608}, bw[3] = {296, 296, 176};
  for (int i = 0; i < 3; ++i) {
    lv_obj_t *b = box(page, bx[i], 0, bw[i], 150);
    text(b, &lv_font_montserrat_20, kAmber, 0, 0, titles[i]);
    lv_obj_t *src = text(b, &lv_font_montserrat_14, kDim, 0, 26, sources[i], bw[i] - 18);
    if (i == 0) cmpSrc = src;
    cmpVal[i] = text(b, &lv_font_montserrat_40, kText, 0, 50, "--", bw[i] - 18);
    cmpNote[i] = text(b, &lv_font_montserrat_14, kDim, 0, 100, "", bw[i] - 18);
    lv_obj_set_height(cmpNote[i], 34);
    lv_label_set_long_mode(cmpNote[i], LV_LABEL_LONG_WRAP);
  }
  lv_obj_t *bars = box(page, 0, 158, 784, 76);
  const char *names[2] = {"Requested", "Actual"};
  for (int i = 0; i < 2; ++i) {
    text(bars, &lv_font_montserrat_14, kDim, 0, 4 + i * 32, names[i]);
    cmpBar[i] = lv_bar_create(bars);
    lv_obj_set_pos(cmpBar[i], 100, 4 + i * 32);
    lv_obj_set_size(cmpBar[i], 380, 18);
    lv_bar_set_mode(cmpBar[i], LV_BAR_MODE_SYMMETRICAL);
    lv_bar_set_range(cmpBar[i], -1000, 1000);
    lv_obj_set_style_bg_color(cmpBar[i], kPanel2, LV_PART_MAIN);
    lv_obj_set_style_bg_color(cmpBar[i], i ? kGreen : kBlue, LV_PART_INDICATOR);
    cmpBarVal[i] = text(bars, &lv_font_montserrat_20, kText, 490, 0 + i * 32, "--", 100);
  }
  text(bars, &lv_font_montserrat_14, kDim, 600, 0, "STEERING SPEED");
  speedValue = text(bars, &lv_font_montserrat_20, kText, 600, 26, "--", 76);
  btnSpeedDown = button(bars, 680, 18, 40, 40, "-", kPanel2, onSpeed, -1);
  btnSpeedUp = button(bars, 726, 18, 40, 40, "+", kPanel2, onSpeed, 1);
  lv_obj_t *servo = box(page, 0, 242, 474, 100);
  text(servo, &lv_font_montserrat_14, kDim, 0, 0, "STEERING SERVO (B1 GPIO14)");
  loopState = text(servo, &lv_font_montserrat_20, kText, 220, 0, "--", 236);
  servoBarBuild(loopBar, servo, 0, 22, 456);
  loopDetail = text(servo, &lv_font_montserrat_14, kDim, 0, 62, "", 456);
  lv_obj_set_height(loopDetail, 18);
  lv_label_set_long_mode(loopDetail, LV_LABEL_LONG_DOT);
  btnStart = button(page, 482, 242, 96, 100, "START", lv_color_hex(0x1F8A57), onStart, 0);
  btnHold = button(page, 585, 242, 96, 100, "HOLD", lv_color_hex(0x8A5A00), onHold, 0);
  btnOff = button(page, 688, 242, 96, 100, "SERVO\nOFF", lv_color_hex(0x5A1E22), onOff, 0);
  for (int k = 0; k < 4; ++k) jogLoop[k] = button(page, k * 98, 350, 92, 54, kJogText[k], kDarkBlue, onJog, k);
  loopFeedback = text(page, &lv_font_montserrat_14, kDim, 400, 350, "", 384);
  lv_obj_set_height(loopFeedback, 54);
  lv_label_set_long_mode(loopFeedback, LV_LABEL_LONG_WRAP);
}

static void buildModules(lv_obj_t *page) {
  for (int i = 0; i < 4; ++i) {
    lv_obj_t *b = box(page, (i % 2) * 396, (i / 2) * 150, 388, 142);
    modRows[i] = text(b, &lv_font_montserrat_14, kText, 0, 0, "", 370);
    lv_obj_set_height(modRows[i], 124);
    lv_label_set_long_mode(modRows[i], LV_LABEL_LONG_WRAP);
  }
}

// ---------------------------------------------------------------- servo shaft test (TP-010 R4)
static const char *kViewTitle[3] = {"STEERING WHEEL - upper pot, GPIO1", "FRONT WHEELS - lower pot, GPIO2",
                                    "SERVO SHAFT - bench pot, GPIO8"};

static void onShaftView(lv_event_t *e) { shaftView = (int)(intptr_t)lv_event_get_user_data(e); }  // display only

static void onCenterConfirmed(lv_event_t *) {
  closeDialog();
  sendRequest(3, "SCENTER", "-", "center 1500 us", -1);
}

static void onCenter(lv_event_t *) {
  lv_obj_t *d = openDialog("Send the servo to center (1500 us)?",
                           "BENCH ONLY. Horn off the spline, hands clear. For the first start the shaft pot is NOT "
                           "coupled: the servo turns from wherever it is to its 1500 us position. Pulses stop by "
                           "themselves after 20 s; SERVO OFF stops them now; the servo supply switch is the emergency stop.");
  lv_obj_t *y = lv_msgbox_add_footer_button(d, "CENTER");
  lv_obj_set_style_bg_color(y, kGreen, 0);
  lv_obj_add_event_cb(y, onCenterConfirmed, LV_EVENT_CLICKED, nullptr);
  lv_obj_add_event_cb(lv_msgbox_add_footer_button(d, "Cancel"), onDialogCancel, LV_EVENT_CLICKED, nullptr);
}

static void onBaseline(lv_event_t *) { sendRequest(3, "SBASE", "-", "record the starting reading", -1); }
static void onMove(lv_event_t *e) {
  bool plus = (intptr_t)lv_event_get_user_data(e) > 0;
  sendRequest(3, "SMOVE", plus ? "+50" : "-50", plus ? "test move +50 us" : "test move -50 us", -1);
}
static void onServoOff(lv_event_t *) { sendRequest(3, "SOFF", "-", "servo pulses off", -1); }  // never confirmed
static void onRotation(lv_event_t *e) {
  static const char *code[3] = {"CW", "CCW", "NONE"};
  int k = (int)(intptr_t)lv_event_get_user_data(e);
  char what[40];
  snprintf(what, sizeof what, "record rotation %s", code[k]);
  sendRequest(3, "SROT", code[k], what, -1);
}

// The SERVO tab holds two panes: SERVO CENTER (fitting the horn, with the steering bench service, Feature 007
// D23) and SERVO TEST (with the servo test bridge, TP-010 R4/R5). Whichever service is talking is shown.
static lv_obj_t *svTestPane, *svCenterPane, *scState, *scDetail, *scWheels, *btnScCenter, *btnScOff, *scFeedback;

static lv_obj_t *pane(lv_obj_t *parent) {
  lv_obj_t *o = lv_obj_create(parent);
  lv_obj_set_pos(o, 0, 0);
  lv_obj_set_size(o, 784, 406);
  lv_obj_set_style_bg_opa(o, LV_OPA_TRANSP, 0);
  lv_obj_set_style_border_width(o, 0, 0);
  lv_obj_set_style_pad_all(o, 0, 0);
  lv_obj_clear_flag(o, LV_OBJ_FLAG_SCROLLABLE);
  return o;
}

static void onScCenterConfirmed(lv_event_t *) {
  closeDialog();
  sendRequest(2, "CENTER", "-", "center the servo", -1);
}

static void onScCenter(lv_event_t *) {
  lv_obj_t *d = openDialog("Center the servo?",
                           "The servo moves AT ONCE to its center, 1500 us. The horn must be OFF the spline (or the "
                           "tie-rod link disconnected); fuse in; hands clear of the servo and the horn.");
  lv_obj_t *y = lv_msgbox_add_footer_button(d, "CENTER");
  lv_obj_set_style_bg_color(y, kGreen, 0);
  lv_obj_add_event_cb(y, onScCenterConfirmed, LV_EVENT_CLICKED, nullptr);
  lv_obj_add_event_cb(lv_msgbox_add_footer_button(d, "Cancel"), onDialogCancel, LV_EVENT_CLICKED, nullptr);
}

static void buildServoCenter(lv_obj_t *root) {
  svCenterPane = pane(root);
  lv_obj_t *steps = box(svCenterPane, 0, 0, 500, 406);
  text(steps, &lv_font_montserrat_20, kAmber, 0, 0, "SERVO MAINTENANCE - center and fit the horn");
  lv_obj_t *t = text(steps, &lv_font_montserrat_14, kText, 0, 30,
                     "1  Pull the servo fuse. Take out the horn's centre screw, loosen its pinch bolt and pull the "
                     "horn off the spline (the tie-rod link may stay on the horn).\n"
                     "2  Fuse IN, hands clear: CENTER SERVO. The spline turns to 1500 us and holds there.\n"
                     "3  SERVO OFF, then pull the fuse. Unpowered, the spline turns freely: do not twist it.\n"
                     "4  Front wheels straight ahead (straightedge).\n"
                     "5  Horn back on the nearest tooth, its arm about 90 deg to the tie-rod link; centre screw and "
                     "pinch bolt tight; the link connected without moving the wheels. Pen line across hub and spline.\n"
                     "6  STEERING CALIBRATION tab: capture CENTER (front wheels) and SAVE.\n"
                     "7  Tell the agent: the linkage sweep (TP-010 R5.5) measures the new steering range.",
                     480);
  lv_label_set_long_mode(t, LV_LABEL_LONG_WRAP);
  lv_obj_t *w = text(steps, &lv_font_montserrat_14, kRed, 0, 330,
                     "The servo HOLDS its position while powered, even with no pulses: SERVO OFF does not release "
                     "it, only pulling the fuse does.",
                     480);
  lv_label_set_long_mode(w, LV_LABEL_LONG_WRAP);
  lv_obj_t *st = box(svCenterPane, 508, 0, 276, 230);
  text(st, &lv_font_montserrat_14, kDim, 0, 0, "STEERING SERVO (B1 GPIO14)");
  scState = text(st, &lv_font_montserrat_28, kText, 0, 22, "--", 258);
  scDetail = text(st, &lv_font_montserrat_14, kDim, 0, 60, "", 258);
  lv_obj_set_height(scDetail, 54);
  lv_label_set_long_mode(scDetail, LV_LABEL_LONG_WRAP);
  scWheels = text(st, &lv_font_montserrat_20, kText, 0, 118, "front wheels --", 258);
  servoBarBuild(maintBar, st, 0, 160, 258);
  btnScCenter = button(svCenterPane, 508, 238, 276, 70, "CENTER SERVO\n1500 us", lv_color_hex(0x1F8A57), onScCenter, 0);
  btnScOff = button(svCenterPane, 508, 314, 276, 46, "SERVO OFF", lv_color_hex(0x5A1E22), onOff, 0);
  scFeedback = text(svCenterPane, &lv_font_montserrat_14, kDim, 508, 366, "", 276);
  lv_obj_set_height(scFeedback, 40);
  lv_label_set_long_mode(scFeedback, LV_LABEL_LONG_WRAP);
}

static void buildServo(lv_obj_t *page) {
  lv_obj_t *root = page;
  svTestPane = pane(root);
  page = svTestPane;
  const char *names[3] = {"STEERING\nWHEEL", "FRONT\nWHEELS", "SERVO\nSHAFT"};
  for (int i = 0; i < 3; ++i) viewBtn[i] = button(page, i * 154, 0, 148, 44, names[i], kPanel2, onShaftView, i);

  lv_obj_t *big = box(page, 0, 50, 462, 172);
  svTitle = text(big, &lv_font_montserrat_14, kAmber, 0, 0, "", 446);
  svValue = text(big, &lv_font_montserrat_48, kText, 0, 20, "--", 446);
  svNote = text(big, &lv_font_montserrat_14, kDim, 0, 78, "", 446);
  lv_obj_set_height(svNote, 36);
  lv_label_set_long_mode(svNote, LV_LABEL_LONG_WRAP);
  svSummary = text(big, &lv_font_montserrat_14, kText, 0, 116, "", 446);
  lv_obj_set_height(svSummary, 38);
  lv_label_set_long_mode(svSummary, LV_LABEL_LONG_WRAP);

  lv_obj_t *right = box(page, 470, 0, 314, 222);
  text(right, &lv_font_montserrat_14, kDim, 0, 0, "STEERING SERVO (B1 GPIO14)");
  svState = text(right, &lv_font_montserrat_20, kText, 0, 18, "--", 298);
  svDetail = text(right, &lv_font_montserrat_14, kDim, 0, 44, "", 298);
  lv_obj_set_height(svDetail, 52);
  lv_label_set_long_mode(svDetail, LV_LABEL_LONG_WRAP);
  text(right, &lv_font_montserrat_14, kDim, 0, 98, "Latest move, seen from the spline end:", 298);
  const char *rot[3] = {"CLOCK-\nWISE", "COUNTER-\nCLOCKWISE", "NOT\nSEEN"};
  for (int k = 0; k < 3; ++k) btnRot[k] = button(right, k * 101, 118, 95, 44, rot[k], kPanel2, onRotation, k);
  svFeedback = text(right, &lv_font_montserrat_14, kDim, 0, 166, "", 298);
  lv_obj_set_height(svFeedback, 38);
  lv_label_set_long_mode(svFeedback, LV_LABEL_LONG_WRAP);

  btnCenter = button(page, 0, 228, 150, 60, "CENTER\n1500 us", lv_color_hex(0x1F8A57), onCenter, 0);
  btnBase = button(page, 156, 228, 160, 60, "POT CONNECTED\nAND HELD STEADY", kDarkBlue, onBaseline, 0);
  btnMinus = button(page, 322, 228, 140, 60, "TEST MOVE\n-50 us", kPanel2, onMove, -1);
  btnPlus = button(page, 468, 228, 140, 60, "TEST MOVE\n+50 us", kPanel2, onMove, 1);
  btnSOff = button(page, 614, 228, 170, 60, "SERVO OFF", lv_color_hex(0x5A1E22), onServoOff, 0);

  lv_obj_t *tbl = box(page, 0, 294, 784, 112);
  const char *heads[5] = {"MOVE", "PULSE (us)", "SHAFT BEFORE -> AFTER", "CHANGE (counts)", "ROTATION SEEN"};
  const int cx[5] = {0, 70, 230, 470, 610}, cw[5] = {66, 156, 236, 136, 158};
  for (int c = 0; c < 5; ++c) {
    text(tbl, &lv_font_montserrat_14, kDim, cx[c], 0, heads[c], cw[c]);
    for (int r = 0; r < 4; ++r) mvCell[r][c] = text(tbl, &lv_font_montserrat_14, kText, cx[c], 19 + r * 19, "", cw[c]);
  }
}

// ---------------------------------------------------------------- settings (Feature 007 D28, D29)
// Each setting is kept by the bench service and sent to B1; the value shown is the one B1 uses.
static const int kSettingRows = 9;  // speed, travel (STEERING); right end, left end (STEERING ENDS, D33); max power,
                                    // boost power, fuse rating, kid max power, wire gauge (DRIVING and WIRING,
                                    // Feature 010; D13 to D15)
static lv_obj_t *setVal[kSettingRows], *setNote[kSettingRows], *setDown[kSettingRows], *setUp[kSettingRows], *setFb;
static lv_obj_t *srcBtn[2], *srcNote, *pairNote, *pairBtn;
// SETTINGS has three pages (Feature 008 D20, Feature 007 D33): STEERING (speed, travel), STEERING ENDS (the pulse
// window's right and left ends) and CONTROLLER (source, pairing, buttons).
static const int kSubPages = 5;  // + DRIVING and WIRING (Feature 010)
static lv_obj_t *subBtn[kSubPages], *subPane[kSubPages], *mapBtn[5][5], *mapNote;
static int settingsSub = 0;
static const int kMapCount[5] = {2, 5, 4, 5, 4};  // stick, enable, stop, resume (D21), throttle (Feature 010 D16)
static const char *kMapLabel[5][5] = {{"RIGHT", "LEFT"}, {"OFF", "LB", "RB", "LT", "RT"}, {"B", "A", "X", "Y"},
                                      {"OFF", "A", "X", "Y", "MENU"}, {"L STICK", "R STICK", "RT / LT", "A / X"}};
static const char *kThrottleName[4] = {"left stick", "right stick", "triggers", "A forward, X back"};
static const char *kResumeName[5] = {"none", "A", "X", "Y", "Menu"};
static const char *kStickName[2] = {"right stick", "left stick"};
static const char *kEnableName[5] = {"none", "LB", "RB", "LT", "RT"};
static const char *kStopName[4] = {"B", "A", "X", "Y"};
static void onSettingsSub(lv_event_t *e) { settingsSub = (int)(intptr_t)lv_event_get_user_data(e); }  // display only
static const char *kSourceArg[2] = {"WHEEL", "XBOX"};
static void onSource(lv_event_t *e) {
  int k = (int)(intptr_t)lv_event_get_user_data(e);
  sendRequest(2, "SOURCE", kSourceArg[k], k ? "control source: parent (Xbox)" : "control source: kid (steering wheel + pedal)", -1);
}
static const char *kSettingCmd[kSettingRows] = {"SPEED", "TRAVEL", "RIGHT_END", "LEFT_END", "MAX_POWER", "BOOST_POWER",
                                                "FUSE", "KID_MAX_POWER", "WIRE_AWG"};
static const char *kSettingName[kSettingRows] = {"steering speed", "max steering travel", "right end", "left end",
                                                 "parent max power", "boost power", "fuse rating", "kid max power",
                                                 "wire gauge"};
static lv_obj_t *wiringSummary;

// Pairing (Feature 008 D19): B1 forgets the paired controller and connects to the next one in pairing mode.
static void onPairConfirmed(lv_event_t *) {
  closeDialog();
  sendRequest(2, "PAIR", "-", "pair a new Xbox controller", -1);
}
static void onPair(lv_event_t *) {
  lv_obj_t *d = openDialog("Pair a new Xbox controller?",
                           "B1 forgets the paired controller and connects to the next one in pairing mode. Then hold "
                           "the controller's pair button (top edge, by the USB port) until the Xbox logo flashes fast. "
                           "It buzzes twice when it connects.");
  lv_obj_t *y = lv_msgbox_add_footer_button(d, "PAIR NEW");
  lv_obj_set_style_bg_color(y, kBlue, 0);
  lv_obj_add_event_cb(y, onPairConfirmed, LV_EVENT_CLICKED, nullptr);
  lv_obj_add_event_cb(lv_msgbox_add_footer_button(d, "Cancel"), onDialogCancel, LV_EVENT_CLICKED, nullptr);
}

static void onSetting(lv_event_t *e) {
  int v = (int)(intptr_t)lv_event_get_user_data(e);  // +1/-1 speed, +2/-2 travel, +3/-3 right end, +4/-4 left end
  int k = abs(v) - 1;
  if (k < 0 || k >= kSettingRows) return;
  bool up = v > 0;
  char what[40];
  snprintf(what, sizeof what, "%s %s", kSettingName[k], k == 2 || k == 3 ? (up ? "out" : "in") : (up ? "up" : "down"));
  sendRequest(2, kSettingCmd[k], up ? "+" : "-", what, -1);
}

// A mapping button: group*10 + choice. The new code is the one set with that digit replaced.
static void onMap(lv_event_t *e) {
  int v = (int)(intptr_t)lv_event_get_user_data(e);
  int g = v / 10, k = v % 10;
  int32_t cur = loopView.mapSet != NONE ? loopView.mapSet : 1010;
  int th = cur / 10000, rs = (cur / 1000) % 10, st = (cur / 100) % 10, en = (cur / 10) % 10, sp = cur % 10;
  if (g == 0) st = k;
  else if (g == 1) en = k;
  else if (g == 2) sp = k;
  else if (g == 3) rs = k;
  else th = k;
  char arg[8], what[40];
  snprintf(arg, sizeof arg, "%d", th * 10000 + rs * 1000 + st * 100 + en * 10 + sp);
  snprintf(what, sizeof what, g == 4 ? "throttle: %s" : "buttons: %s", g == 4 ? kThrottleName[th % 4] : "changed");
  sendRequest(2, "BUTTONS", arg, what, -1);
}

// STEERING ENDS (D34): find each end by a controlled sweep or by jogging, then SET END HERE.
static lv_obj_t *sweepBtn[2], *setHereBtn[2], *jogEnds[4], *endsLive, *endsSweep, *sweepStopBtn, *endsOffBtn;
static int sweepPending = 0;  // +1 right, -1 left
static void onSweepConfirmed(lv_event_t *) {
  closeDialog();
  sendRequest(2, "SWEEP", sweepPending > 0 ? "RIGHT" : "LEFT", sweepPending > 0 ? "sweep right" : "sweep left", -1);
}
static void onSweep(lv_event_t *e) {
  sweepPending = (int)(intptr_t)lv_event_get_user_data(e);
  lv_obj_t *d = openDialog(sweepPending > 0 ? "Sweep to the RIGHT end?" : "Sweep to the LEFT end?",
                           "The servo takes hold where it is and moves 10 us (about 0.3 degrees at the wheels) every "
                           "0.7 s toward that side, until the wheels stop following (B1 eases off), the calibrated "
                           "lock, or 100 us past the current end. Front wheels lifted; hands clear of the wheels, tie "
                           "rod and horn. STOP SWEEP or SERVO OFF stops it; the servo holds where it stops.");
  lv_obj_t *y = lv_msgbox_add_footer_button(d, "SWEEP");
  lv_obj_set_style_bg_color(y, kGreen, 0);
  lv_obj_add_event_cb(y, onSweepConfirmed, LV_EVENT_CLICKED, nullptr);
  lv_obj_add_event_cb(lv_msgbox_add_footer_button(d, "Cancel"), onDialogCancel, LV_EVENT_CLICKED, nullptr);
}
static void onSweepStop(lv_event_t *) { sendRequest(2, "SWEEP", "STOP", "stop the sweep", -1); }
static void onSetHere(lv_event_t *e) {
  int side = (int)(intptr_t)lv_event_get_user_data(e);
  sendRequest(2, "SETEND", side > 0 ? "RIGHT" : "LEFT", side > 0 ? "right end here" : "left end here", -1);
}

static lv_obj_t *subPage(lv_obj_t *parent) {
  lv_obj_t *o = lv_obj_create(parent);
  lv_obj_set_pos(o, 0, 44);
  lv_obj_set_size(o, 784, 336);
  lv_obj_set_style_bg_opa(o, LV_OPA_TRANSP, 0);
  lv_obj_set_style_border_width(o, 0, 0);
  lv_obj_set_style_pad_all(o, 0, 0);
  lv_obj_clear_flag(o, LV_OBJ_FLAG_SCROLLABLE);
  return o;
}

static void buildSettings(lv_obj_t *page) {
  subBtn[0] = button(page, 0, 0, 148, 38, "STEERING", kBlue, onSettingsSub, 0);
  subBtn[2] = button(page, 156, 0, 148, 38, "STEERING ENDS", kPanel2, onSettingsSub, 2);
  subBtn[1] = button(page, 312, 0, 148, 38, "CONTROLLER", kPanel2, onSettingsSub, 1);
  subBtn[3] = button(page, 468, 0, 148, 38, "DRIVING", kPanel2, onSettingsSub, 3);
  subBtn[4] = button(page, 624, 0, 148, 38, "WIRING", kPanel2, onSettingsSub, 4);
  for (int k = 0; k < kSubPages; ++k) subPane[k] = subPage(page);
  for (int k = 1; k < kSubPages; ++k) lv_obj_add_flag(subPane[k], LV_OBJ_FLAG_HIDDEN);
  const char *titles[kSettingRows] = {"STEERING SPEED", "MAX STEERING TRAVEL", "RIGHT END (PULSE LIMIT)",
                                      "LEFT END (PULSE LIMIT)", "PARENT MAX POWER (XBOX STICK)",
                                      "BOOST POWER (RB, XBOX ONLY)", "FUSE RATING (ROBOCLAW FEED)",
                                      "KID MAX POWER (PEDAL)", "WIRE GAUGE (ROBOCLAW FEED, AWG)"};
  // DRIVING (D9, D11, D14): kid max, parent max, boost. WIRING (D13, D15): fuse, wire gauge and the budget. Rows like
  // STEERING's but shorter, three to a page.
  const int rowK[5] = {7, 4, 5, 6, 8}, rowPane[5] = {3, 3, 3, 4, 4}, rowY[5] = {0, 112, 224, 0, 112};
  for (int r = 0; r < 5; ++r) {
    int k = rowK[r];
    lv_obj_t *b = box(subPane[rowPane[r]], 0, rowY[r], 784, 106);
    text(b, &lv_font_montserrat_20, kAmber, 0, 0, titles[k]);
    setNote[k] = text(b, &lv_font_montserrat_14, kDim, 0, 26, "", 500);
    lv_obj_set_height(setNote[k], 62);
    lv_label_set_long_mode(setNote[k], LV_LABEL_LONG_WRAP);
    setVal[k] = text(b, &lv_font_montserrat_40, kText, 510, 20, "--", 110);
    setDown[k] = button(b, 626, 10, 64, 70, "-", kPanel2, onSetting, -(k + 1));
    setUp[k] = button(b, 698, 10, 64, 70, "+", kPanel2, onSetting, k + 1);
  }
  lv_obj_t *wb = box(subPane[4], 0, 224, 784, 106);
  text(wb, &lv_font_montserrat_20, kAmber, 0, 0, "CURRENT BUDGET");
  wiringSummary = text(wb, &lv_font_montserrat_20, kText, 0, 30, "", 766);
  lv_obj_set_height(wiringSummary, 60);
  lv_label_set_long_mode(wiringSummary, LV_LABEL_LONG_WRAP);
  for (int k = 0; k < 2; ++k) {
    lv_obj_t *b = box(subPane[0], 0, k * 130, 784, 122);
    text(b, &lv_font_montserrat_20, kAmber, 0, 0, titles[k]);
    setNote[k] = text(b, &lv_font_montserrat_14, kDim, 0, 26, "", 500);
    lv_obj_set_height(setNote[k], 78);
    lv_label_set_long_mode(setNote[k], LV_LABEL_LONG_WRAP);
    setVal[k] = text(b, &lv_font_montserrat_40, kText, 510, 26, "--", 110);
    setDown[k] = button(b, 626, 16, 64, 74, "-", kPanel2, onSetting, -(k + 1));
    setUp[k] = button(b, 698, 16, 64, 74, "+", kPanel2, onSetting, k + 1);
  }
  // STEERING ENDS: a row per end (value, - / +, SWEEP, SET END HERE), then the servo, the sweep and the jogs.
  for (int k = 2; k < 4; ++k) {
    int side = k == 2 ? +1 : -1, i = k - 2;
    lv_obj_t *b = box(subPane[2], 0, i * 104, 784, 98);
    text(b, &lv_font_montserrat_20, kAmber, 0, 0, titles[k]);
    setNote[k] = text(b, &lv_font_montserrat_14, kDim, 0, 26, "", 380);
    lv_obj_set_height(setNote[k], 54);
    lv_label_set_long_mode(setNote[k], LV_LABEL_LONG_WRAP);
    setVal[k] = text(b, &lv_font_montserrat_40, kText, 388, 16, "--", 104);
    setDown[k] = button(b, 496, 6, 58, 70, "-", kPanel2, onSetting, -(k + 1));
    setUp[k] = button(b, 560, 6, 58, 70, "+", kPanel2, onSetting, k + 1);
    sweepBtn[i] = button(b, 626, 0, 142, 38, side > 0 ? "SWEEP " LV_SYMBOL_RIGHT : LV_SYMBOL_LEFT " SWEEP", kDarkBlue,
                         onSweep, side);
    setHereBtn[i] = button(b, 626, 44, 142, 38, "SET END HERE", kPanel2, onSetHere, side);
  }
  lv_obj_t *eb = box(subPane[2], 0, 208, 784, 128);
  endsLive = text(eb, &lv_font_montserrat_20, kText, 0, 0, "", 768);
  endsSweep = text(eb, &lv_font_montserrat_14, kDim, 0, 28, "", 768);
  lv_obj_set_height(endsSweep, 36);
  lv_label_set_long_mode(endsSweep, LV_LABEL_LONG_WRAP);
  for (int k = 0; k < 4; ++k) jogEnds[k] = button(eb, k * 96, 68, 90, 44, kJogText[k], kDarkBlue, onJog, k);
  sweepStopBtn = button(eb, 396, 68, 180, 44, "STOP SWEEP", kPanel2, onSweepStop, 0);
  endsOffBtn = button(eb, 588, 68, 180, 44, "SERVO OFF", lv_color_hex(0x5A1E22), onOff, 0);
  lv_obj_t *sb = box(subPane[1], 0, 0, 784, 84);
  text(sb, &lv_font_montserrat_20, kAmber, 0, 0, "CONTROL SOURCE");
  srcNote = text(sb, &lv_font_montserrat_14, kDim, 0, 24, "", 400);
  lv_obj_set_height(srcNote, 44);
  lv_label_set_long_mode(srcNote, LV_LABEL_LONG_WRAP);
  srcBtn[0] = button(sb, 412, 2, 170, 62, "KID: WHEEL\n+ PEDAL", kPanel2, onSource, 0);
  srcBtn[1] = button(sb, 592, 2, 170, 62, "PARENT:\nXBOX", kPanel2, onSource, 1);
  lv_obj_t *mb = box(subPane[1], 0, 168, 784, 168);
  const char *rowName[5] = {"STEER WITH", "ENABLE (HOLD)", "STOP", "RESUME (FROM HOLD)", "THROTTLE (FWD / BACK)"};
  for (int g = 0; g < 5; ++g) {
    text(mb, &lv_font_montserrat_14, kAmber, 0, g * 30 + 6, rowName[g]);
    for (int k = 0; k < kMapCount[g]; ++k)
      mapBtn[g][k] = button(mb, 176 + k * 82, g * 30, 74, 28, kMapLabel[g][k], kPanel2, onMap, g * 10 + k);
  }
  mapNote = text(mb, &lv_font_montserrat_14, kDim, 594, 40, "", 174);
  lv_obj_set_height(mapNote, 110);
  lv_label_set_long_mode(mapNote, LV_LABEL_LONG_WRAP);
  lv_obj_t *pb = box(subPane[1], 0, 90, 784, 72);
  text(pb, &lv_font_montserrat_20, kAmber, 0, 0, "CONTROLLER PAIRING");
  pairNote = text(pb, &lv_font_montserrat_14, kDim, 0, 24, "", 580);
  lv_obj_set_height(pairNote, 36);
  lv_label_set_long_mode(pairNote, LV_LABEL_LONG_WRAP);
  pairBtn = button(pb, 592, 2, 170, 56, "PAIR NEW\nCONTROLLER", kPanel2, onPair, 0);
  setFb = text(page, &lv_font_montserrat_14, kText, 4, 384, "", 776);
  lv_obj_set_height(setFb, 22);
  lv_label_set_long_mode(setFb, LV_LABEL_LONG_WRAP);
}

// ---------------------------------------------------------------- pedal (Feature 009 S10): read only
static lv_obj_t *pedMv, *pedRaw, *pedNote, *pedBar, *pedSeen, *pedPos, *pedCal, *pedSetLo, *pedSetHi, *pedClear;
static lv_obj_t *gearLabel, *gearBtn;  // the stock shifter (D17)

// The shifter's help page (D17): a diagram of the stock shifter and how to wire it as an input, over the whole screen.
static lv_obj_t *shifterHelp = nullptr;
static void onShifterHelpClose(lv_event_t *) {
  if (shifterHelp) lv_obj_delete(shifterHelp);
  shifterHelp = nullptr;
}
static lv_obj_t *wire(lv_obj_t *parent, const lv_point_precise_t *pts, uint32_t n, lv_color_t c) {
  lv_obj_t *l = lv_line_create(parent);
  lv_line_set_points(l, pts, n);
  lv_obj_set_style_line_width(l, 4, 0);
  lv_obj_set_style_line_color(l, c, 0);
  lv_obj_set_style_line_rounded(l, true, 0);
  return l;
}
// One rocker switch: 6 tabs in two rows of three, the commons in the middle; the pair to use (a middle tab and an
// end tab) drawn in the wire's color.
static void rocker(lv_obj_t *parent, int x, int y, const char *name, lv_color_t c) {
  lv_obj_t *b = box(parent, x, y, 170, 96, kPanel2);
  text(b, &lv_font_montserrat_14, kText, 0, 0, name);
  for (int r = 0; r < 2; ++r)
    for (int k = 0; k < 3; ++k) {
      bool used = r == 0 && k >= 1;
      lv_obj_t *t = rect(b, 20 + k * 44, 24 + r * 32, 26, 22, used ? c : kDim);
      lv_obj_set_style_radius(t, 3, 0);
    }
  text(b, &lv_font_montserrat_14, kDim, 2, 76, "common  |  throw", 160);
}
static void onShifterHelp(lv_event_t *) {
  if (shifterHelp) return;
  lv_obj_t *s = lv_obj_create(lv_screen_active());
  shifterHelp = s;
  lv_obj_set_pos(s, 0, 0);
  lv_obj_set_size(s, 800, 480);
  lv_obj_set_style_bg_color(s, kBg, 0);
  lv_obj_set_style_border_width(s, 0, 0);
  lv_obj_set_style_radius(s, 0, 0);
  lv_obj_set_style_pad_all(s, 0, 0);
  lv_obj_clear_flag(s, LV_OBJ_FLAG_SCROLLABLE);
  text(s, &lv_font_montserrat_20, kAmber, 16, 10, "THE STOCK SHIFTER AS AN INPUT: FORWARD / NEUTRAL / REVERSE");
  button(s, 676, 6, 112, 40, "CLOSE", kPanel2, onShifterHelpClose, 0);
  // The drawing: the lever, its comb, the two rockers and the wires to B1.
  lv_obj_t *d = box(s, 12, 52, 456, 416, kPanel);
  lv_obj_t *lever = rect(d, 30, 40, 18, 300, kDim);
  lv_obj_set_style_radius(lever, 6, 0);
  lv_obj_t *knob = rect(d, 20, 14, 38, 38, kText);
  lv_obj_set_style_radius(knob, 19, 0);
  for (int k = 0; k < 9; ++k) rect(d, 48, 70 + k * 28, 14, 10, kDim);  // the comb's teeth
  text(d, &lv_font_montserrat_14, kGreen, 68, 52, LV_SYMBOL_UP " UP:\nFORWARD", 90);
  text(d, &lv_font_montserrat_14, kAmber, 68, 176, "MIDDLE:\nNEUTRAL", 90);
  text(d, &lv_font_montserrat_14, kBlue, 68, 296, LV_SYMBOL_DOWN " DOWN:\nREVERSE", 90);
  rocker(d, 150, 40, "FORWARD SWITCH (top)", kGreen);
  rocker(d, 150, 234, "REVERSE SWITCH (bottom)", kBlue);
  lv_obj_t *b1 = box(d, 356, 60, 76, 300, kPanel2);
  text(b1, &lv_font_montserrat_20, kText, 0, 0, "B1");
  text(b1, &lv_font_montserrat_14, kGreen, 0, 40, "GPIO11");
  text(b1, &lv_font_montserrat_14, kBlue, 0, 120, "GPIO12");
  text(b1, &lv_font_montserrat_14, kText, 0, 230, "GND");
  // Wires: from the right-hand (throw) tab of each pair to its GPIO; from each middle (common) tab to GND.
  // In d's content coordinates (boxes pad 8): the top row's middle tab spans x 222..248, its end tab 266..292; rows at
  // y 72..94 (forward) and 266..288 (reverse); B1's labels sit at y 116 (GPIO11), 196 (GPIO12) and 306 (GND).
  static const lv_point_precise_t fwdSig[] = {{292, 83}, {330, 83}, {330, 116}, {356, 116}};
  static const lv_point_precise_t revSig[] = {{292, 277}, {338, 277}, {338, 196}, {356, 196}};
  static const lv_point_precise_t fwdGnd[] = {{235, 72}, {235, 66}, {346, 66}, {346, 306}, {356, 306}};
  static const lv_point_precise_t revGnd[] = {{235, 266}, {235, 258}, {346, 258}};
  wire(d, fwdSig, 4, kGreen);
  wire(d, revSig, 4, kBlue);
  wire(d, fwdGnd, 5, kText);
  wire(d, revGnd, 3, kText);
  text(d, &lv_font_montserrat_14, kDim, 0, 362, "Each switch closes one pair to GND when the lever pushes it. B1 pulls "
                                               "GPIO11 and GPIO12 up inside: closed reads ON. Nothing is driven out.", 430);
  // The steps.
  lv_obj_t *st = text(s, &lv_font_montserrat_14, kText, 482, 56,
                      "1. UNPLUG the stock harness from both switches: it carries 12 V and motor current. None of it may "
                      "touch B1.\n\n"
                      "2. Meter on beep. Lever UP: find the two tabs on the top switch that beep only then (a middle "
                      "and an end tab). Lever DOWN: the same on the bottom switch.\n\n"
                      "3. Forward pair: GPIO11 and GND. Reverse pair: GPIO12 and GND. Thin wire, away from the motor "
                      "wires.\n\n"
                      "4. Tap SHIFTER NOT USED so it reads USED; move the lever: FORWARD, NEUTRAL, REVERSE. Up shows "
                      "REVERSE: swap the two GPIO wires. FAULT: BOTH: a short.\n\n"
                      "5. KID: the pedal drives the way the lever points, at KID MAX POWER; neutral: nothing; after a "
                      "shift, release the pedal first.",
                      304);
  lv_obj_set_height(st, 410);
  lv_label_set_long_mode(st, LV_LABEL_LONG_WRAP);
}
static void onShifter(lv_event_t *) {
  bool used = motorsView.shifterSet == 1;
  sendRequest(2, "SHIFTER", used ? "-" : "+", used ? "shifter: not used" : "shifter: used", -1);
}
static void onPedalReset(lv_event_t *) { pedalSeenMin = pedalSeenMax = NONE; }  // display only
// Pedal calibration (Feature 010 D9): the bench service takes B1's reading now as released or full press.
static void onPedalSet(lv_event_t *e) {
  int k = (int)(intptr_t)lv_event_get_user_data(e);
  if (k == 2) {
    sendRequest(2, "PEDAL_LO", "CLEAR", "pedal calibration cleared", -1);  // PEDAL_HI follows on the next touch
    return;
  }
  sendRequest(2, k ? "PEDAL_HI" : "PEDAL_LO", "HERE", k ? "pedal full press: this reading" : "pedal released: this reading", -1);
}

static void buildPedal(lv_obj_t *page) {
  lv_obj_t *a = box(page, 0, 0, 784, 150);
  text(a, &lv_font_montserrat_20, kAmber, 0, 0, "ACCELERATOR PEDAL - B1 GPIO4 (ADC1) - read only, moves nothing");
  pedMv = text(a, &lv_font_montserrat_40, kText, 0, 34, "--", 280);
  pedRaw = text(a, &lv_font_montserrat_20, kText, 300, 34, "", 290);
  pedNote = text(a, &lv_font_montserrat_14, kDim, 300, 66, "", 290);
  pedSetLo = button(a, 600, 28, 168, 50, "SET RELEASED\n(foot off)", kDarkBlue, onPedalSet, 0);
  pedSetHi = button(a, 600, 84, 168, 50, "SET FULL PRESS\n(floored)", kDarkBlue, onPedalSet, 1);
  lv_obj_set_height(pedNote, 60);
  lv_label_set_long_mode(pedNote, LV_LABEL_LONG_WRAP);
  lv_obj_t *b = box(page, 0, 158, 784, 80);
  text(b, &lv_font_montserrat_14, kDim, 0, 0, "Pin voltage: 0 V");
  text(b, &lv_font_montserrat_14, kDim, 380, 0, "3.3 V");
  pedBar = lv_bar_create(b);
  lv_obj_set_pos(pedBar, 0, 26);
  lv_obj_set_size(pedBar, 420, 26);
  gearLabel = text(b, &lv_font_montserrat_20, kText, 436, 0, "SHIFTER --", 136);
  button(b, 576, 2, 42, 56, LV_SYMBOL_FILE, kDarkBlue, onShifterHelp, 0);  // how to wire the stock shifter (D17)
  lv_obj_set_height(gearLabel, 60);
  lv_label_set_long_mode(gearLabel, LV_LABEL_LONG_WRAP);
  gearBtn = button(b, 624, 2, 144, 56, "SHIFTER\nUSED", kPanel2, onShifter, 0);
  lv_bar_set_range(pedBar, 0, 3300);
  lv_obj_set_style_bg_color(pedBar, kPanel2, LV_PART_MAIN);
  lv_obj_set_style_bg_color(pedBar, kBlue, LV_PART_INDICATOR);
  lv_obj_t *c = box(page, 0, 246, 784, 160);
  pedCal = text(c, &lv_font_montserrat_14, kAmber, 0, 4, "", 580);  // Feature 010: the pedal's calibration
  pedSeen = text(c, &lv_font_montserrat_20, kText, 0, 30, "", 560);
  pedPos = text(c, &lv_font_montserrat_20, kText, 0, 62, "", 560);
  button(c, 596, 0, 170, 60, "RESET\nMIN / MAX", kPanel2, onPedalReset, 0);
  pedClear = button(c, 596, 66, 170, 30, "CLEAR RELEASED", kPanel2, onPedalSet, 2);
  lv_obj_t *w = text(c, &lv_font_montserrat_14, kDim, 0, 96, "", 766);
  lv_obj_set_height(w, 48);
  lv_label_set_long_mode(w, LV_LABEL_LONG_WRAP);
  lv_label_set_text(w, "Measure the pedal with a multimeter before connecting it. Its signal reaches GPIO4 only through "
                       "the divider: the pin must stay below 3.1 V at full press. Press released to full and back; the "
                       "position is between the lowest and highest seen.");
}

// ---------------------------------------------------------------- motors (Feature 010): propulsion and the RoboClaw
static lv_obj_t *moState, *moReason, *moArm, *moDisarm, *moOut, *moBar, *moCap, *moInput, *moCell[6], *moStatus, *moFb;
static void onArmConfirmed(lv_event_t *) {
  closeDialog();
  sendRequest(2, "ARM", "-", "arm propulsion", -1);
}
static void onArm(lv_event_t *) {
  lv_obj_t *d = openDialog("ARM the drive motors?",
                           "WHEELS UP on the stand, nobody in or near the Jeep, your hand on the cut-off switch. "
                           "XBOX: hold LB and use the throttle (RB boosts). KID: the pedal drives the way the shifter "
                           "points (neutral: nothing). "
                           "B on the controller or DISARM here stops at once; letting go of LB or the pedal stops the "
                           "power and stays armed.");
  lv_obj_t *y = lv_msgbox_add_footer_button(d, "ARM");
  lv_obj_set_style_bg_color(y, kGreen, 0);
  lv_obj_add_event_cb(y, onArmConfirmed, LV_EVENT_CLICKED, nullptr);
  lv_obj_add_event_cb(lv_msgbox_add_footer_button(d, "Cancel"), onDialogCancel, LV_EVENT_CLICKED, nullptr);
}
// A stop never waits: DISARM goes even while another request is waiting for its answer.
static void onDisarm(lv_event_t *) {
  pending.active = false;
  sendRequest(2, "DISARM", "-", "disarm propulsion", -1);
}

// ---------------------------------------------------------------- drive screen (Feature 010 D18): the kid's cluster
// A full-screen view for driving: battery, power, steering and throttle, nothing to touch. It is where the display
// starts; everything else is behind the parent PIN (D19), asked for by a tap on the gear in its top-right corner. A prototype of Feature
// 004's Drive page on today's data (no speed sensor yet: the dial shows power).
static bool bridgeStale(uint32_t now);
static lv_obj_t *dv = nullptr, *dvStatus, *dvMode, *dvBattFill, *dvBattPct, *dvBattV, *dvArc, *dvPower, *dvPowerSub,
                *dvWheelL, *dvWheelR, *dvSteer, *dvThrUp, *dvThrDown, *dvThrPct, *dvExitBar, *dvPillSteer, *dvPillMotor;
static bool dvShown = false;
static float dvBattEst = -1;   // smoothed battery voltage, V
static uint32_t dvBattMs = 0, dvExitStart = 0;
static void openPinPad();
static void onDriveExitPressing(lv_event_t *) {}
static void onDriveExitReleased(lv_event_t *) { openPinPad(); }  // a tap on the gear: the parent PIN (D19)
static void showDrive(bool on) {
  dvShown = on;
  dvExitStart = 0;
  if (on) lv_obj_clear_flag(dv, LV_OBJ_FLAG_HIDDEN);
  else lv_obj_add_flag(dv, LV_OBJ_FLAG_HIDDEN);
}
static void onDriveOpen(lv_event_t *) { showDrive(true); }
static lv_obj_t *wheelRect(lv_obj_t *parent, int x, int y) {
  lv_obj_t *w = rect(parent, x, y, 26, 56, kText);
  lv_obj_set_style_radius(w, 6, 0);
  lv_obj_set_style_transform_pivot_x(w, 13, 0);
  lv_obj_set_style_transform_pivot_y(w, 28, 0);
  return w;
}
static void buildDrive() {
  dv = lv_obj_create(lv_screen_active());
  lv_obj_set_pos(dv, 0, 0);
  lv_obj_set_size(dv, 800, 480);
  lv_obj_set_style_bg_color(dv, lv_color_hex(0x05080C), 0);
  lv_obj_set_style_border_width(dv, 0, 0);
  lv_obj_set_style_radius(dv, 0, 0);
  lv_obj_set_style_pad_all(dv, 0, 0);
  lv_obj_clear_flag(dv, LV_OBJ_FLAG_SCROLLABLE);
  dvStatus = text(dv, &lv_font_montserrat_28, kText, 20, 12, "--", 210);
  dvMode = text(dv, &lv_font_montserrat_20, kDim, 450, 18, "", 230);
  // Is the system on (D21): steering and motors, each a pill that is green when on.
  dvPillSteer = button(dv, 236, 10, 104, 40, "STEERING", kPanel2, onDriveExitPressing, 0);
  dvPillMotor = button(dv, 346, 10, 96, 40, "MOTORS", kPanel2, onDriveExitPressing, 0);
  lv_obj_clear_flag(dvPillSteer, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_clear_flag(dvPillMotor, LV_OBJ_FLAG_CLICKABLE);
  // The way out: hold this corner for 3 s.
  lv_obj_t *ex = lv_obj_create(dv);
  lv_obj_set_pos(ex, 712, 0);
  lv_obj_set_size(ex, 88, 64);
  lv_obj_set_style_bg_opa(ex, LV_OPA_TRANSP, 0);
  lv_obj_set_style_border_width(ex, 0, 0);
  lv_obj_clear_flag(ex, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_add_flag(ex, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_add_event_cb(ex, onDriveExitReleased, LV_EVENT_CLICKED, nullptr);
  text(ex, &lv_font_montserrat_14, lv_color_hex(0x2A3440), 18, 22, LV_SYMBOL_SETTINGS);
  dvExitBar = rect(dv, 712, 60, 0, 4, kAmber);
  // Battery (left).
  text(dv, &lv_font_montserrat_20, kDim, 40, 80, "BATTERY");
  lv_obj_t *cap = rect(dv, 82, 112, 44, 14, kDim);
  lv_obj_set_style_radius(cap, 3, 0);
  lv_obj_t *shell = lv_obj_create(dv);
  lv_obj_set_pos(shell, 44, 124);
  lv_obj_set_size(shell, 120, 250);
  lv_obj_set_style_bg_opa(shell, LV_OPA_TRANSP, 0);
  lv_obj_set_style_border_color(shell, kDim, 0);
  lv_obj_set_style_border_width(shell, 5, 0);
  lv_obj_set_style_radius(shell, 12, 0);
  lv_obj_set_style_pad_all(shell, 0, 0);
  lv_obj_clear_flag(shell, LV_OBJ_FLAG_SCROLLABLE);
  dvBattFill = rect(shell, 6, 6, 98, 0, kGreen);
  lv_obj_set_style_radius(dvBattFill, 6, 0);
  dvBattPct = text(dv, &lv_font_montserrat_40, kText, 30, 384, "--", 160);
  lv_obj_set_style_text_align(dvBattPct, LV_TEXT_ALIGN_CENTER, 0);
  dvBattV = text(dv, &lv_font_montserrat_20, kDim, 30, 432, "", 160);
  lv_obj_set_style_text_align(dvBattV, LV_TEXT_ALIGN_CENTER, 0);
  // Power dial (centre).
  dvArc = lv_arc_create(dv);
  lv_obj_set_pos(dvArc, 250, 60);
  lv_obj_set_size(dvArc, 300, 300);
  lv_arc_set_bg_angles(dvArc, 135, 45);
  lv_arc_set_range(dvArc, 0, 100);
  lv_arc_set_value(dvArc, 0);
  lv_obj_remove_style(dvArc, nullptr, LV_PART_KNOB);
  lv_obj_clear_flag(dvArc, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_set_style_arc_width(dvArc, 26, LV_PART_MAIN);
  lv_obj_set_style_arc_width(dvArc, 26, LV_PART_INDICATOR);
  lv_obj_set_style_arc_color(dvArc, kPanel2, LV_PART_MAIN);
  lv_obj_set_style_arc_color(dvArc, kGreen, LV_PART_INDICATOR);
  dvPower = text(dv, &lv_font_montserrat_48, kText, 300, 160, "--", 200);
  lv_obj_set_style_text_align(dvPower, LV_TEXT_ALIGN_CENTER, 0);
  text(dv, &lv_font_montserrat_20, kDim, 350, 222, "POWER %", 100);
  dvPowerSub = text(dv, &lv_font_montserrat_14, kDim, 300, 252, "", 200);
  lv_obj_set_style_text_align(dvPowerSub, LV_TEXT_ALIGN_CENTER, 0);
  // Steering (below the dial): the Jeep from above, its front wheels turning with the real ones.
  lv_obj_t *body = rect(dv, 352, 330, 96, 136, kPanel2);
  lv_obj_set_style_radius(body, 18, 0);
  rect(dv, 368, 344, 64, 30, lv_color_hex(0x35506A));  // windshield
  dvWheelL = wheelRect(dv, 322, 336);
  dvWheelR = wheelRect(dv, 452, 336);
  rect(dv, 322, 404, 26, 56, kText);  // rear wheels
  rect(dv, 452, 404, 26, 56, kText);
  dvSteer = text(dv, &lv_font_montserrat_14, kDim, 490, 440, "STEERING", 200);
  // Throttle (right): up forward, down reverse.
  text(dv, &lv_font_montserrat_20, kDim, 616, 80, "THROTTLE");
  lv_obj_t *track = rect(dv, 660, 112, 60, 300, kPanel2);
  lv_obj_set_style_radius(track, 10, 0);
  rect(dv, 650, 260, 80, 4, kDim);  // the zero line
  dvThrUp = rect(dv, 660, 262, 60, 0, kGreen);
  dvThrDown = rect(dv, 660, 262, 60, 0, kBlue);
  dvThrPct = text(dv, &lv_font_montserrat_28, kText, 610, 420, "--", 160);
  lv_obj_set_style_text_align(dvThrPct, LV_TEXT_ALIGN_CENTER, 0);
  lv_obj_add_flag(dv, LV_OBJ_FLAG_HIDDEN);
}

// A 12 V sealed lead-acid battery: about 12.7 V full and 11.8 V empty at rest. The voltage sags under load, so the
// estimate follows slowly (about 20 s), and only the voltage itself is shown as measured.
static int battPct(float v) {
  float p = (v - 11.8f) * 100.0f / (12.7f - 11.8f);
  return p < 0 ? 0 : p > 100 ? 100 : (int)(p + 0.5f);
}

static void refreshDrive(uint32_t now) {
  const MotorsView &m = motorsView;
  const LoopView &q = loopView;
  bool live = !bridgeStale(now) && m.ms && now - m.ms <= 500 && !strcmp(m.link, "LIVE");
  bool armed = live && m.armed == 1;
  bool kid = !strcmp(m.source, "KID");
  lv_obj_set_width(dvExitBar, 0);
  // Status.
  int32_t out = live && m.out != NONE ? m.out : 0;  // x10
  if (!live) {
    lv_label_set_text(dvStatus, "NO DATA");
    lv_obj_set_style_text_color(dvStatus, kRed, 0);
  } else if (!armed) {
    lv_label_set_text(dvStatus, "STOPPED");
    lv_obj_set_style_text_color(dvStatus, kAmber, 0);
  } else if (out != 0) {
    lv_label_set_text(dvStatus, m.boost == 1 ? "BOOST!" : "DRIVING");
    lv_obj_set_style_text_color(dvStatus, m.boost == 1 ? kAmber : kGreen, 0);
  } else {
    lv_label_set_text(dvStatus, "READY");
    lv_obj_set_style_text_color(dvStatus, kGreen, 0);
  }
  lv_label_set_text(dvMode, !live ? "" : kid ? "KID DRIVING" : "PARENT DRIVING");
  {
    bool steerOn = !bridgeStale(now) && q.ms && now - q.ms <= 500 &&
                   (!strcmp(q.state, "TRACKING") || !strcmp(q.state, "ON_TARGET"));
    lv_obj_set_style_bg_color(dvPillSteer, steerOn ? kGreen : kPanel2, 0);
    lv_obj_set_style_bg_color(dvPillMotor, armed ? kGreen : kPanel2, 0);
    lv_label_set_text(lv_obj_get_child(dvPillSteer, 0), steerOn ? "STEERING\nON" : "STEERING\nOFF");
    lv_label_set_text(lv_obj_get_child(dvPillMotor, 0), armed ? "MOTORS\nON" : "MOTORS\nOFF");
  }
  // Battery.
  if (live && m.batt != NONE) {
    float v = m.batt / 10.0f;
    if (dvBattEst < 0) dvBattEst = v;
    float dt = dvBattMs ? (now - dvBattMs) / 1000.0f : 0;
    dvBattEst += (v - dvBattEst) * (dt > 2 ? 1.0f : dt / 20.0f);
    dvBattMs = now;
    int p = battPct(dvBattEst);
    lv_obj_set_height(dvBattFill, 228 * p / 100);
    lv_obj_set_y(dvBattFill, 6 + 228 - 228 * p / 100);
    lv_obj_set_style_bg_color(dvBattFill, p > 40 ? kGreen : p > 15 ? kAmber : kRed, 0);
    lv_label_set_text_fmt(dvBattPct, "%d %%", p);
    char bv[16];  // LVGL's own formatter has no %f (showed "fV"); snprintf does
    snprintf(bv, sizeof bv, "%.1f V", v);
    lv_label_set_text(dvBattV, bv);
  } else {
    lv_obj_set_height(dvBattFill, 0);
    lv_label_set_text(dvBattPct, "--");
    lv_label_set_text(dvBattV, "");
  }
  // Power dial: the output, % of full.
  int pw = (int)((out < 0 ? -out : out) / 10);
  lv_arc_set_value(dvArc, pw > 100 ? 100 : pw);
  lv_obj_set_style_arc_color(dvArc, m.boost == 1 ? kAmber : out < 0 ? kBlue : kGreen, LV_PART_INDICATOR);
  if (live) lv_label_set_text_fmt(dvPower, "%d", pw);
  else lv_label_set_text(dvPower, "--");
  if (live && m.cap != NONE)
    lv_label_set_text_fmt(dvPowerSub, "%s  -  limit %ld %%", out < 0 ? "REVERSE" : out > 0 ? "FORWARD" : "",
                          (long)m.cap);
  else lv_label_set_text(dvPowerSub, "");
  // Steering: the front wheels' position (the lower sensor), drawn up to 30 degrees each way.
  bool steerLive = !bridgeStale(now) && q.ms && now - q.ms <= 500 && q.act != NONE;
  int32_t ang = steerLive ? (int32_t)(q.act * 30 / 1000) : 0;  // act is % x10
  if (ang > 30) ang = 30;
  if (ang < -30) ang = -30;
  lv_obj_set_style_transform_rotation(dvWheelL, ang * 10, 0);
  lv_obj_set_style_transform_rotation(dvWheelR, ang * 10, 0);
  lv_label_set_text(dvSteer, !steerLive ? "STEERING --" : ang > 2 ? "STEERING RIGHT" : ang < -2 ? "STEERING LEFT"
                                                                   : "STEERING STRAIGHT");
  // Throttle: what the pedal or stick asks for.
  int32_t req = live && m.req != NONE ? m.req / 10 : 0;
  if (req > 100) req = 100;
  if (req < -100) req = -100;
  int32_t h = (req < 0 ? -req : req) * 148 / 100;
  lv_obj_set_height(dvThrUp, req > 0 ? h : 0);
  lv_obj_set_y(dvThrUp, 262 - (req > 0 ? h : 0));
  lv_obj_set_height(dvThrDown, req < 0 ? h : 0);
  if (live) lv_label_set_text_fmt(dvThrPct, "%ld %%", (long)req);
  else lv_label_set_text(dvThrPct, "--");
}

// ---------------------------------------------------------------- parent PIN (D19)
// 4 to 6 digits, chosen on first use and kept on this display (a hash, in NVS). Five wrong tries lock the pad for
// 60 s. `bench.sh pin-reset` clears it over the USB cable (the Z line). The parent screens lock again after 5 min
// without a touch, with the lock button, or with DRIVE SCREEN on MOTORS.
static Preferences pinPrefs;
static uint32_t pinHash = 0;          // 0: no PIN set yet
static lv_obj_t *pinPad = nullptr, *pinTitle, *pinDots, *pinMsg;
static char pinEntry[8] = "", pinFirst[8] = "";
static int pinStep = 0;               // 0 enter, 1 choose, 2 choose again
static int pinWrong = 0;
static uint32_t pinLockUntil = 0;
static uint32_t hashPin(const char *pin) {
  uint32_t h = 2166136261u;  // FNV-1a of a fixed prefix and the digits: enough to keep the digits off the flash
  for (const char *p = "powerwheels-parent:"; *p; ++p) h = (h ^ (uint8_t)*p) * 16777619u;
  for (const char *p = pin; *p; ++p) h = (h ^ (uint8_t)*p) * 16777619u;
  return h ? h : 1;
}
void pinReset() {
  pinHash = 0;
  pinPrefs.putUInt("hash", 0);
  pinWrong = 0;
  pinLockUntil = 0;
  setFeedback("Parent PIN cleared over USB: choose a new one at the next tap on the gear.", kAmber);
  Serial.printf("I,event,parent PIN cleared over USB\n");
}
static void pinShow() {
  char d[16] = "";
  for (size_t k = 0; k < strlen(pinEntry); ++k) strlcat(d, "*  ", sizeof d);
  lv_label_set_text(pinDots, d[0] ? d : "_");
  lv_label_set_text(pinTitle, pinStep == 0 ? "PARENT PIN" : pinStep == 1 ? "CHOOSE A PARENT PIN (4 TO 6 DIGITS)"
                                                                         : "ENTER THE NEW PIN AGAIN");
}
static void pinClose() {
  if (pinPad) lv_obj_delete(pinPad);
  pinPad = nullptr;
  pinEntry[0] = 0;
}
static void onPinCancel(lv_event_t *) { pinClose(); }
static void onPinKey(lv_event_t *e) {
  int k = (int)(intptr_t)lv_event_get_user_data(e);  // 0..9, 10 back, 11 OK
  uint32_t now = millis();
  if (pinLockUntil && (int32_t)(now - pinLockUntil) < 0) {
    lv_label_set_text_fmt(pinMsg, "Too many wrong tries: wait %lu s.", (unsigned long)((pinLockUntil - now) / 1000 + 1));
    return;
  }
  size_t len = strlen(pinEntry);
  if (k <= 9) {
    if (len < 6) pinEntry[len] = (char)('0' + k), pinEntry[len + 1] = 0;
    lv_label_set_text(pinMsg, "");
  } else if (k == 10) {
    if (len) pinEntry[len - 1] = 0;
  } else {  // OK
    if (len < 4) {
      lv_label_set_text(pinMsg, "4 to 6 digits.");
    } else if (pinStep == 0) {
      if (hashPin(pinEntry) == pinHash) {
        pinWrong = 0;
        pinClose();
        showDrive(false);  // the parent screens
        lastTouchMs = now;
        return;
      }
      pinEntry[0] = 0;
      if (++pinWrong >= 5) {
        pinWrong = 0;
        pinLockUntil = now + 60000;
        lv_label_set_text(pinMsg, "Wrong PIN 5 times: locked for 60 s.");
      } else {
        lv_label_set_text_fmt(pinMsg, "Wrong PIN (%d of 5).", pinWrong);
      }
    } else if (pinStep == 1) {
      strlcpy(pinFirst, pinEntry, sizeof pinFirst);
      pinEntry[0] = 0;
      pinStep = 2;
    } else {
      if (!strcmp(pinFirst, pinEntry)) {
        pinHash = hashPin(pinEntry);
        pinPrefs.putUInt("hash", pinHash);
        pinClose();
        showDrive(false);
        lastTouchMs = now;
        setFeedback("Parent PIN set. Tap the lock at the top, or wait 5 minutes, to go back to the drive screen.", kGreen);
        return;
      }
      pinEntry[0] = pinFirst[0] = 0;
      pinStep = 1;
      lv_label_set_text(pinMsg, "The two did not match: choose again.");
    }
  }
  pinShow();
}
static void openPinPad() {
  if (pinPad) return;
  pinStep = pinHash ? 0 : 1;
  pinEntry[0] = pinFirst[0] = 0;
  lv_obj_t *s = lv_obj_create(lv_screen_active());
  pinPad = s;
  lv_obj_set_pos(s, 0, 0);
  lv_obj_set_size(s, 800, 480);
  lv_obj_set_style_bg_color(s, kBg, 0);
  lv_obj_set_style_border_width(s, 0, 0);
  lv_obj_set_style_radius(s, 0, 0);
  lv_obj_set_style_pad_all(s, 0, 0);
  lv_obj_clear_flag(s, LV_OBJ_FLAG_SCROLLABLE);
  pinTitle = text(s, &lv_font_montserrat_20, kAmber, 40, 30, "", 400);
  pinDots = text(s, &lv_font_montserrat_40, kText, 40, 90, "_", 360);
  pinMsg = text(s, &lv_font_montserrat_20, kAmber, 40, 170, "", 380);
  lv_obj_set_height(pinMsg, 120);
  lv_label_set_long_mode(pinMsg, LV_LABEL_LONG_WRAP);
  text(s, &lv_font_montserrat_14, kDim, 40, 400, "Forgot it? Connect the laptop and run: bash tools/bench/bench.sh pin-reset", 380);
  button(s, 40, 330, 160, 56, "CANCEL", kPanel2, onPinCancel, 0);
  static const char *keys[12] = {"1", "2", "3", "4", "5", "6", "7", "8", "9", LV_SYMBOL_BACKSPACE, "0", "OK"};
  static const int vals[12] = {1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 0, 11};
  for (int i = 0; i < 12; ++i)
    button(s, 470 + (i % 3) * 104, 30 + (i / 3) * 108, 96, 96, keys[i], i == 11 ? kDarkGreen : kPanel2, onPinKey, vals[i]);
  pinShow();
}
static void onLock(lv_event_t *) { showDrive(true); }

static void buildMotors(lv_obj_t *page) {
  lv_obj_t *a = box(page, 0, 0, 784, 118);
  moState = text(a, &lv_font_montserrat_40, kDim, 0, 0, "--", 420);
  moReason = text(a, &lv_font_montserrat_14, kDim, 0, 50, "", 420);
  lv_obj_set_height(moReason, 50);
  lv_label_set_long_mode(moReason, LV_LABEL_LONG_WRAP);
  moArm = button(a, 436, 4, 160, 94, "ARM", kDarkGreen, onArm, 0);
  moDisarm = button(a, 604, 4, 164, 94, "DISARM", lv_color_hex(0x8A1E22), onDisarm, 0);
  lv_obj_t *b = box(page, 0, 126, 784, 128);
  text(b, &lv_font_montserrat_14, kAmber, 0, 0, "POWER TO THE REAR MOTORS");
  moOut = text(b, &lv_font_montserrat_40, kText, 0, 20, "--", 200);
  moCap = text(b, &lv_font_montserrat_20, kText, 210, 20, "", 556);
  moInput = text(b, &lv_font_montserrat_14, kDim, 210, 52, "", 556);
  moBar = lv_bar_create(b);
  lv_obj_set_pos(moBar, 0, 88);
  lv_obj_set_size(moBar, 766, 20);
  lv_bar_set_mode(moBar, LV_BAR_MODE_SYMMETRICAL);
  lv_bar_set_range(moBar, -100, 100);
  lv_obj_set_style_bg_color(moBar, kPanel2, LV_PART_MAIN);
  lv_obj_set_style_bg_color(moBar, kGreen, LV_PART_INDICATOR);
  lv_obj_t *c = box(page, 0, 262, 784, 116);
  const char *names[6] = {"BATTERY", "LEFT REAR (M1)", "RIGHT REAR (M2)", "ROBOCLAW TEMP", "ROBOCLAW", "SAFETY SETTINGS"};
  for (int k = 0; k < 6; ++k) moCell[k] = cell(c, k * 128, 0, names[k]);
  moStatus = text(c, &lv_font_montserrat_14, kDim, 0, 50, "", 766);
  lv_obj_set_height(moStatus, 44);
  lv_label_set_long_mode(moStatus, LV_LABEL_LONG_WRAP);
  moFb = text(page, &lv_font_montserrat_14, kText, 4, 384, "", 620);
  button(page, 636, 378, 148, 28, "DRIVE SCREEN", kDarkBlue, onDriveOpen, 0);  // the kid's cluster (D18); locks (D19)
  lv_obj_set_height(moFb, 22);
  lv_label_set_long_mode(moFb, LV_LABEL_LONG_WRAP);
}

static void buildUi() {
  lv_obj_t *scr = lv_screen_active();
  lv_obj_set_style_bg_color(scr, kBg, 0);
  lv_obj_clear_flag(scr, LV_OBJ_FLAG_SCROLLABLE);

  const char *tabNames[kScreens] = {"STEERING\nCALIBRATION", "STEERING\nLOOP", "MODULES", "SERVO\nMAINTENANCE",
                                    "SETTINGS", "PEDAL", "MOTORS"};
  const int tabW[kScreens] = {100, 76, 80, 104, 82, 64, 76};  // re-spaced for the seventh tab (Feature 010)
  int x = 8;
  for (int i = 0; i < kScreens; ++i) {
    tabs[i] = button(scr, x, 6, tabW[i], 40, tabNames[i], i == 0 ? kBlue : kPanel2, onTab, i);
    x += tabW[i] + 6;
  }
  button(scr, 752, 8, 40, 36, LV_SYMBOL_EYE_CLOSE, kDarkBlue, onLock, 0);  // lock: back to the drive screen (D19)
  linkChip = lv_obj_create(scr);
  lv_obj_set_pos(linkChip, 632, 10);
  lv_obj_set_size(linkChip, 116, 32);
  lv_obj_set_style_radius(linkChip, 16, 0);
  lv_obj_set_style_border_width(linkChip, 0, 0);
  lv_obj_clear_flag(linkChip, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_clear_flag(linkChip, LV_OBJ_FLAG_CLICKABLE);
  linkLabel = lv_label_create(linkChip);
  lv_obj_set_style_text_font(linkLabel, &lv_font_montserrat_14, 0);
  lv_obj_center(linkLabel);

  strip = lv_obj_create(scr);
  lv_obj_set_pos(strip, 8, 50);
  lv_obj_set_size(strip, 784, 20);
  lv_obj_set_style_radius(strip, 4, 0);
  lv_obj_set_style_border_width(strip, 0, 0);
  lv_obj_set_style_pad_all(strip, 0, 0);
  lv_obj_clear_flag(strip, LV_OBJ_FLAG_SCROLLABLE);
  stripLabel = lv_label_create(strip);
  lv_obj_set_style_text_font(stripLabel, &lv_font_montserrat_14, 0);
  lv_obj_center(stripLabel);

  for (int i = 0; i < kScreens; ++i) {
    pages[i] = lv_obj_create(scr);
    lv_obj_set_pos(pages[i], 8, 74);
    lv_obj_set_size(pages[i], 784, 406);
    lv_obj_set_style_bg_opa(pages[i], LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(pages[i], 0, 0);
    lv_obj_set_style_pad_all(pages[i], 0, 0);
    lv_obj_clear_flag(pages[i], LV_OBJ_FLAG_SCROLLABLE);
    if (i) lv_obj_add_flag(pages[i], LV_OBJ_FLAG_HIDDEN);
  }
  buildCalibrate(pages[0]);
  buildCompare(pages[1]);
  buildModules(pages[2]);
  buildServo(pages[3]);
  buildServoCenter(pages[3]);
  buildSettings(pages[4]);
  buildPedal(pages[5]);
  buildMotors(pages[6]);
  buildDrive();  // over everything; the display starts on it (D19)
  pinPrefs.begin("parent", false);
  pinHash = pinPrefs.getUInt("hash", 0);
  showDrive(true);
}

// ---------------------------------------------------------------- refresh
static bool bridgeStale(uint32_t now) { return lastUpperS == 0 || now - lastUpperS > kStaleMs; }

static bool sensorLive(const SensorView &v, uint32_t now) {
  return !bridgeStale(now) && v.sMs && now - v.sMs <= 1500 && !strcmp(v.state, "LIVE");
}

static void fmtPos(char *out, size_t n, int32_t x10) {
  if (x10 == NONE) { strlcpy(out, "--", n); return; }
  snprintf(out, n, "%s%ld.%ld %%", x10 < 0 ? "-" : "+", labs((long)x10) / 10, labs((long)x10) % 10);
}

static const char *statusText(const SensorView &v, lv_color_t *color) {
  const char *s = v.status;
  if (!strcmp(s, "SAVED")) { *color = kGreen; return "CALIBRATED (SAVED)"; }
  if (!strcmp(s, "SAVED_DRAFT")) { *color = kBlue; return "RECALIBRATING"; }
  if (!strcmp(s, "DRAFT")) { *color = kBlue; return "CALIBRATING"; }
  if (!strcmp(s, "UNCALIBRATED")) { *color = kAmber; return "NOT CALIBRATED"; }
  if (!strcmp(s, "NOT_INSTALLED")) { *color = kDim; return "NOT INSTALLED"; }
  if (!strcmp(s, "LOAD_ERROR")) { *color = kRed; return "SAVED DATA REJECTED"; }
  *color = kDim;
  return "WAITING FOR SERVICE";
}

static int nextMissing(const SensorView &v) {
  for (int p = 0; p < 3; ++p)
    if (v.d[p] == NONE) return p;
  return -1;
}

static void refreshCalibrate(uint32_t now) {
  bool stale = bridgeStale(now);
  for (int i = 0; i < 2; ++i) {
    SensorView &v = sensors[i];
    lv_obj_set_style_border_width(cards[i], i == selected ? 3 : 0, 0);
    lv_obj_set_style_bg_color(cards[i], i == selected ? kPanel2 : kPanel, 0);
    lv_label_set_text_fmt(cardIdent[i], "%s - %s", v.channel, v.installed ? v.partLabel : "no part fitted");
    lv_color_t c;
    const char *st = statusText(v, &c);
    if (v.profile != NONE && !strcmp(v.status, "SAVED")) lv_label_set_text_fmt(cardStatus[i], "%s #%ld", st, (long)v.profile);
    else lv_label_set_text(cardStatus[i], st);
    lv_obj_set_style_text_color(cardStatus[i], c, 0);
    char pos[16];
    bool live = sensorLive(v, now);
    fmtPos(pos, sizeof pos, live ? v.posX10 : NONE);
    lv_label_set_text(cardPos[i], pos);
    lv_obj_set_style_text_color(cardPos[i], live && v.posX10 != NONE ? kText : kDim, 0);
    if (!v.installed && v.cMs) lv_label_set_text(cardSignal[i], v.note);
    else if (stale) lv_label_set_text(cardSignal[i], "No data from the bench service");
    else if (!live) lv_label_set_text_fmt(cardSignal[i], "No current reading (%s)", v.state);
    else lv_label_set_text_fmt(cardSignal[i], "raw %ld - %s - %s%s", (long)v.raw, v.stable == 1 ? "STABLE" : "MOVING",
                               v.band, !strcmp(v.posSrc, "PREVIEW") ? "\nposition is a preview, not saved" : "");
  }

  SensorView &v = sensors[selected];
  bool live = sensorLive(v, now);
  lv_label_set_text_fmt(dTitle, "%s - %s", kSensorTitle[selected], selected ? "linkage" : "wheel");
  if (v.profile != NONE)
    lv_label_set_text_fmt(dIdent, "%s - %s - saved profile #%ld, %s", v.channel, v.partLabel, (long)v.profile, v.savedAt);
  else
    lv_label_set_text_fmt(dIdent, "%s - %s - no saved calibration", v.channel, v.installed ? v.partLabel : "not installed");

  char buf[64];
  if (live) {
    lv_label_set_text_fmt(dRaw, "%ld", (long)v.raw);
    lv_label_set_text_fmt(dMv, "%ld mV", (long)v.mv);
    lv_label_set_text_fmt(dFilt, "%ld", (long)v.filt);
    if (v.stable == 1) lv_label_set_text(dStab, "STABLE");
    else lv_label_set_text_fmt(dStab, "MOVING %ld.%02ld%%", (long)v.mppX100 / 100, (long)v.mppX100 % 100);
    lv_obj_set_style_text_color(dStab, v.stable == 1 ? kGreen : kAmber, 0);
    lv_label_set_text(dSig, v.band);
    lv_obj_set_style_text_color(dSig, !strcmp(v.band, "OK") ? kGreen : kRed, 0);
    fmtPos(buf, sizeof buf, v.posX10);
    lv_label_set_text(dPos, buf);
    lv_obj_set_style_text_color(dPos, v.posX10 == NONE ? kDim : !strcmp(v.posSrc, "PREVIEW") ? kBlue : kText, 0);
    for (lv_obj_t *l : {dRaw, dMv, dFilt}) lv_obj_set_style_text_color(l, kText, 0);
  } else {
    const char *why = !v.installed && v.cMs ? "NOT INSTALLED" : stale ? "NO SERVICE" : "NO DATA";
    for (lv_obj_t *l : {dRaw, dMv, dFilt, dStab, dSig, dPos}) {
      lv_label_set_text(l, "--");
      lv_obj_set_style_text_color(l, kDim, 0);
    }
    lv_label_set_text(dSig, why);
    lv_obj_set_style_text_color(dSig, !v.installed && v.cMs ? kDim : kRed, 0);
  }
  if (live && v.posX10 != NONE) {
    int32_t p = v.posX10 > 1000 ? 1000 : v.posX10 < -1000 ? -1000 : v.posX10;
    lv_bar_set_value(posBar, p, LV_ANIM_OFF);
    lv_obj_set_style_bg_color(posBar, labs((long)v.posX10) > 1000 ? kRed : !strcmp(v.posSrc, "PREVIEW") ? kBlue : kGreen,
                              LV_PART_INDICATOR);
    lv_label_set_text(posBarLabel, labs((long)v.posX10) > 1000 ? "BEYOND\nCAPTURED" : !strcmp(v.posSrc, "PREVIEW") ? "PREVIEW" : "SAVED");
  } else {
    lv_bar_set_value(posBar, 0, LV_ANIM_OFF);
    lv_label_set_text(posBarLabel, live ? "NOT\nCALIBRATED" : "");
  }

  // Guidance
  bool draft = !strcmp(v.status, "DRAFT") || !strcmp(v.status, "SAVED_DRAFT");
  int missing = draft ? nextMissing(v) : 0;
  if (stale) snprintf(buf, sizeof buf, "No data from the bench service: nothing can be captured.");
  else if (!v.installed && v.cMs) snprintf(buf, sizeof buf, "Not installed: nothing to calibrate until it is wired and read.");
  else if (!live) snprintf(buf, sizeof buf, "No current reading from B1: captures are refused.");
  else buf[0] = 0;
  static char g[220];
  if (buf[0]) strlcpy(g, buf, sizeof g);
  else if (!strcmp(v.status, "SAVED"))
    snprintf(g, sizeof g, "Calibrated. Turn through the range to check -100 / 0 / +100. To change one point, capture it again; "
             "START OVER captures all three anew.");
  else if (missing >= 0)
    snprintf(g, sizeof g, "Step %d of 3: turn to %s%s and hold still until STABLE, then tap %s.%s", missing + 1,
             kPointName[missing], missing == 1 ? "" : " (near, not against, the end stop)", kPointName[missing],
             v.stable != 1 ? "  Now: MOVING." : strcmp(v.band, "OK") ? "  Now: SATURATED, back off." : "");
  else if (v.valid)
    snprintf(g, sizeof g, "All three points pass validation. Turn through the range to check the preview, then tap SAVE "
             "CALIBRATION.");
  else
    snprintf(g, sizeof g, "Validation fails (see below). Recapture the wrong point, or START OVER.");
  lv_label_set_text(guide, g);
  lv_obj_set_style_text_color(guide, buf[0] ? kRed : missing < 0 && v.valid ? kGreen : kAmber, 0);

  for (int p = 0; p < 3; ++p) {
    bool inDraft = draft && v.d[p] != NONE;
    bool savedOnly = !draft && v.s[p] != NONE;
    if (inDraft) {
      bool changed = v.s[p] != NONE && v.s[p] != v.d[p];
      lv_label_set_text_fmt(capValue[p], "%ld%s", (long)v.d[p], changed ? " (new)" : v.s[p] != NONE ? " (as saved)" : "");
    } else if (savedOnly) {
      lv_label_set_text_fmt(capValue[p], "%ld saved", (long)v.s[p]);
    } else {
      lv_label_set_text(capValue[p], v.installed ? "not captured" : "not installed");
    }
    lv_color_t bg = inDraft ? kDarkBlue : savedOnly ? kDarkGreen : kPanel2;
    lv_obj_set_style_bg_color(capBtn[p], bg, 0);
    bool flashing = flashPoint == p && now < flashUntil;
    lv_obj_set_style_border_width(capBtn[p], flashing ? 4 : (draft && p == missing ? 2 : 0), 0);
    lv_obj_set_style_border_color(capBtn[p], flashing ? (flashOk ? kGreen : kAmber) : kAmber, 0);
    lv_obj_set_style_text_color(capName[p], v.installed ? kText : kDim, 0);
  }

  if (!strcmp(v.rulesSrc, "NONE") || v.order < 0) {
    int have = 0;
    for (int p = 0; p < 3; ++p) have += draft ? v.d[p] != NONE : v.s[p] != NONE;
    lv_label_set_text_fmt(rulesLabel, "Validation needs all three points (%d of 3).", have);
    lv_obj_set_style_text_color(rulesLabel, kDim, 0);
  } else {
    lv_label_set_text_fmt(rulesLabel, "%s: order %s   range %ld.%ld %% %s (min 40)   separation %ld / %ld %% %s (min 25)",
                          !strcmp(v.rulesSrc, "DRAFT") ? "Draft" : "Saved", v.order == 1 ? LV_SYMBOL_OK : LV_SYMBOL_CLOSE,
                          (long)v.spanX10 / 10, (long)v.spanX10 % 10, v.spanOk == 1 ? LV_SYMBOL_OK : LV_SYMBOL_CLOSE,
                          (long)v.mL, (long)v.mR, v.marginOk == 1 ? LV_SYMBOL_OK : LV_SYMBOL_CLOSE);
    lv_obj_set_style_text_color(rulesLabel, v.valid ? kGreen : kRed, 0);
  }
  lv_obj_set_style_bg_color(btnSave, draft && v.valid ? lv_color_hex(0x1F8A57) : kDarkGreen, 0);
  lv_obj_set_style_bg_opa(btnSave, draft && v.valid ? LV_OPA_COVER : LV_OPA_50, 0);
  lv_obj_set_style_bg_opa(btnCancel, draft ? LV_OPA_COVER : LV_OPA_50, 0);
  lv_obj_set_style_bg_opa(btnClear, v.profile != NONE ? LV_OPA_COVER : LV_OPA_50, 0);

  lv_label_set_text(feedbackLabel, feedback);
  lv_obj_set_style_text_color(feedbackLabel, feedbackColor, 0);
}

static void setEnabled(lv_obj_t *b, bool on) {
  if (on) lv_obj_clear_state(b, LV_STATE_DISABLED);
  else lv_obj_add_state(b, LV_STATE_DISABLED);
  lv_obj_set_style_bg_opa(b, on ? LV_OPA_COVER : LV_OPA_40, 0);
}

static void refreshCompare(uint32_t now) {
  const LoopView &q = loopView;
  bool fresh = !bridgeStale(now) && q.ms && now - q.ms <= 500;
  bool live = fresh && !strcmp(q.link, "LIVE");
  int32_t val[2] = {live ? q.req : NONE, live ? q.act : NONE};
  for (int i = 0; i < 2; ++i) {
    const char *why = nullptr;
    if (bridgeStale(now) || !fresh) why = "No data from the bench service.";
    else if (!strcmp(q.link, "NO_LOOP_FW")) why = "B1 is not running the steering loop firmware.";
    else if (!live) why = "No report from B1's loop.";
    else if (val[i] == NONE) why = "B1 holds no calibration of both sensors.";
    char b[16];
    fmtPos(b, sizeof b, val[i]);
    lv_label_set_text(cmpVal[i], why ? "--" : b);
    if (why) {
      lv_label_set_text(cmpNote[i], why);
      lv_obj_set_style_text_color(cmpNote[i], kAmber, 0);
    } else {
      bool beyond = labs((long)val[i]) > 1000;
      lv_label_set_text(cmpNote[i], beyond ? "BEYOND CALIBRATED RANGE" : "of full lock, as B1 reads it");
      lv_obj_set_style_text_color(cmpNote[i], beyond ? kRed : kDim, 0);
    }
    lv_label_set_text(cmpBarVal[i], why ? "--" : b);
    lv_bar_set_value(cmpBar[i], why ? 0 : val[i] > 1000 ? 1000 : val[i] < -1000 ? -1000 : val[i], LV_ANIM_OFF);
  }
  if (live && q.err != NONE) {
    lv_label_set_text_fmt(cmpVal[2], "%s%ld.%ld", q.err < 0 ? "-" : "+", labs((long)q.err) / 10, labs((long)q.err) % 10);
    lv_label_set_text(cmpNote[2], "percentage points");
    lv_obj_set_style_text_color(cmpNote[2], kDim, 0);
  } else {
    lv_label_set_text(cmpVal[2], "--");
    lv_label_set_text(cmpNote[2], "");
  }

  const char *st = "NO DATA";
  lv_color_t col = kRed;
  char detail[160] = "";
  if (live) {
    if (!strcmp(q.state, "OFF")) { st = "OFF - no pulses"; col = kDim; }
    else if (!strcmp(q.state, "ON_TARGET")) { st = "ON TARGET - holding"; col = kGreen; }
    else if (!strcmp(q.state, "TRACKING")) {
      st = !strcmp(q.reason, "STALL") ? "STALL - eased off" : q.limit ? "AT PULSE LIMIT"
           : q.moving > 0 ? "MOVING RIGHT >>" : q.moving < 0 ? "<< MOVING LEFT" : "TRACKING";
      col = q.limit ? kAmber : kBlue;
    } else if (!strcmp(q.state, "MANUAL")) {
      st = !strcmp(q.reason, "STALL") ? "JOG - STOP (5 us nudges)" : "JOG - manual";
      col = !strcmp(q.reason, "STALL") ? kAmber : kBlue;
    } else if (!strcmp(q.state, "HOLD")) { st = !strcmp(q.reason, "OPERATOR") ? "HOLD (by you)" : "HOLD - FAULT"; col = kAmber; }
    char pulse[16] = "--";
    if (q.pulse != NONE) snprintf(pulse, sizeof pulse, "%ld us", (long)q.pulse);
    snprintf(detail, sizeof detail, "reason %s   calibration in B1 %s (saved %s)", q.reason, q.b1Cal, q.savedCal);
    (void)pulse;
  } else if (fresh && !strcmp(q.link, "NO_LOOP_FW")) {
    st = "NO LOOP FIRMWARE";
    col = kDim;
    strlcpy(detail, "B1 runs the read-only bench firmware; flash steer-loop under TP-010.", sizeof detail);
  }
  lv_label_set_text(loopState, st);
  lv_obj_set_style_text_color(loopState, col, 0);
  lv_label_set_text(loopDetail, detail);
  servoBarRefresh(loopBar, q, live);

  bool running = live && (!strcmp(q.state, "TRACKING") || !strcmp(q.state, "ON_TARGET"));
  bool holding = live && !strcmp(q.state, "HOLD");
  bool manual = live && !strcmp(q.state, "MANUAL");
  if (!strcmp(q.source, "XBOX")) {
    const char *stick = q.map != NONE && (q.map / 100) % 10 == 1 ? "Xbox left stick" : "Xbox right stick";
    char cs[64];
    if (strcmp(q.ctrl, "OK")) snprintf(cs, sizeof cs, "%s - NOT CONNECTED", stick);
    else if (!strcmp(q.enable, "0"))
      snprintf(cs, sizeof cs, "%s - hold %s to steer", stick, q.map != NONE ? kEnableName[(q.map / 10) % 10 % 5] : "enable");
    else snprintf(cs, sizeof cs, "%s", stick);
    lv_label_set_text(cmpSrc, cs);
  } else if (live && (!strcmp(q.pickup, "R") || !strcmp(q.pickup, "L"))) {  // View handed back (Feature 009 D7)
    lv_label_set_text_fmt(cmpSrc, "Steering wheel: turn %s to pick up", !strcmp(q.pickup, "R") ? "RIGHT" : "LEFT");
  } else {
    lv_label_set_text(cmpSrc, "Upper pot - steering wheel");
  }
  if (live && q.speed != NONE) {
    if (q.speedSet != NONE && q.speedSet != q.speed) lv_label_set_text_fmt(speedValue, "%ld>%ld", (long)q.speed, (long)q.speedSet);
    else lv_label_set_text_fmt(speedValue, "%ld us/s", (long)q.speed);
  } else {
    lv_label_set_text(speedValue, "--");
  }
  setEnabled(btnSpeedDown, live && q.speedSet != NONE && q.speedSet > 100);
  setEnabled(btnSpeedUp, live && q.speedSet != NONE && q.speedSet < 2000);
  setEnabled(btnStart, live && (holding || manual || (!strcmp(q.state, "OFF") && q.startable)));
  setEnabled(btnHold, running);
  setEnabled(btnOff, running || holding || manual);

  char fb[260];
  if (pending.active || strncmp(feedback, "Touch a sensor", 14) != 0)
    snprintf(fb, sizeof fb, "%s\n%s", feedback, live && !q.startable && !strcmp(q.state, "OFF") ? q.note : "");
  else
    snprintf(fb, sizeof fb, "%s", live ? q.note : "Waiting for B1's steering loop.");
  lv_label_set_text(loopFeedback, fb);
  lv_obj_set_style_text_color(loopFeedback, pending.active || strncmp(feedback, "Touch a sensor", 14) != 0 ? feedbackColor : kDim, 0);
}

static const char *moduleName(const char *id) {
  if (!strcmp(id, "B1")) return "B1 vehicle controller (bench firmware)";
  if (!strcmp(id, "WSB")) return "Workstation bridge + calibration service (temp)";
  if (!strcmp(id, "B2")) return "B2 telemetry bridge";
  return id;
}

static void refreshModules(uint32_t now) {
  for (int i = 0; i < 3; ++i) {
    Module &m = modules[i];
    bool seen = m.receivedMs != 0 && now - m.receivedMs <= 3000;
    if (!strcmp(m.id, "B2")) {
      lv_label_set_text(modRows[i], "B2 telemetry bridge\nNOT INSTALLED\nnot part of this test");
      lv_obj_set_style_text_color(modRows[i], kDim, 0);
    } else if (!seen) {
      lv_label_set_text_fmt(modRows[i], "%s\nUNKNOWN\nno report from the bridge", moduleName(m.id));
      lv_obj_set_style_text_color(modRows[i], kAmber, 0);
    } else {
      lv_label_set_text_fmt(modRows[i], "%s\n%s\nfirmware %s\nuptime %s s   age %s ms   rate %s (x0.1 Hz)\nerrors %s   restarts %s   reset %s",
                            moduleName(m.id), m.state, m.fw, m.uptime, m.age, m.rate, m.errors, m.restarts, m.reset);
      lv_obj_set_style_text_color(modRows[i], !strcmp(m.state, "ONLINE") ? kText : kAmber, 0);
    }
  }
  lv_mem_monitor_t mon;
  lv_mem_monitor(&mon);
  lv_label_set_text_fmt(modRows[3],
                        "CrowPanel (this display)\nONLINE   firmware %s   boot %s\ntouch GT911 %s   uptime %lu s\n"
                        "lines good %lu  bad %lu   requests sent %lu\nheap %lu K  PSRAM %lu K  LVGL %d %%",
                        FW_REV, bootId, touchOk ? touchAddr : "NOT FOUND", (unsigned long)(now / 1000),
                        (unsigned long)linesOk, (unsigned long)linesBad, (unsigned long)(nextRequestId - 1),
                        (unsigned long)(ESP.getFreeHeap() / 1024), (unsigned long)(ESP.getFreePsram() / 1024),
                        (int)mon.used_pct);
}

static bool servoFresh(uint32_t now) { return servoView.ms && now - servoView.ms <= 500; }

static void fmtNum(char *out, size_t n, int32_t v, bool sign = false) {
  if (v == NONE) strlcpy(out, "--", n);
  else snprintf(out, n, sign ? "%+ld" : "%ld", (long)v);
}

static void refreshServo(uint32_t now) {
  const ServoView &v = servoView;
  bool fresh = servoFresh(now);
  bool live = fresh && !strcmp(v.link, "LIVE");
  for (int i = 0; i < 3; ++i) lv_obj_set_style_bg_color(viewBtn[i], i == shaftView ? kBlue : kPanel2, 0);
  lv_label_set_text(svTitle, kViewTitle[shaftView]);

  // The large reading: only the selected sensor; nothing here reaches B1.
  int32_t val = !live ? NONE : shaftView == 0 ? v.upper : shaftView == 1 ? v.lower : v.shaft;
  char buf[200];
  if (!fresh) {
    lv_label_set_text(svValue, "--");
    lv_label_set_text(svNote, "No data from the servo test bridge. Start it with: bash tools/bench/bench.sh servo");
  } else if (!strcmp(v.link, "NO_FW")) {
    lv_label_set_text(svValue, "--");
    lv_label_set_text(svNote, "B1 is not running the servo-center firmware.");
  } else if (!live) {
    lv_label_set_text(svValue, "--");
    lv_label_set_text(svNote, "No current report from B1.");
  } else if (shaftView == 2 && strcmp(v.shaftState, "OK") != 0) {
    lv_label_set_text(svValue, "Shaft reading unavailable");
    lv_label_set_text(svNote, "B1's firmware does not send the shaft field (seventh value).");
  } else {
    fmtNum(buf, sizeof buf, val);
    lv_label_set_text(svValue, buf);
    if (shaftView == 2) {
      char spread[16];
      fmtNum(spread, sizeof spread, v.spread);
      snprintf(buf, sizeof buf, "raw counts (0..4095)   %s, spread %s over 1 s\nstarting reading %s", v.steady ? "STEADY" : "MOVING",
               spread, v.baseline == NONE ? "not recorded" : "");
      if (v.baseline != NONE) {
        size_t l = strlen(buf);
        snprintf(buf + l, sizeof buf - l, "%ld at %ld us", (long)v.baseline, (long)v.baseUs);
      }
    } else {
      snprintf(buf, sizeof buf, "raw counts (0..4095), not calibrated. Display only: the steering loop's feedback is "
               "unchanged.");
    }
    lv_label_set_text(svNote, buf);
  }
  bool unavailable = live && shaftView == 2 && strcmp(v.shaftState, "OK") != 0;
  lv_obj_set_style_text_font(svValue, unavailable ? &lv_font_montserrat_28 : &lv_font_montserrat_48, 0);
  lv_obj_set_style_text_color(svValue, live && !unavailable && val != NONE ? kText : kAmber, 0);
  lv_label_set_text(svSummary, live ? v.summary : "");

  const char *st = "NO DATA";
  lv_color_t col = kRed;
  buf[0] = 0;
  if (live) {
    bool on = !strcmp(v.state, "ON");
    char last[16];
    fmtNum(last, sizeof last, v.last);
    if (on) {
      snprintf(buf, sizeof buf, "pulses ON  %ld us", (long)v.pulse);
      st = buf;
      col = kGreen;
    } else {
      st = "pulses OFF";
      col = kDim;
    }
    static char detail[160];
    char off[12];
    fmtNum(off, sizeof off, v.offIn);
    snprintf(detail, sizeof detail, "last commanded %s us%s%s%s%s", last, on ? "\nauto-off in " : "", on ? off : "",
             on ? " s" : "", v.measuring ? "\nmeasuring the test move..." : "");
    lv_label_set_text(svDetail, detail);
  } else {
    lv_label_set_text(svDetail, "");
  }
  lv_label_set_text(svState, st);
  lv_obj_set_style_text_color(svState, col, 0);

  // Move buttons only on a current report (V line within 0.5 s, B1 report within 0.6 s at the bridge), pulses ON,
  // a steady shaft reading and a starting reading the bridge still holds: OFF, a center, a B1 restart or report gap
  // and a CrowPanel restart or silence all clear it there, so the buttons go grey until a new tap.
  bool shaftOk = live && !strcmp(v.shaftState, "OK");
  bool pulsesOn = live && !strcmp(v.state, "ON");
  bool canMove = shaftOk && pulsesOn && v.steady && v.baseline != NONE && v.last != NONE && !v.measuring;
  setEnabled(btnCenter, live && !v.measuring);
  setEnabled(btnBase, shaftOk && pulsesOn && !v.measuring);
  setEnabled(btnMinus, canMove && v.last - 50 >= 1400);
  setEnabled(btnPlus, canMove && v.last + 50 <= 1600);
  setEnabled(btnSOff, fresh);  // OFF is offered whenever the bridge is there
  bool anyDone = moveRows[0].index != NONE && moveRows[0].after != NONE;
  for (int k = 0; k < 3; ++k) setEnabled(btnRot[k], fresh && anyDone);

  static const char *rotText[] = {"clockwise", "counterclockwise", "not seen"};
  for (int r = 0; r < 4; ++r) {
    const MoveRow &m = moveRows[r];
    if (m.index == NONE) {
      for (int c = 0; c < 5; ++c) lv_label_set_text(mvCell[r][c], "");
      continue;
    }
    char a[24], b[24];
    lv_label_set_text_fmt(mvCell[r][0], "%ld", (long)m.index);
    lv_label_set_text_fmt(mvCell[r][1], "%ld -> %ld", (long)m.prev, (long)m.next);
    fmtNum(a, sizeof a, m.after);
    lv_label_set_text_fmt(mvCell[r][2], "%ld -> %s", (long)m.before, m.after == NONE ? "measuring" : a);
    fmtNum(b, sizeof b, m.delta, true);
    lv_label_set_text_fmt(mvCell[r][3], "%s%s", b, m.settled == 0 ? " NOT SETTLED" : "");
    lv_obj_set_style_text_color(mvCell[r][3], m.settled == 0 ? kAmber : kText, 0);
    const char *rt = !strcmp(m.rot, "CW") ? rotText[0] : !strcmp(m.rot, "CCW") ? rotText[1] : !strcmp(m.rot, "NONE") ? rotText[2]
                     : m.after == NONE ? "" : "tap below";
    lv_label_set_text(mvCell[r][4], rt);
    lv_obj_set_style_text_color(mvCell[r][4], !strcmp(m.rot, "-") ? kAmber : kText, 0);
  }

  lv_label_set_text(svFeedback, pending.active || strncmp(feedback, "Touch a sensor", 14) != 0 ? feedback
                                : "Center with the shaft pot detached, couple it, CENTER again, wait 1 s, then tap POT CONNECTED.");
  lv_obj_set_style_text_color(svFeedback, pending.active || strncmp(feedback, "Touch a sensor", 14) != 0 ? feedbackColor : kDim, 0);
}

// SERVO CENTER pane: B1's steering firmware as the bench service reports it (Q line), and the front-wheel reading.
static void refreshServoCenter(uint32_t now) {
  const LoopView &q = loopView;
  bool live = !bridgeStale(now) && q.ms && now - q.ms <= 500 && !strcmp(q.link, "LIVE");
  bool running = live && (!strcmp(q.state, "TRACKING") || !strcmp(q.state, "ON_TARGET"));
  char buf[96];
  const char *st = "NO DATA";
  lv_color_t col = kRed;
  if (live) {
    if (!strcmp(q.state, "OFF")) { st = "OFF - no pulses"; col = kDim; }
    else if (!strcmp(q.state, "MANUAL")) { snprintf(buf, sizeof buf, "HELD %ld us", (long)q.pulse); st = buf; col = kGreen; }
    else if (!strcmp(q.state, "HOLD")) { st = "HOLD"; col = kAmber; }
    else { st = "LOOP RUNNING"; col = kAmber; }
  }
  lv_label_set_text(scState, st);
  lv_obj_set_style_text_color(scState, col, 0);
  lv_label_set_text(scDetail, !live ? "No report from B1's steering firmware (bench service: bench.sh start)."
                              : running ? "The steering loop is running: HOLD or SERVO OFF on the STEERING LOOP tab first."
                              : !strcmp(q.state, "OFF") ? "No pulses, but a powered servo still holds where it is."
                              : "Pulses on: the servo holds this position.");
  const SensorView &lo = sensors[1];
  if (lo.raw != NONE && sensorLive(lo, now)) lv_label_set_text_fmt(scWheels, "front wheels %ld", (long)lo.raw);
  else lv_label_set_text(scWheels, "front wheels --");
  servoBarRefresh(maintBar, q, live);
  setEnabled(btnScCenter, live && !running);
  setEnabled(btnScOff, live && strcmp(q.state, "OFF") != 0);
  lv_label_set_text(scFeedback, feedback);
  lv_obj_set_style_text_color(scFeedback, feedbackColor, 0);
}

static void refreshPedal(uint32_t now) {
  const PedalView &v = pedalView;
  {
    const MotorsView &m = motorsView;
    bool mLive = !bridgeStale(now) && m.ms && now - m.ms <= 500 && !strcmp(m.link, "LIVE");
    bool kidArmed = mLive && m.armed == 1 && !strcmp(m.source, "KID");
    setEnabled(pedSetLo, mLive && !kidArmed);
    setEnabled(pedSetHi, mLive && !kidArmed);
    setEnabled(pedClear, mLive && !kidArmed);
    char c[160];
    if (!mLive) snprintf(c, sizeof c, "PEDAL CALIBRATION: no report from B1");
    else if (m.pedLo > 0 && m.pedHi > m.pedLo + 300 && m.pedRaw != NONE)
      snprintf(c, sizeof c, "PEDAL CALIBRATION: released %ld, full %ld; now %ld %%", (long)m.pedLo, (long)m.pedHi,
               (long)((m.pedRaw - m.pedLo) * 100 / (m.pedHi - m.pedLo)));
    else
      snprintf(c, sizeof c, "PEDAL CALIBRATION: released %ld, full %ld - not calibrated: foot off, SET RELEASED; floor "
               "it, SET FULL PRESS", (long)m.pedLo, (long)m.pedHi);
    lv_label_set_text(pedCal, c);
    // The stock shifter (D17): live, so its wiring can be checked before arming.
    const char *gn = !mLive ? "--" : !strcmp(m.gear, "F") ? "FORWARD" : !strcmp(m.gear, "R") ? "REVERSE"
                     : !strcmp(m.gear, "N") ? "NEUTRAL" : !strcmp(m.gear, "X") ? "FAULT: BOTH" : "--";
    if (mLive && m.shifterB1 == 0) lv_label_set_text(gearLabel, "SHIFTER NOT USED\n(pedal forward only)");
    else lv_label_set_text_fmt(gearLabel, "SHIFTER\n%s", gn);
    lv_obj_set_style_text_color(gearLabel, !mLive ? kDim : !strcmp(m.gear, "X") ? kRed : !strcmp(m.gear, "N") ? kAmber
                                           : kGreen, 0);
    lv_obj_t *gl = lv_obj_get_child(gearBtn, 0);
    if (gl) lv_label_set_text(gl, m.shifterSet == 1 ? "SHIFTER USED\n(tap: not used)" : "SHIFTER NOT USED\n(tap: used)");
    setEnabled(gearBtn, mLive && !kidArmed);
  }
  bool live = !bridgeStale(now) && v.ms && now - v.ms <= 500 && v.mv != NONE;
  if (!live) {
    lv_label_set_text(pedMv, "--");
    lv_label_set_text(pedRaw, "no pedal reading");
    lv_label_set_text(pedNote, "Waiting for B1's F lines through the bench service.");
    lv_obj_set_style_text_color(pedNote, kDim, 0);
    lv_bar_set_value(pedBar, 0, LV_ANIM_OFF);
  } else {
    lv_label_set_text_fmt(pedMv, "%ld mV", (long)v.mv);
    lv_label_set_text_fmt(pedRaw, "raw %ld  (50 ms window %ld..%ld)", (long)v.raw, (long)v.rmin, (long)v.rmax);
    lv_bar_set_value(pedBar, v.mv > 3300 ? 3300 : v.mv, LV_ANIM_OFF);
    if (v.mv >= 3100) {
      lv_label_set_text(pedNote, "AT THE ADC LIMIT: unplug the signal and check the divider.");
      lv_obj_set_style_text_color(pedNote, kRed, 0);
    } else if (v.rmax - v.rmin > 200) {
      lv_label_set_text(pedNote, "Jumping within 50 ms: the input looks unconnected (floating), or a loose wire.");
      lv_obj_set_style_text_color(pedNote, kAmber, 0);
    } else {
      lv_label_set_text(pedNote, "Steady reading.");
      lv_obj_set_style_text_color(pedNote, kGreen, 0);
    }
  }
  if (pedalSeenMin == NONE) {
    lv_label_set_text(pedSeen, "lowest --  highest --");
    lv_label_set_text(pedPos, "");
  } else {
    lv_label_set_text_fmt(pedSeen, "lowest %ld mV   highest %ld mV", (long)pedalSeenMin, (long)pedalSeenMax);
    int32_t span = pedalSeenMax - pedalSeenMin;
    if (live && span >= 100)
      lv_label_set_text_fmt(pedPos, "position %ld %% of that span", (long)((v.mv - pedalSeenMin) * 100 / span));
    else lv_label_set_text(pedPos, "position -- (press the pedal through its travel)");
  }
}

static const char *driveReasonText(const char *r) {
  if (!strcmp(r, "NOT_ARMED")) return "Not armed. Press ARM when the Jeep is ready.";
  if (!strcmp(r, "OPERATOR")) return "Disarmed from the screen.";
  if (!strcmp(r, "STOP_BUTTON")) return "Stopped: B pressed on the controller.";
  if (!strcmp(r, "CONTROLLER_LOST")) return "Stopped: the Xbox controller link was lost.";
  if (!strcmp(r, "NO_ENABLE_BUTTON")) return "Stopped: no enable button is mapped (SETTINGS > CONTROLLER).";
  if (!strcmp(r, "STEERING_NOT_RUNNING")) return "Stopped: the steering loop is not running. START it, then ARM.";
  if (!strcmp(r, "ROBOCLAW_NOT_READY")) return "Stopped: the RoboClaw is not answering or its settings are not checked.";
  if (!strcmp(r, "ROBOCLAW_ERROR")) return "Stopped: the RoboClaw reports an error (see its status below).";
  if (!strcmp(r, "BATTERY_LOW")) return "Stopped: the battery was below 10.5 V for over a second.";
  if (!strcmp(r, "BATTERY_HIGH")) return "Stopped: the battery is above 15.0 V.";
  if (!strcmp(r, "PEDAL_SIGNAL")) return "Stopped: the pedal's signal is out of range (a loose wire?).";
  if (!strcmp(r, "PEDAL_NOT_CALIBRATED")) return "Stopped: the pedal is not calibrated (PEDAL tab).";
  if (!strcmp(r, "SHIFTER_FAULT")) return "Stopped: the shifter read forward and reverse at once (wiring?).";
  return r;
}

static void rcStatusText(const char *hex, char *out, size_t n) {
  if (!strcmp(hex, "-")) { strlcpy(out, "RoboClaw status: not read yet.", n); return; }
  uint32_t s = strtoul(hex, nullptr, 16);
  static const struct { uint32_t bit; const char *name; } bits[] = {
    {0x1, "E-STOP"}, {0x2, "TEMPERATURE ERROR"}, {0x4, "TEMPERATURE 2 ERROR"}, {0x10, "LOGIC BATTERY HIGH"},
    {0x20, "LOGIC BATTERY LOW"}, {0x40, "M1 DRIVER FAULT"}, {0x80, "M2 DRIVER FAULT"}, {0x1000, "M1 CURRENT ERROR"},
    {0x2000, "M2 CURRENT ERROR"}, {0x10000, "M1 over current"}, {0x20000, "M2 over current"},
    {0x40000, "battery high"}, {0x80000, "battery low"}, {0x100000, "temperature"}, {0x20000000, "restarted"},
    {0x40000000, "M1 regen limited"}, {0x80000000, "M2 regen limited"}};
  size_t len = (size_t)snprintf(out, n, "RoboClaw status %08lx:", (unsigned long)s);
  bool any = false;
  for (auto &b : bits)
    if ((s & b.bit) && len < n) {
      len += (size_t)snprintf(out + len, n - len, " %s,", b.name);
      any = true;
    }
  if (any && len < n) out[len - 1] = '.';
  else if (len < n) snprintf(out + len, n - len, " normal (idle).");
}

static void refreshMotors(uint32_t now) {
  const MotorsView &m = motorsView;
  bool live = !bridgeStale(now) && m.ms && now - m.ms <= 500 && !strcmp(m.link, "LIVE");
  bool armed = live && m.armed == 1;
  bool ready = live && m.online == 1 && m.settingsOk == 1;
  if (!live) {
    lv_label_set_text(moState, "NO DATA");
    lv_obj_set_style_text_color(moState, kRed, 0);
    lv_label_set_text(moReason, "No propulsion report from B1 through the bench service. If the wheels were turning, "
                                "use the cut-off switch.");
  } else if (armed) {
    lv_label_set_text(moState, "ARMED");
    lv_obj_set_style_text_color(moState, kGreen, 0);
    lv_label_set_text(moReason, !strcmp(m.source, "XBOX") ? "XBOX drives: hold the enable button and use the throttle; RB boosts. "
                                                             "B or DISARM stops."
                                                           : "KID drives: the pedal, in the shifter's direction (neutral: "
                                                             "none). B on the controller or DISARM stops.");
  } else {
    lv_label_set_text(moState, "DISARMED");
    bool fault = strcmp(m.reason, "NOT_ARMED") && strcmp(m.reason, "OPERATOR");
    lv_obj_set_style_text_color(moState, fault ? kAmber : kDim, 0);
    lv_label_set_text(moReason, driveReasonText(m.reason));
  }
  setEnabled(moArm, live && !armed && ready);
  setEnabled(moDisarm, true);  // always: a stop is never refused here
  lv_obj_set_style_bg_color(moArm, live && !armed && ready ? kGreen : kDarkGreen, 0);
  if (live && m.out != NONE) {
    lv_label_set_text_fmt(moOut, "%+.1f %%", m.out / 10.0);
    lv_bar_set_value(moBar, (int32_t)(m.out / 10), LV_ANIM_OFF);
    lv_obj_set_style_bg_color(moBar, m.boost == 1 ? kAmber : kGreen, LV_PART_INDICATOR);
  } else {
    lv_label_set_text(moOut, "--");
    lv_bar_set_value(moBar, 0, LV_ANIM_OFF);
  }
  if (live && m.cap != NONE)
    lv_label_set_text_fmt(moCap, m.boost == 1 ? "BOOST: cap %ld %%"
                                 : !strcmp(m.source, "KID") ? "cap %ld %% (KID MAX POWER)" : "cap %ld %% (PARENT MAX POWER)",
                          (long)m.cap);
  else lv_label_set_text(moCap, "");
  lv_obj_set_style_text_color(moCap, m.boost == 1 ? kAmber : kText, 0);
  char in[160] = "";
  if (live && !strcmp(m.source, "XBOX"))
    snprintf(in, sizeof in, "Source XBOX: throttle input %+.0f %%, asks %+.0f %% (enable held; 10 %% deadband).",
             m.stick == NONE ? 0.0 : m.stick / 10.0, m.req == NONE ? 0.0 : m.req / 10.0);
  else if (live)
    snprintf(in, sizeof in, "Source KID: shifter %s, pedal raw %ld, asks %+.0f %% (calibration %ld..%ld).",
             m.shifterB1 == 0 ? "not used" : !strcmp(m.gear, "F") ? "FORWARD" : !strcmp(m.gear, "R") ? "REVERSE"
             : !strcmp(m.gear, "N") ? "NEUTRAL" : "FAULT", (long)m.pedRaw, m.req == NONE ? 0.0 : m.req / 10.0,
             (long)m.pedLo, (long)m.pedHi);
  lv_label_set_text(moInput, in);
  char v[24];
  if (live && m.batt != NONE) snprintf(v, sizeof v, "%.1f V", m.batt / 10.0); else strlcpy(v, "--", sizeof v);
  lv_label_set_text(moCell[0], v);
  lv_obj_set_style_text_color(moCell[0], live && m.batt != NONE && m.batt < 115 ? kAmber : kText, 0);
  if (live && m.m1 != NONE) snprintf(v, sizeof v, "%.1f A", m.m1 / 100.0); else strlcpy(v, "--", sizeof v);
  lv_label_set_text(moCell[1], v);
  if (live && m.m2 != NONE) snprintf(v, sizeof v, "%.1f A", m.m2 / 100.0); else strlcpy(v, "--", sizeof v);
  lv_label_set_text(moCell[2], v);
  if (live && m.temp != NONE) snprintf(v, sizeof v, "%.1f C", m.temp / 10.0); else strlcpy(v, "--", sizeof v);
  lv_label_set_text(moCell[3], v);
  lv_label_set_text(moCell[4], !live ? "--" : m.online == 1 ? "ONLINE" : "NOT ANSWERING");
  lv_obj_set_style_text_color(moCell[4], live && m.online == 1 ? kGreen : kAmber, 0);
  lv_label_set_text(moCell[5], !live ? "--" : m.settingsOk == 1 ? "CHECKED" : "NOT CHECKED");
  lv_obj_set_style_text_color(moCell[5], live && m.settingsOk == 1 ? kGreen : kAmber, 0);
  char st[220];
  rcStatusText(live ? m.status : "-", st, sizeof st);
  {  // D26: B1's own supplies, when the dividers are fitted
    char sup[80];
    if (live && m.railMv != NONE && m.railMv > 0)
      snprintf(sup, sizeof sup, "  B1 supply %.2f V%s / 5 V %.2f V.", m.railMv / 1000.0, m.railMv < 3150 ? " LOW" : "",
               m.fiveMv != NONE && m.fiveMv > 0 ? m.fiveMv / 1000.0 : 0.0);
    else
      snprintf(sup, sizeof sup, "  B1 supply not measured (no divider on GPIO7).");
    strlcat(st, sup, sizeof st);
  }
  lv_label_set_text(moStatus, st);
  lv_label_set_text(moFb, feedback);
  lv_obj_set_style_text_color(moFb, feedbackColor, 0);
}

static void refreshSettings(uint32_t now) {
  const LoopView &q = loopView;
  bool live = !bridgeStale(now) && q.ms && now - q.ms <= 500 && !strcmp(q.link, "LIVE");
  const MotorsView &mv = motorsView;
  bool mLive = !bridgeStale(now) && mv.ms && now - mv.ms <= 500 && !strcmp(mv.link, "LIVE");
  // The fuse row shows the fuse as set (B1 holds the budget, the lower of fuse and wire); the wire is kept by the bench
  // service only.
  int32_t used[kSettingRows] = {q.speed, q.travel, q.rightEnd, q.leftEnd, mv.maxB1, mv.boostB1, mv.fuseSet, mv.kidB1,
                                mv.wireSet};
  int32_t set[kSettingRows] = {q.speedSet, q.travelSet, q.rightEndSet, q.leftEndSet, mv.maxSet, mv.boostSet, mv.fuseSet,
                               mv.kidSet, mv.wireSet};
  const int32_t lo[kSettingRows] = {100, 20, 100, 100, 5, 20, 10, 5, 8};
  const int32_t hi[kSettingRows] = {2000, 100, 500, 500, 50, 100, 60, 50, 18};
  const char *unit[kSettingRows] = {"us/s", "%", "us", "us", "%", "%", "A", "%", "AWG"};
  for (int k = 0; k < kSettingRows; ++k) {
    bool live = k >= 4 ? mLive : !bridgeStale(now) && q.ms && now - q.ms <= 500 && !strcmp(q.link, "LIVE");
    if (live && used[k] != NONE) {
      if (set[k] != NONE && set[k] != used[k]) lv_label_set_text_fmt(setVal[k], "%ld>%ld", (long)used[k], (long)set[k]);
      else lv_label_set_text_fmt(setVal[k], "%ld", (long)used[k]);
    } else {
      lv_label_set_text(setVal[k], "--");
    }
    setEnabled(setDown[k], live && set[k] != NONE && set[k] > lo[k]);
    setEnabled(setUp[k], live && set[k] != NONE && set[k] < hi[k]);
    (void)unit;
  }
  lv_label_set_text(setNote[7], "The most the PEDAL can ask for, % of full: the kid's limit. 5 to 50 in steps of 5; 20 "
                                "by default. Set it low for a toddler. Applies at once, also while armed.");
  lv_label_set_text(setNote[4], "The most the XBOX STICK can ask for (the parent driving), % of full. 5 to 50 in steps "
                                "of 5; 20 by default. Applies at once, also while armed.");
  lv_label_set_text(setNote[8], "The wire from the battery through the fuse to the RoboClaw. A bigger number is a "
                                "thinner wire: 18 carries 10 A, 16 15 A, 14 20 A, 12 30 A, 10 40 A, 8 55 A (short runs).");
  {
    char ws[200];
    if (mLive && mv.budgetSet != NONE && mv.limitA != NONE)
      snprintf(ws, sizeof ws, "%ld A: the lower of the %ld A fuse and what %ld AWG carries. Each motor is limited to %ld A "
               "(both %ld A)%s.", (long)mv.budgetSet, (long)mv.fuseSet, (long)mv.wireSet, (long)mv.limitA,
               (long)(2 * mv.limitA), mv.fuseB1 != mv.budgetSet ? "; sending to B1" : "");
    else
      snprintf(ws, sizeof ws, "No report from B1 yet.");
    lv_label_set_text(wiringSummary, ws);
  }
  lv_label_set_text(setNote[5], "XBOX only: holding RB with LB raises the cap to this, ramping up about 40 % a second; "
                                "letting go of RB drops back to MAX POWER at once. 20 to 100 in steps of 10. The fuse "
                                "rating below limits each motor's current.");
  {
    char fn[200];
    snprintf(fn, sizeof fn, "The fuse in the RoboClaw's battery feed, 10 to 60 A in steps of 5. With the wire gauge it "
             "sets the current budget below; change it when the fuse is changed. DISARM first.");
    lv_label_set_text(setNote[6], fn);
  }
  lv_label_set_text(setNote[0], "us of servo pulse per second: how quickly the wheels follow the steering wheel. 100 to "
                                "2000 in steps of 100. Simulation (gain 16): a full swing takes about 2.2 s at 300, 0.9 s at "
                                "1200, 0.8 s at 2000 (it peaks near 1700 on a full swing). Applies at once.");
  char note[220];
  if (q.winMin != NONE)
    snprintf(note, sizeof note, "%% of the calibrated range each way that the steering wheel may ask for. 20 to 100 in "
             "steps of 5. Above about 60 %% the servo's pulse limits (%ld..%ld us) may stop the wheels first: AT PULSE "
             "LIMIT / STALL, and the servo eases off.", (long)q.winMin, (long)q.winMax);
  else
    snprintf(note, sizeof note, "%% of the calibrated range each way that the steering wheel may ask for. 20 to 100 in "
             "steps of 5. Above about 60 %% the servo's pulse limits may stop the wheels first.");
  lv_label_set_text(setNote[1], note);
  // The window's ends (D33): us of pulse from the servo's center toward each side; + is more travel that way.
  const SweepView &g = sweepView;
  bool sweepFresh = live && g.ms && now - g.ms <= 1500;
  bool sweeping = sweepFresh && (!strcmp(g.state, "RIGHT") || !strcmp(g.state, "LEFT"));
  int32_t servoAt = q.pulse != NONE ? q.pulse : q.held;
  bool canMove = live && (!strcmp(q.state, "OFF") || !strcmp(q.state, "MANUAL") || !strcmp(q.state, "HOLD"));
  for (int k = 2; k < 4; ++k) {
    int side = k == 2 ? +1 : -1, i = k - 2;
    int32_t reach = used[k] != NONE ? used[k] : set[k];
    bool waiting = live && used[k] != NONE && set[k] != NONE && used[k] != set[k];
    char en[200];
    if (reach != NONE && q.center != NONE && q.dir != NONE)
      snprintf(en, sizeof en, "Limit now %ld us of pulse (%ld us past center %ld). + is more travel.%s",
               (long)(q.center + side * q.dir * reach), (long)reach, (long)q.center,
               waiting ? " Not taken yet: the servo is beyond it; steer inward." : "");
    else
      snprintf(en, sizeof en, "us past the servo's center toward the %s; + is more travel. 100 to 500.",
               side > 0 ? "right" : "left");
    lv_label_set_text(setNote[k], en);
    lv_obj_set_style_text_color(setNote[k], waiting ? kAmber : kDim, 0);
    bool found = sweepFresh && !strcmp(g.state, "FOUND") && g.side == side;
    setEnabled(sweepBtn[i], canMove && !sweeping);
    setEnabled(setHereBtn[i], live && !sweeping && servoAt != NONE);
    lv_obj_set_style_bg_color(setHereBtn[i], found ? kGreen : kPanel2, 0);
  }
  {
    char ln[160];
    const char *st = !live ? "B1 not live" : !strcmp(q.state, "MANUAL") ? (!strcmp(q.reason, "STALL") ? "JOG - STOP" : "JOG")
                     : q.state;
    char wheels[16] = "--";
    if (q.act != NONE) snprintf(wheels, sizeof wheels, "%+.0f %%", q.act / 10.0);
    if (servoAt != NONE)
      snprintf(ln, sizeof ln, "Servo %ld us%s   Wheels %s   %s", (long)servoAt, q.pulse == NONE ? " (held)" : "",
               wheels, st);
    else
      snprintf(ln, sizeof ln, "Servo position not known yet: jog or sweep   Wheels %s   %s", wheels, st);
    lv_label_set_text(endsLive, ln);
    lv_label_set_text(endsSweep, sweepFresh ? g.text : "Sweep status not received from the bench service.");
    lv_obj_set_style_text_color(endsSweep, sweeping ? kBlue : !strcmp(g.state, "FOUND") ? kGreen
                                           : !strcmp(g.state, "STOPPED") ? kAmber : kDim, 0);
    setEnabled(sweepStopBtn, sweeping);
    setEnabled(endsOffBtn, live && strcmp(q.state, "OFF") != 0);
  }
  bool xboxSrc = !strcmp(q.source, "XBOX");
  bool off = live && !strcmp(q.state, "OFF");
  for (int k = 0; k < 2; ++k) {
    lv_obj_set_style_bg_color(srcBtn[k], (k == 1) == xboxSrc && live ? kBlue : kPanel2, 0);
    setEnabled(srcBtn[k], live && strcmp(q.state, "MANUAL") != 0);  // on the fly, not while jogging (009 D8)
  }
  const char *c = !strcmp(q.ctrl, "OK") ? "Xbox controller: CONNECTED."
                  : !strcmp(q.ctrl, "STALE") ? "Xbox controller: NOT CONNECTED (out of range, off, or asleep)."
                  : "Xbox controller: not connected. Hold its pair button until the Xbox logo flashes fast.";
  char sn[220];
  snprintf(sn, sizeof sn, "%s Change any time (not while jogging), here or with View on the controller. Link lost 0.5 s: HOLD.", c);
  lv_label_set_text(srcNote, sn);
  lv_obj_set_style_text_color(srcNote, !strcmp(q.ctrl, "OK") ? kGreen : kDim, 0);
  // Pairing: B1 accepts only the paired controller; PAIR NEW makes it forget that one (Feature 008 D19).
  char pn[160];
  lv_color_t pc = kDim;
  const char *ps = live ? q.pairing : "-";
  if (!strncmp(ps, "PAIRING", 7)) {
    snprintf(pn, sizeof pn, "PAIRING: hold the controller's pair button until the Xbox logo flashes fast.");
    pc = kAmber;
  } else if (!strncmp(ps, "CONNECTED ", 10)) {
    snprintf(pn, sizeof pn, "Paired and connected: %s. PAIR NEW to use another controller.", ps + 10);
    pc = kGreen;
  } else if (!strncmp(ps, "NOT_CONNECTED ", 14)) {
    snprintf(pn, sizeof pn, "Paired to %s, not connected: press its Xbox button to wake it.", ps + 14);
  } else {
    snprintf(pn, sizeof pn, "No pairing status from B1.");
  }
  lv_label_set_text(pairNote, pn);
  lv_obj_set_style_text_color(pairNote, pc, 0);
  bool pulsingXbox = xboxSrc && live && strcmp(q.state, "OFF") && strcmp(q.state, "-");
  setEnabled(pairBtn, live && !pulsingXbox && strncmp(ps, "PAIRING", 7));
  for (int k = 0; k < kSubPages; ++k) {
    lv_obj_set_style_bg_color(subBtn[k], k == settingsSub ? kBlue : kPanel2, 0);
    if (k == settingsSub) lv_obj_clear_flag(subPane[k], LV_OBJ_FLAG_HIDDEN);
    else lv_obj_add_flag(subPane[k], LV_OBJ_FLAG_HIDDEN);
  }
  // The button mapping (Feature 008 D20): blue is the one set; changed with the loop OFF.
  int32_t ms = q.mapSet;
  int digit[5] = {ms == NONE ? -1 : (int)((ms / 100) % 10), ms == NONE ? -1 : (int)((ms / 10) % 10),
                  ms == NONE ? -1 : (int)(ms % 10), ms == NONE ? -1 : (int)((ms / 1000) % 10),
                  ms == NONE ? -1 : (int)(ms / 10000)};
  for (int g = 0; g < 5; ++g)
    for (int k = 0; k < kMapCount[g]; ++k) {
      lv_obj_set_style_bg_color(mapBtn[g][k], k == digit[g] ? kBlue : kPanel2, 0);
      setEnabled(mapBtn[g][k], off && ms != NONE);
    }
  char mn[160];
  if (!live || q.map == NONE) snprintf(mn, sizeof mn, "Change with the loop OFF.");
  else if (q.mapSet != NONE && q.mapSet != q.map) snprintf(mn, sizeof mn, "Sending to B1...");
  else if (!strcmp(q.enable, "-")) snprintf(mn, sizeof mn, "No enable button: the stick always steers. Change with the loop OFF.");
  else snprintf(mn, sizeof mn, "%s: %s. Released: the wheels stay where they are. Change with the loop OFF.",
                kEnableName[digit[1] >= 0 && digit[1] < 5 ? digit[1] : 0], !strcmp(q.enable, "1") ? "HELD" : "released");
  lv_label_set_text(mapNote, mn);
  lv_obj_set_style_text_color(mapNote, !strcmp(q.enable, "1") ? kGreen : kDim, 0);
  lv_label_set_text(setFb, feedback);
  lv_obj_set_style_text_color(setFb, feedbackColor, 0);
}

// The jog buttons on both tabs: B1 live and the loop not steering. No calibration is needed: jogging is how the
// locks are found when calibrating.
static void refreshJog(uint32_t now) {
  const LoopView &q = loopView;
  bool live = !bridgeStale(now) && q.ms && now - q.ms <= 500 && !strcmp(q.link, "LIVE");
  bool canJog = live && (!strcmp(q.state, "OFF") || !strcmp(q.state, "MANUAL") || !strcmp(q.state, "HOLD"));
  bool stop = live && !strcmp(q.state, "MANUAL") && !strcmp(q.reason, "STALL");
  for (int k = 0; k < 4; ++k) {
    setEnabled(jogLoop[k], canJog);
    setEnabled(jogCal[k], canJog);
    setEnabled(jogEnds[k], canJog);
  }
  setEnabled(btnCalOff, live && strcmp(q.state, "OFF") != 0);
  lv_obj_set_style_bg_color(btnCalOff, stop ? lv_color_hex(0x8A5A00) : lv_color_hex(0x5A1E22), 0);
}

static void refresh() {
  uint32_t now = millis();
  if (dvShown) {  // the drive screen covers everything: refresh only it
    refreshDrive(now);
    if (dvShown) return;
  }
  if (!pinPad && lastTouchMs && now - lastTouchMs > 300000) {  // 5 minutes without a touch: lock (D19)
    showDrive(true);
    return;
  }
  refreshJog(now);
  if (pending.active && now - pending.sentMs > 2000) {  // on every screen
    snprintf(feedback, sizeof feedback, "NO ANSWER within 2 s to \"%s\". Check the values shown before continuing.", pending.what);
    feedbackColor = kRed;
    pending.active = false;
  }
  bool stale = bridgeStale(now);
  bool b1Live = sensorLive(sensors[0], now);
  lv_obj_set_style_text_color(linkLabel, lv_color_hex(0x000000), 0);
  bool servoTest = servoFresh(now);  // the servo test bridge is talking (else: SERVO CENTER with the bench service)
  if (screen == 3 && servoTest) {  // the servo test bridge sends no S lines; its own V line tells whether it is there
    bool fresh = servoFresh(now), live = fresh && !strcmp(servoView.link, "LIVE");
    lv_obj_set_style_bg_color(linkChip, live ? kGreen : fresh ? kAmber : kRed, 0);
    lv_label_set_text(linkLabel, live ? "SERVO TEST LIVE" : fresh ? "NO DATA - B1" : "NO SERVO BRIDGE");
  } else if (lastUpperS == 0) {
    lv_obj_set_style_bg_color(linkChip, kDim, 0);
    lv_label_set_text(linkLabel, "WAITING FOR SERVICE");
  } else if (stale) {
    lv_obj_set_style_bg_color(linkChip, kRed, 0);
    lv_label_set_text(linkLabel, "NO DATA - SERVICE");
  } else if (!b1Live) {
    lv_obj_set_style_bg_color(linkChip, kAmber, 0);
    lv_label_set_text(linkLabel, "NO DATA - B1");
  } else {
    lv_obj_set_style_bg_color(linkChip, kGreen, 0);
    lv_label_set_text(linkLabel, "LIVE");
  }
  if (screen == 3 && servoTest) {
    lv_obj_set_style_bg_color(strip, kBg, 0);
    lv_obj_set_style_text_color(stripLabel, kAmber, 0);
    lv_label_set_text(stripLabel, "BENCH ONLY - horn off the spline - shaft pot detached for the first center - hands clear");
  } else if (screen == 3) {
    lv_obj_set_style_bg_color(strip, kBg, 0);
    lv_obj_set_style_text_color(stripLabel, kAmber, 0);
    lv_label_set_text(stripLabel, "SERVO CENTER - horn off before CENTER - the servo holds while powered: pull the fuse to release it");
  } else if (screen == 6 && !stale) {
    lv_obj_set_style_bg_color(strip, kBg, 0);
    lv_obj_set_style_text_color(stripLabel, kAmber, 0);
    lv_label_set_text(stripLabel, "DRIVE MOTORS - wheels up on the stand, nobody in or near the Jeep, hand on the cut-off switch");
  } else if (stale) {
    lv_obj_set_style_bg_color(strip, kRed, 0);
    lv_obj_set_style_text_color(stripLabel, lv_color_hex(0x000000), 0);
    lv_label_set_text(stripLabel, "NO DATA FROM THE BENCH SERVICE - values cleared, nothing can be captured");
  } else {
    lv_obj_set_style_bg_color(strip, kBg, 0);
    lv_obj_set_style_text_color(stripLabel, kDim, 0);
    lv_label_set_text(stripLabel, "BENCH ONLY - wheels lifted, hands clear of wheels, tie rod and horn - no drive "
                                  "motors - angles in % of full lock");
  }
  if (screen == 0) refreshCalibrate(now);
  else if (screen == 1) refreshCompare(now);
  else if (screen == 2) refreshModules(now);
  else if (screen == 4) refreshSettings(now);
  else if (screen == 5) refreshPedal(now);
  else if (screen == 6) refreshMotors(now);
  else {
    if (servoTest) {
      lv_obj_clear_flag(svTestPane, LV_OBJ_FLAG_HIDDEN);
      lv_obj_add_flag(svCenterPane, LV_OBJ_FLAG_HIDDEN);
      refreshServo(now);
    } else {
      lv_obj_add_flag(svTestPane, LV_OBJ_FLAG_HIDDEN);
      lv_obj_clear_flag(svCenterPane, LV_OBJ_FLAG_HIDDEN);
      refreshServoCenter(now);
    }
  }
}

// ---------------------------------------------------------------- main
static char lineBuf[256];
static size_t lineLen = 0;
static uint32_t lastRefresh = 0, lastHeartbeat = 0;

void setup() {
  Serial.setRxBufferSize(4096);  // must precede begin()
  Serial.begin(115200);
  delay(100);
  snprintf(bootId, sizeof bootId, "%04lx", (unsigned long)(esp_random() & 0xFFFF));
  Serial.printf("bench-display %s starting; boot %s; PSRAM %u bytes\n", FW_REV, bootId, ESP.getPsramSize());
  feedbackColor = kDim;

  strcpy(modules[0].id, "B1");
  strcpy(modules[1].id, "WSB");
  strcpy(modules[2].id, "B2");
  strcpy(sensors[0].id, "upper");
  strcpy(sensors[1].id, "lower");

  releasePanelReset();
  touchInit();
  if (!lcd.begin()) Serial.println("lcd.begin() failed");
  pinMode(kBacklight, OUTPUT);
  digitalWrite(kBacklight, HIGH);

  lv_init();
  lv_tick_set_cb(tick);
  lv_display_t *disp = lv_display_create(800, 480);
  // One draw buffer in internal RAM, so a redraw does not compete with the panel's PSRAM reads.
  const size_t bufBytes = 800 * 32 * 2;
  void *b1 = heap_caps_malloc(bufBytes, MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
  if (!b1) Serial.println("draw buffer allocation failed");
  lv_display_set_color_format(disp, LV_COLOR_FORMAT_RGB565);
  lv_display_set_flush_cb(disp, flush);
  lv_display_set_buffers(disp, b1, nullptr, bufBytes, LV_DISPLAY_RENDER_MODE_PARTIAL);
  lv_display_set_theme(disp, lv_theme_default_init(disp, lv_palette_main(LV_PALETTE_BLUE),
                                                   lv_palette_main(LV_PALETTE_AMBER), true, &lv_font_montserrat_14));
  lv_indev_t *indev = lv_indev_create();
  lv_indev_set_type(indev, LV_INDEV_TYPE_POINTER);
  lv_indev_set_read_cb(indev, touchRead);
  buildUi();
  Serial.printf("bench-display ready; touch %s; free heap %u, free PSRAM %u\n", touchOk ? touchAddr : "NOT FOUND",
                ESP.getFreeHeap(), ESP.getFreePsram());
}

void loop() {
  while (Serial.available()) {
    char c = (char)Serial.read();
    if (c == '\n' || c == '\r') {
      if (lineLen) {
        lineBuf[lineLen] = 0;
        handleLine(lineBuf);
        lineLen = 0;
      }
    } else if (lineLen < sizeof(lineBuf) - 1) {
      lineBuf[lineLen++] = c;
    } else {
      lineLen = 0;  // overlong line: drop it
      linesBad++;
    }
  }
  uint32_t now = millis();
  if (now - lastHeartbeat >= 1000) {
    char body[96];
    snprintf(body, sizeof body, "H,%s,%s,%s,%s,%s,%lu,%lu", bootId, FW_REV, touchOk ? touchAddr : "none",
             kScreenName[screen], kSensorId[selected], (unsigned long)(now / 1000), (unsigned long)linesBad);
    sendLine(body);
    lastHeartbeat = now;
  }
  if (now - lastRefresh >= 100) {
    refresh();
    lastRefresh = now;
  }
  lv_timer_handler();
  delay(2);
}
