/*------------------------------------------------------------------------------

   Copyright (c) 2000-2007 Tyrell Corporation. All rights reserved.

   Tyrell DarkIce

   File     : FileSink.cpp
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

#ifdef HAVE_UNISTD_H
#include <unistd.h>
#else
#error need unistd.h
#endif

#ifdef HAVE_STDLIB_H
#include <stdlib.h>
#else
#error need stdlib.h
#endif

#ifdef HAVE_SYS_TYPES_H
#include <sys/types.h>
#else
#error need sys/types.h
#endif

#ifdef HAVE_ERRNO_H
#include <errno.h>
#else
#error need errno.h
#endif

#ifdef HAVE_SYS_STAT_H
#include <sys/stat.h>
#else
#error need sys/stat.h
#endif

#ifdef HAVE_FCNTL_H
#include <fcntl.h>
#else
#error need fcntl.h
#endif

#ifdef HAVE_SYS_TIME_H
#include <sys/time.h>
#else
#error need sys/time.h
#endif

#ifdef HAVE_STRING_H
#include <string.h>
#else
#error need string.h
#endif

#ifdef HAVE_SIGNAL_H
#include <signal.h>
#else
#error need signal.h
#endif


#include <iostream>
#include <sstream>
#include <fstream>
#include <memory>


#include "Util.h"
#include "Exception.h"
#include "FileSink.h"


/* ===================================================  local data structures */


/* ================================================  local constants & macros */

/*------------------------------------------------------------------------------
 *  File identity
 *----------------------------------------------------------------------------*/
static const char fileid[] = "$Id$";


/* ===============================================  local function prototypes */


/* =============================================================  module code */

/*------------------------------------------------------------------------------
 *  Initialize the object
 *----------------------------------------------------------------------------*/
void
FileSink :: init (  const char    * configName,
                    const char    * name,
		    const bool      nameAddDate,
		    const char    * fileDateFormat )
{
    this->configName  = Util::strDup(configName);
    fileName          = Util::strDup(name);
    addDate           = nameAddDate;
    this->fileDateFormat = fileDateFormat ? Util::strDup(fileDateFormat) : 0;
    openedOnce        = false;
    fileDescriptor    = 0;
    fileNameActual    = 0;
}


/*------------------------------------------------------------------------------
 *  De-initialize the object
 *----------------------------------------------------------------------------*/
void
FileSink :: strip ( void)                           
{
    if ( isOpen() ) {
        close();
    }

    delete[] configName;
    delete[] fileName;
    delete[] fileNameActual;
    delete[] fileDateFormat;
}


/*------------------------------------------------------------------------------
 *  Copy Constructor
 *----------------------------------------------------------------------------*/
FileSink :: FileSink (  const FileSink &    fs )    
                : Sink( fs )
{
    int     fd;
    
    init( fs.configName, fs.fileName, fs.addDate, fs.fileDateFormat);
    
    if ( (fd = fs.fileDescriptor ? dup( fs.fileDescriptor) : 0) == -1 ) {
        strip();
        throw Exception( __FILE__, __LINE__, "dup failure");
    }

    fileDescriptor = fd;
}


/*------------------------------------------------------------------------------
 *  Assignment operator
 *----------------------------------------------------------------------------*/
FileSink &
FileSink :: operator= (  const FileSink &    fs )   
{
    if ( this != &fs ) {
        int     fd;

        /* first strip */
        strip();


        /* then build up */
        Sink::operator=( fs );
        
        init( fs.configName, fs.fileName, fs.addDate, fs.fileDateFormat);
        
        if ( (fd = fs.fileDescriptor ? dup( fs.fileDescriptor) : 0) == -1 ) {
            strip();
            throw Exception( __FILE__, __LINE__, "dup failure");
        }

        fileDescriptor = fd;
    }

    return *this;
}


/*------------------------------------------------------------------------------
 *  Check whether a file exists and is regular file
 *----------------------------------------------------------------------------*/
bool
FileSink :: exists ( void ) const               throw ()
{
    struct stat     st;

    if ( stat( (const char*)fileName, &st) == -1 ) {
        return false;
    }

    return S_ISREG( st.st_mode);
}


/*------------------------------------------------------------------------------
 *  Create a file, truncate if already exists
 *----------------------------------------------------------------------------*/
bool
FileSink :: create ( void )                     
{
    int     fd;
    
    if ( isOpen() ) {
        return false;
    }
    /* filemode default to 0666 */
    const int filemode = (S_IRUSR|S_IWUSR|S_IWGRP|S_IRGRP|S_IROTH|S_IWOTH) ;
    /* create the file */
    if (fileNameActual != 0) {
        delete[] fileNameActual;
        fileNameActual = nullptr;
    }

    if ( addDate ) {
         if (fileDateFormat == 0) {
             fileNameActual = Util::fileAddDate(fileName);
         }
         else {
             fileNameActual = Util::fileAddDate( fileName,
                                                 fileDateFormat );
         }
    }
    else {
        fileNameActual = Util::strDup(fileName);
    }


    if ( (fd = ::creat( fileNameActual, filemode)) == -1 ) {
        reportEvent( 3, "can't create file", fileNameActual, errno);
        return false;
    }

    ::close( fd);
    return true;
}


/*------------------------------------------------------------------------------
 *  Open the file
 *----------------------------------------------------------------------------*/
bool
FileSink :: open ( void )                       
{
    if ( isOpen() ) {
        return false;
    }

    // Existing files skip create(), so resolve their output path here too.
    if ( !fileNameActual ) {
        if ( addDate ) {
            if ( !create() ) return false;
        } else {
            fileNameActual = Util::strDup(fileName);
        }
    }
    int flags = O_WRONLY | (openedOnce ? O_APPEND : O_TRUNC);
    if ( (fileDescriptor = ::open( fileNameActual, flags, 0)) == -1 ) {
        fileDescriptor = 0;
        return false;
    }
    openedOnce = true;
    return true;
}


/*------------------------------------------------------------------------------
 *  Check whether the file can be written to
 *----------------------------------------------------------------------------*/
bool
FileSink :: canWrite (     unsigned int    sec,
                           unsigned int    usec )   
{
    fd_set              fdset;
    struct timespec     timespec;
    sigset_t            sigset;
    int                 ret;

    if ( !isOpen() ) {
        return false;
    }

    FD_ZERO( &fdset);
    FD_SET( fileDescriptor, &fdset);

    timespec.tv_sec  = sec;
    timespec.tv_nsec = usec * 1000L;

    // mask out SIGUSR1, as we're expecting that signal for other reasons
    sigemptyset(&sigset);
    sigaddset(&sigset, SIGUSR1);

    ret = pselect( fileDescriptor + 1, NULL, &fdset, NULL, &timespec, &sigset);
    
    if ( ret == -1 ) {
        throw Exception( __FILE__, __LINE__, "select error");
    }

    return ret > 0;
}


/*------------------------------------------------------------------------------
 *  Write to the FileSink
 *----------------------------------------------------------------------------*/
unsigned int
FileSink :: write (    const void    * buf,
                       unsigned int    len )        
{
    ssize_t     ret;

    if ( !isOpen() ) {
        return 0;
    }

    ret = ::write( fileDescriptor, buf, len);

    if ( ret == -1 ) {
        if ( errno == EAGAIN ) {
            ret = 0;
        } else {
            throw Exception( __FILE__, __LINE__, "write error", errno);
        }
    }

    return ret;
}


/*------------------------------------------------------------------------------
 *  Get the file name to where to move the data saved so far.
 *  The trick is to read the file name from a file named
 *  /tmp/darkice.$configName.$PID , where:
 *   - $configName is the name of the configuration section for this file sink
 *   - $PID is the current process id
 *----------------------------------------------------------------------------*/
std::string
FileSink :: getArchiveFileName ( void )             
{
    pid_t               pid = getpid();
    std::stringstream   metaFileName;

    metaFileName << "/tmp/darkice." << configName << "." << pid;

    std::ifstream   ifs(metaFileName.str().c_str());
    if (!ifs && addDate && errno == ENOENT) return {};
    std::string destination;
    if (!std::getline(ifs, destination) || destination.empty())
        throw Exception(__FILE__, __LINE__, "missing archive destination in ", metaFileName.str().c_str(), 0);
    return destination;
}

// Check the destination before an encoder writes its end-of-stream marker.
// A dated recording can rotate without the legacy archive instruction file.
bool FileSink::prepareCut()
{
    if (!isOpen()) return false;
    try {
        archiveName = getArchiveFileName();
        if (addDate) {
            std::unique_ptr<char[]> dated(fileDateFormat ?
                Util::fileAddDate(fileName, fileDateFormat) : Util::fileAddDate(fileName));
            nextName = dated.get();
        } else {
            nextName = fileName;
        }
    } catch (const Exception &e) {
        reportEvent(1, "Recording cut skipped", e.getDescription());
        return false;
    }
    if ((!archiveName.empty() && (archiveName == nextName || !access(archiveName.c_str(), F_OK))) ||
        (addDate && !access(nextName.c_str(), F_OK))) {
        reportEvent(1, "Recording cut skipped: destination already exists");
        return false;
    }
    return true;
}

void FileSink::cut()
{
    if (!isOpen() || nextName.empty()) return;
    std::unique_ptr<char[]> next(Util::strDup(nextName.c_str()));
    // Keep the old descriptor writable until its replacement is ready.
    // link() refuses an existing archive instead of overwriting it.
    if (!archiveName.empty()) {
        if (::link(fileNameActual, archiveName.c_str()) != 0) {
            reportEvent(1, "Cannot archive recording to", archiveName, errno);
            return;
        }
        if (::unlink(fileNameActual) != 0) {
            reportEvent(1, "Cannot remove old recording name", fileNameActual, errno);
            ::unlink(archiveName.c_str());
            return;
        }
    }
    int fd = ::open(next.get(), O_WRONLY | O_CREAT | O_EXCL, 0666);
    if (fd < 0) {
        reportEvent(1, "Cannot start next recording", next.get(), errno);
        if (!archiveName.empty()) {
            // The old recording is still open under its archive name.
            delete[] fileNameActual;
            fileNameActual = Util::strDup(archiveName.c_str());
        }
        return;
    }
    ::close(fileDescriptor);
    fileDescriptor = fd;
    delete[] fileNameActual;
    fileNameActual = next.release();
    nextName.clear();
}

/*------------------------------------------------------------------------------
 *  Close the FileSink
 *----------------------------------------------------------------------------*/
void
FileSink :: close ( void )                          
{
    if ( !isOpen() ) {
        return;
    }

    flush();
    ::close( fileDescriptor);
    fileDescriptor = 0;
}


