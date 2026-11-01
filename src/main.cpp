#include <Arduino.h>
#include <math.h>

namespace config {
constexpr uint8_t _u8AdcPin = 4;
constexpr uint32_t _u32IntervalMs = 100;
constexpr float _fltFullScaleMv = 3100.0f;
constexpr float _fltFullScaleRaw = 4095.0f;
}

void setup()
{
    Serial.begin(115200);
    analogReadResolution(12);
    analogSetPinAttenuation(config::_u8AdcPin, ADC_11db);
    Serial.println("RAW\tU_manual(mV)\tU_cali(mV)\tError(%)");
}

void loop()
{
    static uint32_t u32Last = millis();
    const uint32_t u32Now = millis();
    if (u32Now - u32Last < config::_u32IntervalMs) {
        return;
    }
    u32Last = u32Now;
    const uint16_t u16Raw = analogRead(config::_u8AdcPin);
    const uint32_t u32Calibrated = analogReadMilliVolts(config::_u8AdcPin);
    const float fltManual = u16Raw * config::_fltFullScaleMv / config::_fltFullScaleRaw;
    Serial.printf("%u\t%.1f\t%lu\t", unsigned(u16Raw), fltManual,
                  static_cast<unsigned long>(u32Calibrated));
    if (u32Calibrated != 0) {
        Serial.printf("%.2f\n", 100.0f * fabsf(fltManual - u32Calibrated) / u32Calibrated);
    } else {
        Serial.println("n/a");
    }
}
