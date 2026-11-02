#include <Arduino.h>

enum class LedState : uint8_t { Off, On };

struct Config {
    static constexpr uint8_t u8LedPin = 15;
    static constexpr uint32_t u32BlinkIntervalMs = 500;
};

class Led {
public:
    void init()
    {
        pinMode(Config::u8LedPin, OUTPUT);
        set(LedState::Off);
    }

    void set(LedState ledState)
    {
        digitalWrite(Config::u8LedPin, ledState == LedState::On ? HIGH : LOW);
        _ledState = ledState;
    }

    void poll(uint32_t u32Now)
    {
        if (u32Now - _u32LastToggle >= Config::u32BlinkIntervalMs) {
            _u32LastToggle = u32Now;
            set(_ledState == LedState::On ? LedState::Off : LedState::On);
        }
    }

private:
    LedState _ledState = LedState::Off;
    uint32_t _u32LastToggle = 0;
};

static Led &indicator()
{
    static Led ledIndicator;
    return ledIndicator;
}

void setup()
{
    indicator().init();
}

void loop()
{
    indicator().poll(millis());
}
