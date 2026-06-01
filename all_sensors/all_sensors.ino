#include <WiFi.h>
#include <PubSubClient.h>
#include <Wire.h>
#include <SensirionI2cScd4x.h>
#include <ld2410.h>
#include <BH1750.h>

// ================= WIFI DETAILS =================
const char* WIFI_SSID = "Coral_Wifi_Mesh";
const char* WIFI_PASS = "Coral@Wifi";

// ================= MQTT DETAILS =================
const char* MQTT_SERVER = "35.154.62.193";
const int MQTT_PORT = 1883;

const char* DEVICE_ID = "bedroom";


// ================= MQTT TOPICS =================
String topic_co2      = "smart_home/scd40/"   + String(DEVICE_ID) + "/co2";
String topic_temp     = "smart_home/scd40/"   + String(DEVICE_ID) + "/temperature";
String topic_hum      = "smart_home/scd40/"   + String(DEVICE_ID) + "/humidity";
String topic_lux      = "smart_home/bh1750/"  + String(DEVICE_ID) + "/lux";
String topic_presence = "smart_home/ld2410b/" + String(DEVICE_ID) + "/presence";

// ================= PINS =================
// SCD40 I2C bus
#define SCD40_SDA 21
#define SCD40_SCL 22

// BH1750 I2C bus
#define BH1750_SDA 18
#define BH1750_SCL 19

// LD2410B UART
#define RADAR_RX 16
#define RADAR_TX 17

// ================= OBJECTS =================
WiFiClient espClient;
PubSubClient mqtt(espClient);

TwoWire I2C_SCD40 = TwoWire(0);
TwoWire I2C_BH1750 = TwoWire(1);

SensirionI2cScd4x scd4x;
BH1750 lightMeter;

ld2410 radar;
HardwareSerial RadarSerial(2);

// ================= TIMING =================
unsigned long lastSCD40Read = 0;
unsigned long lastBH1750Read = 0;
unsigned long lastRadarRead = 0;

const unsigned long SCD40_INTERVAL = 5000;
const unsigned long BH1750_INTERVAL = 2000;
const unsigned long RADAR_INTERVAL = 1000;

// ================= PAYLOAD FORMAT =================
String makePayload(String value) {
  return "value=\"" + value + "\"";
}

// ================= WIFI CONNECT =================
void connectWiFi() {
  Serial.print("Connecting to WiFi");

  WiFi.begin(WIFI_SSID, WIFI_PASS);

  while (WiFi.status() != WL_CONNECTED) {
    delay(500);
    Serial.print(".");
  }

  Serial.println();
  Serial.println("WiFi connected");
  Serial.print("IP Address: ");
  Serial.println(WiFi.localIP());
}

// ================= MQTT CONNECT =================
void connectMQTT() {
  while (!mqtt.connected()) {
    Serial.print("Connecting to MQTT... ");

    if (mqtt.connect(DEVICE_ID)) {
      Serial.println("connected");
    } else {
      Serial.print("failed, rc=");
      Serial.println(mqtt.state());
      delay(2000);
    }
  }
}

// ================= SCD40 SETUP =================
void setupSCD40() {
  Serial.println("Starting SCD40...");

  I2C_SCD40.begin(SCD40_SDA, SCD40_SCL);

  scd4x.begin(I2C_SCD40, SCD41_I2C_ADDR_62);

  uint16_t error;
  char errorMessage[256];

  error = scd4x.stopPeriodicMeasurement();
  delay(500);

  error = scd4x.startPeriodicMeasurement();

  if (error) {
    Serial.print("SCD40 start error: ");
    errorToString(error, errorMessage, 256);
    Serial.println(errorMessage);
  } else {
    Serial.println("SCD40 measurement started");
  }
}

// ================= BH1750 SETUP =================
void setupBH1750() {
  Serial.println("Starting BH1750...");

  I2C_BH1750.begin(BH1750_SDA, BH1750_SCL);

  if (lightMeter.begin(BH1750::CONTINUOUS_HIGH_RES_MODE, 0x23, &I2C_BH1750)) {
    Serial.println("BH1750 started");
  } else {
    Serial.println("BH1750 not detected");
  }
}

// ================= RADAR SETUP =================
void setupRadar() {
  RadarSerial.begin(256000, SERIAL_8N1, RADAR_RX, RADAR_TX);
  delay(1000);

  Serial.println("Starting LD2410B...");

  if (radar.begin(RadarSerial)) {
    Serial.println("LD2410B connected successfully");
  } else {
    Serial.println("LD2410B not connected");
  }
}

// ================= READ SCD40 =================
void readSCD40() {
  uint16_t error;
  char errorMessage[256];

  bool dataReady = false;
  error = scd4x.getDataReadyStatus(dataReady);

  if (error) {
    Serial.print("SCD40 data ready error: ");
    errorToString(error, errorMessage, 256);
    Serial.println(errorMessage);
    return;
  }

  if (!dataReady) {
    Serial.println("SCD40 data not ready");
    return;
  }

  uint16_t co2 = 0;
  float temperature = 0.0;
  float humidity = 0.0;

  error = scd4x.readMeasurement(co2, temperature, humidity);

  if (error) {
    Serial.print("SCD40 read error: ");
    errorToString(error, errorMessage, 256);
    Serial.println(errorMessage);
    return;
  }

  if (co2 == 0) {
    Serial.println("Invalid SCD40 reading: CO2 is 0");
    return;
  }

  String co2Payload  = makePayload(String(co2));
  String tempPayload = makePayload(String(temperature, 2));
  String humPayload  = makePayload(String(humidity, 2));

  Serial.print("CO2: ");
  Serial.print(co2Payload);
  Serial.print(" | Temp: ");
  Serial.print(tempPayload);
  Serial.print(" | Humidity: ");
  Serial.println(humPayload);

  mqtt.publish(topic_co2.c_str(), co2Payload.c_str(), true);
  mqtt.publish(topic_temp.c_str(), tempPayload.c_str(), true);
  mqtt.publish(topic_hum.c_str(), humPayload.c_str(), true);
}

// ================= READ BH1750 =================
void readBH1750() {
  float lux = lightMeter.readLightLevel();

  if (lux < 0) {
    Serial.println("BH1750 read error");
    return;
  }

  String luxPayload = makePayload(String(lux, 2));

  Serial.print("Light: ");
  Serial.println(luxPayload);

  mqtt.publish(topic_lux.c_str(), luxPayload.c_str(), true);
}

// ================= READ RADAR =================
void readRadar() {
  radar.read();

  int presenceValue = 0;

  if (radar.isConnected()) {
    if (radar.presenceDetected() ||
        radar.movingTargetDetected() ||
        radar.stationaryTargetDetected()) {
      presenceValue = 1;
    }
  } else {
    Serial.println("Radar not connected");
  }

  String presencePayload = makePayload(String(presenceValue));

  Serial.print("Presence: ");
  Serial.println(presencePayload);

  mqtt.publish(topic_presence.c_str(), presencePayload.c_str(), true);
}

// ================= SETUP =================
void setup() {
  Serial.begin(115200);
  delay(1000);

  connectWiFi();

  mqtt.setServer(MQTT_SERVER, MQTT_PORT);

  setupSCD40();
  setupBH1750();
  setupRadar();

  Serial.println("System started");
}

// ================= LOOP =================
void loop() {
  if (!mqtt.connected()) {
    connectMQTT();
  }

  mqtt.loop();

  unsigned long currentMillis = millis();

  if (currentMillis - lastRadarRead >= RADAR_INTERVAL) {
    lastRadarRead = currentMillis;
    readRadar();
  }

  if (currentMillis - lastBH1750Read >= BH1750_INTERVAL) {
    lastBH1750Read = currentMillis;
    readBH1750();
  }

  if (currentMillis - lastSCD40Read >= SCD40_INTERVAL) {
    lastSCD40Read = currentMillis;
    readSCD40();
  }
}