#include "ota_github.h"
#include <WiFiClientSecure.h>
#include <HTTPClient.h>
#include <Update.h>
#include <ArduinoJson.h>

GitHubOta::GitHubOta(SemaphoreHandle_t i2cMutex) : _i2cMutex(i2cMutex) {}

bool GitHubOta::parseSemver(const String& ver, int& major, int& minor, int& patch) {
  String s = ver;
  s.trim();
  if (s.startsWith("v") || s.startsWith("V")) {
    s.remove(0, 1);
  }
  int d1 = s.indexOf('.');
  int d2 = s.indexOf('.', d1 + 1);
  if (d1 < 0 || d2 < 0) return false;

  major = s.substring(0, d1).toInt();
  minor = s.substring(d1 + 1, d2).toInt();
  patch = s.substring(d2 + 1).toInt();
  return true;
}

bool GitHubOta::isNewerVersion(const String& remoteVer, const String& localVer) {
  int rMaj, rMin, rPat, lMaj, lMin, lPat;
  if (!parseSemver(remoteVer, rMaj, rMin, rPat)) return false;
  if (!parseSemver(localVer,  lMaj, lMin, lPat)) return false;

  if (rMaj != lMaj) return rMaj > lMaj;
  if (rMin != lMin) return rMin > lMin;
  return rPat > lPat;
}

bool GitHubOta::checkLatestRelease(const char* owner, const char* repo,
                                   const char* currentVersion, const char* assetName,
                                   OtaCheckResult& out) {
  String apiUrl = String("https://api.github.com/repos/") + owner + "/" + repo + "/releases/latest";

  WiFiClientSecure client;
  client.setInsecure(); // Para producción: fijar certificado/CA o validar en capa TLS

  HTTPClient http;
  http.setTimeout(15000);
  if (!http.begin(client, apiUrl)) {
    return false;
  }
  http.addHeader("User-Agent", "ESP32-S3-OTA");
  http.addHeader("Accept", "application/vnd.github+json");

  int code = http.GET();
  if (code != HTTP_CODE_OK) {
    Serial.printf("[OTA] GitHub API HTTP %d\n", code);
    http.end();
    return false;
  }

  String payload = http.getString();
  http.end();

  JsonDocument doc;
  DeserializationError err = deserializeJson(doc, payload);
  if (err) {
    Serial.printf("[OTA] JSON error: %s\n", err.c_str());
    return false;
  }

  const char* tag = doc["tag_name"] | "";
  out.latestTag = String(tag);
  out.downloadUrl = "";

  JsonArray assets = doc["assets"].as<JsonArray>();
  for (JsonObject asset : assets) {
    const char* name = asset["name"] | "";
    if (String(name) == assetName) {
      out.downloadUrl = String(asset["browser_download_url"] | "");
      break;
    }
  }

  if (out.latestTag.isEmpty() || out.downloadUrl.isEmpty()) {
    Serial.println("[OTA] Release sin tag_name o asset firmware.bin");
    return false;
  }

  out.updateAvailable = isNewerVersion(out.latestTag, currentVersion);
  Serial.printf("[OTA] Local=%s | Remoto=%s | Actualizar=%s\n",
                currentVersion, out.latestTag.c_str(),
                out.updateAvailable ? "SI" : "NO");
  return true;
}

bool GitHubOta::performUpdate(const String& downloadUrl, void (*onSafeOutputs)()) {
  if (onSafeOutputs) {
    onSafeOutputs();
  }

  WiFiClientSecure client;
  client.setInsecure();
  client.setTimeout(20000);

  HTTPClient http;
  http.setFollowRedirects(HTTPC_STRICT_FOLLOW_REDIRECTS);
  http.setTimeout(20000);

  if (!http.begin(client, downloadUrl)) {
    return false;
  }
  http.addHeader("User-Agent", "ESP32-S3-OTA");

  int code = http.GET();
  if (code != HTTP_CODE_OK) {
    Serial.printf("[OTA] Descarga fallida HTTP %d\n", code);
    http.end();
    return false;
  }

  int contentLength = http.getSize();
  WiFiClient* stream = http.getStreamPtr();

  if (!Update.begin(contentLength > 0 ? contentLength : UPDATE_SIZE_UNKNOWN)) {
    Serial.printf("[OTA] Update.begin error: %s\n", Update.errorString());
    http.end();
    return false;
  }

  size_t written = Update.writeStream(*stream);
  if (contentLength > 0 && (int)written != contentLength) {
    Serial.printf("[OTA] Escrito %u de %d bytes\n", (unsigned)written, contentLength);
    Update.abort();
    http.end();
    return false;
  }

  if (!Update.end() || !Update.isFinished()) {
    Serial.printf("[OTA] Update.end error: %s\n", Update.errorString());
    http.end();
    return false;
  }

  http.end();
  Serial.println("[OTA] Actualización completa. Reiniciando...");
  delay(500);
  ESP.restart();
  return true;
}