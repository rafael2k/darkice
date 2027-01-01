/*------------------------------------------------------------------------------

   Copyright (c) 2000-2007 Tyrell Corporation. All rights reserved.

   Tyrell DarkIce

   File     : OpusLibEncoder.cpp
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

// compile only if configured for Ogg / Opus
#ifdef HAVE_OPUS_LIB

#include <stdio.h>
#include <string.h>
#include <unistd.h>

#include "Exception.h"
#include "Util.h"
#include "OpusLibEncoder.h"
#include "CastSink.h"
#include <cstring>
#include <cstdlib>
#include <algorithm>


/* ===================================================  local data structures */


/* ================================================  local constants & macros */

/*------------------------------------------------------------------------------
 *  File identity
 *----------------------------------------------------------------------------*/
static const char fileid[] = "$Id$";


/* ===============================================  local function prototypes */


/* =============================================================  module code */

/*------------------------------------------------------------------------------
 *  Initialize the encoder
 *----------------------------------------------------------------------------*/
void
OpusLibEncoder :: init ( unsigned int     outMaxBitrate )
                                                            
{
    this->outMaxBitrate = outMaxBitrate;

    if ( getInBitsPerSample() != 16 && getInBitsPerSample() != 8 ) {
        throw Exception( __FILE__, __LINE__,
                         "specified bits per sample not supported",
                         getInBitsPerSample() );
    }

    if ( getInChannel() != 1 && getInChannel() != 2 ) {
        throw Exception( __FILE__, __LINE__,
                         "unsupported number of channels for the encoder",
                         getInChannel() );
    }

    if ( getOutChannel() < 1 || getOutChannel() > getInChannel() || !getInSampleRate() ) {
        throw Exception( __FILE__, __LINE__, "unsupported Opus input rate or channel count");
    }

    if ( getOutSampleRate() != 48000 ) {
        throw Exception( __FILE__, __LINE__,
                         "unsupported sample rate for this encoder, you should resample your input to 48000Hz",
                         getOutSampleRate() );
    }

    if ( getOutSampleRate() == getInSampleRate() ) {
        resampleRatio = 1;
        converter     = 0;
    } else {
        resampleRatio = ( (double) getOutSampleRate() /
                          (double) getInSampleRate() );

        // Determine if we can use linear interpolation.
        // The inverse of the ratio must be a power of two for linear mode to
        // be of sufficient quality.

        bool    useLinear = true;
        double  inverse   = 1 / resampleRatio;
        int     integer   = (int) inverse;

        // Check that the inverse of the ratio is an integer
        if( integer == inverse ) {
            while( useLinear && integer ) { // Loop through the bits
                // If the lowest order bit is not the only one set
                if( integer & 1 && integer != 1 ) {
                    // Not a power of two; cannot use linear
                    useLinear = false;
                } else {
                    // Shift all the bits over and try again
                    integer >>= 1;
                }
            }
        } else {
           useLinear = false;
        }

        // If we get here and useLinear is still true, then we have
        // a power of two.

        // open the aflibConverter in
        // - high quality
        // - linear or quadratic (non-linear) based on algorithm
        // - not filter interpolation
#ifdef HAVE_SRC_LIB
        int srcError = 0;
        converter = src_new(useLinear == true ? SRC_LINEAR : SRC_SINC_FASTEST,
                            getOutChannel(), &srcError);
        if(srcError)
            throw Exception (__FILE__, __LINE__, "libsamplerate error: ", src_strerror (srcError));
#else
        converter = new aflibConverter( true, useLinear, false);
#endif
    }

    encoderOpen = false;
}


/*------------------------------------------------------------------------------
 *  Open an encoding session
 *----------------------------------------------------------------------------*/
bool
OpusLibEncoder :: open ( void )
                                                            
{
    int     ret;

    if ( isOpen() ) {
        close();
    }

    // open the underlying sink
    if ( !openSink() ) {
        throw Exception( __FILE__, __LINE__,
                         "opus lib opening underlying sink error");
    }

    pending = 0;
    input.clear();

    int err;
    opusEncoder = opus_encoder_create( getOutSampleRate(),
                                       getOutChannel(),
                                       OPUS_APPLICATION_AUDIO,
                                       &err);
    if( err != OPUS_OK ) {
        throw Exception( __FILE__, __LINE__,
                         "opus encoder creation error",
                         err);
    }

    opus_encoder_ctl(opusEncoder, OPUS_SET_COMPLEXITY(10));
    opus_encoder_ctl(opusEncoder, OPUS_SET_SIGNAL(OPUS_SIGNAL_MUSIC));

    switch ( getOutBitrateMode() ) {

        case cbr: {
                int     maxBitrate = getOutBitrate() * 1000;
                if ( !maxBitrate ) {
                    maxBitrate = 96000;
                }
                opus_encoder_ctl(opusEncoder, OPUS_SET_BITRATE(maxBitrate));
                opus_encoder_ctl(opusEncoder, OPUS_SET_VBR(0));
            } break;

        case abr: {
                int     maxBitrate = getOutBitrate() * 1000;
                if ( !maxBitrate ) {
                    maxBitrate = 96000;
                }
                /* set non-managed VBR around the average bitrate */
                opus_encoder_ctl(opusEncoder, OPUS_SET_BITRATE(maxBitrate));
                opus_encoder_ctl(opusEncoder, OPUS_SET_VBR(1));
                opus_encoder_ctl(opusEncoder, OPUS_SET_VBR_CONSTRAINT(1));
            } break;
        case vbr:
                int     maxBitrate = getOutBitrate() * 1000;
                if ( !maxBitrate ) {
                    maxBitrate = 96000;
                }
                /* set non-managed VBR around the average bitrate */
                opus_encoder_ctl(opusEncoder, OPUS_SET_BITRATE(maxBitrate));
                opus_encoder_ctl(opusEncoder, OPUS_SET_VBR(1));
                opus_encoder_ctl(opusEncoder, OPUS_SET_VBR_CONSTRAINT(0));
                break;
    }

    if ( (ret = ogg_stream_init( &oggStreamState, streamSerial++)) ) {
        throw Exception( __FILE__, __LINE__, "ogg stream init error", ret);
    }

    // First, we need to assemble and send a OggOpus header.
    OpusIdHeader header;
    strncpy(header.magic, "OpusHead", 8);
    header.version = 1;
    header.channels = getOutChannel();
    if (opus_encoder_ctl(opusEncoder, OPUS_GET_LOOKAHEAD(&lookahead)) != OPUS_OK ||
        lookahead < 0 || lookahead > 65535)
        throw Exception(__FILE__, __LINE__, "invalid Opus encoder delay");
    header.preskip = lookahead;
    header.samplerate = getInSampleRate();
    header.gain = 0; // technically a fixed-point decimal.
    header.chanmap = 0;

    // And, now we need to send a Opus comment header.
    // Anything after this can be audio.

    char vendor[8] = "darkice";
    char titlestr[7] = "TITLE=";
    OpusCommentHeader::Tags tags[1];
    char name[40];
    CastSink* sink = dynamic_cast<CastSink*>(getSink().get());
    if( sink && sink->getName() ) {
        strncpy(name, (char*)sink->getName(), 39);
        name[39] = 0;
    }
    else {
        strncpy(name, "Darkice Stream", 39);
    }
    tags[0].tag_len = strlen(titlestr) + strlen(name);
    tags[0].tag_str = (char*) malloc( tags[0].tag_len + 1 );
    if( tags[0].tag_str == NULL ) {
        throw Exception( __FILE__, __LINE__, "malloc failed");
    }
    strncpy( tags[0].tag_str, titlestr, tags[0].tag_len);
    strncat( tags[0].tag_str, name, tags[0].tag_len);

    OpusCommentHeader commentHeader;
    strncpy(commentHeader.magic, "OpusTags", 8);
    commentHeader.vendor_length = strlen(vendor);
    commentHeader.vendor_string = vendor;
    commentHeader.num_tags = 1;
    commentHeader.tags = tags;

    ogg_packet      oggHeader;
    ogg_packet      oggCommentHeader;
    memset(&oggHeader, 0, sizeof(oggHeader));
    memset(&oggCommentHeader, 0, sizeof(oggCommentHeader));
    unsigned char* headerData = NULL;
    unsigned char* commentData = NULL;
    int headerLen = 0;
    int commentLen = 0;

    headerLen = header.buildPacket( &headerData);
    commentLen = commentHeader.buildPacket( &commentData);

    oggHeader.packet = headerData;
    oggHeader.bytes = headerLen;
    oggHeader.b_o_s = 1;
    oggHeader.e_o_s = 0;
    oggHeader.granulepos = 0;
    oggHeader.packetno = 0;

    oggCommentHeader.packet = commentData;
    oggCommentHeader.bytes = commentLen;
    oggCommentHeader.b_o_s = 0;
    oggCommentHeader.e_o_s = 0;
    oggCommentHeader.granulepos = 0;
    oggCommentHeader.packetno = 1;

    oggPacketNumber = 2;
    oggGranulePosition = 0;

    ogg_stream_packetin( &oggStreamState, &oggHeader);
    ogg_stream_packetin( &oggStreamState, &oggCommentHeader);

    ogg_page oggPage;
    while ( ogg_stream_flush( &oggStreamState, &oggPage) ) {
        getSink()->write( oggPage.header, oggPage.header_len);
        getSink()->write( oggPage.body, oggPage.body_len);
    }

    free(tags[0].tag_str);
    free(headerData);
    free(commentData);

    if ( converter ) {
#ifdef HAVE_SRC_LIB
        src_reset(converter);
#else
        converter->initialize(resampleRatio, getOutChannel());
#endif
    }

    encoderOpen = true;
    reconnectError = false;

    return true;
}


/*------------------------------------------------------------------------------
 *  Write data to the encoder
 *----------------------------------------------------------------------------*/
unsigned int
OpusLibEncoder :: write ( const void    * buf,
                          unsigned int    len )             
{
    if ( !isOpen() || len == 0 ) {
        return 0;
    }

    const unsigned int channels = getOutChannel();
    const unsigned int bytes = getInBitsPerSample() / 8 * getInChannel();
    const unsigned int frames = len / bytes;
    const size_t start = input.size();
    input.resize(start + frames * getInChannel());
    if (!frames) return 0;
    Util::conv(getInBitsPerSample(), (unsigned char *)buf, frames * bytes,
               &input[start], isInBigEndian());

    // Other outputs share the capture buffer. Downmix only our own copy.
    if (getInChannel() == 2 && channels == 1) {
        for (unsigned int i = 0; i < frames; ++i)
            input[start + i] = (input[start + 2*i] + input[start + 2*i + 1]) / 2;
        input.resize(start + frames);
    }

    size_t used = 0;
    if (!converter) {
        while (input.size() - used >= 480 * channels) {
            std::copy_n(&input[used], 480 * channels, pcm);
            encodePacket(false);
            used += 480 * channels;
        }
    } else {
#ifdef HAVE_SRC_LIB
        // SRC can consume or produce a partial block, especially at startup.
        // Count input and output independently, in frames per channel.
        float in[1024 * 2], out[480 * 2];
        while (used < input.size()) {
            SRC_DATA data = {};
            data.src_ratio = resampleRatio;
            data.input_frames = std::min<size_t>(1024, (input.size() - used) / channels);
            data.output_frames = 480 - pending;
            data.data_in = in;
            data.data_out = out;
            src_short_to_float_array(&input[used], in, data.input_frames * channels);
            int err = src_process(converter, &data);
            if (err)
                throw Exception(__FILE__, __LINE__, "libsamplerate error: ", src_strerror(err));
            if (!data.input_frames_used && !data.output_frames_gen)
                throw Exception(__FILE__, __LINE__, "Opus resampler stalled");
            used += data.input_frames_used * channels;
            src_float_to_short_array(out, pcm + pending * channels,
                                     data.output_frames_gen * channels);
            pending += data.output_frames_gen;
            if (pending == 480) encodePacket(false);
        }
#else
        // aflib takes planar input and output. Wait for a complete input
        // interval (1920 frames at 192 kHz) before asking for 480 frames.
        const size_t count = (getInSampleRate() + 99UL) / 100;
        while (input.size() - used >= count * channels) {
            std::vector<short> planar(count * channels);
            short out[480 * 2];
            for (size_t i = 0; i < count; ++i)
                for (unsigned int c = 0; c < channels; ++c)
                    planar[c * count + i] = input[used + i * channels + c];
            int n = count;
            if (converter->resample(n, 480, planar.data(), out) != 480)
                throw Exception(__FILE__, __LINE__, "Opus resampler error");
            for (unsigned int i = 0; i < 480; ++i)
                for (unsigned int c = 0; c < channels; ++c)
                    pcm[i * channels + c] = out[c * 480 + i];
            encodePacket(false);
            used += count * channels;
        }
#endif
    }
    input.erase(input.begin(), input.begin() + used);
    return frames * bytes;
}

void
OpusLibEncoder :: encodePacket(bool eos, unsigned int frames)
{
    unsigned char packet[1275 * 3 + 7];
    int bytes = opus_encode(opusEncoder, pcm, 480, packet, sizeof(packet));
    if (bytes < 0)
        throw Exception(__FILE__, __LINE__, "Opus encoder error: ", opus_strerror(bytes));
    pending = 0;
    oggGranulePosition += frames;
    opusBlocksOut(bytes, packet, eos);
}

void
OpusLibEncoder :: flush ( void )
{
    if (!isOpen() || reconnectError) return;
    if (!converter && input.size() < 480 * getOutChannel()) {
        std::copy(input.begin(), input.end(), pcm);
        pending = input.size() / getOutChannel();
        input.clear();
    }
    // Feed enough silence to recover the codec delay. The final granule
    // excludes packet padding, so adjacent recordings have no extra gap.
    unsigned int remaining = pending + lookahead;
    while (remaining > 480) {
        std::fill(pcm + pending * getOutChannel(), pcm + 480 * getOutChannel(), 0);
        encodePacket(false);
        remaining -= 480;
    }
    std::fill(pcm + pending * getOutChannel(), pcm + 480 * getOutChannel(), 0);
    encodePacket(true, remaining);
    getSink()->flush();
}


/*------------------------------------------------------------------------------
 *  Send pending Opus blocks to the underlying stream
 *----------------------------------------------------------------------------*/
void
OpusLibEncoder :: opusBlocksOut ( int bytes,
                                  unsigned char* data,
                                  bool eos )               
{
    ogg_packet      oggPacket;
    ogg_page        oggPage;

    oggPacket.packet = data;
    oggPacket.bytes = bytes;
    oggPacket.b_o_s = 0;
    oggPacket.e_o_s = ( eos ) ? 1 : 0;
    oggPacket.granulepos = oggGranulePosition;
    oggPacket.packetno = oggPacketNumber;
    oggPacketNumber++;

    if( ogg_stream_packetin( &oggStreamState, &oggPacket) == 0) {
        while( ogg_stream_pageout( &oggStreamState, &oggPage) ||
            ( eos && ogg_stream_flush( &oggStreamState, &oggPage) ) ) {
            int    written;

            written  = getSink()->write(oggPage.header, oggPage.header_len);
            written += getSink()->write( oggPage.body, oggPage.body_len);

            if ( written < oggPage.header_len + oggPage.body_len ) {
                reconnectError = true;
                // just let go data that could not be written
                reportEvent( 2,
                       "couldn't write full opus data to underlying sink",
                       oggPage.header_len + oggPage.body_len - written);
            }
        }
    } else {
        throw Exception( __FILE__, __LINE__, "internal ogg error");
    }
}


/*------------------------------------------------------------------------------
 *  Close the encoding session
 *----------------------------------------------------------------------------*/
void
OpusLibEncoder :: close ( void )                    
{
    if ( isOpen() ) {
        flush();

        ogg_stream_clear( &oggStreamState);
        opus_encoder_destroy( opusEncoder);
        opusEncoder = NULL;

        encoderOpen = false;
        closeSink();
    }
}


#endif // HAVE_OPUS_LIB

