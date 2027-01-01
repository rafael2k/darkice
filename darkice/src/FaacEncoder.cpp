/*------------------------------------------------------------------------------

   Copyright (c) 2000-2007 Tyrell Corporation. All rights reserved.

   Tyrell DarkIce

   File     : FaacEncoder.cpp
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

// compile the whole file only if faac support configured in
#ifdef HAVE_FAAC_LIB

#include <algorithm>

#include "Exception.h"
#include "Util.h"
#include "FaacEncoder.h"


/* ===================================================  local data structures */


/* ================================================  local constants & macros */

/*------------------------------------------------------------------------------
 *  File identity
 *----------------------------------------------------------------------------*/
static const char fileid[] = "$Id$";


// These are optional even when the installed headers expose the profiles.
#if FAAC_VERSION_HEX >= 0x030000
static bool faacFeature(unsigned int flag)
{
    faac_library_info info = {};
    info.struct_size = sizeof(info);
    return faac_get_library_info(&info) == FAAC_OK && (info.flags & flag);
}
#endif

bool FaacEncoder::supportsSbr()
{
#if FAAC_VERSION_HEX >= 0x030000
    return faacFeature(FAAC_LIB_SBR);
#elif FAAC_VERSION_MAJOR >= 1
    // FAAC 2.x (ABI 1 and 2) includes SBR without a feature flag.
    return true;
#else
    return false;
#endif
}

bool FaacEncoder::supportsPs()
{
#if FAAC_VERSION_HEX >= 0x030100
    return faacFeature(FAAC_LIB_PS);
#else
    return false;
#endif
}

bool FaacEncoder::supportsUsac()
{
#if FAAC_VERSION_HEX >= 0x030200
    return faacFeature(FAAC_LIB_USAC);
#else
    return false;
#endif
}

// FAAC supplies a raw USAC access unit and a byte-padded AudioSpecificConfig.
// LATM version 1 carries an explicit ASC length. Repeat the configuration
// on each usacIndependencyFlag so a new Icecast listener can start there.
static std::vector<unsigned char> loasFrame(const std::vector<unsigned char> &asc,
                                            const unsigned char *au, unsigned int size)
{
    std::vector<unsigned char> frame{0x56, 0xe0, 0};
    unsigned int used = 0;
    auto put = [&](unsigned int value, unsigned int bits) {
        while (bits--) {
            if (!used) frame.push_back(0);
            frame.back() |= ((value >> bits) & 1u) << (7 - used);
            used = (used + 1) % 8;
        }
    };
    bool independent = au[0] & 0x80;
    put(!independent, 1); // useSameStreamMux
    if (independent) {
        put(2, 2);        // audioMuxVersion 1, audioMuxVersionA 0
        put(0, 10);       // taraBufferFullness
        put(1, 1);        // allStreamsSameTimeFraming
        put(0, 6+4+3);    // one subframe, program and layer
        put(1, 2);        // two-byte latmGetValue
        put(asc.size() * 8, 16);
        for (auto byte : asc) put(byte, 8);
        put(0, 3);        // frameLengthType
        put(255, 8);      // latmBufferFullness
        put(0, 2);        // no other data or CRC
    }
    for (unsigned int n = size; n >= 255; n -= 255) put(255, 8);
    put(size % 255, 8);
    for (unsigned int i = 0; i < size; ++i) put(au[i], 8);
    unsigned int length = frame.size() - 3;
    if (length > 8191)
        throw Exception(__FILE__, __LINE__, "FAAC access unit exceeds LOAS length");
    frame[1] |= length >> 8;
    frame[2] = length & 255;
    return frame;
}

// Keep legacy FAAC and the status-based FAAC 2+ API behind one frame writer.
int
FaacEncoder :: encode(short *pcm, unsigned int count)
{
#if FAAC_VERSION_MAJOR >= 1
    uint32_t bytes = 0;
    faac_status status = faac_encoder_encode(encoderHandle, pcm, count,
                                             output.data(), output.size(), &bytes);
    if (status < 0) {
        throw Exception(__FILE__, __LINE__, "FAAC encoding failed: ", faac_strerror(status));
    }
#else
    int bytes = faacEncEncode(encoderHandle, reinterpret_cast<int32_t *>(pcm),
                              count, output.data(), output.size());
    if (bytes < 0) {
        throw Exception(__FILE__, __LINE__, "FAAC encoding failed", bytes);
    }
#endif
    if (!bytes) return 0;
    std::vector<unsigned char> frame;
    if (usac) frame = loasFrame(asc, output.data(), bytes);
    const auto &packet = usac ? frame : output;
    unsigned int length = usac ? frame.size() : bytes;
    if (getSink()->write(packet.data(), length) != length) {
        throw Exception(__FILE__, __LINE__, "incomplete FAAC frame write");
    }
    return bytes;
}

#if FAAC_VERSION_MAJOR >= 1
static void
faacEncClose( faac_encoder * encoder )
{
    faac_encoder_close( &encoder);
}
#endif // FAAC_VERSION_MAJOR >= 1


/* =============================================================  module code */

/*------------------------------------------------------------------------------
 *  Open an encoding session
 *----------------------------------------------------------------------------*/
bool
FaacEncoder :: open ( void )
                                                            
{
    if ( isOpen() ) {
        close();
    }

    if (usac && !supportsUsac())
        throw Exception(__FILE__, __LINE__, "xHE-AAC requires FAAC 3.2+ built with encoder-usac");
    if (sbr == sbrWithPs) {
        if (getInChannel() != 2)
            throw Exception(__FILE__, __LINE__, "ps = yes requires stereo input");
        if (!supportsPs())
            throw Exception(__FILE__, __LINE__, "ps = yes requires FAAC 3.1+ built with encoder-ps");
    }
#if FAAC_VERSION_MAJOR >= 1
    faac_library_info     libInfo = {};

    libInfo.struct_size = sizeof(libInfo);
    if ( faac_get_library_info( &libInfo) == FAAC_OK ) {
        reportEvent(1, "Using faac codec version", libInfo.version);
    }

    faac_params           params;
    faac_status           status;

#if FAAC_VERSION_MAJOR >= 2
    if ( (status = faac_params_init( &params, sizeof( params))) < 0 ) {
#else
    if ( (status = faac_params_init( &params)) < 0 ) {
#endif
        throw Exception(__FILE__, __LINE__,
                        "error initializing faac parameters: ",
                        faac_strerror(status));
    }

    params.sample_rate   = getOutSampleRate();
    params.input_format  = FAAC_INPUT_16BIT;
    params.bandwidth     = (uint32_t) lowpass;
#ifdef FAAC_MAX_PEAK_BIT_RATE
    // The ABI 3 field renames landed after the version bump.
    params.channels      = getInChannel();
    params.object_type   = sbr == sbrOn ? FAAC_OBJ_HE_AAC_V1 : FAAC_OBJ_LC;
    params.stream_format = FAAC_STREAM_ADTS;
#if FAAC_VERSION_HEX >= 0x030100
    if (sbr == sbrWithPs) params.object_type = FAAC_OBJ_HE_AAC_V2;
#endif
#if FAAC_VERSION_HEX >= 0x030200
    if (usac) {
        params.object_type = FAAC_OBJ_XHE_AAC;
        params.stream_format = FAAC_STREAM_RAW;
    }
#endif
    if (getOutBitrateMode() == vbr) {
        params.rate_control = FAAC_RC_VBR;
        params.bit_rate     = 0;
        params.quality      = std::max(1, int(getOutQuality() * 1000));
    } else {
        params.rate_control = getOutBitrateMode() == cbr ? FAAC_RC_CBR : FAAC_RC_ABR;
        params.bit_rate     = getOutBitrate() * 1000; // whole stream
        params.quality      = 0;
    }
#else
    params.num_channels  = getInChannel();
    params.object_type   = sbr == sbrOn ? FAAC_OBJ_HE_AAC_V1 : FAAC_OBJ_LOW;
    params.mpeg_version  = sbr == sbrOn ? FAAC_MPEG4 : FAAC_MPEG2;
    params.use_tns       = true;
    params.short_control = FAAC_SHORTCTL_NORMAL;
    params.use_lfe       = false;
    params.joint_mode    = FAAC_JOINT_MS;
    params.bit_rate      = getOutBitrate() * 1000 / getOutChannel();
    params.quant_quality = (uint32_t) (getOutQuality() * 1000.0);
    params.output_format = FAAC_STREAM_ADTS;
#endif // FAAC_MAX_PEAK_BIT_RATE

    if ( (status = faac_encoder_open( &params, &encoderHandle)) < 0 ) {
        throw Exception(__FILE__, __LINE__,
                        "error configuring faac library: ",
                        faac_strerror(status));
    }

    faac_encoder_info     encInfo = {};

    encInfo.struct_size = sizeof(encInfo);
    if ( (status = faac_encoder_get_info( encoderHandle, &encInfo)) < 0 ) {
        faacEncClose(encoderHandle);
        throw Exception(__FILE__, __LINE__,
                        "error querying faac encoder properties: ",
                        faac_strerror(status));
    }
    if (encInfo.object_type != params.object_type) {
        faacEncClose(encoderHandle);
        throw Exception(__FILE__, __LINE__, "FAAC could not select the requested AAC profile");
    }
    inputSamples   = encInfo.frame_samples * getInChannel();
    maxOutputBytes = encInfo.max_output_bytes;
#else
    if (sbr == sbrOn) {
        throw Exception(__FILE__, __LINE__, "sbr = yes requires FAAC 2.0 or later");
    }
    char      * faacVersion;
    char      * faacCopyright;
    faacEncGetVersion(&faacVersion, &faacCopyright);
    reportEvent(1, "Using faac codec version", faacVersion);

    encoderHandle = faacEncOpen(getOutSampleRate(),
                                getInChannel(),
                                &inputSamples,
                                &maxOutputBytes);

    if (!encoderHandle) {
        throw Exception(__FILE__, __LINE__, "error opening faac encoder");
    }

    faacEncConfiguration      * faacConfig;

    faacConfig = faacEncGetCurrentConfiguration(encoderHandle);

    faacConfig->aacObjectType = LOW;
    faacConfig->mpegVersion   = MPEG2;
    faacConfig->useTns        = 1;
    faacConfig->shortctl      = SHORTCTL_NORMAL;
    faacConfig->useLfe        = 0;
    faacConfig->allowMidside  = 1;
    faacConfig->bitRate       = getOutBitrate() * 1000 / getOutChannel();
    faacConfig->bandWidth     = lowpass;
    faacConfig->quantqual     = (unsigned long) (getOutQuality() * 1000.0);
    faacConfig->outputFormat  = 1;
    faacConfig->inputFormat   = FAAC_INPUT_16BIT;

    if (!faacEncSetConfiguration(encoderHandle, faacConfig)) {
        faacEncClose(encoderHandle);
        throw Exception(__FILE__, __LINE__,
                        "error configuring faac library");
    }
#endif // FAAC_VERSION_MAJOR >= 1

    try {
#if FAAC_VERSION_HEX >= 0x030200
        if (usac) {
            const uint8_t *config = nullptr;
            uint32_t length = 0;
            if (faac_encoder_asc(encoderHandle, &config, &length) != FAAC_OK ||
                !config || !length || length > 8191)
                throw Exception(__FILE__, __LINE__, "invalid FAAC AudioSpecificConfig");
            asc.assign(config, config + length);
        }
#endif
        output.resize(maxOutputBytes);
        if (!openSink()) {
            throw Exception(__FILE__, __LINE__, "faac lib opening underlying sink error");
        }
    } catch (...) {
        faacEncClose(encoderHandle);
        throw;
    }
    reportEvent(1, usac ? "FAAC xHE-AAC (USAC, LATM/LOAS)" :
                   sbr == sbrWithPs ? "HE-AAC v2 (SBR + PS)" :
                   sbr == sbrOn ? "HE-AAC (SBR)" : "AAC-LC");

    // initialize the resampling converter if needed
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
	int         outCount = 2 * getInChannel() * (inputSamples + 1);
        if (resampleRatio > 1)
	    outCount = (int) (outCount * resampleRatio);        
        delete[] resampledOffset;
        resampledOffset = new short int[outCount];
#endif
        resampledOffsetSize = 0;
    }

    faacOpen = true;

    return true;
}


/*------------------------------------------------------------------------------
 *  Write data to the encoder
 *----------------------------------------------------------------------------*/
unsigned int
FaacEncoder :: write (  const void    * buf,
                        unsigned int    len )           
{
    if ( !isOpen() || len == 0 ) {
        return 0;
    }

    unsigned int    channels         = getInChannel();
    unsigned int    bitsPerSample    = getInBitsPerSample();
    unsigned int    sampleSize       = (bitsPerSample / 8) * channels;
    unsigned char * b                = (unsigned char*) buf;
    unsigned int    processed        = len - (len % sampleSize);
    unsigned int    nSamples         = processed / sampleSize;
    int             samples          = (int) nSamples * channels;
    int             processedSamples = 0;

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
        while(resampledOffsetSize - processedSamples >= inputSamples/channels) {
#ifdef HAVE_SRC_LIB
            std::vector<short> pcm(inputSamples);
            src_float_to_short_array(resampledOffset + processedSamples * channels,
                                     pcm.data(), inputSamples);
            encode(pcm.data(), inputSamples);
#else
            encode(resampledOffset + processedSamples * channels, inputSamples);
#endif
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
        std::vector<short> converted;
        short *pcm = reinterpret_cast<short *>(b);
        if (bitsPerSample == 8) {
            converted.resize(samples);
            for (int i = 0; i < samples; ++i) {
                converted[i] = (int(b[i]) - 128) * 256;
            }
            pcm = converted.data();
        }
        while (processedSamples < samples) {
            int inSamples = samples - processedSamples < (int) inputSamples
                          ? samples - processedSamples : inputSamples;
            encode(pcm + processedSamples, inSamples);
            processedSamples += inSamples;
        }
    }

    return processed;
}


/*------------------------------------------------------------------------------
 *  Flush the data from the encoder
 *----------------------------------------------------------------------------*/
void
FaacEncoder :: flush ( void )
                                                            
{
    if ( !isOpen() ) {
        return;
    }

    getSink()->flush();
}


/*------------------------------------------------------------------------------
 *  Close the encoding session
 *----------------------------------------------------------------------------*/
void
FaacEncoder :: close ( void )                           
{
    if ( isOpen() ) {
        faacOpen = false;
        try {
            if (converter && resampledOffsetSize) {
                unsigned int count = resampledOffsetSize * getInChannel();
#ifdef HAVE_SRC_LIB
                std::vector<short> pcm(count);
                src_float_to_short_array(resampledOffset, pcm.data(), count);
                encode(pcm.data(), count);
#else
                encode(resampledOffset, count);
#endif
            }
            // Both APIs return zero once all delayed frames have been emitted.
            while (encode(nullptr, 0) > 0) {}
            getSink()->flush();
        } catch (...) {
            faacEncClose(encoderHandle);
            closeSink();
            throw;
        }
        faacEncClose(encoderHandle);
        closeSink();
    }
}


#endif // HAVE_FAAC_LIB

