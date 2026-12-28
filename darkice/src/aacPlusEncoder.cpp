/*------------------------------------------------------------------------------

   Copyright (c) 2005 Tyrell Corporation.
   Copyright (c) 2024 Rafael Diniz.
   All rights reserved.

   DarkIce

   File     : aacPlusEncoder.cpp
   Version  : $Revision$
   Author   : $Author$
   Location : $HeadURL$

   Copyright notice:

    This program is free software; you can redistribute it and/or
    modify it under the terms of the GNU General Public License
    as published by the Free Software Foundation; either version 3
    of the License, or (at your option) any later version.

    This program is distributed in the hope that it will be useful,
    but WITHOUT ANY WARRANTY; without even the implied warranty of
    MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
    GNU General Public License for more details.

    You should have received a copy of the GNU General Public License
    along with this program; if not, write to the Free Software
    Foundation, Inc., 59 Temple Place - Suite 330, Boston, MA  02111-1307, USA.

------------------------------------------------------------------------------*/

/* ============================================================ include files */

#ifdef HAVE_CONFIG_H
#include "config.h"
#endif

// compile the whole file only if fdk-aac support configured in
#ifdef HAVE_FDKAAC_LIB



#include <memory>
#include <vector>
#include <cstring>
#include "Exception.h"
#include "Util.h"
#include "aacPlusEncoder.h"


/* ===================================================  local data structures */


/* ================================================  local constants & macros */

/*------------------------------------------------------------------------------
 *  File identity
 *----------------------------------------------------------------------------*/
static const char fileid[] = "$Id$";


/* ===============================================  local function prototypes */


/* =============================================================  module code */

/*------------------------------------------------------------------------------
 *  Open an encoding session
 *----------------------------------------------------------------------------*/
bool
aacPlusEncoder :: open ( void )
{
    if ( isOpen() ) {
        close();
    }

    // open the underlying sink
    if ( !sink->open() ) {
        throw Exception( __FILE__, __LINE__,
                         "fdk-aac lib opening underlying sink error");
    }

    reportEvent(1, "Using fdk-aac codec");

    int InChannels = getInChannel();
    int OutChannels = getOutChannel();

    if (aacEncOpen(&encoderHandle, 0, InChannels) != AACENC_OK) {
        throw Exception( __FILE__, __LINE__,
                         "fdk-aac unable to open encoder");
		return 1;
	}

    int bitrate = getOutBitrate() * 1000;
    maxOutputBytes = 20480;

    const bool useSbr = sbr == sbrOn || (sbr == sbrDefault && bitrate < 64000);
    int aot = sbr == sbrWithPs ? AOT_PS : (useSbr ? AOT_SBR : AOT_AAC_LC);
    AACENC_ERROR status = aacEncoder_SetParam(encoderHandle, AACENC_AOT, aot);
    // Some distributions ship FDK with only the AAC-LC profile.
    if (status != AACENC_OK && aot == AOT_SBR && sbr == sbrDefault) {
        reportEvent(1, "FDK-AAC lacks SBR, falling back to AAC-LC");
        aot = AOT_AAC_LC;
        status = aacEncoder_SetParam(encoderHandle, AACENC_AOT, aot);
    }
    if (status != AACENC_OK) {
        throw Exception(__FILE__, __LINE__,
                        aot == AOT_PS ? "FDK-AAC does not support PS" :
                        aot == AOT_SBR ? "FDK-AAC does not support SBR" :
                        "FDK-AAC cannot select AAC-LC", status);
    }
    reportEvent(1, aot == AOT_PS ? "HE-AAC v2 (SBR + PS)" :
                   aot == AOT_SBR ? "HE-AAC (SBR)" : "AAC-LC");

    if (aacEncoder_SetParam(encoderHandle, AACENC_SAMPLERATE, getOutSampleRate()) != AACENC_OK) {
        throw Exception( __FILE__, __LINE__,
                         "fdk-aac unable to set the sample rate");
		return 1;
	}

    CHANNEL_MODE mode = MODE_2;
    switch (OutChannels) {
	case 1:
        mode = MODE_1;       break;
	case 2:
        mode = MODE_2;       break;
	case 3:
        mode = MODE_1_2;     break;
	case 4:
        mode = MODE_1_2_1;   break;
	case 5:
        mode = MODE_1_2_2;   break;
	case 6:
        mode = MODE_1_2_2_1; break;;
    }

    if (aacEncoder_SetParam(encoderHandle, AACENC_CHANNELMODE, mode) != AACENC_OK) {
        throw Exception( __FILE__, __LINE__,
                         "fdk-aac unable to set the channel mode");
		return 1;
	}

	if (aacEncoder_SetParam(encoderHandle, AACENC_CHANNELORDER, 1) != AACENC_OK) {
        throw Exception( __FILE__, __LINE__,
                         "fdk-aac unable to set the channel order");
		return 1;
	}

	if (aacEncoder_SetParam(encoderHandle, AACENC_BITRATE, bitrate) != AACENC_OK) {
        throw Exception( __FILE__, __LINE__,
                         "fdk-aac unable to set the bitrate");
        return 1;
    }

    if (aacEncoder_SetParam(encoderHandle, AACENC_TRANSMUX, TT_MP4_ADTS) != AACENC_OK) {
        throw Exception( __FILE__, __LINE__,
                         "fdk-aac unable to ADTS mux mode");
		return 1;
	}

    if (aacEncoder_SetParam(encoderHandle, AACENC_SIGNALING_MODE, SIG_IMPLICIT) != AACENC_OK) {
        throw Exception( __FILE__, __LINE__,
                         "fdk-aac unable to aot extension signaling");
		return 1;
	}

    if (aacEncEncode(encoderHandle, NULL, NULL, NULL, NULL) != AACENC_OK) {
        throw Exception( __FILE__, __LINE__,
                         "fdk-aac unable to initialize");
		return 1;
	}

    if (lowpass >= 6000)
    {
        if (aacEncoder_SetParam(encoderHandle, AACENC_BANDWIDTH, lowpass)) {
            throw Exception( __FILE__, __LINE__,
                             "fdk-aac unable to set lowpass");
            return 1;
        }
    }

    if (aacEncoder_SetParam(encoderHandle, AACENC_AFTERBURNER, 1) != AACENC_OK) {
        throw Exception( __FILE__, __LINE__,
                         "fdk-aac unable to set afterburner");
		return 1;
    }

    AACENC_InfoStruct info = { 0 };
    if (aacEncInfo(encoderHandle, &info) != AACENC_OK) {
        throw Exception( __FILE__, __LINE__,
                         "fdk-aac unable to get encoder info initialize");
		return 1;
	}

    // With PS the ADTS core is mono, but the encoder still takes stereo PCM.
    inputSamples = info.frameLength * info.inputChannels;
    // initialize the resampling coverter if needed
    if ( converter ) {
#ifdef HAVE_SRC_LIB
        delete[] converterData.data_in;
        src_reset(converter);
        converterData.input_frames   = 4096/((getInBitsPerSample() / 8) * getInChannel());
        converterData.data_in        = new float[converterData.input_frames*getInChannel()];
        converterData.output_frames  = (int) (converterData.input_frames * resampleRatio + 1);
        delete[] resampledOffset;
        resampledOffset = new float[inputSamples + getInChannel() * converterData.output_frames];
        converterData.src_ratio      = resampleRatio;
        converterData.end_of_input   = 0;
#else
        converter->initialize( resampleRatio, getInChannel());
        //needed 2x(converted input samples) to handle offsets
        int outCount                 = 2 * getInChannel() * (inputSamples + 1);
        if (resampleRatio > 1)
        outCount = (int) (outCount * resampleRatio);
        delete[] resampledOffset;
        resampledOffset = new short int[outCount];
#endif
        resampledOffsetSize = 0;
    }

    hasAudio = false;
    aacplusOpen = true;
    reportEvent(10, "nChannelsAAC", OutChannels);
    reportEvent(10, "sampleRateAAC", getOutSampleRate());
    reportEvent(10, "inSamples", inputSamples);
    return true;
}


/*------------------------------------------------------------------------------
 *  Write data to the encoder
 *----------------------------------------------------------------------------*/
unsigned int
aacPlusEncoder :: write (  const void    * buf,
                        unsigned int    len )
{
    if ( !isOpen() || len == 0) {
        return 0;
    }

    unsigned int    channels         = getInChannel();
    unsigned int    bitsPerSample    = getInBitsPerSample();
    unsigned int    sampleSize       = (bitsPerSample / 8) * channels;
    unsigned char * b                = (unsigned char*) buf;
    unsigned int    processed        = len - (len % sampleSize);
    unsigned int    nSamples         = processed / sampleSize;
    std::unique_ptr<unsigned char[]> output(new unsigned char[maxOutputBytes]);
    void *aacplusBuf = output.get();
    int             samples          = (int) nSamples * channels;
    int             processedSamples = 0;

    unsigned int outputBytes;
    // aac encoder cruft
    AACENC_ERROR err;
    AACENC_BufDesc in_buf = { 0 }, out_buf = { 0 };
    AACENC_InArgs in_args = { 0 };
    AACENC_OutArgs out_args = { 0 };
    int in_identifier = IN_AUDIO_DATA;
    int in_elem_size;
    int out_identifier = OUT_BITSTREAM_DATA;
    int out_size, out_elem_size;
    int input_size;

    in_elem_size = (getInBitsPerSample() / 8);
    in_buf.bufElSizes = &in_elem_size;
    in_buf.numBufs = 1;
    in_buf.bufferIdentifiers = &in_identifier;

    out_size = maxOutputBytes;
    out_elem_size = 1;
    out_buf.numBufs = 1;
    out_buf.bufs = &aacplusBuf;
    out_buf.bufferIdentifiers = &out_identifier;
    out_buf.bufSizes = &out_size;
    out_buf.bufElSizes = &out_elem_size;

    if ( converter ) {
        unsigned int         converted;
#ifdef HAVE_SRC_LIB
        src_short_to_float_array ((short *) b, (float *) converterData.data_in, samples);
        converterData.input_frames   = nSamples;
        converterData.data_out = resampledOffset + (resampledOffsetSize * channels);
        int srcError = src_process (converter, &converterData);
        if (srcError)
             throw Exception (__FILE__, __LINE__, "libsamplerate error: ", src_strerror (srcError));
        converted = converterData.output_frames_gen;
#else
        int         inCount  = nSamples;
        short int     * shortBuffer  = new short int[samples];
        int         outCount = (int) (inCount * resampleRatio);
        Util::conv( bitsPerSample, b, processed, shortBuffer, isInBigEndian());
        converted = converter->resample( inCount,
                                         outCount+1,
                                         shortBuffer,
                                         &resampledOffset[resampledOffsetSize*channels]);
        delete[] shortBuffer;
#endif
        resampledOffsetSize += converted;

        // encode samples (if enough)
        while(resampledOffsetSize - processedSamples >= inputSamples / channels) {
#ifdef HAVE_SRC_LIB
            input_size = inputSamples * (bitsPerSample / 8);
            short *shortData = (int16_t*) malloc(input_size);

            src_float_to_short_array(resampledOffset + (processedSamples * channels),
                                     shortData, inputSamples) ;

            in_buf.bufs = (void **) &shortData;

            in_args.numInSamples = inputSamples;
            in_buf.bufSizes = &input_size;

            if ((err = aacEncEncode(encoderHandle, &in_buf, &out_buf, &in_args, &out_args)) != AACENC_OK)
                throw Exception( __FILE__, __LINE__, "fdk-aac aacEncEncode error");

            outputBytes = out_args.numOutBytes;

            free(shortData);
#else
            void *pcm = resampledOffset + processedSamples * channels;
            in_buf.bufs = &pcm;
            input_size = inputSamples * (bitsPerSample / 8);
            in_args.numInSamples = inputSamples;
            in_buf.bufSizes = &input_size;

            if ((err = aacEncEncode(encoderHandle, &in_buf, &out_buf, &in_args, &out_args)) != AACENC_OK)
                throw Exception( __FILE__, __LINE__, "fdk-aac aacEncEncode error");

            outputBytes = out_args.numOutBytes;

#endif
            unsigned int wrote = getSink()->write(aacplusBuf, outputBytes);
            
            if (wrote < outputBytes) {
                reportEvent(3, "aacPlusEncoder :: write, couldn't write full data to underlying sink");
            }

            processedSamples+=inputSamples/channels;
        }

        if (processedSamples && (int) resampledOffsetSize >= processedSamples) {
            resampledOffsetSize -= processedSamples;
            //move least part of resampled data to beginning
            if(resampledOffsetSize)
#ifdef HAVE_SRC_LIB
                resampledOffset = (float *) memmove(resampledOffset, &resampledOffset[processedSamples*channels],
                                                    resampledOffsetSize*channels*sizeof(float));
#else
                resampledOffset = (short *) memmove(resampledOffset, &resampledOffset[processedSamples*channels],
                                                    resampledOffsetSize*sampleSize);
#endif
        }
    } else {
        while (processedSamples < samples) {
            int     inSamples = samples - processedSamples < (int) inputSamples
                              ? samples - processedSamples
                              : inputSamples;

            // FDK counts interleaved samples, not bytes or channel frames.
            void *tmp = b + processedSamples * in_elem_size;
            in_buf.bufs = &tmp;
            input_size = inSamples * in_elem_size;
            in_args.numInSamples = inSamples;
            in_buf.bufSizes = &input_size;

            if ((err = aacEncEncode(encoderHandle, &in_buf, &out_buf, &in_args, &out_args)) != AACENC_OK)
                throw Exception( __FILE__, __LINE__, "fdk-aac aacEncEncode error");

            outputBytes = out_args.numOutBytes;

            unsigned int wrote = getSink()->write(aacplusBuf, outputBytes);
            
            if (wrote < outputBytes) {
                reportEvent(3, "aacPlusEncoder :: write, couldn't write full data to underlying sink");
            }
            
            if (out_args.numInSamples <= 0) {
                throw Exception(__FILE__, __LINE__, "fdk-aac consumed no samples");
            }
            processedSamples += out_args.numInSamples;
        }
    }

    hasAudio = true;
    return processed;
}

// FDK buffers partial PCM frames and encoder delay. Only end the stream on
// close, never on a regular sink flush or a temporary gap in capture.
void aacPlusEncoder::drain()
{
    int samples = converter ? resampledOffsetSize * getInChannel() : 0;
    std::vector<short> tail(samples + 1);
    if (samples) {
#ifdef HAVE_SRC_LIB
        src_float_to_short_array(resampledOffset, tail.data(), samples);
#else
        std::memcpy(tail.data(), resampledOffset, samples * sizeof(short));
#endif
    }

    std::vector<unsigned char> bytes(maxOutputBytes);
    int inId = IN_AUDIO_DATA, inSize = samples * sizeof(short), inElement = sizeof(short);
    int outId = OUT_BITSTREAM_DATA, outSize = maxOutputBytes, outElement = 1;
    void *pcm = tail.data(), *out = bytes.data();
    AACENC_BufDesc input = {1, &pcm, &inId, &inSize, &inElement};
    AACENC_BufDesc output = {1, &out, &outId, &outSize, &outElement};
    for (unsigned int attempt = 0; attempt < 64; ++attempt) {
        AACENC_InArgs args = {};
        args.numInSamples = samples ? samples : -1;
        AACENC_OutArgs result = {};
        AACENC_ERROR status = aacEncEncode(encoderHandle, &input, &output, &args, &result);
        if (status != AACENC_OK && status != AACENC_ENCODE_EOF)
            throw Exception(__FILE__, __LINE__, "FDK-AAC drain failed", status);
        if (result.numOutBytes) {
            unsigned int n = result.numOutBytes;
            if (sink->write(bytes.data(), n) != n)
                throw Exception(__FILE__, __LINE__, "short write draining FDK-AAC");
        }
        if (status == AACENC_ENCODE_EOF) return;
        if (samples) {
            if (result.numInSamples != samples)
                throw Exception(__FILE__, __LINE__, "incomplete FDK-AAC resampler tail");
            samples = inSize = 0;
        }
    }
    throw Exception(__FILE__, __LINE__, "FDK-AAC encoder did not drain");
}

/*------------------------------------------------------------------------------
 *  Flush the data from the encoder
 *----------------------------------------------------------------------------*/
void
aacPlusEncoder :: flush ( void )
{
    if ( !isOpen() ) {
        return;
    }

    sink->flush();
}


/*------------------------------------------------------------------------------
 *  Close the encoding session
 *----------------------------------------------------------------------------*/
void
aacPlusEncoder :: close ( void )
{
    if (!isOpen()) return;
    aacplusOpen = false;
    try {
        if (sink->isOpen()) {
            if (hasAudio) drain();
            sink->flush();
        }
    } catch (...) {
        aacEncClose(&encoderHandle);
        sink->close();
        throw;
    }
    aacEncClose(&encoderHandle);
    sink->close();
}


#endif // HAVE_FDKAAC_LIB
