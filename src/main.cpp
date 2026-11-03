#include <Arduino.h>

namespace config {
constexpr uint8_t _u8Drive = 48;
constexpr uint8_t _u8Contact = 16;
constexpr uint8_t _u8Samples = 10;
constexpr uint32_t _u32StableUs = 15000;
constexpr uint32_t _u32TimeoutUs = 250000;
constexpr uint32_t _u32RestUs = 400000;
}

namespace state {
portMUX_TYPE _muxContact = portMUX_INITIALIZER_UNLOCKED;
volatile uint32_t _u32EdgeAt = 0;
volatile uint32_t _u32EdgeSequence = 0;
}

void IRAM_ATTR contactEdge()
{
    portENTER_CRITICAL_ISR(&state::_muxContact);
    state::_u32EdgeAt = micros();
    ++state::_u32EdgeSequence;
    portEXIT_CRITICAL_ISR(&state::_muxContact);
}

static uint32_t contactSnapshot(uint32_t &u32EdgeAt)
{
    portENTER_CRITICAL(&state::_muxContact);
    const uint32_t u32Sequence = state::_u32EdgeSequence;
    u32EdgeAt = state::_u32EdgeAt;
    portEXIT_CRITICAL(&state::_muxContact);
    return u32Sequence;
}

void setup()
{
    Serial.begin(115200);
    pinMode(config::_u8Drive, OUTPUT);
    digitalWrite(config::_u8Drive, LOW);
    pinMode(config::_u8Contact, INPUT_PULLUP);
    attachInterrupt(digitalPinToInterrupt(config::_u8Contact), contactEdge, CHANGE);
}

void loop()
{
    static uint32_t u32ReadyAt = micros();
    static uint32_t u32StartedAt = 0;
    static uint32_t u32StartEdge = 0;
    static uint32_t u32Totals[2]{};
    static uint8_t u8Counts[2]{};
    static bool fDriving = false;
    static bool fWaiting = false;
    static bool fFinished = false;
    if (fFinished) {
        return;
    }

    uint32_t u32EdgeAt;
    const uint32_t u32Sequence = contactSnapshot(u32EdgeAt);
    const uint32_t u32Now = micros();
    if (!fWaiting) {
        if (u32Now - u32ReadyAt >= config::_u32RestUs) {
            fDriving = !fDriving;
            u32StartEdge = u32Sequence;
            u32StartedAt = micros();
            digitalWrite(config::_u8Drive, fDriving ? HIGH : LOW);
            fWaiting = true;
        }
        return;
    }

    const bool fContactClosed = digitalRead(config::_u8Contact) == LOW;
    const bool fAccepted = u32Sequence != u32StartEdge && fContactClosed == fDriving &&
                           u32EdgeAt - u32StartedAt < config::_u32TimeoutUs &&
                           u32Now - u32EdgeAt >= config::_u32StableUs;
    if (!fAccepted && u32Now - u32StartedAt < config::_u32TimeoutUs) {
        return;
    }

    const uint8_t u8Direction = fDriving ? 1 : 0;
    const char *pchDirection = fDriving ? "ON" : "OFF";
    if (fAccepted && u8Counts[u8Direction] < config::_u8Samples) {
        const uint32_t u32Elapsed = u32EdgeAt - u32StartedAt;
        u32Totals[u8Direction] += u32Elapsed;
        ++u8Counts[u8Direction];
        Serial.printf("%s %u: %lu us\n", pchDirection, unsigned(u8Counts[u8Direction]),
                      static_cast<unsigned long>(u32Elapsed));
    } else if (!fAccepted) {
        Serial.printf("%s timeout, retrying on the next cycle\n", pchDirection);
    }

    if (u8Counts[0] == config::_u8Samples && u8Counts[1] == config::_u8Samples) {
        digitalWrite(config::_u8Drive, LOW);
        Serial.printf("Mean ON: %.1f us; mean OFF: %.1f us\n",
                      double(u32Totals[1]) / config::_u8Samples, double(u32Totals[0]) / config::_u8Samples);
        fFinished = true;
    }
    u32ReadyAt = micros();
    fWaiting = false;
}
