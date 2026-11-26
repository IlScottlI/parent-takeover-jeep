// Feature 003 Step 0 bench firmware (TP-001, TP-002). Read-only: no pin is
// configured as an output. Prints the board's identity, then every 50 ms one
// line of ADC statistics for GPIO1 (steering potentiometer wiper) and GPIO7
// (optional sensor-rail divider).
//
// Output lines:
//   I,<key>,<value>                                   identity and events
//   D,<t_ms>,<n>,<raw_mean>,<raw_min>,<raw_max>,<mv_mean>,<rail_mv_mean>
// Commands (one character): i = print identity again, r = software restart.

#include <Arduino.h>
#include <esp_system.h>

#ifndef FW_REV
#define FW_REV "unknown"
#endif

static const int kPotPin = 1;       // ADC1_CH0
static const int kRailPin = 7;      // ADC1_CH6
static const uint32_t kSamplePeriodUs = 1000;  // 1 kHz
static const uint32_t kWindow = 50;            // samples per line, 50 ms

static const char *resetReason(esp_reset_reason_t r) {
  switch (r) {
    case ESP_RST_POWERON: return "POWERON";
    case ESP_RST_EXT: return "EXTERNAL";
    case ESP_RST_SW: return "SOFTWARE";
    case ESP_RST_PANIC: return "PANIC";
    case ESP_RST_INT_WDT: return "INT_WDT";
    case ESP_RST_TASK_WDT: return "TASK_WDT";
    case ESP_RST_WDT: return "OTHER_WDT";
    case ESP_RST_DEEPSLEEP: return "DEEPSLEEP";
    case ESP_RST_BROWNOUT: return "BROWNOUT";
    case ESP_RST_SDIO: return "SDIO";
    default: return "UNKNOWN";
  }
}

static void printIdentity() {
  uint64_t mac = ESP.getEfuseMac();
  Serial.printf("I,fw_rev,%s\n", FW_REV);
  Serial.printf("I,firmware,bench-adc (Feature 003 Step 0, read-only)\n");
  Serial.printf("I,chip,%s rev %d, %d cores\n", ESP.getChipModel(), ESP.getChipRevision(), ESP.getChipCores());
  Serial.printf("I,flash_bytes,%u\n", ESP.getFlashChipSize());
  Serial.printf("I,psram_found,%s\n", psramFound() ? "yes" : "no");
  Serial.printf("I,psram_bytes,%u\n", ESP.getPsramSize());
  Serial.printf("I,mac_suffix,%02X:%02X:%02X\n", (unsigned)((mac >> 24) & 0xFF), (unsigned)((mac >> 32) & 0xFF),
                (unsigned)((mac >> 40) & 0xFF));
  Serial.printf("I,reset_reason,%s\n", resetReason(esp_reset_reason()));
  Serial.printf("I,sdk,%s\n", ESP.getSdkVersion());
  Serial.printf("I,adc,GPIO%d pot, GPIO%d rail, 12-bit, 11 dB attenuation, %u Hz, %u-sample windows\n", kPotPin,
                kRailPin, (unsigned)(1000000 / kSamplePeriodUs), (unsigned)kWindow);
}

void setup() {
  Serial.begin(115200);
  delay(200);
  analogReadResolution(12);
  analogSetPinAttenuation(kPotPin, ADC_11db);
  analogSetPinAttenuation(kRailPin, ADC_11db);
  printIdentity();
}

void loop() {
  static uint32_t next = micros();
  static uint32_t n = 0, rawMin = 4095, rawMax = 0;
  static uint64_t rawSum = 0, mvSum = 0, railSum = 0;

  while (Serial.available()) {
    int c = Serial.read();
    if (c == 'i') printIdentity();
    if (c == 'r') {
      Serial.println("I,event,software restart requested");
      Serial.flush();
      esp_restart();
    }
  }

  if ((int32_t)(micros() - next) < 0) return;
  next += kSamplePeriodUs;

  uint32_t raw = analogRead(kPotPin);
  rawSum += raw;
  if (raw < rawMin) rawMin = raw;
  if (raw > rawMax) rawMax = raw;
  mvSum += analogReadMilliVolts(kPotPin);
  railSum += analogReadMilliVolts(kRailPin);

  if (++n == kWindow) {
    Serial.printf("D,%lu,%lu,%lu,%lu,%lu,%lu,%lu\n", (unsigned long)millis(), (unsigned long)n,
                  (unsigned long)(rawSum / n), (unsigned long)rawMin, (unsigned long)rawMax,
                  (unsigned long)(mvSum / n), (unsigned long)(railSum / n));
    n = 0; rawSum = 0; mvSum = 0; railSum = 0; rawMin = 4095; rawMax = 0;
  }
}
