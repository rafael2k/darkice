// Simulate a USB device disappearing during an active capture session.
#include "AlsaDspSource.h"
#include "Util.h"
#include <cerrno>
#include <cstring>
#include <unistd.h>

class Unplugged : public AlsaDspSource {
public:
    unsigned int attempts = 0;
    bool stopOnRetry = false;
    Unplugged() : AlsaDspSource("null", 48000, 24, 2) {}
    bool open() override {
        if (++attempts == 2) {
            if (stopOnRetry) Util::requestStop();
            return false; // still unplugged on first retry
        }
        return AlsaDspSource::open();
    }
    snd_pcm_sframes_t readFrames(void *data, snd_pcm_uframes_t frames) override {
        if (attempts == 1) return -ENODEV;
        memset(data, 0x55, frames * 8);
        return frames;
    }
};

int main() {
    int events[2];
    if (pipe(events)) return 1;
    Util::setStatusFd(events[1]);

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
        return 1;
    } catch (const Exception &) {
        if (failFast.attempts != 1 || failFast.isOpen()) return 1;
    }

    Unplugged stopping;
    stopping.stopOnRetry = true;
    stopping.configureInput("S24_LE", true);
    if (!stopping.open() || stopping.read(data, sizeof(data)) != 0 ||
        stopping.attempts != 2 || stopping.isOpen()) return 1;
    close(events[1]);
    const char expected[] = "input-retrying\ninput-ready\ninput-retrying\n";
    char received[sizeof(expected)] = {};
    ssize_t count = read(events[0], received, sizeof(received));
    close(events[0]);
    return count == sizeof(expected) - 1 && !strcmp(received, expected) ? 0 : 1;
}
