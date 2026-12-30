#include <Arduino.h>
#include <Wire.h>
#include <SPI.h>
#include <WiFi.h>
#include <Settimino.h>
#include "board_config.h"
#include "ota_github.h"

SemaphoreHandle_t i2cMutex = nullptr;
GitHubOta ota(nullptr);
S7Client plcClient;

static uint8_t plcMac[] = {0x02, 0xA1, 0xB2, 0xC3, 0xD4, 0xE5};
static const IPAddress WAVESHARE_IP(192, 168, 10, 121);
static const IPAddress PLC_IP(192, 168, 10, 101);
static constexpr uint32_t PLC_POLL_INTERVAL_MS = 250;
static constexpr uint32_t PLC_RECONNECT_INTERVAL_MS = 3000;
static constexpr uint32_t LAN_RETRY_INTERVAL_MS = 10000;
static uint8_t lastOutputRegister = 0xFF;
static uint32_t lastPlcPoll = 0;
static uint32_t lastPlcReconnect = 0;
static uint32_t lastLanRetry = 0;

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
  if (tcaWriteReg(TCA_REG_OUTPUT, 0xFF)) {
    lastOutputRegister = 0xFF;
  }
}

static void applyPlcOutputs(uint8_t plcByte) {
  const uint8_t outputRegister = static_cast<uint8_t>(~plcByte);
  if (outputRegister == lastOutputRegister) {
    return;
  }
  if (tcaWriteReg(TCA_REG_OUTPUT, outputRegister)) {
    lastOutputRegister = outputRegister;
    Serial.printf("[PLC] DB1 byte 18=0x%02X | DO register=0x%02X\n",
                  plcByte, outputRegister);
  }
}

static void startEthernet() {
  pinMode(ETH_RST, OUTPUT);
  digitalWrite(ETH_RST, LOW);
  delay(50);
  digitalWrite(ETH_RST, HIGH);
  delay(200);

  SPI.begin(ETH_SCLK, ETH_MISO, ETH_MOSI, ETH_CS);
  Ethernet.init(ETH_CS);
  Ethernet.begin(plcMac, WAVESHARE_IP);
  Serial.printf("[LAN] IP: %s\n", Ethernet.localIP().toString().c_str());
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

static void pollPlc() {
  const uint32_t now = millis();
  if (now - lastPlcPoll < PLC_POLL_INTERVAL_MS) {
    return;
  }
  lastPlcPoll = now;

  if (Ethernet.localIP() == IPAddress(0, 0, 0, 0)) {
    if (plcClient.Connected) {
      plcClient.Disconnect();
      forceSafeOutputsOff();
    }
    if (now - lastLanRetry >= LAN_RETRY_INTERVAL_MS) {
      lastLanRetry = now;
      startEthernet();
    }
    return;
  }

  if (!plcClient.Connected) {
    if (now - lastPlcReconnect < PLC_RECONNECT_INTERVAL_MS) {
      return;
    }
    lastPlcReconnect = now;
    const int result = plcClient.ConnectTo(PLC_IP, 0, 0);
    if (result != 0) {
      Serial.printf("[PLC] Conexión LAN fallida, error 0x%X\n", result);
      forceSafeOutputsOff();
      return;
    }
    Serial.printf("[PLC] Conectado por LAN a %s, PDU=%d\n",
                  PLC_IP.toString().c_str(), plcClient.GetPDULength());
  }

  uint8_t plcByte = 0;
  const int result = plcClient.ReadArea(S7AreaDB, 1, 18, 1, &plcByte);
  if (result != 0) {
    Serial.printf("[PLC] Error leyendo DB1 byte 18: 0x%X\n", result);
    plcClient.Disconnect();
    forceSafeOutputsOff();
    return;
  }

  applyPlcOutputs(plcByte);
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

  startEthernet();

  if (connectWiFi()) {
    checkAndRunOta();
  }
}

void loop() {
  static uint32_t lastCheck = 0;
  pollPlc();

  // Re-chequeo periódico cada 6 horas si hay Wi-Fi
  if (WiFi.status() == WL_CONNECTED && (millis() - lastCheck > 6UL * 3600UL * 1000UL)) {
    lastCheck = millis();
    checkAndRunOta();
  }
  delay(10);
}