#include <Arduino.h>

struct Button {
    explicit Button(uint8_t u8Gpio) : u8Pin(u8Gpio) {}

    uint8_t u8Pin;
    bool fRaw = false;
    bool fPressed = false;
    uint32_t u32ChangedAt = 0;

    bool update(uint32_t u32Now)
    {
        const bool fReading = digitalRead(u8Pin) == LOW;
        if (fReading != fRaw) {
            fRaw = fReading;
            u32ChangedAt = u32Now;
        }
        if (fRaw == fPressed || u32Now - u32ChangedAt < 25) {
            return false;
        }
        fPressed = fRaw;
        return fPressed;
    }
};

namespace state {
constexpr uint8_t _u8LedFirst = 15;
constexpr uint8_t _u8LedSecond = 16;
Button _buttonExternal{47};
Button _buttonBoot{0};
uint32_t _u32LastChange = 0;
bool _fAlternate = false;
bool _fPhase = true;
}

static void showLeds()
{
    digitalWrite(state::_u8LedFirst, state::_fPhase ? HIGH : LOW);
    digitalWrite(state::_u8LedSecond, state::_fPhase != state::_fAlternate ? HIGH : LOW);
}

void setup()
{
    pinMode(state::_u8LedFirst, OUTPUT);
    pinMode(state::_u8LedSecond, OUTPUT);
    pinMode(state::_buttonExternal.u8Pin, INPUT_PULLUP);
    pinMode(state::_buttonBoot.u8Pin, INPUT);
    state::_u32LastChange = millis();
    showLeds();
}

void loop()
{
    const uint32_t u32Now = millis();
    const bool fExternal = state::_buttonExternal.update(u32Now);
    const bool fBoot = state::_buttonBoot.update(u32Now);
    if (fExternal || fBoot) {
        state::_fAlternate = fBoot;
        state::_fPhase = true;
        state::_u32LastChange = u32Now;
        showLeds();
    }
    const uint32_t u32Interval = state::_fAlternate ? 1000U : 200U;
    if (u32Now - state::_u32LastChange >= u32Interval) {
        state::_u32LastChange = u32Now;
        state::_fPhase = !state::_fPhase;
        showLeds();
    }
}
