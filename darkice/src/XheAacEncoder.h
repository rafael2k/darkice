// SPDX-License-Identifier: GPL-3.0-or-later
#ifndef XHE_AAC_ENCODER_H
#define XHE_AAC_ENCODER_H

#include <vector>
#include <fdk-xhe-aac/xHEAACEnc.h>

#include "Ref.h"
#include "AudioEncoder.h"
#include "Reporter.h"

/**
 * Encode 16-bit mono or stereo PCM as xHE-AAC in LOAS/LATM.
 * The encoder uses the input rate and channel count. Buffer sizes requested
 * by FDK count interleaved samples across all channels.
 */
class XheAacEncoder : public AudioEncoder, public virtual Reporter
{
    private:
        bool restartOnCut() const override { return true; }
        IIS_XHEAACENC_INSTANCE_HANDLE handle;
        float liveLoudness;
        std::vector<float> samples;
        unsigned int filled;
        bool started;

        void nextFrame();
        void encode(const float *pcm, int count);
        void release();

        using AudioEncoder::operator=;
        XheAacEncoder(const XheAacEncoder &) = delete;
        XheAacEncoder &operator=(const XheAacEncoder &) = delete;

    public:
        XheAacEncoder(Sink *sink, const AudioSource *source, BitrateMode mode,
                      unsigned int bitrate, unsigned int sampleRate,
                      unsigned int channel, float liveLoudness);
        ~XheAacEncoder() override;

        bool isRunning() const throw() override { return isOpen(); }
        bool start() override { return open(); }
        void stop() override { close(); }

        bool open() override;
        bool isOpen() const throw() override { return handle != nullptr; }
        bool canWrite(unsigned int, unsigned int) override { return isOpen(); }
        unsigned int write(const void *buf, unsigned int len) override;
        void flush() override;
        void close() override;
};

#endif
