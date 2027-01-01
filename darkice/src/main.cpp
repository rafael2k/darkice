/*------------------------------------------------------------------------------

   Copyright (c) 2000-2007 Tyrell Corporation. All rights reserved.

   Tyrell DarkIce

   File     : main.cpp
   Version  : $Revision$
   Author   : $Author$
   Location : $HeadURL$
   
   Abstract : 

    Program entry point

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
    along with this program. If not, see <https://www.gnu.org/licenses/>.

------------------------------------------------------------------------------*/

/* ============================================================ include files */

#ifdef HAVE_CONFIG_H
#include "config.h"
#endif

#ifdef HAVE_STDLIB_H
#include <stdlib.h>
#else
#error needs stdlib.h
#endif

#ifdef HAVE_SIGNAL_H
#include <signal.h>
#else
#error needs signal.h
#endif

#include <cerrno>
#include <cstring>
#include <climits>
#include <iostream>
#include <fstream>

#include "Ref.h"
#include "Exception.h"
#include "Util.h"
#include "DarkIce.h"
#ifdef HAVE_FAAC_LIB
#include "FaacEncoder.h"
#endif


/* ===================================================  local data structures */

/*------------------------------------------------------------------------------
 *  The DarkIce object we're running
 *----------------------------------------------------------------------------*/
static Ref<DarkIce>     darkice;


/* ================================================  local constants & macros */

/*------------------------------------------------------------------------------
 *  File identity
 *----------------------------------------------------------------------------*/
static const char fileid[] = "$Id$";

/*------------------------------------------------------------------------------
 *  Default config file name
 *----------------------------------------------------------------------------*/
static const char *DEFAULT_CONFIG_FILE = "/etc/darkice.cfg";


/* ===============================================  local function prototypes */

/*------------------------------------------------------------------------------
 *  Show program usage
 *----------------------------------------------------------------------------*/
static void
showUsage (     std::ostream  & os );

/*------------------------------------------------------------------------------
 *  Handler for the SIGUSR1 signal
 *----------------------------------------------------------------------------*/
static void
sigusr1Handler(int  value);

static void stopHandler(int)
{
    Util::requestStop();
}


/* =============================================================  module code */

// A GLib key file. Keep this query independent of audio hardware, profiles
// and the human-readable banner so frontends can probe an installed binary.
static void showCapabilities()
{
    std::cout << "[darkice]\nprotocol=1\nversion=" VERSION "\nformats="
#ifdef HAVE_LAME_LIB
        "mp3;"
#endif
#ifdef HAVE_VORBIS_LIB
        "vorbis;"
#endif
#ifdef HAVE_OPUS_LIB
        "opus;"
#endif
#ifdef HAVE_FLAC_LIB
        "flac;"
#endif
#if defined(HAVE_FAAC_LIB) || defined(HAVE_FDKAAC_LIB)
        "aac;aacp;"
#endif
#ifdef HAVE_TWOLAME_LIB
        "mp2;"
#endif
        ;
#ifdef HAVE_FDKXHEAAC_LIB
    std::cout << "xaac;";
#elif defined(HAVE_FAAC_LIB)
    if (FaacEncoder::supportsUsac()) std::cout << "xaac;";
#endif
    std::cout << "\ninputs=stdin;"
#ifdef SUPPORT_ALSA_DSP
        "alsa;"
#endif
#ifdef SUPPORT_PULSEAUDIO_DSP
        "pulseaudio;"
#endif
#ifdef SUPPORT_JACK_DSP
        "jack;"
#endif
#ifdef SUPPORT_OSS_DSP
        "oss;"
#endif
#ifdef SUPPORT_SOLARIS_DSP
        "solaris;"
#endif
#ifdef SUPPORT_SERIAL_ULAW
        "serial;"
#endif
#ifdef HAVE_OPENSSL
        "\ntls=true\n";
#else
        "\ntls=false\n";
#endif
#ifdef HAVE_FAAC_LIB
    std::cout << "faac=true\n";
    if (FaacEncoder::supportsUsac()) std::cout << "faac_usac=true\n";
    if (FaacEncoder::supportsPs()) std::cout << "faac_ps=true\n";
#endif
}

/*------------------------------------------------------------------------------
 *  Program entry point
 *----------------------------------------------------------------------------*/
int
main (
    int     argc,
    char  * argv[] )
{
    if (argc == 2 && !std::strcmp(argv[1], "--capabilities")) {
        showCapabilities();
        return 0;
    }
    int     res = -1;

    std::cout << "DarkIce " << VERSION
         << " live audio streamer, https://github.com/rafael2k/darkice"
         << std::endl
         << "Copyright (c) 2000-2007, Tyrell Hungary"
         << std::endl
         << "Copyright (c) 2008-2013, Ákos Maróy and Rafael Diniz"
         << std::endl
         << "Copyright (c) 2014-2027, Rafael Diniz and others"
         << std::endl
         << "This is free software, and you are welcome to redistribute it "
         << std::endl
	 << "under the terms of the GNU General Public License version 3 or"
         << std::endl
	 << "any later version."
         << std::endl << std::endl;

    try {
        const char    * configFileName = DEFAULT_CONFIG_FILE;
        unsigned int    verbosity      = 1;
        int             i;
        const char      opts[] = "hc:v:s:";

        while ( (i = getopt( argc, argv, opts)) != -1 ) {
            switch ( i ) {
                case 'c':
                    configFileName = optarg;
                    break;

                case 's': {
                    char *end = nullptr;
                    errno = 0;
                    long fd = strtol(optarg, &end, 10);
                    if (errno || *end || fd < 3 || fd > INT_MAX)
                        throw Exception(__FILE__, __LINE__, "invalid status descriptor");
                    Util::setStatusFd(static_cast<int>(fd));
                    break;
                }

                case 'v':
                    verbosity = Util::strToL( optarg);
                    break;

                default:
                case ':':
                case '?':
                case 'h':
                    showUsage( std::cout);
                    return 1;
            }
        }

        std::cout << "Using config file: " << configFileName << std::endl;

        std::ifstream       configFile( configFileName);
        Reporter::setReportVerbosity( verbosity );
        Reporter::setReportOutputStream( std::cout );
        Config              config( configFile);

        darkice = new DarkIce( config);

        // Broken pipes must reach the output worker as write errors.
        signal(SIGPIPE, SIG_IGN);
        signal(SIGUSR1, sigusr1Handler);

        // A blocked capture read must be able to return EINTR on shutdown.
        struct sigaction action = {};
        action.sa_handler = stopHandler;
        sigemptyset(&action.sa_mask);
        if (sigaction(SIGTERM, &action, nullptr) < 0 ||
            sigaction(SIGINT, &action, nullptr) < 0)
            throw Exception(__FILE__, __LINE__, "install stop handler", errno);

        res = darkice->run();

    } catch ( Exception   & e ) {
        std::cout << "DarkIce: " << e << std::endl << std::flush;
        _exit(1);
    }

    return res;
}


/*------------------------------------------------------------------------------
 *  Show program usage
 *----------------------------------------------------------------------------*/
static void
showUsage (     std::ostream      & os )
{
    os
    << "usage: darkice [-v n] [-s fd] -c config.file"
    << std::endl
    << std::endl
    << "options:"
    << std::endl
    << "   -c config.file     use configuration file config.file"
    << std::endl
    << "                      if not specified, /etc/darkice.cfg is used"
    << std::endl
    << "   -v n               verbosity level (0 = silent, 10 = loud)"
    << std::endl
    << "   -s fd              send status events to an inherited pipe (fd >= 3)" << std::endl
    << "   --capabilities     print machine-readable build features and exit" << std::endl
    << "   -h                 print this message and exit"
    << std::endl
    << std::endl;
}


/*------------------------------------------------------------------------------
 *  Handle the SIGUSR1 signal here
 *----------------------------------------------------------------------------*/
static void
sigusr1Handler(int    value)
{
    Util::requestCut();
}

