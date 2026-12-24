#include <Arduino.h>
#include <Wire.h>
#include <WiFi.h>
#include "board_config.h"
#include "ota_github.h"

SemaphoreHandle_t i2cMutex = nullptr;
GitHubOta ota(nullptr);

static bool tcaWriteReg(uint8_t reg, uint8_t val) {
  if (i2cMutex && xSemaphoreTake(i2cMutex, pdMS_TO_TICKS(100)) != pdTRUE) {
    return false;
  }
  Wire.beginTransmission(TCA9554_ADDR);
  Wire.write(reg);
  Wire.write(val);
  uint8_t err = Wire.endTransmission(true);
  if (i2cMutex) xSemaphoreGive(i2cMutex);
  return (err == 0);
}

// Estado seguro obligatorio: todas las salidas OFF (0xFF en polaridad real 0=ON, 1=OFF)
static void forceSafeOutputsOff() {
  tcaWriteReg(TCA_REG_OUTPUT, 0xFF);
}

static bool connectWiFi(uint32_t timeoutMs = 20000) {
  WiFi.mode(WIFI_STA);
  WiFi.begin(WIFI_SSID, WIFI_PASS);

  uint32_t start = millis();
  while (WiFi.status() != WL_CONNECTED && (millis() - start) < timeoutMs) {
    delay(500);
  }
  if (WiFi.status() == WL_CONNECTED) {
    Serial.printf("[WiFi] Conectado a %s | IP: %s\n",
                  WIFI_SSID, WiFi.localIP().toString().c_str());
    return true;
  }
  Serial.println("[WiFi] Sin conexión STA");
  return false;
}

static void checkAndRunOta() {
  OtaCheckResult res;
  if (ota.checkLatestRelease(GITHUB_OWNER, GITHUB_REPO, FW_VERSION, OTA_ASSET_NAME, res)) {
    if (res.updateAvailable) {
      ota.performUpdate(res.downloadUrl, forceSafeOutputsOff);
    }
  }
}

void setup() {
  Serial.begin(115200);

  i2cMutex = xSemaphoreCreateMutex();
  ota = GitHubOta(i2cMutex);

  Wire.begin(I2C_SDA_PIN, I2C_SCL_PIN, I2C_FREQ_HZ);
  // Inicialización segura inmediata del TCA9554
  tcaWriteReg(TCA_REG_CONFIG, 0x00); // Todos Output
  forceSafeOutputsOff();              // 0xFF -> todas OFF

  for (uint8_t pin : DI_PINS) {
    pinMode(pin, INPUT_PULLUP);
  }

  if (connectWiFi()) {
    checkAndRunOta();
  }
}

void loop() {
  static uint32_t lastCheck = 0;
  // Re-chequeo periódico cada 6 horas si hay Wi-Fi
  if (WiFi.status() == WL_CONNECTED && (millis() - lastCheck > 6UL * 3600UL * 1000UL)) {
    lastCheck = millis();
    checkAndRunOta();
  }
  delay(1000);
}