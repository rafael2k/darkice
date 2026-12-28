// DarkIce - SPDX-License-Identifier: GPL-3.0-or-later
#include "StdinSource.h"
#include "Exception.h"
#include "Util.h"
#include <algorithm>
#include <cerrno>
#include <cstring>
#include <fcntl.h>
#include <poll.h>
#include <unistd.h>

StdinSource::StdinSource(int rate, int bits, int channels)
    : AudioSource(rate, bits, channels)
{
    if (rate <= 0 || (bits != 16 && bits != 24) || (channels != 1 && channels != 2))
        throw Exception(__FILE__, __LINE__,
                        "stdin requires a positive sample rate and 16- or 24-bit mono or stereo PCM");
}

bool StdinSource::open()
{
    if (opened) return false;
    int flags = fcntl(STDIN_FILENO, F_GETFL);
    if (flags < 0 || (flags & O_ACCMODE) == O_WRONLY)
        throw Exception(__FILE__, __LINE__, "stdin is not readable");
    opened = true;
    return true;
}

unsigned int StdinSource::read(void *buffer, unsigned int length)
{
    const unsigned int frame = getSampleSize();
    length -= length % frame;
    if (!opened || !length) return 0;
    auto *pcm = static_cast<unsigned char *>(buffer);
    std::memcpy(pcm, tail, pending);
    unsigned int count = pending;
    while (count < frame) {
        // A quiet pipe is not EOF. Bound the wait even if a worker thread
        // receives the stop signal, and drain queued data on POLLHUP.
        if (Util::stopRequested()) return 0;
        pollfd input = {STDIN_FILENO, POLLIN, 0};
        int ready = poll(&input, 1, 100);
        if (!ready || (ready < 0 && errno == EINTR)) continue;
        if (ready < 0) throw Exception(__FILE__, __LINE__, "poll stdin", errno);
        ssize_t n = ::read(STDIN_FILENO, pcm + count, length - count);
        if (n < 0 && (errno == EINTR || errno == EAGAIN)) continue;
        if (n < 0) throw Exception(__FILE__, __LINE__, "read stdin", errno);
        if (!n) {
            if (count) throw Exception(__FILE__, __LINE__, "incomplete PCM frame at end of stdin");
            return 0;
        }
        count += n;
    }
    pending = count % frame;
    count -= pending;
    std::memcpy(tail, pcm + count, pending);
#ifdef WORDS_BIGENDIAN
    // Encoders consume native 16-bit integers and packed little-endian 24-bit PCM.
    if (getBitsPerSample() == 16)
        for (unsigned int i = 0; i < count; i += 2) std::swap(pcm[i], pcm[i+1]);
#endif
    return count;
}
