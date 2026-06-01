#include "all.h"

namespace {
const uint32_t SETTINGS_MAGIC = 0x42535343UL;
const uint16_t SETTINGS_VERSION = 1;

struct StaircaseSettings {
  uint32_t magic;
  uint16_t version;
  char wifiSsid[33];
  char wifiPassword[65];
  char backendDeviceId[33];
  uint8_t fetchDeviceId;
  uint8_t factoryMode;
  uint8_t elegantOtaEnabled;
};

StaircaseSettings settingsData;

void clearSettingsData() {
  memset(&settingsData, 0, sizeof(settingsData));
  settingsData.magic = SETTINGS_MAGIC;
  settingsData.version = SETTINGS_VERSION;
}

void copyToField(char* destination, size_t size, const String& value) {
  strncpy(destination, value.c_str(), size - 1);
  destination[size - 1] = '\0';
}

void saveSettingsData() {
  EEPROM.put(0, settingsData);
  EEPROM.commit();
}
}

void settingsSetup() {
  EEPROM.begin(EEPROM_SIZE);
  EEPROM.get(0, settingsData);

  if (settingsData.magic != SETTINGS_MAGIC || settingsData.version != SETTINGS_VERSION) {
    clearSettingsData();
    saveSettingsData();
  }
}

String settingsGetWifiSsid() {
  return String(settingsData.wifiSsid);
}

String settingsGetWifiPassword() {
  return String(settingsData.wifiPassword);
}

bool settingsHasWifiCredentials() {
  return strlen(settingsData.wifiSsid) > 0;
}

bool settingsShouldFetchDeviceId() {
  return settingsData.fetchDeviceId != 0;
}

void settingsMarkFetchDeviceId(bool pending) {
  settingsData.fetchDeviceId = pending ? 1 : 0;
  saveSettingsData();
}

String settingsGetBackendDeviceId() {
  return String(settingsData.backendDeviceId);
}

String settingsGetApName() {
  if (strlen(settingsData.backendDeviceId) > 0) {
    return String(settingsData.backendDeviceId);
  }

  return String(HOSTNAME) + "-" + String(MQTT_NODE_ID);
}

void settingsSetWifiCredentials(const String& ssid, const String& password) {
  copyToField(settingsData.wifiSsid, sizeof(settingsData.wifiSsid), ssid);
  copyToField(settingsData.wifiPassword, sizeof(settingsData.wifiPassword), password);
  settingsData.fetchDeviceId = 1;
  settingsData.factoryMode = 0;
  saveSettingsData();
}

void settingsSetBackendDeviceId(const String& deviceId) {
  copyToField(settingsData.backendDeviceId, sizeof(settingsData.backendDeviceId), deviceId);
  settingsData.fetchDeviceId = 0;
  settingsData.factoryMode = 0;
  saveSettingsData();
}

void settingsEnterFactoryMode(bool clearWifi) {
  settingsData.factoryMode = 1;

  if (clearWifi) {
    settingsData.wifiSsid[0] = '\0';
    settingsData.wifiPassword[0] = '\0';
  }

  saveSettingsData();
}

bool settingsIsFactoryMode() {
  return settingsData.factoryMode != 0;
}

bool settingsIsElegantOtaEnabled() {
  return settingsData.elegantOtaEnabled != 0;
}

void settingsSetElegantOtaEnabled(bool enabled) {
  settingsData.elegantOtaEnabled = enabled ? 1 : 0;
  saveSettingsData();
}
