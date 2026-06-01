# Code Changes Summary (Changelog)

This document details the exact modifications made to the codebase to resolve the WiFi instability issue.

---

### 1. `bs_esp.ino`
**Purpose:** Added `yield()` to prevent WiFi starvation.
```diff
 void loop() {
   unsigned long start = millis();
   for (unsigned char i = 0; i < _loops.size(); i++) {
       (_loops[i])();
   }
+  yield();
 }
```

---

### 2. `power.ino`
**Purpose:** Deferred EEPROM writes from Ticker ISR to the main loop context.
```diff
+volatile bool _energy_save_pending = false;

 void tickerCallback(){
     // ... calculations ...
     if(resettingEnergy) return;
-    setSetting(SETTING_POWER_ENERGY_TOTAL, powerActiveEnergyTotal);
-    setSetting(SETTING_POWER_ENERGY_APPARENT, powerApparentEnergyTotal);
-    setSetting(SETTING_POWER_ENERGY_REACTIVE, powerReactiveEnergyTotal);
-    saveSettings(true);
+    _energy_save_pending = true;
 }

 void powerLoop(void){
     static int _powerReportLast = 0;

+    if(_energy_save_pending) {
+        _energy_save_pending = false;
+        setSetting(SETTING_POWER_ENERGY_TOTAL, powerActiveEnergyTotal);
+        setSetting(SETTING_POWER_ENERGY_APPARENT, powerApparentEnergyTotal);
+        setSetting(SETTING_POWER_ENERGY_REACTIVE, powerReactiveEnergyTotal);
+        saveSettings(true);
+    }
     // ...
 }
```

---

### 3. `offlineTimer.ino`
**Purpose:** Moved relay toggling and EEPROM writes out of the Ticker ISR into the main loop.
```diff
+volatile bool _offline_timer_fired = false;
+volatile bool _offline_timer_disable = false;

 void offlineTimer1SecLoop(){
     if(!enableTimer){
-        disableOfflineTimer();
+        _offline_timer_disable = true;
         return;
     }

     offlineTimerDuration--;
-    DEBUG_PRINT("Offline timer: %d\n", offlineTimerDuration);
     if(!offlineTimerDuration){
-        DEBUG_PRINT("Offline timer expired\n");
         offlineTimer.detach();
-        relayUpdate((action/10), (action%10), RELAY_ONOFF_CAUSE_TIMER);
+        _offline_timer_fired = true;
     }
 }

+void offlineTimerLoop(){
+    if(_offline_timer_disable){
+        _offline_timer_disable = false;
+        disableOfflineTimer();
+    }
+    if(_offline_timer_fired){
+        _offline_timer_fired = false;
+        DEBUG_PRINT("Offline timer expired\n");
+        relayUpdate((action/10), (action%10), RELAY_ONOFF_CAUSE_TIMER);
+    }
+}

 void offlineTimerSetup(){
     // ... setup ...
     mqttRegisterCallback(mqttCallbackOfflineTimer);
+    loopRegister(offlineTimerLoop);
 }
```

---

### 4. `http.ino`
**Purpose:** Prevented heap allocation of HTTPClient and WiFiClientSecure from the Ticker ISR.
```diff
+volatile bool _ota_check_pending = false;

 void httpSetup(){
     otaTicker.attach(120, []() {
-        startUpdateCheck();
+        _ota_check_pending = true;
     });
     // ...
 }

 void httpLoop() {
   static int lastChecked = 0;
   static unsigned long lastTestDebugAt = 0;
+  
+  if (_ota_check_pending && WiFi.isConnected()) {
+      _ota_check_pending = false;
+      startUpdateCheck();
+  }

   httpServer.handleClient();
   // ...
 }
```

---

### 5. `relay.ino`
**Purpose:** Fixed the `_changed` flag to clear unconditionally, stopping a loop that repeatedly writes the same state to the relay GPIO when MQTT is disconnected.
```diff
 void relayLoop(){
     if(_changed){
         for(uint8_t i=0; i<_relays.size(); i++){
             digitalWrite(_relays[i].pin, _relays[i].status);
         }
         takeDimmerAction();
-        if(reportSwitchStatus()){
-            _changed = false;
-        }
+        reportSwitchStatus();
+        _changed = false;
     }
 }
```

---

### 6. `web.ino`
**Purpose:** Removed the duplicate `httpServer.handleClient()` call to save CPU cycles.
```diff
 void webServerLoop() {
-  httpServer.handleClient();
+  // httpServer.handleClient() is already called in httpLoop()
   // Captive redirect only during explicit 30s portal trigger window.
   if (_is_wifiAPMode() && isForcedAPWindowActive()) dnsServer.processNextRequest();
   wifiBoss();
 }
```

---

### 7. `power_bl0940.ino`
**Purpose:** Fixed a safety bug where over-current and over-temperature protection were targeting an invalid relay ID (`0`), rendering the protections non-functional.
```diff
 double _powerCurrent() {
     if (myenergy.getCurrent() > 16) {
-        relayUpdate(0, false, RELAY_ONOFF_CAUSE_CURRENT);
+        relayUpdate(1, false, RELAY_ONOFF_CAUSE_CURRENT);
     }
     return (myenergy.getCurrent()<0)?myenergy.getCurrent()*(-1):myenergy.getCurrent();
 }

 double _powerTemperature() {
     if (myenergy.getTemperature() > 75) {
-        relayUpdate(0, false, RELAY_ONOFF_CAUSE_TEMPERATURE);
+        relayUpdate(1, false, RELAY_ONOFF_CAUSE_TEMPERATURE);
     }
     return myenergy.getTemperature();
 }
```
