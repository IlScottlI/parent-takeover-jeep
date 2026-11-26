// Servo center test (TP-010 rework, 2026-11-20). Experiment code, bench only.
//
// One job: prove that the steering servo goes to one position and settles, and learn what a longer pulse does to
// the bare output spline. At boot GPIO14 is driven low before anything else and stays low (no pulses). The exact
// console line "ENABLE CENTER" starts 1500 us pulses at 50 Hz; "OFF" stops them, and they stop by themselves
// kAutoOffMs after the last ENABLE CENTER or MOVE, whether or not anything is still connected to the serial port.
// While pulses are ON after a center, "MOVE <us>" changes the pulse by a step of 1..50 us from the last
// commanded pulse, never outside 500..2500 us, the servo's listed range (TP-010 R4, horn off the spline; the CrowPanel's
// manual moves stay within 1400..1600 us, the PC's range sweep uses the rest); a MOVE never restarts pulses that
// are OFF. There is no control loop.
// Both steering potentiometers and the bench shaft potentiometer (a spare pot coupled to the servo's output spline,
// bench instrument only) are read and reported, so the servo's own movement is seen with the horn off.
//
// Output, 115200 baud on the CH340 (UART) port:
//   I,<key>,<value>                                    identity and events
//   S,<t_ms>,<ON|OFF>,<pulse_us|->,<off_in_ms|->,<upper_raw>,<lower_raw>,<shaft_raw>,<last_us|->   every 200 ms
//     last_us: the last pulse commanded since boot, kept after the pulses stop; '-' before the first center
// Input lines (exact text, newline-terminated): ENABLE CENTER | OFF | STATUS | MOVE <us>

#include <Arduino.h>
#include <esp_system.h>

#ifndef FW_REV
#define FW_REV "unknown"
#endif

static const int kServoPin = 14;   // servo pulse, external 10 kOhm pull-down
static const int kUpperPin = 1;    // ADC1_CH0, upper potentiometer wiper (steering wheel)
static const int kLowerPin = 2;    // ADC1_CH1, lower potentiometer wiper (knuckle)
static const int kShaftPin = 8;    // ADC1_CH7, bench shaft potentiometer wiper (servo output); free in the pin table
static const int kPwmChannel = 0;
static const int kPwmBits = 14;
static const uint32_t kPwmHz = 50;
static const uint32_t kCenterUs = 1500;    // the servo's documented center (listing: 500..2500 us, center 1500 us)
static const uint32_t kAutoOffMs = 20000;  // pulses stop by themselves after 20 s; each command starts it again
static const uint32_t kMinTestUs = 500, kMaxTestUs = 2500, kStepUs = 50;  // MOVE limits; a step is 1..kStepUs (TP-010 R4, R5)
static const uint32_t kReportMs = 200;

static bool enabled = false;
static uint32_t enabledAtMs = 0;
static uint32_t pulseUs = 0;  // the pulse being sent while enabled
static uint32_t lastUs = 0;   // the last pulse commanded since boot; 0 before the first ENABLE CENTER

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

static void setPulses(bool on, uint32_t us = 0) {
  uint32_t duty = on ? (uint32_t)((uint64_t)us * (1u << kPwmBits) / 20000u) : 0;
  ledcWrite(kPwmChannel, duty);  // 0: the pin stays low, no pulses
  enabled = on;
  if (on) {
    pulseUs = lastUs = us;
    enabledAtMs = millis();
  }
}

// The pulse a "MOVE <us>" line asks for, or 0 with the reason it is refused.
static uint32_t moveTarget(const char *arg, const char **why) {
  size_t n = strlen(arg);
  if (n < 3 || n > 4 || strspn(arg, "0123456789") != n) { *why = "MOVE needs three or four digits"; return 0; }
  uint32_t us = (uint32_t)atoi(arg);
  if (lastUs == 0) { *why = "no center since boot; ENABLE CENTER first"; return 0; }
  if (!enabled) { *why = "pulses are OFF; ENABLE CENTER first"; return 0; }  // a move never restarts pulses
  if (us < kMinTestUs || us > kMaxTestUs) { *why = "outside 500..2500 us"; return 0; }
  uint32_t d = us > lastUs ? us - lastUs : lastUs - us;
  if (d == 0 || d > kStepUs) { *why = "not a step of 1..50 us from the last pulse"; return 0; }
  return us;
}

static void identity() {
  Serial.printf("I,fw_rev,%s\n", FW_REV);
  Serial.printf("I,firmware,servo-center (center, then 50 us test steps; servo GPIO%d)\n", kServoPin);
  Serial.printf("I,reset_reason,%s\n", resetReason(esp_reset_reason()));
  Serial.printf("I,servo,%lu Hz; center %lu us; auto-off %lu ms; output OFF at boot\n", (unsigned long)kPwmHz,
                (unsigned long)kCenterUs, (unsigned long)kAutoOffMs);
  Serial.printf("I,adc,GPIO%d upper, GPIO%d lower, GPIO%d shaft, 12-bit, 11 dB, mean of 16 reads\n", kUpperPin, kLowerPin,
                kShaftPin);
  Serial.printf("I,moves,MOVE <us>: up to %lu us from the last pulse, %lu..%lu us, only while pulses are ON\n",
                (unsigned long)kStepUs, (unsigned long)kMinTestUs, (unsigned long)kMaxTestUs);
  Serial.printf("I,commands,ENABLE CENTER | OFF | STATUS | MOVE <us>\n");
}

static int meanRead(int pin) {
  uint32_t s = 0;
  for (int i = 0; i < 16; i++) s += analogRead(pin);
  return (int)(s / 16);
}

static void report() {
  uint32_t now = millis();
  int up = meanRead(kUpperPin), lo = meanRead(kLowerPin), sh = meanRead(kShaftPin);
  char last[12] = "-";
  if (lastUs) snprintf(last, sizeof last, "%lu", (unsigned long)lastUs);
  if (enabled) {
    uint32_t left = kAutoOffMs - (now - enabledAtMs);
    Serial.printf("S,%lu,ON,%lu,%lu,%d,%d,%d,%s\n", (unsigned long)now, (unsigned long)pulseUs, (unsigned long)left, up, lo,
                  sh, last);
  } else {
    Serial.printf("S,%lu,OFF,-,-,%d,%d,%d,%s\n", (unsigned long)now, up, lo, sh, last);
  }
}

static void handle(const char *line) {
  if (strcmp(line, "ENABLE CENTER") == 0) {
    setPulses(true, kCenterUs);
    Serial.printf("I,event,pulses ON at %lu us for at most %lu ms\n", (unsigned long)kCenterUs, (unsigned long)kAutoOffMs);
  } else if (strncmp(line, "MOVE ", 5) == 0) {
    const char *why = "";
    uint32_t from = lastUs, us = moveTarget(line + 5, &why);
    if (us) {
      setPulses(true, us);
      Serial.printf("I,event,pulses ON at %lu us (from %lu us) for at most %lu ms\n", (unsigned long)us,
                    (unsigned long)from, (unsigned long)kAutoOffMs);
    } else {
      Serial.printf("I,refused,%s\n", why);  // nothing changes
    }
  } else if (strcmp(line, "OFF") == 0) {
    setPulses(false);
    Serial.printf("I,event,pulses OFF by command\n");
  } else if (strcmp(line, "STATUS") == 0) {
    identity();
  } else if (line[0]) {
    Serial.printf("I,ignored,unknown command\n");  // anything else, including noise, changes nothing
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
  analogReadResolution(12);
  analogSetPinAttenuation(kUpperPin, ADC_11db);
  analogSetPinAttenuation(kLowerPin, ADC_11db);
  analogSetPinAttenuation(kShaftPin, ADC_11db);
  identity();
}

void loop() {
  static char buf[64];
  static size_t len = 0;
  static uint32_t nextReport = 0;
  while (Serial.available()) {
    char c = (char)Serial.read();
    if (c == '\r') continue;
    if (c == '\n') {
      buf[len] = 0;
      handle(buf);
      len = 0;
    } else if (len < sizeof buf - 1) {
      buf[len++] = c;
    } else {
      len = 0;  // overlong line: discarded
    }
  }
  if (enabled && millis() - enabledAtMs >= kAutoOffMs) {
    setPulses(false);
    Serial.printf("I,event,pulses OFF by the %lu ms limit\n", (unsigned long)kAutoOffMs);
  }
  if ((int32_t)(millis() - nextReport) >= 0) {
    nextReport = millis() + kReportMs;
    report();
  }
}
