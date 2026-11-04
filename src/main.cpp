#include <Arduino.h>

struct Blinker {
    Blinker(uint8_t u8Gpio, uint16_t u16Period) : u8Pin(u8Gpio), u16IntervalMs(u16Period) {}

    uint8_t u8Pin;
    uint16_t u16IntervalMs;
    uint32_t u32LastToggle = 0;
    bool fOn = false;
};

namespace state {
Blinker _blinkerLeds[] = {{4, 200}, {5, 500}, {6, 1000}};
}

void setup()
{
    for (Blinker &blinkerLed : state::_blinkerLeds) {
        pinMode(blinkerLed.u8Pin, OUTPUT);
        digitalWrite(blinkerLed.u8Pin, LOW);
        blinkerLed.u32LastToggle = millis();
    }
}

void loop()
{
    const uint32_t u32Now = millis();
    for (Blinker &blinkerLed : state::_blinkerLeds) {
        const uint32_t u32Intervals = (u32Now - blinkerLed.u32LastToggle) / blinkerLed.u16IntervalMs;
        if (u32Intervals != 0) {
            blinkerLed.u32LastToggle += u32Intervals * blinkerLed.u16IntervalMs;
            blinkerLed.fOn ^= (u32Intervals & 1U) != 0;
            digitalWrite(blinkerLed.u8Pin, blinkerLed.fOn ? HIGH : LOW);
        }
    }
}
