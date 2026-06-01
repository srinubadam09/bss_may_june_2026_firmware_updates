#include "all.h"
#include "bl0940Sensor.h"
#include "SoftwareSerial.h"

#if POWER_PROVIDER == POWER_PROVIDER_BL0940
#if DEBUG_BL0940_SOFTWARE_SERIAL
SoftwareSerial bl0940Serial(POWER_SOFT_SERIAL_RX, POWER_SOFT_SERIAL_TX); // RX and TX pins of ESP8266
char* states[] =  { "NO_ERROR", "TIMEOUT_ERR", "BADFRAME_ERR", "CRCFRAME_ERR", "READY", "COMM_ERROR" };
#endif
#define BL0940_SERIAL_PORT Serial
bl0940 myenergy;

double _powerCurrent() {
    static double prevValue = 0;
    double currentValue = myenergy.getCurrent();
    if (currentValue < 0) {
        return prevValue;
    }
    prevValue = currentValue;
    return currentValue;
}

double _powerVoltage() {
    static double prevValue = 0;
    double currentValue = myenergy.getVoltage();
    if (currentValue == 0) {
        
        Serial.flush();
        Serial.begin(4800);
    }
    else if (currentValue < 0) {
        return prevValue;
    }
        
    prevValue = currentValue;
    return currentValue;
}

double _powerActivePower() {
    static double prevValue = 0;
    double currentValue = myenergy.getActivePower();
    if(currentValue < 0){
        currentValue = -currentValue;
    }
  
    return currentValue;
}

double _powerApparentPower() {
    static double prevValue = 0;
    double currentValue = myenergy.getApparentPower();
    if (currentValue < 0) {
        return prevValue;
    }
    prevValue = currentValue;
    return currentValue;
}

double _powerReactivePower() {
    static double prevValue = 0;
    double currentValue = myenergy.getReactivePower();
    if (currentValue < 0) {
        return prevValue;
    }
    prevValue = currentValue;
    return currentValue;
}

double _powerPowerFactor() {
    static double prevValue = 0;
    double currentValue = _powerActivePower() / (_powerVoltage() * _powerCurrent());
    if (currentValue > 1) {
        return 1;
    }
    if (currentValue < 0) {
        return prevValue;
    }
    prevValue = currentValue;
    return currentValue;
}
double _powerPhaseAngle() {
    static double prevValue = 0;
    double currentValue = myenergy.getPhaseAngle();
    currentValue =  currentValue * 57.296;
    // if (currentValue < 0) {
    //     return prevValue;
    // }
    prevValue = currentValue;
    return currentValue;
}
double _powerEnergy() {
    static double prevValue = 0;
    double currentValue = myenergy.getEnergy();
    if (currentValue < 0) {
        return prevValue;
    }
    prevValue = currentValue;
    return currentValue;
}

void powerSetupBl0940(){
    double _shunt_resistance = getSetting("sr", BL0940_SHUNT_RESISTANCE).toDouble();
    #if DEBUG_BL0940_SOFTWARE_SERIAL
    bl0940Serial.begin(9600);
    #endif

    myenergy.setRMSUpdate(BL0940_RMS_REG_UPDATE_RATE_800MS);
    myenergy.setACFrequency(BL0940_AC_FREQ_50HZ);
    myenergy.writeModeRegister();

    myenergy.setResistance(_shunt_resistance);
    loopRegister(powerLoopBl0940);
}

void powerLoopBl0940()
{
    static uint32_t _powerlast = 0;

    if(millis() - _powerlast >= 1000){
        myenergy.readValues();
        // _power_newdata = true;

        #if DEBUG_BL0940_SOFTWARE_SERIAL
        bl0940Serial.println("\nACTIVE POWER = " + String(myenergy.getActivePower()));
        bl0940Serial.println("CURRENT = " + String(myenergy.getCurrent()));
        bl0940Serial.println("VOLTAGE = " + String(myenergy.getVoltage()));
        bl0940Serial.println("ENERGY = " + String(myenergy.getEnergy(myenergy.getEnergy())));
        bl0940Serial.println("TEMPERATURE = " + String(myenergy.getTemperature()));
        bl0940Serial.println("APPARANT POWER = " + String(myenergy.getApparentPower()));
        bl0940Serial.println("ENERGY DELTA = " + String(myenergy.getEnergyDelta()));
        bl0940Serial.println("PHASE ANGLE = " + String(myenergy.getPhaseAngle()));
        bl0940Serial.println("POWER FACTOR = " + String(myenergy.getPowerFactor(false)));
        bl0940Serial.println("REACTIVE POWER = " + String(myenergy.getReactivePower()));
        bl0940Serial.println("STATE = " + String(states[myenergy.getState()]));
        #endif
        
        // // delay(3000);
        _powerlast = millis();
        verifySystemStability(); //sometimes the Serial buffer creates problem, reset communication
    }

}

void verifySystemStability(){
    if(_powerCurrent()>10000){
        BL0940_SERIAL_PORT.begin(4800);
    }
}

#endif