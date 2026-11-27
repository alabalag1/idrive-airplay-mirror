// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto)
#ifndef MIRROR_INPUT_HPP
#define MIRROR_INPUT_HPP

// iPhone screen mirroring (AirPlay) input. A separate receiver process (airplay-mirrord, GPLv3, built from UxPlay's
// lib/) does discovery, pairing, FairPlay and decryption, and connects to 127.0.0.1:NBT_MIRROR_PORT (52791) for
// each mirroring session. Messages: [u8 type][u32 BE payload length][payload]
//   1 = stream size (u16 BE width, u16 BE height), 2 = Annex-B access unit (SPS/PPS inline before IDR frames),
//   3 = audio, PCM s16le 44100 Hz stereo (the receiver decodes the phone's AAC-ELD and applies the iPhone volume).
// Closing the connection ends the session. No input channel: AirPlay mirroring cannot be controlled from the car.
// Audio plays through a BrowserAudio of its own (audio/browser_audio.hpp: the browser source, in every NBT_AUDIO_MODE),
// started on the first audible block and stopped after kMirrorQuietMs of silence (MirrorAudioGate), so the source that
// pauses the radio is released while the iPhone is quiet. NBT_MIRROR_AUDIO=0 drops the audio.
// Android Auto has priority: no mirror session starts while it is connected, and a running one is dropped when
// Android Auto connects.

#include <stddef.h>
#include <stdint.h>

namespace nbt {

class VideoManager;

// Starts the listener thread and, if NBT_MIRROR_CMD (default /opt/aa/airplay-mirrord) exists, the receiver.
// busy() returns true while Android Auto owns the screen. NBT_MIRROR=0 turns all of it off.
bool startMirrorInput(VideoManager* video, bool (*busy)());
void stopMirrorReceiver();     // shutdown: SIGTERM to the receiver started above
bool mirrorActive();           // a mirroring session is feeding the decoder

// Mirror audio gate (see above). block() takes one PCM block: whether any sample is louder than the noise floor, and
// its length; returns whether the stream plays after it, *changed when it started or stopped with this block.
static const uint32_t kMirrorQuietMs = 2000;
class MirrorAudioGate {
public:
    MirrorAudioGate() : started_(false), quiet_ms_(0) {}
    static bool audible(const uint8_t* s16le, size_t n) {   // any sample over ~-66 dBFS (decoded silence is not exact 0)
        for (size_t i = 0; i + 1 < n; i += 2) {
            int v = (int16_t)(s16le[i] | (s16le[i + 1] << 8));
            if (v > 16 || v < -16) return true;
        }
        return false;
    }
    bool block(bool loud, uint32_t ms, bool* changed) {
        const bool was = started_;
        quiet_ms_ = loud ? 0 : quiet_ms_ + ms;
        if (loud) started_ = true;
        else if (started_ && quiet_ms_ >= kMirrorQuietMs) started_ = false;
        *changed = started_ != was;
        return started_;
    }
    bool started() const { return started_; }
    void reset() { started_ = false; quiet_ms_ = 0; }
private:
    bool started_;
    uint32_t quiet_ms_;
};

// Controller input while an iPhone mirroring picture is on screen (nbt-aad's knob handler): the iPhone takes no car
// input, so a key press (MENU, BACK, COM...), a tilt or a turn means the driver wants iDrive and the picture steps aside,
// like MENU leaving CarPlay; the iPhone Mirroring page's "Show iPhone screen" brings it back. Not the knob push: iDrive
// selects what is focused under the picture, usually that same "Show iPhone screen" row, which would show it again.
inline bool mirrorStepsAside(int kind, bool down, bool push, bool cancel) {
    return !cancel && (kind == 2 || (kind == 1 && down && !push));
}

// Byte length of the SPS / PPS NAL units (types 7, 8) at the start of an Annex-B access unit; 0 if it does not start
// with one, n if the whole unit is config. The mirror input posts them through postCodecConfig(), the way Android
// Auto delivers its codec config.
inline size_t leadingConfigLen(const uint8_t* d, size_t n) {
    size_t pos = 0;
    for (;;) {
        size_t sc = (pos + 4 <= n && d[pos] == 0 && d[pos + 1] == 0 && d[pos + 2] == 0 && d[pos + 3] == 1) ? 4
                  : (pos + 3 <= n && d[pos] == 0 && d[pos + 1] == 0 && d[pos + 2] == 1) ? 3 : 0;
        if (!sc || pos + sc >= n) return pos;
        int type = d[pos + sc] & 0x1F;
        if (type != 7 && type != 8) return pos;
        size_t next = pos + sc + 1;   // next start code ends this NAL
        while (next + 3 <= n && !(d[next] == 0 && d[next + 1] == 0 && d[next + 2] == 1)) ++next;
        if (next + 3 > n) return n;    // this config NAL runs to the end: the whole unit is config
        if (next > 0 && d[next - 1] == 0) --next;   // 4-byte start code
        pos = next;
    }
}

} // namespace nbt

#endif // MIRROR_INPUT_HPP
