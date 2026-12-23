/* ============================================================ include files */

#ifdef HAVE_CONFIG_H
#include "config.h"
#endif

// compile only if configured for Ogg / FLAC
#ifdef HAVE_FLAC_LIB

#include <stdio.h>
#include <string.h>
#include <unistd.h>

#include <cstring>
#include <cstdlib>
#include <vector>

#include "Exception.h"
#include "Util.h"
#include "FlacLibEncoder.h"
#include "CastSink.h"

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
FlacLibEncoder :: init ( unsigned int compression )

{

    this->compression = compression;

    if ( getInBitsPerSample() != 16 && getInBitsPerSample() != 24 ) {
        throw Exception( __FILE__, __LINE__,
                         "FLAC requires 16 or 24 bits per sample",
                         getInBitsPerSample() );
    }

    if ( getInChannel() != 1 && getInChannel() != 2 ) {
        throw Exception( __FILE__, __LINE__,
                         "FLAC requires mono or stereo",
                         getInChannel() );
    }

    if ( getOutSampleRate() != getInSampleRate() ) {
        throw Exception( __FILE__, __LINE__,
                         "resampling not supported at the moment");
    }

    if ( compression < 0 || compression > 8 ) {
        throw Exception( __FILE__, __LINE__,
                         "unsupported compression level for the encoder",
                         compression );
    }

    encoderOpen = false;
}


/*------------------------------------------------------------------------------
 *  Start an encoding session
 *----------------------------------------------------------------------------*/
bool
FlacLibEncoder :: open ( void )

{
    if ( isOpen() ) {
        close();
    }

    // open the underlying sink
    if ( !getSink()->open() ) {
        throw Exception( __FILE__, __LINE__,
                         "FLAC lib opening underlying sink error");
    }

    se = FLAC__stream_encoder_new();
    if (!se) {
        getSink()->close();
        throw Exception( __FILE__, __LINE__,
                         "FLAC encoder creation error");
    }
    FLAC__stream_encoder_set_channels(se, getInChannel());
    FLAC__stream_encoder_set_ogg_serial_number(se, rand());
    FLAC__stream_encoder_set_bits_per_sample(se, getInBitsPerSample());
    FLAC__stream_encoder_set_sample_rate(se, getInSampleRate());
    FLAC__stream_encoder_set_compression_level(se, this->compression);

    FLAC__StreamEncoderInitStatus status;
    status = FLAC__stream_encoder_init_ogg_stream(se, NULL,
                   FlacLibEncoder::encoder_cb,
                   NULL, NULL, NULL, this);
    if (status != FLAC__STREAM_ENCODER_INIT_STATUS_OK) {
        FLAC__stream_encoder_delete(se);
        se = NULL;
        getSink()->close();
        throw Exception( __FILE__, __LINE__,
                         "FLAC encoder initialisation failed");
    }

    encoderOpen = true;

    return true;
}

/*------------------------------------------------------------------------------
 * Callback function for the FLAC encoder
 *----------------------------------------------------------------------------*/
FLAC__StreamEncoderWriteStatus
FlacLibEncoder :: encoder_cb (const FLAC__StreamEncoder *encoder,
                              const FLAC__byte buffer[],
                              size_t len,
                              uint32_t samples,
                              uint32_t current_frame,
                              void *flacencoder ) {
    FlacLibEncoder *fle = (FlacLibEncoder*)flacencoder;
    // Report failed writes through the libFLAC callback contract. The
    // worker will restart the stream when process_interleaved fails.
    unsigned int written;
    try {
        written = fle->getSink()->write(buffer, len);
    } catch (const Exception &) {
        return FLAC__STREAM_ENCODER_WRITE_STATUS_FATAL_ERROR;
    }
    if (written != len) return FLAC__STREAM_ENCODER_WRITE_STATUS_FATAL_ERROR;
    // Write callback is called twice; once for the page header, once for the
    // page body. When page header is written, samples is 0.
    if (samples != 0) {
        fle->written = written;
    }
    return FLAC__STREAM_ENCODER_WRITE_STATUS_OK;
}

/*------------------------------------------------------------------------------
 *  Write data to the encoder
 *----------------------------------------------------------------------------*/
unsigned int
FlacLibEncoder :: write ( const void   * buf,
                          unsigned int   len )
{
    if ( !isOpen() || len == 0 ) {
        return 0;
    }
    this->written = 0;

    unsigned int   bitsPerSample = getInBitsPerSample();
    unsigned char *b = (unsigned char*)buf;
    const uint32_t samples = len / (bitsPerSample / 8);
    const uint32_t samples_per_channel = samples / getInChannel();
    std::vector<FLAC__int32> buffer(samples);
    if (bitsPerSample == 24) {
        for (uint32_t i = 0; i < samples; ++i)
            buffer[i] = Util::readS24LE(b + 3*i);
    } else {
        Util::conv<FLAC__int32>(bitsPerSample, b, len, buffer.data(), isInBigEndian());
    }
    if (!FLAC__stream_encoder_process_interleaved(se, buffer.data(), samples_per_channel)) {
        throw Exception(__FILE__, __LINE__, "FLAC encoder error: ",
                        FLAC__stream_encoder_get_resolved_state_string(se));
    }
    return this->written;
}

/*------------------------------------------------------------------------------
 *  Close the encoding session
 *----------------------------------------------------------------------------*/
void
FlacLibEncoder :: close ( void )

{
    if ( isOpen() ) {

        bool finished = FLAC__stream_encoder_finish(se);
        FLAC__stream_encoder_delete(se);
        se = NULL;

        encoderOpen = false;

        if (!finished) {
            getSink()->close();
            throw Exception(__FILE__, __LINE__, "FLAC stream finalization failed");
        }
        getSink()->flush();
        getSink()->close();
    }
}

/*------------------------------------------------------------------------------
 *  Flush the data from the encoder
 *----------------------------------------------------------------------------*/
void
FlacLibEncoder :: flush ( void )

{
    if ( !isOpen() ) {
        return;
    }

    getSink()->flush();
}

#endif // HAVE_FLAC_LIB
