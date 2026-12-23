// Simulate a USB device disappearing during an active capture session.
#include "AlsaDspSource.h"
#include <cerrno>
#include <cstring>

class Unplugged : public AlsaDspSource {
public:
    unsigned int attempts = 0;
    Unplugged() : AlsaDspSource("null", 48000, 24, 2) {}
    bool open() override {
        if (++attempts == 2) return false; // still unplugged on first retry
        return AlsaDspSource::open();
    }
    snd_pcm_sframes_t readFrames(void *data, snd_pcm_uframes_t frames) override {
        if (attempts == 1) return -ENODEV;
        memset(data, 0x55, frames * 8);
        return frames;
    }
};

int main() {
    unsigned char data[6] = {};
    Unplugged device;
    device.configureInput("S24_LE", true);
    if (!device.open() || device.read(data, sizeof(data)) != sizeof(data) ||
        device.attempts != 3 || data[5] != 0x55) return 1;

    Unplugged failFast;
    failFast.configureInput("S24_LE", false);
    if (!failFast.open()) return 1;
    try {
        failFast.read(data, sizeof(data));
    } catch (const Exception &) {
        return failFast.attempts == 1 && !failFast.isOpen() ? 0 : 1;
    }
    return 1;
}
