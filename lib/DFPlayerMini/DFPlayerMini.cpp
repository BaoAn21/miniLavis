#include "DFPlayerMini.h"

void DFPlayerMini::begin(Stream &stream) {
    _stream = &stream;
}

void DFPlayerMini::sendCommand(uint8_t cmd, uint16_t param) {
    if (_stream == nullptr) return;

    // The module silently drops frames that arrive back-to-back,
    // so keep at least 30 ms between two commands.
    uint32_t sinceLast = millis() - _lastSendMs;
    if (sinceLast < 30) delay(30 - sinceLast);

    uint8_t frame[10];
    encodeFrame(cmd, param, frame);
    _stream->write(frame, 10);
    _lastSendMs = millis();
}

// ---------------- control commands ----------------

void DFPlayerMini::play(uint16_t track) { sendCommand(0x03, track); }
void DFPlayerMini::next()               { sendCommand(0x01, 0); }
void DFPlayerMini::previous()           { sendCommand(0x02, 0); }
void DFPlayerMini::pause()              { sendCommand(0x0E, 0); }
void DFPlayerMini::resume()             { sendCommand(0x0D, 0); }
void DFPlayerMini::stop()               { sendCommand(0x16, 0); }
void DFPlayerMini::volumeUp()           { sendCommand(0x04, 0); }
void DFPlayerMini::volumeDown()         { sendCommand(0x05, 0); }
void DFPlayerMini::reset()              { sendCommand(0x0C, 0); }

void DFPlayerMini::volume(uint8_t level) {
    if (level > 30) level = 30;       // clamp -- module only understands 0..30
    sendCommand(0x06, level);
}

// ---------------- queries ----------------

int32_t DFPlayerMini::queryStatus(uint32_t timeoutMs)       { return query(0x42, timeoutMs); }
int32_t DFPlayerMini::queryVolume(uint32_t timeoutMs)       { return query(0x43, timeoutMs); }
int32_t DFPlayerMini::queryTotalTracks(uint32_t timeoutMs)  { return query(0x48, timeoutMs); }
int32_t DFPlayerMini::queryCurrentTrack(uint32_t timeoutMs) { return query(0x4C, timeoutMs); }

int32_t DFPlayerMini::query(uint8_t cmd, uint32_t timeoutMs) {
    sendCommand(cmd, 0);

    uint32_t start = millis();
    while (millis() - start < timeoutMs) {
        if (readFrame()) {
            // The answer to a query carries the same command byte we sent.
            if (_receivedCmd == cmd) return _receivedParam;

            // Not our answer -- an event slipped in while we were waiting.
            // Stash it so the main loop still gets to see it via available().
            _stashedFrame = true;
            _stashedCmd = _receivedCmd;
            _stashedParam = _receivedParam;
        }
    }
    return -1; // no answer in time
}

// ---------------- frame encoding ----------------

uint16_t DFPlayerMini::checksum(const uint8_t *frame) {
    uint16_t sum = 0;
    for (uint8_t i = 1; i < 7; i++) {
        sum += frame[i];
    }
    return -sum;
}

void DFPlayerMini::encodeFrame(uint8_t cmd, uint16_t param, uint8_t out[10]) {
    out[0] = 0x7E;
    out[1] = 0xFF;
    out[2] = 0x06;                    // length (always 6)
    out[3] = cmd;                     // the command
    out[4] = 0x00;                    // ack -- 0 = don't send an ACK frame back
    out[5] = (uint8_t)(param >> 8);   // param high byte
    out[6] = (uint8_t)(param & 0xFF); // param low byte

    uint16_t ck = checksum(out);

    out[7] = (uint8_t)(ck >> 8);      // checksum high byte
    out[8] = (uint8_t)(ck & 0xFF);    // checksum low byte
    out[9] = 0xEF;
}

// ---------------- receiving ----------------

bool DFPlayerMini::available() {
    // Deliver a stashed event first (one that arrived during a query).
    if (_stashedFrame) {
        _stashedFrame = false;
        _receivedCmd = _stashedCmd;
        _receivedParam = _stashedParam;
        return true;
    }
    return readFrame();
}

bool DFPlayerMini::readFrame() {
    if (_stream == nullptr) return false;

    while (_stream->available()) {
        uint8_t b = _stream->read();

        // Wait for the start byte before collecting anything. Note we only
        // sync on 0x7E at position 0 -- a 0x7E appearing inside a frame
        // (e.g. in the checksum) must NOT reset the parser.
        if (_rxIndex == 0 && b != 0x7E) continue;

        // Byte 1 must be the version byte 0xFF, otherwise that 0x7E was
        // not really the start of a frame.
        if (_rxIndex == 1 && b != 0xFF) {
            _rxIndex = (b == 0x7E) ? 1 : 0; // maybe THIS byte is the real start
            continue;
        }

        _rxBuffer[_rxIndex++] = b;

        if (_rxIndex == 10) {
            _rxIndex = 0; // ready for the next frame either way

            if (_rxBuffer[9] != 0xEF) continue; // bad end byte, drop it

            uint16_t calcCheck = checksum(_rxBuffer);
            uint16_t rxCheck = ((uint16_t)_rxBuffer[7] << 8) | _rxBuffer[8];

            if (calcCheck == rxCheck) {
                _receivedCmd = _rxBuffer[3];
                _receivedParam = ((uint16_t)_rxBuffer[5] << 8) | _rxBuffer[6];
                return true; // one valid frame parsed
            }
        }
    }
    return false;
}

uint8_t DFPlayerMini::getCommand() {
    return _receivedCmd;
}

uint16_t DFPlayerMini::getParameter() {
    return _receivedParam;
}
