#pragma once
#include <Arduino.h>

// Versión actual del firmware (actualizar en cada release o vía -DFW_VERSION)
#ifndef FW_VERSION
#define FW_VERSION "0.1.1"
#endif

// Wi-Fi solicitado
constexpr const char* WIFI_SSID = "zona-wifi";
constexpr const char* WIFI_PASS = "SipgerM12CO";

// Repositorio GitHub (reemplazar por tu usuario/repo)
constexpr const char* GITHUB_OWNER = "figjosem";
constexpr const char* GITHUB_REPO  = "waveshare-torre-fw";
constexpr const char* OTA_ASSET_NAME = "firmware.bin";

// Bus I2C y dispositivos (interfaz cerrada)
constexpr uint8_t I2C_SDA_PIN    = 42;
constexpr uint8_t I2C_SCL_PIN    = 41;
constexpr uint32_t I2C_FREQ_HZ   = 100000;
constexpr uint8_t TCA9554_ADDR   = 0x20;
constexpr uint8_t PCF85063_ADDR  = 0x51;

constexpr uint8_t TCA_REG_INPUT  = 0x00;
constexpr uint8_t TCA_REG_OUTPUT = 0x01;
constexpr uint8_t TCA_REG_POL    = 0x02;
constexpr uint8_t TCA_REG_CONFIG = 0x03;

// Entradas digitales (activo = LOW con INPUT_PULLUP)
constexpr uint8_t DI_PINS[8] = {4, 5, 6, 7, 8, 9, 10, 11};

// Ethernet W5500 (referencia cerrada)
constexpr uint8_t ETH_MOSI = 13;
constexpr uint8_t ETH_MISO = 14;
constexpr uint8_t ETH_SCLK = 15;
constexpr uint8_t ETH_CS   = 16;
constexpr uint8_t ETH_INT  = 12;
constexpr uint8_t ETH_RST  = 39;