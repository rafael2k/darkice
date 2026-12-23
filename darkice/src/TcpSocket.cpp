/*------------------------------------------------------------------------------

   Copyright (c) 2000-2007 Tyrell Corporation. All rights reserved.

   Tyrell DarkIce

   File     : TcpSocket.cpp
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

#ifdef HAVE_STRING_H
#include <string.h>
#else
#error need string.h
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

#ifdef HAVE_SYS_SOCKET_H
#include <sys/socket.h>
#else
#error need sys/socket.h
#endif

#ifdef HAVE_NETINET_IN_H
#include <netinet/in.h>
#else
#error need netinet/in.h
#endif

#ifdef HAVE_NETDB_H
#include <netdb.h>
#else
#error need netdb.h
#endif

#ifdef HAVE_UNISTD_H
#include <unistd.h>
#else
#error need unistd.h
#endif

#ifdef HAVE_SYS_TIME_H
#include <sys/time.h>
#else
#error need sys/time.h
#endif

#ifdef HAVE_SIGNAL_H
#include <signal.h>
#else
#error need signal.h
#endif


#include <arpa/inet.h>
#include <fcntl.h>
#include <poll.h>
#include <cstdio>
#include <memory>
#ifdef HAVE_OPENSSL
#include <openssl/ssl.h>
#include <openssl/err.h>
#include <openssl/x509v3.h>
#endif
#include "Util.h"
#include "Exception.h"
#include "TcpSocket.h"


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
TcpSocket :: init (   const char    * host,
                      unsigned short  port )          
{
    this->host   = Util::strDup( host);
    this->port   = port;
    this->sockfd = -1;
}


/*------------------------------------------------------------------------------
 *  De-initialize the object
 *----------------------------------------------------------------------------*/
void
TcpSocket :: strip ( void)                           
{
    if ( isOpen() ) {
        close();
    }

    delete[] host;
}


/*------------------------------------------------------------------------------
 *  Copy Constructor
 *----------------------------------------------------------------------------*/
TcpSocket :: TcpSocket (  const TcpSocket &    ss )    
                : Source( ss), Sink( ss )
{
#ifdef HAVE_OPENSSL
    if (ss.tls && ss.isOpen())
        throw Exception(__FILE__, __LINE__, "cannot duplicate an active TLS session");
    tls = ss.tls;
    caFile = ss.caFile;
#endif
    init(ss.host, ss.port);
    if (ss.isOpen() && (sockfd = dup(ss.sockfd)) < 0) {
        strip();
        throw Exception(__FILE__, __LINE__, "dup failure");
    }
}

TcpSocket &
TcpSocket :: operator=(const TcpSocket &ss)
{
    if (this != &ss) {
        TcpSocket copy(ss);
        std::swap(host, copy.host);
        std::swap(port, copy.port);
        std::swap(sockfd, copy.sockfd);
#ifdef HAVE_OPENSSL
        std::swap(tls, copy.tls);
        caFile.swap(copy.caFile);
        std::swap(session, copy.session);
#endif
    }
    return *this;
}

void
TcpSocket :: enableTls(const char *ca)
{
#ifdef HAVE_OPENSSL
    if (isOpen()) throw Exception(__FILE__, __LINE__, "socket already open");
    tls = true;
    caFile = ca ? ca : "";
#else
    throw Exception(__FILE__, __LINE__, "TLS requires DarkIce built with OpenSSL");
#endif
}

#ifdef HAVE_OPENSSL
void
TcpSocket :: startTls()
{
    ERR_clear_error();
    std::unique_ptr<SSL_CTX, decltype(&SSL_CTX_free)> ctx(
        SSL_CTX_new(TLS_client_method()), SSL_CTX_free);
    if (!ctx || SSL_CTX_set_min_proto_version(ctx.get(), TLS1_2_VERSION) != 1)
        throw Exception(__FILE__, __LINE__, "TLS context initialization failed");
    SSL_CTX_set_verify(ctx.get(), SSL_VERIFY_PEER, nullptr);
    int trusted = caFile.empty() ? SSL_CTX_set_default_verify_paths(ctx.get())
                                 : SSL_CTX_load_verify_locations(ctx.get(), caFile.c_str(), nullptr);
    if (trusted != 1)
        throw Exception(__FILE__, __LINE__, "cannot load TLS CA certificates");

    std::unique_ptr<SSL, decltype(&SSL_free)> ssl(SSL_new(ctx.get()), SSL_free);
    if (!ssl || SSL_set_fd(ssl.get(), sockfd) != 1)
        throw Exception(__FILE__, __LINE__, "TLS socket setup failed");

    unsigned char address[16];
    if (inet_pton(AF_INET, host, address) == 1 || inet_pton(AF_INET6, host, address) == 1) {
        if (X509_VERIFY_PARAM_set1_ip_asc(SSL_get0_param(ssl.get()), host) != 1)
            throw Exception(__FILE__, __LINE__, "TLS IP verification setup failed");
    } else {
        SSL_set_hostflags(ssl.get(), X509_CHECK_FLAG_NO_PARTIAL_WILDCARDS);
        if (SSL_set_tlsext_host_name(ssl.get(), host) != 1 || SSL_set1_host(ssl.get(), host) != 1)
            throw Exception(__FILE__, __LINE__, "TLS hostname verification setup failed");
    }
    if (SSL_connect(ssl.get()) != 1) {
        long result = SSL_get_verify_result(ssl.get());
        if (result != X509_V_OK)
            throw Exception(__FILE__, __LINE__, "TLS certificate verification failed: ",
                            X509_verify_cert_error_string(result));
        throw Exception(__FILE__, __LINE__, "TLS handshake failed");
    }
    session = ssl.release();
}
#endif

static int connectAddress(const sockaddr *addr, socklen_t len)
{
    int fd = socket(addr->sa_family, SOCK_STREAM, IPPROTO_TCP);
    if (fd < 0) return -1;

    // Limit both connection setup and blocking login/stream I/O.
    int flags = fcntl(fd, F_GETFL);
    timeval timeout = {5, 0};
    bool ok = flags >= 0 && fcntl(fd, F_SETFL, flags | O_NONBLOCK) == 0;
    if (ok && connect(fd, addr, len) < 0) {
        ok = false;
        if (errno == EINPROGRESS) {
            pollfd ready = {fd, POLLOUT, 0};
            int result = poll(&ready, 1, 5000);
            if (result > 0) {
                int error;
                socklen_t size = sizeof(error);
                if (getsockopt(fd, SOL_SOCKET, SO_ERROR, &error, &size) == 0) {
                    errno = error;
                    ok = !error;
                }
            } else if (result == 0) errno = ETIMEDOUT;
        }
    }
    if (!ok || fcntl(fd, F_SETFL, flags) < 0 ||
        setsockopt(fd, SOL_SOCKET, SO_SNDTIMEO, &timeout, sizeof(timeout)) < 0 ||
        setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &timeout, sizeof(timeout)) < 0) {
        int error = errno;
        ::close(fd);
        errno = error;
        return -1;
    }
    int on = 1;
    setsockopt(fd, SOL_SOCKET, SO_KEEPALIVE, &on, sizeof(on));
    return fd;
}

bool
TcpSocket :: open ( void )                       
{
    if (isOpen()) return false;
#ifdef HAVE_GETADDRINFO
    addrinfo hints = {};
    hints.ai_socktype = SOCK_STREAM;
    hints.ai_family = AF_UNSPEC;
    char service[6];
    snprintf(service, sizeof(service), "%u", unsigned(port));
    addrinfo *addresses;
    int status = getaddrinfo(host, service, &hints, &addresses);
    if (status)
        throw Exception(__FILE__, __LINE__, "getaddrinfo: ", gai_strerror(status));
    for (addrinfo *addr = addresses; addr; addr = addr->ai_next) {
        sockfd = connectAddress(addr->ai_addr, addr->ai_addrlen);
        if (isOpen()) break;
    }
    int error = errno;
    freeaddrinfo(addresses);
#else
    hostent *entry = gethostbyname(host);
    if (!entry) throw Exception(__FILE__, __LINE__, "gethostbyname error");
    sockaddr_in addr = {};
    addr.sin_family = AF_INET;
    addr.sin_port = htons(port);
    memcpy(&addr.sin_addr, entry->h_addr_list[0], sizeof(addr.sin_addr));
    sockfd = connectAddress(reinterpret_cast<sockaddr *>(&addr), sizeof(addr));
    int error = errno;
#endif
    if (!isOpen()) throw Exception(__FILE__, __LINE__, "connect error", error);
#ifdef HAVE_OPENSSL
    if (tls) {
        try {
            startTls();
        } catch (...) {
            close();
            throw;
        }
    }
#endif
    return true;
}


/*------------------------------------------------------------------------------
 *  Check whether read() would return anything
 *----------------------------------------------------------------------------*/
bool
TcpSocket :: canRead (      unsigned int    sec,
                            unsigned int    usec )      
{
    fd_set              fdset;
    struct timespec     timespec;
    sigset_t            sigset;
    int                 ret;

    if ( !isOpen() ) {
        return false;
    }

#ifdef HAVE_OPENSSL
    if (session && SSL_pending(session)) return true;
#endif
    FD_ZERO( &fdset);
    FD_SET( sockfd, &fdset);

    timespec.tv_sec  = sec;
    timespec.tv_nsec = usec * 1000L;

    // mask out SIGUSR1, as we're expecting that signal for other reasons
    sigemptyset(&sigset);
    sigaddset(&sigset, SIGUSR1);

    ret = pselect( sockfd + 1, &fdset, NULL, NULL, &timespec, &sigset);

    if ( ret == -1 ) {
        if (errno == EINTR) return false;
        close();
        throw Exception(__FILE__, __LINE__, "select error");
    }

    return ret > 0;
}


/*------------------------------------------------------------------------------
 *  Read from the socket
 *----------------------------------------------------------------------------*/
unsigned int
TcpSocket :: read (     void          * buf,
                        unsigned int    len )       
{
    int         ret;

    if ( !isOpen() ) {
        return 0;
    }

#ifdef HAVE_OPENSSL
    if (session) {
        size_t n;
        ERR_clear_error();
        if (SSL_read_ex(session, buf, len, &n) == 1) return n;
        SSL_free(session);
        session = nullptr;
        close();
        throw Exception(__FILE__, __LINE__, "TLS receive failed");
    }
#endif
    do {
        ret = recv(sockfd, buf, len, 0);
    } while (ret < 0 && errno == EINTR);
    if (ret < 0) {
        int error = errno;
        close();
        throw Exception(__FILE__, __LINE__, "receive error", error);
    }
    return ret;
}


/*------------------------------------------------------------------------------
 *  Check whether write() would send anything
 *----------------------------------------------------------------------------*/
bool
TcpSocket :: canWrite (    unsigned int    sec,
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
    FD_SET( sockfd, &fdset);

    timespec.tv_sec  = sec;
    timespec.tv_nsec = usec * 1000L;

    // mask out SIGUSR1, as we're expecting that signal for other reasons
    sigemptyset(&sigset);
    sigaddset(&sigset, SIGUSR1);

    ret = pselect( sockfd + 1, NULL, &fdset, NULL, &timespec, &sigset);
    
    if ( ret == -1 ) {
        if (errno == EINTR) return false;
        close();
        throw Exception(__FILE__, __LINE__, "select error");
    }
  
    return ret > 0;
}


/*------------------------------------------------------------------------------
 *  Write to the socket
 *----------------------------------------------------------------------------*/
unsigned int
TcpSocket :: write (    const void    * buf,
                        unsigned int    len )       
{
    int         ret;

    if ( !isOpen() ) {
        return 0;
    }

#ifdef HAVE_OPENSSL
    if (session) {
        if (!len) return 0;
        size_t n;
        ERR_clear_error();
        if (SSL_write_ex(session, buf, len, &n) == 1) return n;
        SSL_free(session);
        session = nullptr;
        close();
        throw Exception(__FILE__, __LINE__, "TLS send failed");
    }
#endif
    do {
#ifdef HAVE_MSG_NOSIGNAL
        ret = send(sockfd, buf, len, MSG_NOSIGNAL);
#else
        ret = send(sockfd, buf, len, 0);
#endif
    } while (ret < 0 && errno == EINTR);
    if (ret < 0) {
        int error = errno;
        close();
        throw Exception(__FILE__, __LINE__, "send error", error);
    }
    return ret;
}


/*------------------------------------------------------------------------------
 *  Close the socket
 *----------------------------------------------------------------------------*/
void
TcpSocket :: close ( void )                          
{
    if ( !isOpen() ) {
        return;
    }

#ifdef HAVE_OPENSSL
    if (session) {
        SSL_shutdown(session);
        SSL_free(session);
        session = nullptr;
    }
#endif
    ::close( sockfd);
    sockfd = -1;
}


