#pragma once
#include <Arduino.h>
#include <freertos/FreeRTOS.h>
#include <freertos/semphr.h>

struct OtaCheckResult {
  bool updateAvailable = false;
  String latestTag;
  String downloadUrl;
};

class GitHubOta {
public:
  explicit GitHubOta(SemaphoreHandle_t i2cMutex = nullptr);

  bool checkLatestRelease(const char* owner, const char* repo,
                          const char* currentVersion, const char* assetName,
                          OtaCheckResult& out);

  bool performUpdate(const String& downloadUrl,
                     void (*onSafeOutputs)() = nullptr);

private:
  SemaphoreHandle_t _i2cMutex;
  static bool parseSemver(const String& ver, int& major, int& minor, int& patch);
  static bool isNewerVersion(const String& remoteVer, const String& localVer);
};