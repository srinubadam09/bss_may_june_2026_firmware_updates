//for OTA-web server
#include <ESP8266httpUpdate.h>
#include "all.h"
//for OTA
#include <ESP8266mDNS.h>
#include <WiFiUdp.h>
#include <ArduinoOTA.h>
#include <ESP8266WebServer.h>


//OTA configuration
const char* otaPassword = "5678";
ESP8266WebServer server2(90);
String serialData = "Hi";
const char* webUsername = "admin";
const char* webPassword = "admin";


bool isAuthenticated() {
  if (!server2.authenticate(webUsername, webPassword)) {
    server2.requestAuthentication();
    return false;
  }
  return true;
}

void OTA_Setup(){
  if(_is_wifiAPMode()) return;
    
  ArduinoOTA.setHostname(getSetting(SETTING_DEVICE_ID, HOSTNAME).c_str());
  ArduinoOTA.setPassword(otaPassword);

  ArduinoOTA.onStart([]() {
    String type;
    if (ArduinoOTA.getCommand() == U_FLASH) {
      type = "sketch";
    } else {
      type = "filesystem";
    }
    DEBUG_PRINT("Start updating %s\n", type.c_str());
  });

  ArduinoOTA.onEnd([]() {
    DEBUG_PRINT("\nEnd\n");
  });

  ArduinoOTA.onProgress([](unsigned int progress, unsigned int total) {
    DEBUG_PRINT("Progress: %u%%\r", (progress / (total / 100)));
  });

  ArduinoOTA.onError([](ota_error_t error) {
    DEBUG_PRINT("Error[%u]: \n", error);
    if (error == OTA_AUTH_ERROR) {
      DEBUG_PRINT("Auth Failed\n");
    } else if (error == OTA_BEGIN_ERROR) {
      DEBUG_PRINT("Begin Failed\n");
    } else if (error == OTA_CONNECT_ERROR) {
      DEBUG_PRINT("Connect Failed\n");
    } else if (error == OTA_RECEIVE_ERROR) {
      DEBUG_PRINT("Receive Failed\n");
    } else if (error == OTA_END_ERROR) {
      DEBUG_PRINT("End Failed\n");
    }
  });

  ArduinoOTA.begin();
  DEBUG_PRINT("OTA Ready\n");
  DEBUG_PRINT("IP address: %s\n", WiFi.localIP().toString().c_str());

  server2.on("/", HTTP_GET, []() {
    if (!isAuthenticated()) {
      return;
    }
    server2.send(200, "text/html",
                 "<html><body><h1>BSS-SmartPlug-Serial Monitor</h1><pre id='serialData'></pre>"
                 "<script>"
                 "setInterval(function() {"
                 "  fetch('/serial').then(response => response.text()).then(data => {"
                 "    document.getElementById('serialData').innerText = data;"
                 "  });"
                 "}, 1000);"
                 "</script>"
                 "</body></html>");
  });

  server2.on("/serial", HTTP_GET, []() {
    if (!isAuthenticated()) {
      return;
    }
    server2.send(200, "text/plain", serialData);
  });

  server2.begin();

}

void OTA_Handle(){
    
  ArduinoOTA.handle();
  server2.handleClient();
}
/*
void writeVersionToEEPROM(const String& version) {
  for (int i = 0; i < version.length(); i++) {
    EEPROM.write(VERSION_ADDR + i, version[i]);
  }
  EEPROM.write(VERSION_ADDR + version.length(), '\0');  // Null-terminate the string
  EEPROM.commit();
}*/
/*
String readVersionFromEEPROM() {
  String version = "";
  for (int i = VERSION_ADDR; i < EEPROM_SIZE; i++) {
    char ch = EEPROM.read(i);
    if (ch == '\0') break;
    version += ch;
  }
  return version;
}*/
