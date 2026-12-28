// DarkIce - SPDX-License-Identifier: GPL-3.0-or-later
#ifndef DARKICE_STDIN_SOURCE_H
#define DARKICE_STDIN_SOURCE_H

#include "AudioSource.h"

// Raw signed little-endian PCM. The caller retains ownership of fd 0.
class StdinSource final : public AudioSource {
    // A second reader cannot safely share the stream and partial frame.
    using AudioSource::operator=;
    StdinSource(const StdinSource &) = delete;
    StdinSource &operator=(const StdinSource &) = delete;

    bool opened = false;
    unsigned char tail[6]; // At most one incomplete 24-bit stereo frame.
    unsigned int pending = 0;

public:
    StdinSource(int rate, int bits, int channels);
    bool open() override;
    bool isOpen() const noexcept override { return opened; }
    bool canRead(unsigned int, unsigned int) override { return opened; }
    unsigned int read(void *buffer, unsigned int length) override;
    void close() override { opened = false; pending = 0; }
};

#endif
