#include <Arduino.h>
#include <TFT_eSPI.h>
#include "DFPlayerMini.h"

// ---------------- pins ----------------
#define PIN_POWER_ON 15   // T-Display S3: must be HIGH or display loses power on battery
#define PIN_BTN_NEXT 14   // KEY button  : press = next (random), hold = volume up
#define PIN_BTN_PREV 0    // BOOT button : press = restart / previous, hold = volume down

#define DF_TX_PIN 1       // ESP transmits here -> DFPlayer RX
#define DF_RX_PIN 2       // ESP receives here  <- DFPlayer TX

DFPlayerMini player;
TFT_eSPI tft;
TFT_eSprite spr(&tft);    // draw off-screen, push in one go -> no flicker

// ---------------- player state ----------------
uint16_t totalTracks = 0;
uint16_t currentTrack = 0;
uint8_t volumeLevel = 15;

// shuffle history so "previous" works even in random mode
uint16_t history[16];
uint8_t historyLen = 0;

// prev-button behaviour: first press restarts the song, presses after
// that (within this window) really go back
const uint32_t PREV_WINDOW_MS = 3000;
uint32_t lastPrevPressMs = 0;
bool prevArmed = false;

// the module reports "track finished" twice per track -- remember the
// last one so we can ignore the duplicate
uint16_t lastFinishTrack = 0;
uint32_t lastFinishMs = 0;

// ---------------- buttons ----------------
struct Button {
    static const uint32_t DEBOUNCE_MS = 30;
    static const uint32_t HOLD_MS = 450;   // held longer than this = volume mode
    static const uint32_t REPEAT_MS = 150; // volume step rate while held

    enum Event : uint8_t { NONE, SHORT_PRESS, HOLD_TICK };

    uint8_t pin;
    bool stable = false;      // debounced "is pressed" state
    bool lastRaw = false;
    uint32_t lastChange = 0;
    uint32_t pressStart = 0;
    uint32_t lastRepeat = 0;
    bool holdFired = false;   // this press became a hold, don't count the release

    void begin(uint8_t p) {
        pin = p;
        pinMode(pin, INPUT_PULLUP); // both buttons pull the pin to GND
    }

    Event poll() {
        bool raw = digitalRead(pin) == LOW;
        uint32_t now = millis();

        if (raw != lastRaw) {
            lastRaw = raw;
            lastChange = now;
        }
        if (now - lastChange >= DEBOUNCE_MS && raw != stable) {
            stable = raw;
            if (stable) {
                pressStart = now;
                holdFired = false;
            } else if (!holdFired) {
                return SHORT_PRESS; // released before it became a hold
            }
        }
        if (stable && now - pressStart >= HOLD_MS) {
            if (!holdFired || now - lastRepeat >= REPEAT_MS) {
                holdFired = true;
                lastRepeat = now;
                return HOLD_TICK;
            }
        }
        return NONE;
    }
};

Button btnNext;
Button btnPrev;

// ---------------- display ----------------
void drawUI() {
    spr.fillSprite(TFT_BLACK);

    spr.setTextDatum(TC_DATUM);
    spr.setTextColor(TFT_CYAN, TFT_BLACK);
    spr.drawString("MINI MUSIC PLAYER", 160, 6, 2);
    spr.drawFastHLine(10, 26, 300, TFT_DARKGREY);

    if (totalTracks == 0) {
        spr.setTextColor(TFT_RED, TFT_BLACK);
        spr.drawString("NO SD CARD", 160, 70, 4);
    } else {
        // big "current / total"
        char buf[24];
        snprintf(buf, sizeof(buf), "%u / %u", currentTrack, totalTracks);
        spr.setTextColor(TFT_WHITE, TFT_BLACK);
        spr.drawString(buf, 160, 42, 6);

        spr.setTextColor(TFT_GREENYELLOW, TFT_BLACK);
        spr.drawString("SHUFFLE", 160, 96, 2);
    }

    // volume bar along the bottom
    const int barX = 60, barY = 138, barW = 200, barH = 14;
    spr.setTextDatum(ML_DATUM);
    spr.setTextColor(TFT_SILVER, TFT_BLACK);
    spr.drawString("VOL", 20, barY + barH / 2, 2);

    spr.drawRect(barX, barY, barW, barH, TFT_SILVER);
    int fillW = (barW - 4) * volumeLevel / 30;
    if (fillW > 0) spr.fillRect(barX + 2, barY + 2, fillW, barH - 4, TFT_ORANGE);

    char volBuf[8];
    snprintf(volBuf, sizeof(volBuf), "%u", volumeLevel);
    spr.drawString(volBuf, barX + barW + 12, barY + barH / 2, 2);

    spr.pushSprite(0, 0);
}

// ---------------- playback logic ----------------
uint16_t pickRandomTrack() {
    if (totalTracks <= 1) return 1;
    uint16_t t;
    do {
        t = (esp_random() % totalTracks) + 1;
    } while (t == currentTrack); // avoid playing the same song twice in a row
    return t;
}

void playTrack(uint16_t track) {
    player.play(track);
    currentTrack = track;
    drawUI();
}

void playNextRandom() {
    if (totalTracks == 0) return;

    // remember where we were so "previous" can find its way back
    if (currentTrack != 0) {
        if (historyLen == sizeof(history) / sizeof(history[0])) {
            memmove(history, history + 1, (historyLen - 1) * sizeof(history[0]));
            historyLen--;
        }
        history[historyLen++] = currentTrack;
    }
    playTrack(pickRandomTrack());
}

void handlePrevPress() {
    if (totalTracks == 0) return;
    uint32_t now = millis();

    if (prevArmed && now - lastPrevPressMs < PREV_WINDOW_MS) {
        // second (third, ...) press: really go back
        if (historyLen > 0) {
            playTrack(history[--historyLen]);
        } else {
            playTrack(currentTrack); // nothing to go back to, restart again
        }
    } else {
        // first press: restart the current song from the beginning
        playTrack(currentTrack);
        prevArmed = true;
    }
    lastPrevPressMs = now;
}

void changeVolume(int8_t delta) {
    int8_t v = (int8_t)volumeLevel + delta;
    if (v < 0) v = 0;
    if (v > 30) v = 30;
    if (v == (int8_t)volumeLevel) return;
    volumeLevel = v;
    player.volume(volumeLevel);
    drawUI();
}

// ---------------- setup / loop ----------------
void setup() {
    pinMode(PIN_POWER_ON, OUTPUT);
    digitalWrite(PIN_POWER_ON, HIGH);

    Serial.begin(115200);   // USB log to your computer

    btnNext.begin(PIN_BTN_NEXT);
    btnPrev.begin(PIN_BTN_PREV);

    tft.init();
    tft.setRotation(1);     // landscape, 320x170
    spr.createSprite(320, 170);
    drawUI();               // shows "NO SD CARD" until the module answers

    Serial1.begin(9600, SERIAL_8N1, DF_RX_PIN, DF_TX_PIN);  // DFPlayer port
    player.begin(Serial1);

    delay(1000);            // let the module boot

    // ask how many songs are on the card; retry a few times because the
    // module can take a while to index the SD card after power-up
    for (int i = 0; i < 10 && totalTracks == 0; i++) {
        int32_t n = player.queryTotalTracks(300);
        if (n > 0) {
            totalTracks = (uint16_t)n;
        } else {
            delay(300);
        }
    }
    Serial.printf("total tracks: %u\n", totalTracks);

    player.volume(volumeLevel);
    playNextRandom();       // shuffle is the default mode
}

void loop() {
    // ---- buttons ----
    switch (btnNext.poll()) {
        case Button::SHORT_PRESS: playNextRandom(); break;
        case Button::HOLD_TICK:   changeVolume(+1); break;
        default: break;
    }
    switch (btnPrev.poll()) {
        case Button::SHORT_PRESS: handlePrevPress(); break;
        case Button::HOLD_TICK:   changeVolume(-1); break;
        default: break;
    }

    // disarm the prev button once the double-press window has passed
    if (prevArmed && millis() - lastPrevPressMs >= PREV_WINDOW_MS) {
        prevArmed = false;
    }

    // ---- messages from the DFPlayer ----
    if (player.available()) {
        uint8_t cmd = player.getCommand();
        uint16_t param = player.getParameter();

        switch (cmd) {
            case DFPlayerMini::EVT_SD_FINISHED:
                // the module reports each finished track twice
                if (param == lastFinishTrack && millis() - lastFinishMs < 800) break;
                lastFinishTrack = param;
                lastFinishMs = millis();
                Serial.printf("track %u finished\n", param);
                playNextRandom();
                break;

            case DFPlayerMini::EVT_MEDIA_INSERTED:
                Serial.println("SD card inserted");
                delay(500); // give it a moment to index the card
                {
                    int32_t n = player.queryTotalTracks(500);
                    totalTracks = (n > 0) ? (uint16_t)n : 0;
                }
                currentTrack = 0;
                historyLen = 0;
                playNextRandom();
                break;

            case DFPlayerMini::EVT_MEDIA_REMOVED:
                Serial.println("SD card removed");
                totalTracks = 0;
                currentTrack = 0;
                historyLen = 0;
                drawUI();
                break;

            case DFPlayerMini::EVT_ERROR:
                Serial.printf("DFPlayer error: %u\n", param);
                break;

            default:
                Serial.printf("DFPlayer msg cmd=0x%02X param=%u\n", cmd, param);
                break;
        }
    }
}
