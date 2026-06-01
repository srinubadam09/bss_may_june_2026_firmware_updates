#include <Adafruit_NeoPixel.h>
#include "all.h"
// #define LED_PIN 1        // Pin where the NeoPixels are connected
#if LED_PROVIDER != LED_PROVIDER_NONE

int red, green, blue;
int currentBrightness = 255;
// Create a NeoPixel object
Adafruit_NeoPixel leds = Adafruit_NeoPixel(NUMPIXELS_COUNT, LED_PIN, NEO_GRB + NEO_KHZ800);
uint8_t led_on_color[3] = {0, 255, 0};
uint8_t led_off_color[3] = {0, 0, 0};
uint8_t led_on_brightness = 255;
uint8_t led_off_brightness = 0;
uint32_t led_off_interval = 10;

static bool _brightness_changed = false;
static unsigned int _changed_on_millis = 0;

uint8_t getNeoPixelIndex(uint8_t i)
{
    switch (i)
    {
    case 0:
        return NEOPIXEL_LED1_INDEX;
    case 1:
        return NEOPIXEL_LED2_INDEX;
    case 2:
        return NEOPIXEL_LED3_INDEX;
    case 3:
        return NEOPIXEL_LED4_INDEX;
    case 4:
        return NEOPIXEL_LED5_INDEX;
    default:
        return 0;
    }
}

void LEDMqttcallback(uint8_t event, const char* topic, const char* payload, unsigned int length){
    DEBUG_PRINT("Led mqtt callback\n");
    if(event==MQTT_EVENT_CONNECT){
        String deviceid = getSetting("device_id", "");
        char topic[50];
        sprintf(topic, "%s/%s/%s/command", MQTT_DEVICE_AS, deviceid.c_str(), "led");

        mqtt_subscribe(topic);
        return;
    }

    if(event==MQTT_EVENT_MESSAGE){
       
        char subscribeTopic[50];
        String deviceid = DEVICE_ID();
        snprintf(subscribeTopic, sizeof(subscribeTopic), "%s/%s/led/command", MQTT_DEVICE_AS, deviceid.c_str());
        if(strcmp(topic, subscribeTopic)!=0) return;
    }

    StaticJsonDocument<200> root;
    DeserializationError error = deserializeJson(root, payload);
    if(error){
        DEBUG_PRINT("deserializeJson() failed: %s\n", error.f_str());
        return;
    }
    DEBUG_PRINT("led mqtt callback 1\n");

    if(root.containsKey("entityId")){
        String deviceid = root["entityId"];
        if(strcmp(deviceid.c_str(), DEVICE_ID().c_str())!=0) return;
    }


    if(root.containsKey("leds")){
        JsonArray ledLights = root["leds"];

        String output;
        serializeJson(ledLights, output);
        DEBUG_PRINT("leds: %s\n", output.c_str());

        setSetting(SETTING_TOUCH_PANEL_LEDS, output);
        saveSettings(false);

        uint8_t led_setting[9] = {0};
        led_setting[0] = ledLights[0];
        led_setting[1] = ledLights[1];
        led_setting[2] = ledLights[2];
        led_setting[3] = ledLights[3];
        led_setting[4] = ledLights[4];
        led_setting[5] = ledLights[5];
        led_setting[6] = ledLights[6];//brightness
        led_setting[7] = ledLights[7];
        led_setting[8] = ledLights[8];
  
        for (int i = 0; i < NUMPIXELS_COUNT; i++) {
          // Set all LEDs to the extracted RGB values
          setAllLedsColor(led_setting[2], led_setting[1], led_setting[0]);
        }
        SetBrightness(led_setting[6]);
        currentBrightness = led_setting[6];
        SetInterval(led_setting[7]);
        leds.show();
    }

}

void RetrieveLastState(){
  String default_led = getSetting(SETTING_TOUCH_PANEL_BKLT, SETTING_TOUCH_PANEL_BACKLIGHT);
    JsonDocument doc;
    deserializeJson(doc, default_led);
    JsonArray led_array = doc.as<JsonArray>();
    uint8_t led_setting[9] = {0};
    led_setting[0] = led_array[0];
    led_setting[1] = led_array[1];
    led_setting[2] = led_array[2];
    led_setting[3] = led_array[3];
    led_setting[4] = led_array[4];
    led_setting[5] = led_array[5];
    led_setting[6] = led_array[6];//brightness
    led_setting[7] = led_array[7];
    led_setting[8] = led_array[8];//brightness

    led_on_color[0] = led_setting[2];
    led_on_color[1] = led_setting[1];
    led_on_color[2] = led_setting[0];

    led_off_color[0] = led_setting[5];
    led_off_color[1] = led_setting[4];
    led_off_color[2] = led_setting[3];

    led_on_brightness = led_setting[6];
    led_off_brightness = led_setting[8];
    led_off_interval = led_setting[7];

    // for (int i = 0; i < NUMPIXELS_COUNT; i++) {
    //   // Set all LEDs to the extracted RGB values
    //   setAllLedsColor(led_on_color[0], led_on_color[1], led_on_color[2]);
    // }
    // SetBrightness(led_setting[6]);
    currentBrightness = led_setting[6];

    SetInterval(led_setting[7]);
    // leds.show();
}

void setOnOffValue(uint8_t index, bool status){
  if (status) {
    leds.setPixelColor(getNeoPixelIndex(index), leds.Color(led_on_color[0], led_on_color[1], led_on_color[2]));
  } else {
    leds.setPixelColor(getNeoPixelIndex(index), leds.Color(led_off_color[0], led_off_color[1], led_off_color[2]));
  }
  SetBrightness(255);
  leds.show();
}

void Led_setup() {
  
  // Initialize NeoPixel
  leds.begin();
  leds.show();  // Turn off all LEDs initially
  RetrieveLastState();
  mqttRegisterCallback(LEDMqttcallback);
  loopRegister(ledLoop);
}

void ledLoop(){

  if((_changed_on_millis != 0) && (millis() - _changed_on_millis > led_off_interval*1000) && _brightness_changed){
    _brightness_changed = false;
    SetBrightness(100);
    leds.show();
  }

}


void SetBrightness(int brightness){
  _changed_on_millis = millis();
  _brightness_changed = true;
  leds.setBrightness(brightness);
}
void SetInterval(long interval){
  unsigned long previousMillis = 0;
  unsigned long currentMillis = millis();
  int targetBrightness = 200;

  interval  = interval * 1000;
  // Check if the delay time has passed (5 seconds)
  if (currentMillis - previousMillis >= interval)
  {
    previousMillis = currentMillis;

    if (currentBrightness > targetBrightness) {
      currentBrightness -= 1;  // Decrease brightness
      if (currentBrightness < targetBrightness) {
        currentBrightness = targetBrightness;  // Ensure it doesn't go below target
      }

      leds.setBrightness(currentBrightness); // Set the new brightness
      leds.show();                           // Update the strip with the new brightness
    }
  }
}

// Function to set all LEDs to the color specified by decimal RGB values
void setAllLedsColor(int r, int g, int b) {
  for (int i = 0; i < NUMPIXELS_COUNT; i++) {
    leds.setPixelColor(i, leds.Color(r, g, b));  // Set each LED to the color
  }
}

#endif