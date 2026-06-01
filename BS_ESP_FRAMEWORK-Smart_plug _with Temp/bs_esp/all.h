#include "general.h"
#include "hardware.h"
#include "common.h"
#include "prototypes.h"
#include "hardware.h"
#include "default.h"
#include <AsyncMqttClient.h>
#include "version.h"
#include "ArduinoJson.h"
extern bool wifiConnecting;  // For web.ino access
extern bool wifiTestInProgress;
extern bool restartScheduled;
extern float _externalTemperature;

void temperatureSetup();
