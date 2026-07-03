#ifndef DFLAYER_MINI_H
#define DFLAYER_MINI_H

#include <Arduino.h>

class DFPlayerMini {
public:
    // Events the module pushes to us on its own (read them with
    // available() + getCommand()/getParameter()).
    static const uint8_t EVT_MEDIA_INSERTED = 0x3A; // SD card plugged in
    static const uint8_t EVT_MEDIA_REMOVED  = 0x3B; // SD card pulled out
    static const uint8_t EVT_USB_FINISHED   = 0x3C; // track on USB finished
    static const uint8_t EVT_SD_FINISHED    = 0x3D; // track on SD finished (param = track number)
    static const uint8_t EVT_ONLINE         = 0x3F; // module finished booting
    static const uint8_t EVT_ERROR          = 0x40; // something went wrong (param = error code)
    static const uint8_t EVT_ACK            = 0x41; // command acknowledged

    void begin(Stream &stream);

    // ---- control commands (fire and forget) ----
    void play(uint16_t track);    // play file number N on the SD card
    void next();
    void previous();
    void pause();
    void resume();
    void stop();
    void volume(uint8_t level);   // 0..30
    void volumeUp();
    void volumeDown();
    void reset();                 // module reboots, takes ~1-2 s

    // ---- queries: send a request, wait for the answer, -1 on timeout ----
    int32_t queryStatus(uint32_t timeoutMs = 200);       // 1 = playing, 0 = stopped/paused
    int32_t queryVolume(uint32_t timeoutMs = 200);
    int32_t queryTotalTracks(uint32_t timeoutMs = 200);  // number of files on the SD card
    int32_t queryCurrentTrack(uint32_t timeoutMs = 200);

    // ---- receiving ----
    bool available();             // true when a valid frame has been parsed
    uint8_t getCommand();
    uint16_t getParameter();

    static void encodeFrame(uint8_t cmd, uint16_t param, uint8_t out[10]);
    static uint16_t checksum(const uint8_t *frame);

private:
    void sendCommand(uint8_t cmd, uint16_t param);
    int32_t query(uint8_t cmd, uint32_t timeoutMs);
    bool readFrame();             // pull bytes from the stream, true when a frame completes

    Stream *_stream = nullptr;
    uint32_t _lastSendMs = 0;     // to space commands apart (module drops back-to-back frames)

    uint8_t _rxBuffer[10];
    uint8_t _rxIndex = 0;
    uint8_t _receivedCmd = 0;
    uint16_t _receivedParam = 0;

    // One-slot stash: if an event arrives while we are waiting for a query
    // answer, keep it here so the main loop still sees it.
    bool _stashedFrame = false;
    uint8_t _stashedCmd = 0;
    uint16_t _stashedParam = 0;
};

#endif
