/*------------------------------------------------------------------------------

   Copyright (c) 2000-2007 Tyrell Corporation. All rights reserved.

   Copyright (c) 2004
   LS Informationstechnik (LIKE)
   University of Erlangen Nuremberg
   All rights reserved.

   Tyrell DarkIce

   File     : AlsaDspSource.cpp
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

#include "AudioSource.h"

// compile only if configured for ALSA
#ifdef SUPPORT_ALSA_DSP

#ifdef HAVE_CONFIG_H
#include "config.h"
#endif

#include "Util.h"
#include "Exception.h"
#include "AlsaDspSource.h"


/* ===================================================  local data structures */


/* ================================================  local constants & macros */

/*------------------------------------------------------------------------------
 *  File identity
 *----------------------------------------------------------------------------*/
static const char fileid[] = "$Id$";


/* ===============================================  local function prototypes */


/* =============================================================  module code */

/*------------------------------------------------------------------------------
 *  Tell if source id big endian
 *----------------------------------------------------------------------------*/
bool
AlsaDspSource :: isBigEndian ( void ) const                  throw ()
{
    return getBitsPerSample() != 24 && SND_PCM_FORMAT_S16 == SND_PCM_FORMAT_S16_BE;
}


/*------------------------------------------------------------------------------
 *  Initialize the object
 *----------------------------------------------------------------------------*/
void
AlsaDspSource :: init (  const char      * name )
{
    pcmName       = Util::strDup( name);
    captureHandle = 0;
    bufferTime    = 1000000; // Do 1s buffering
}

void
AlsaDspSource :: configureInput(const char *format, bool retry)
{
    reconnect = retry;
    if (!format) return;
    if (getBitsPerSample() != 24)
        throw Exception(__FILE__, __LINE__, "sampleFormat requires bitsPerSample = 24");
    if (Util::strEq(format, "S24_LE"))
        requestedFormat = SND_PCM_FORMAT_S24_LE;
    else if (Util::strEq(format, "S24_3LE"))
        requestedFormat = SND_PCM_FORMAT_S24_3LE;
    else
        throw Exception(__FILE__, __LINE__, "sampleFormat must be S24_LE or S24_3LE");
}


/*------------------------------------------------------------------------------
 *  De-initialize the object
 *----------------------------------------------------------------------------*/
void
AlsaDspSource :: strip ( void )
{
    if ( isOpen() ) {
        close();
    }

    delete[] pcmName;
}


/*------------------------------------------------------------------------------
 *  Open the audio source
 *----------------------------------------------------------------------------*/
bool
AlsaDspSource :: open ( void )
{
    unsigned int        u;
    snd_pcm_format_t    format;
    snd_pcm_hw_params_t *hwParams;

    if ( isOpen() ) {
        return false;
    }

    switch ( getBitsPerSample() ) {
        case 8:
            format = SND_PCM_FORMAT_S8;
            break;

        case 16:
            format = SND_PCM_FORMAT_S16;
            break;
            
        case 24:
            format = requestedFormat;
            break;
        default:
            throw Exception(__FILE__, __LINE__, "ALSA expects 8, 16 or 24 bits per sample");
    }

    if (snd_pcm_open(&captureHandle, pcmName, SND_PCM_STREAM_CAPTURE, 0) < 0) {
        captureHandle = 0;
        return false;
    }

    if (snd_pcm_hw_params_malloc(&hwParams) < 0) {
        close();
        throw Exception( __FILE__, __LINE__, "can't alloc hardware "\
                        "parameter structure");
    }

    if (snd_pcm_hw_params_any(captureHandle, hwParams) < 0) {
        snd_pcm_hw_params_free(hwParams);
        close();
        throw Exception( __FILE__, __LINE__, "can't initialize hardware "\
                        "parameter structure");
    }

    if (snd_pcm_hw_params_set_access(captureHandle, hwParams,
                                     SND_PCM_ACCESS_RW_INTERLEAVED) < 0) {
        snd_pcm_hw_params_free(hwParams);
        close();
        throw Exception( __FILE__, __LINE__, "can't set access type");
    }

    // A card can advertise both 24-bit layouts but support just one at
    // the requested rate and channel count. Constrain those first.
    const bool native24 = getBitsPerSample() == 24;
    if (native24 &&
        (snd_pcm_hw_params_set_channels(captureHandle, hwParams, getChannel()) < 0 ||
         snd_pcm_hw_params_set_rate(captureHandle, hwParams, getSampleRate(), 0) < 0)) {
        snd_pcm_hw_params_free(hwParams);
        close();
        throw Exception(__FILE__, __LINE__, "unsupported 24-bit channel count or sample rate");
    }
    if (format == SND_PCM_FORMAT_UNKNOWN) {
        format = snd_pcm_hw_params_test_format(captureHandle, hwParams, SND_PCM_FORMAT_S24_LE) == 0
               ? SND_PCM_FORMAT_S24_LE : SND_PCM_FORMAT_S24_3LE;
    }
    if (snd_pcm_hw_params_set_format(captureHandle, hwParams, format) < 0) {
        snd_pcm_hw_params_free(hwParams);
        close();
        throw Exception( __FILE__, __LINE__, "can't set sample format");
    }

    // The encoder and duration counter already use the configured rate.
    // Accepting ALSA's nearest alternative changes both pitch and timing.
    if (!native24 && snd_pcm_hw_params_set_rate(captureHandle, hwParams,
                                                 getSampleRate(), 0) < 0) {
        snd_pcm_hw_params_free(hwParams);
        close();
        throw Exception(__FILE__, __LINE__, "unsupported ALSA sample rate", getSampleRate());
    }

    u = getChannel();
    if (!native24 &&
        snd_pcm_hw_params_set_channels(captureHandle, hwParams, u) < 0) {
        snd_pcm_hw_params_free(hwParams);
        close();
        throw Exception( __FILE__, __LINE__, "can't set channels", u);
    }

    u = 4;
    if (snd_pcm_hw_params_set_periods_near(captureHandle, hwParams, &u, 0)
                                                                          < 0) {
        snd_pcm_hw_params_free(hwParams);
        close();
        throw Exception( __FILE__, __LINE__, "can't set interrupt frequency");
    }

    u = getBufferTime();
    if (snd_pcm_hw_params_set_buffer_time_near(captureHandle, hwParams, &u, 0)
                                                                          < 0) {
        snd_pcm_hw_params_free(hwParams);
        close();
        throw Exception( __FILE__, __LINE__, "can't set buffer size");
    }

    if (snd_pcm_hw_params(captureHandle, hwParams) < 0) {
        snd_pcm_hw_params_free(hwParams);
        close();
        throw Exception( __FILE__, __LINE__, "can't set hardware parameters");
    }

    snd_pcm_hw_params_free(hwParams);

    if (snd_pcm_prepare(captureHandle) < 0) {
        close();
        throw Exception( __FILE__, __LINE__, "can't prepare audio interface "\
                        "for use");
    }

    padded = format == SND_PCM_FORMAT_S24_LE;
    bytesPerFrame = getSampleSize();
    reportEvent(2, "ALSA capture format", snd_pcm_format_name(format));

    return true;
}


/*------------------------------------------------------------------------------
 *  Check whether read() would return anything
 *----------------------------------------------------------------------------*/
bool
AlsaDspSource :: canRead ( unsigned int    sec,
                           unsigned int    usec )
{
    // Blocking snd_pcm_readi starts prepared capture devices automatically.
    return isOpen();
}


/*------------------------------------------------------------------------------
 *  Read from the audio source
 *----------------------------------------------------------------------------*/
unsigned int
AlsaDspSource :: read (    void          * buf,
                           unsigned int    len )
{
    if (!isOpen() || len < (unsigned int)bytesPerFrame) return 0;
    const unsigned int frames = len / bytesPerFrame;
    for (;;) {
        if (padded) capture.resize(frames * getChannel() * 4);
        snd_pcm_sframes_t count = readFrames(padded ? capture.data() : buf, frames);
        // Some ALSA plugins report a full block even after an interrupted
        // read. Finish with the last block delivered before the stop request.
        if (Util::stopRequested()) return 0;
        if (count > 0) {
            // Both ALSA layouts become packed little-endian PCM. Only the
            // unused high byte of S24_LE is discarded.
            if (padded) {
                unsigned char *dst = static_cast<unsigned char *>(buf);
                for (size_t i = 0; i < size_t(count) * getChannel(); ++i)
                    memcpy(dst + 3*i, capture.data() + 4*i, 3);
            }
            return count * bytesPerFrame;
        }
        if (count == -EINTR) continue;
        if (count == -EAGAIN) {
            count = snd_pcm_wait(captureHandle, 100);
            if (count >= 0 || count == -EINTR) continue;
        }
        if (count == -EPIPE || count == -ESTRPIPE) {
            reportEvent(1, "ALSA capture interrupted", snd_strerror(count));
            count = snd_pcm_recover(captureHandle, count, 1);
            if (!count) continue;
        }
        if (snd_pcm_state(captureHandle) == SND_PCM_STATE_DISCONNECTED) count = -ENODEV;
        if (!count) return 0;
        close();
        if (!reconnect || (count != -ENODEV && count != -ENXIO &&
                           count != -EIO && count != -EBADFD))
            throw Exception(__FILE__, __LINE__, "ALSA capture failed: ", snd_strerror(count));

        // Reopen only after a previously working input disappears. Keep
        // encoders open across the gap and retry the original device name.
        Util::status("input-retrying");
        reportEvent(1, "ALSA input disconnected, retrying", pcmName);
        do {
            Util::sleep(1L, 0L);
            if (Util::stopRequested()) return 0;
            try {
                if (open()) break;
            } catch (const Exception &e) {
                reportEvent(2, "ALSA reopen failed", e.getDescription());
            }
        } while (!Util::stopRequested());
        if (Util::stopRequested()) return 0;
        Util::status("input-ready");
        reportEvent(1, "ALSA input restored", pcmName);
    }
}


/*------------------------------------------------------------------------------
 *  Close the audio source
 *----------------------------------------------------------------------------*/
void
AlsaDspSource :: close ( void )
{
    if ( !isOpen() ) {
        return;
    }

    snd_pcm_close(captureHandle);

    captureHandle  = 0;
}

#endif // HAVE_ALSA_LIB

