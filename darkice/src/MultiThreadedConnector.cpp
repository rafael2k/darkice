/*------------------------------------------------------------------------------

   Copyright (c) 2000-2007 Tyrell Corporation. All rights reserved.

   Tyrell DarkIce

   File     : MultiThreadedConnector.cpp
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

#ifdef HAVE_SYS_TYPES_H
#include <sys/types.h>
#else
#error need sys/types.h
#endif


#include "Exception.h"
#include "MultiThreadedConnector.h"
#include "Util.h"
#include <vector>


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
MultiThreadedConnector :: init ( bool    reconnect )    
{
    this->reconnect = reconnect;
    running = false;

    pthread_mutex_init( &mutexProduce, 0);
    pthread_cond_init( &condProduce, 0);
    threads = 0;
}


/*------------------------------------------------------------------------------
 *  De-initialize the object
 *----------------------------------------------------------------------------*/
void
MultiThreadedConnector :: strip ( void )                
{
    if (threads) close();

    pthread_cond_destroy( &condProduce);
    pthread_mutex_destroy( &mutexProduce);
}


/*------------------------------------------------------------------------------
 *  Constructor
 *----------------------------------------------------------------------------*/
MultiThreadedConnector :: MultiThreadedConnector (
                                const MultiThreadedConnector &   connector )
                                                            
            : Connector( connector)
{
    init(connector.reconnect);
}

MultiThreadedConnector &
MultiThreadedConnector :: operator= ( const MultiThreadedConnector & connector )
{
    if (this != &connector) {
        if (threads) close();
        Connector::operator=(connector);
        reconnect = connector.reconnect;
    }
    return *this;
}


/*------------------------------------------------------------------------------
 *  Open the source and all the sinks if needed
 *  Create the sink threads
 *----------------------------------------------------------------------------*/
bool
MultiThreadedConnector :: open ( void )                     
{
    unsigned int        i;
    size_t              st;

    if ( !Connector::open() ) {
        return false;
    }

    running = true;

    pthread_attr_init( &threadAttr);
    pthread_attr_getstacksize(&threadAttr, &st);
    if (st < 128 * 1024) {
        reportEvent( 5, "MultiThreadedConnector :: open, stack size ",
                        (long)st);
        st = 128 * 1024;
        pthread_attr_setstacksize(&threadAttr, st);
    }
    pthread_attr_setdetachstate( &threadAttr, PTHREAD_CREATE_JOINABLE);

    threads = new ThreadData[numSinks];
    for ( i = 0; i < numSinks; ++i ) {
        ThreadData    * threadData = threads + i;

        threadData->connector = this;
        threadData->ixSink    = i;
        threadData->accepting = true;
        threadData->isDone    = true;
        if ( pthread_create( &(threadData->thread),
                             &threadAttr,
                             ThreadData::threadFunction,
                             threadData ) ) {
            break;
        }
    }

    // if could not create all, delete the ones created
    if ( i < numSinks ) {
        unsigned int    j;

        // signal to stop for all running threads
        pthread_mutex_lock( &mutexProduce);
        running = false;
        pthread_cond_broadcast( &condProduce);
        pthread_mutex_unlock( &mutexProduce);

        for ( j = 0; j < i; ++j ) {
            pthread_join( threads[j].thread, 0);
        }

        delete[] threads;
        threads = 0;
        pthread_attr_destroy(&threadAttr);
        Connector::close();
        return false;
    }

    return true;
}


/*------------------------------------------------------------------------------
 *  Transfer some data from the source to the sink
 *----------------------------------------------------------------------------*/
std::uint64_t
MultiThreadedConnector :: transfer ( std::uint64_t       bytes,
                                     unsigned int        bufSize,
                                     unsigned int        sec,
                                     unsigned int        usec )
                                                            
{   
    if (!numSinks || !bufSize) return 0;
    std::vector<unsigned char> buffer(bufSize);
    std::uint64_t transferred = 0;
    while (!Util::stopRequested() && (!bytes || transferred < bytes)) {
        // No worker uses the previous block after the completion barrier.
        // Capture may block, retry a removed device, or throw.
        if (!source->canRead(sec, usec)) break;
        unsigned int limit = bufSize;
        if (bytes && bytes - transferred < limit) limit = bytes - transferred;
        unsigned int count = source->read(buffer.data(), limit);
        if (!count) break;

        pthread_mutex_lock(&mutexProduce);
        if (Util::takeCut()) cut();
        dataBuffer = buffer.data();
        dataSize = count;
        for (unsigned int i = 0; i < numSinks; ++i)
            threads[i].isDone = !threads[i].accepting;
        pthread_cond_broadcast(&condProduce);

        // A reconnecting output skips blocks. Pause only if all outputs
        // are offline, so a healthy recording or second station keeps going.
        while (running) {
            bool done = true, active = false;
            for (unsigned int i = 0; i < numSinks; ++i) {
                done &= threads[i].isDone;
                active |= threads[i].accepting;
            }
            // Finish the current block before releasing the shared buffer.
            if (done && (active || Util::stopRequested() ||
                         (bytes && count == bytes - transferred))) break;
            pthread_cond_wait(&condProduce, &mutexProduce);
        }
        bool failed = !running;
        pthread_mutex_unlock(&mutexProduce);
        if (failed)
            throw Exception(__FILE__, __LINE__, "output failed and reconnect is disabled");
        transferred += count;
    }
    return transferred;
}

void
MultiThreadedConnector :: sinkThread(int ixSink)
{
    ThreadData &worker = threads[ixSink];
    Sink *sink = sinks[ixSink].get();
    pthread_mutex_lock(&mutexProduce);
    while (running) {
        while (running && worker.isDone)
            pthread_cond_wait(&condProduce, &mutexProduce);
        if (!running) break;

        try {
            if (worker.cut) {
                worker.cut = false;
                sink->cut();
            }
            if (sink->canWrite(0, 0))
                sink->write(dataBuffer, dataSize);
        } catch (const Exception &e) {
            reportEvent(1, "Output failed", ixSink, e.getDescription());
            if (reconnect) Util::status("output-retrying", ixSink);
            worker.accepting = false;
            if (!reconnect) running = false;
        }
        worker.isDone = true;
        pthread_cond_broadcast(&condProduce);

        // Never hold the producer mutex across close, retry delays, DNS,
        // TCP connection setup or the source login.
        while (running && !worker.accepting) {
            pthread_mutex_unlock(&mutexProduce);
            try {
                sink->close();
            } catch (const Exception &e) {
                reportEvent(2, "Output cleanup", ixSink, e.getDescription());
            }
            if (!Util::stopRequested()) Util::sleep(1L, 0L);
            pthread_mutex_lock(&mutexProduce);
            if (!running || Util::stopRequested()) {
                // Capture may be waiting here with every output offline.
                pthread_cond_broadcast(&condProduce);
                break;
            }
            pthread_mutex_unlock(&mutexProduce);
            bool opened = false;
            try {
                opened = sink->open() && sink->isOpen();
            } catch (const Exception &e) {
                reportEvent(1, "Output reconnect failed", ixSink, e.getDescription());
            }
            pthread_mutex_lock(&mutexProduce);
            worker.accepting = opened;
            if (opened) {
                Util::status("output-ready", ixSink);
                reportEvent(1, "Output reconnected", ixSink);
                pthread_cond_broadcast(&condProduce);
            }
        }
    }
    pthread_mutex_unlock(&mutexProduce);
}


/*------------------------------------------------------------------------------
 *  Signal to each sink to cut what they've done so far, and start anew.
 *----------------------------------------------------------------------------*/
void
MultiThreadedConnector :: cut ( void )                      throw ()
{
    if (!threads) return;
    for ( unsigned int i = 0; i < numSinks; ++i ) {
        threads[i].cut = true;
    }

    // TODO: it might be more appropriate to signal all the threads here
    //       but, they'll get signaled on new data anyway, and it might be
    //       enough for them to cut at that time
}


/*------------------------------------------------------------------------------
 *  Stop the treads
 *  Close the source and all the sinks if needed
 *----------------------------------------------------------------------------*/
void
MultiThreadedConnector :: close ( void )                    
{
    unsigned int    i;

    if (!threads) return;
    // signal to stop for all threads
    pthread_mutex_lock( &mutexProduce);
    running = false;
    pthread_cond_broadcast( &condProduce);
    pthread_mutex_unlock( &mutexProduce);

    // wait for all the threads to finish
    for ( i = 0; i < numSinks; ++i ) {
        pthread_join( threads[i].thread, 0);
    }
    pthread_attr_destroy( &threadAttr);
    delete[] threads;
    threads = 0;
    Connector::close();
}


/*------------------------------------------------------------------------------
 *  The thread function
 *----------------------------------------------------------------------------*/
void *
MultiThreadedConnector :: ThreadData :: threadFunction( void  * param )
{
    struct sched_param  sched;
    int sched_type;
    ThreadData     * threadData = (ThreadData*) param;
    
    pthread_getschedparam( pthread_self(), &sched_type, &sched );

    reportEvent( 5,
                 "MultiThreadedConnector :: ThreadData :: threadFunction, "
                 "was (thread, priority, type): ",
                 param,
	             sched.sched_priority,
                 sched_type == SCHED_FIFO ? "SCHED_FIFO" :
                    sched_type == SCHED_RR ? "SCHED_RR" :
                    sched_type == SCHED_OTHER ? "SCHED_OTHER" :
                    "INVALID"
    );

    sched.sched_priority = 1;
    pthread_setschedparam( pthread_self(), SCHED_FIFO, &sched);

    pthread_getschedparam( pthread_self(), &sched_type, &sched );
    reportEvent( 5,
                 "MultiThreadedConnector :: ThreadData :: threadFunction, "
                 "now is (thread, priority, type): ",
                 param,
	             sched.sched_priority,
                 sched_type == SCHED_FIFO ? "SCHED_FIFO" :
                    sched_type == SCHED_RR ? "SCHED_RR" :
                    sched_type == SCHED_OTHER ? "SCHED_OTHER" :
                    "INVALID"
    );

    threadData->connector->sinkThread( threadData->ixSink);

    return 0;
}

