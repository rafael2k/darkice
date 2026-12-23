// SPDX-License-Identifier: GPL-3.0-or-later
#ifdef HAVE_CONFIG_H
#include "config.h"
#endif

#ifdef HAVE_FDKXHEAAC_LIB

#include <algorithm>
#include <climits>
#include <cstdint>

#include "XheAacEncoder.h"

namespace {
void check(IIS_XHEAACENC_RETURN_CODE result, const char *operation)
{
    if (result >= IIS_XHEAACENC_ERROR_FIRST ||
        result == IIS_XHEAACENC_WARNING_INVALID_CONFIG) {
        throw Exception(__FILE__, __LINE__, "xHE-AAC failed to ", operation, result);
    }
}

struct Configuration {
    IIS_XHEAACENC_CONFIG_INSTANCE_HANDLE config = nullptr;

    ~Configuration()
    {
        if (config) IIS_xHEAACEnc_Config_Delete(config);
    }

    void set(IIS_XHEAACENC_PARAMETER parameter, int value)
    {
        check(IIS_xHEAACEnc_Config_AddParamValueInt(config, parameter, value),
              "set encoder parameter");
    }
};
}

XheAacEncoder::XheAacEncoder(Sink *sink, const AudioSource *source, BitrateMode mode,
                             unsigned int bitrate, unsigned int sampleRate,
                             unsigned int channel, float loudness)
    : AudioEncoder(sink, source, mode, bitrate, 0, sampleRate, channel),
      handle(nullptr), liveLoudness(loudness), filled(0), started(false)
{
    if (mode != cbr || !bitrate || bitrate > INT_MAX / 1000) {
        throw Exception(__FILE__, __LINE__, "xHE-AAC requires CBR and a positive bitrate");
    }
    if (getInBitsPerSample() != 16 || (getInChannel() != 1 && getInChannel() != 2)) {
        throw Exception(__FILE__, __LINE__, "xHE-AAC requires 16-bit mono or stereo input");
    }
    if (getInSampleRate() != getOutSampleRate() || getInChannel() != getOutChannel()) {
        throw Exception(__FILE__, __LINE__, "xHE-AAC sampleRate and channel must match input");
    }
    if (!(loudness >= -31 && loudness <= -10)) {
        throw Exception(__FILE__, __LINE__, "xHE-AAC liveLoudness must be -31 to -10 LUFS");
    }
}

XheAacEncoder::~XheAacEncoder()
{
    try {
        close();
    } catch (const Exception &e) {
        reportEvent(1, "Error closing xHE-AAC encoder", e.getDescription());
    }
}

bool XheAacEncoder::open()
{
    if (isOpen()) close();

    Configuration settings;
    check(IIS_xHEAACEnc_Config_Open(&settings.config, getInSampleRate(),
              getInChannel() == 1 ? IIS_XHEAACENC_CHANNELCONFIG_MONO
                                  : IIS_XHEAACENC_CHANNELCONFIG_STEREO),
          "configure input");
    settings.set(IIS_XHEAACENC_PARAMETER_BITRATE, getOutBitrate() * 1000);
    settings.set(IIS_XHEAACENC_PARAMETER_BITRATEMODE, IIS_XHEAACENC_BITRATEMODE_CBR);
    settings.set(IIS_XHEAACENC_PARAMETER_AOT, IIS_XHEAACENC_AOT_USAC);
    settings.set(IIS_XHEAACENC_PARAMETER_TRANSPORTFORMAT, IIS_XHEAACENC_TRANSPORTFORMAT_LATMLOAS);
    settings.set(IIS_XHEAACENC_PARAMETER_STREAMID, 0);
    // Repeat configuration and preroll for listeners joining a live stream.
    settings.set(IIS_XHEAACENC_PARAMETER_RAP_OCCURRENCE, IIS_XHEAACENC_RAP_OCCURRENCE_CONSTANT_INTERVAL);
    settings.set(IIS_XHEAACENC_PARAMETER_RAP_INTERVAL_MS, 1000);
    check(IIS_xHEAACEnc_Config_AddParamValueFloat(settings.config,
              IIS_XHEAACENC_PARAMETER_LIVE_LOUDNESS_LEVEL, liveLoudness),
          "set live loudness");
    check(IIS_xHEAACEnc_Config_Finalize(settings.config), "finalize configuration");

    try {
        check(IIS_xHEAACEnc_Open(&handle, settings.config), "open encoder");
        started = false;
        nextFrame();
        if (!getSink()->open()) {
            throw Exception(__FILE__, __LINE__, "xHE-AAC failed to open output");
        }
    } catch (...) {
        if (handle) IIS_xHEAACEnc_Delete(handle);
        handle = nullptr;
        throw;
    }

    reportEvent(1, "Using fdk-xhe-aac (USAC, LATM/LOAS)", getOutBitrate(), "kbps");
    return true;
}

void XheAacEncoder::nextFrame()
{
    // SAMPLES_NEXT includes all channels and can change between access units.
    int count = 0;
    check(IIS_xHEAACEnc_GetParam(handle, IIS_XHEAACENC_PARAMETER_SAMPLES_NEXT,
              IIS_XHEAACENC_PARAM_INT, &count, sizeof(count)), "query frame size");
    if (count <= 0 || count % getInChannel()) {
        throw Exception(__FILE__, __LINE__, "invalid xHE-AAC sample count", count);
    }
    samples.resize(count);
    filled = 0;
}

void XheAacEncoder::encode(const float *pcm, int count)
{
    unsigned char output[20480]; // FDK reference encoder's output buffer size
    int bytes = 0;
    IIS_XHEAACENC_AUINFO info;
    check(IIS_xHEAACEnc_EncodeFrame(handle, pcm, count, output, &bytes,
                                    sizeof(output), &info), "encode frame");
    // Priming may produce no output. Keep any partial writes in frame order.
    int offset = 0;
    while (offset < bytes) {
        unsigned int written = getSink()->write(output + offset, bytes - offset);
        if (!written) {
            throw Exception(__FILE__, __LINE__, "xHE-AAC output stalled");
        }
        offset += written;
    }
}

unsigned int XheAacEncoder::write(const void *buf, unsigned int len)
{
    if (!isOpen()) return 0;

    const unsigned char *in = static_cast<const unsigned char *>(buf);
    const int high = isInBigEndian() ? 0 : 1;
    const unsigned int bytes = len - len % (2 * getInChannel());
    unsigned int remaining = bytes / 2;
    while (remaining) {
        unsigned int count = std::min<unsigned int>(remaining, samples.size() - filled);
        for (unsigned int i = 0; i < count; ++i, in += 2) {
            int16_t value = (in[high] << 8) | in[1 - high];
            samples[filled++] = value / 32768.0f;
        }
        remaining -= count;
        if (filled == samples.size()) {
            // A failed output must not resubmit this frame on reconnect.
            filled = 0;
            encode(samples.data(), samples.size());
            started = true;
            nextFrame();
        }
    }
    return bytes;
}

void XheAacEncoder::flush()
{
    // Zero samples signal end of input to FDK. Only close() may do that.
    if (isOpen()) getSink()->flush();
}

void XheAacEncoder::release()
{
    IIS_xHEAACEnc_Delete(handle);
    handle = nullptr;
    getSink()->close();
}

void XheAacEncoder::close()
{
    if (!isOpen()) return;
    if (!getSink()->isOpen()) {
        // The connection failed. No pending packet belongs on the new stream.
        release();
        return;
    }

    try {
        if (filled) encode(samples.data(), filled);
        if (started || filled) {
            IIS_XHEAACENC_ENCODER_STATE state;
            unsigned int attempts = 0;
            do {
                if (++attempts > 256) {
                    throw Exception(__FILE__, __LINE__, "xHE-AAC encoder did not drain");
                }
                encode(nullptr, 0);
                check(IIS_xHEAACEnc_GetEncoderState(handle, &state), "query encoder state");
            } while (state != IIS_XHEAACENC_ENCODER_STATE_READY_TO_CLOSE);
        }
        flush();
    } catch (...) {
        release();
        throw;
    }
    release();
}

#endif // HAVE_FDKXHEAAC_LIB
