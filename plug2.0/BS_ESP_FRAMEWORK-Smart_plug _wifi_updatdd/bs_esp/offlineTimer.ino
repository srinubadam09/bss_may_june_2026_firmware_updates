#include "all.h"
#include "prototypes.h"

#if ENABLE_OFFLINE_TIMER
#include <Ticker.h>

Ticker offlineTimer;
unsigned long offlineTimerStart = 0;
unsigned long offlineTimerDuration = 0;
unsigned long offlineTimerInterval = 0;
uint8_t action;
bool enableTimer = false;


void offlineTimer1SecLoop(){

    if(!enableTimer){
        disableOfflineTimer();
        return;
    }

    offlineTimerDuration--;
    DEBUG_PRINT("Offline timer: %d\n", offlineTimerDuration);
    if(!offlineTimerDuration){
        DEBUG_PRINT("Offline timer expired\n");
        // enableTimer = false;
        offlineTimer.detach();
        relayUpdate((action/10), (action%10), RELAY_ONOFF_CAUSE_TIMER);
        // setSetting(SETTING_OFFLINE_TIMER_ACTION, String(0));
        // setSetting(SETTING_OFFLINE_TIMER, String(0));
        // saveSettings(true);
    }else{
        // setSetting(SETTING_OFFLINE_TIMER_ACTION, String(action));
        // setSetting(SETTING_OFFLINE_TIMER, String(offlineTimerDuration));
        // saveSettings(true);
    }

}

void getOfflineTimerStatus(StaticJsonDocument<200>& doc){
    JsonObject timerObj = doc.createNestedObject("timer");
    timerObj["remaining"] = offlineTimerDuration; // in seconds
    timerObj["action"] = action; // action to be performed

}

void restartOfflineTimer(){
    if(!enableTimer) return;
    offlineTimer.detach();
    DEBUG_PRINT("Restart offline timer\n");
    offlineTimerDuration = getSetting(SETTING_OFFLINE_TIMER, "0").toInt();
    offlineTimer.attach(1, offlineTimer1SecLoop);
}

void disableOfflineTimer(){
    enableTimer = false;
    offlineTimer.detach();
    setSetting(SETTING_OFFLINE_TIMER, String(0));
    setSetting(SETTING_OFFLINE_TIMER_ACTION, String(0));
    saveSettings(true);
}

void mqttCallbackOfflineTimer(uint8_t event, const char* topic, const char* payload, unsigned int length){
    DEBUG_PRINT("Mqtt callback offline timer\n");
    if(event==MQTT_EVENT_CONNECT){
        char subscriptionTopic[50];
        DEBUG_PRINT("Connect event, offline timer\n");
        String deviceid = getSetting(SETTING_DEVICE_ID, HOSTNAME);
        snprintf(subscriptionTopic, sizeof(subscriptionTopic), "%s/%s/timer/command", MQTT_DEVICE_AS, deviceid.c_str());
        mqtt_subscribe(subscriptionTopic); 
        return;
    }

    if(event==MQTT_EVENT_MESSAGE){
        char subscriptionTopic[50];
        String deviceid = getSetting("device_id", "");
        snprintf(subscriptionTopic, sizeof(subscriptionTopic), "%s/%s/timer/command", MQTT_DEVICE_AS, deviceid.c_str());
        if(strcmp(subscriptionTopic, topic)!=0) return;
    }

    StaticJsonDocument<200> root;
    DeserializationError error = deserializeJson(root, payload);

    if(error){
        DEBUG_PRINT("deserializeJson() failed: %s\n", error.f_str());
        return;
    }

    if(root.containsKey("timer") && root.containsKey("action")){
        // processAction(root["action"]);
        offlineTimerDuration = root["timer"]; // in minutes
        offlineTimerDuration *= 60; // convert to seconds
        action = root["action"];
        enableTimer = true;
        if(action){
            // enableTimer = false; // if action is 0, disable timer
            offlineTimer.attach(1, offlineTimer1SecLoop);
            setSetting(SETTING_OFFLINE_TIMER, String(offlineTimerDuration));
            setSetting(SETTING_OFFLINE_TIMER_ACTION, String(action));
            saveSettings(true);
            DEBUG_PRINT("Timer: %d, action: %d\n", offlineTimerDuration, action);
        }else{
            enableTimer = false; // if action is 0, disable timer
            offlineTimer.detach();
            setSetting(SETTING_OFFLINE_TIMER, String(0));
            setSetting(SETTING_OFFLINE_TIMER_ACTION, String(0));
        }
        
    }
    // if(root.containsKey("action")){
    //     processConfig(root["config"]);
    // }
}


void offlineTimerSetup(){

    offlineTimerStart = millis();
    offlineTimerDuration = getSetting(SETTING_OFFLINE_TIMER, "0").toInt();
    action = getSetting(SETTING_OFFLINE_TIMER_ACTION, "0").toInt();
    if((offlineTimerDuration > 0) && action){
        enableTimer = true;
        offlineTimer.attach(1, offlineTimer1SecLoop);
        DEBUG_PRINT("Offline timer: %d\n", offlineTimerDuration);
    }else{
        enableTimer = false;
    }

    mqttRegisterCallback(mqttCallbackOfflineTimer);

}



#endif