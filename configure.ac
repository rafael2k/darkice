AC_INIT([DarkIce], [1.9], [https://github.com/rafael2k/darkice/issues], [darkice-suite])
AC_SUBST([DARKSNOW_VERSION], [0.9.0])
AC_CONFIG_SRCDIR([darkice/src/DarkIce.cpp])
AC_CONFIG_AUX_DIR([build-aux])
AC_CONFIG_HEADERS([darkice/src/config.h])
AM_INIT_AUTOMAKE([foreign])
AC_PROG_CC
AC_PROG_CXX
AC_PROG_INSTALL
PKG_PROG_PKG_CONFIG

AC_ARG_ENABLE([darkice],
    AS_HELP_STRING([--disable-darkice], [build only the DarkSnow frontend]),
    [], [enable_darkice=yes])
AC_ARG_ENABLE([darksnow],
    AS_HELP_STRING([--enable-darksnow], [build the GTK 4 frontend @<:@auto@:>@]),
    [], [enable_darksnow=auto])
AS_CASE([$enable_darkice], [yes|no], [], [AC_MSG_ERROR([use --enable-darkice or --disable-darkice])])
AS_CASE([$enable_darksnow], [yes|no|auto], [], [AC_MSG_ERROR([use --enable-darksnow or --disable-darksnow])])

AS_IF([test "x$enable_darksnow" != xno], [
    PKG_CHECK_MODULES([GTK], [gtk4 >= 4.10 glib-2.0 >= 2.68],
        [have_gtk=yes], [have_gtk=no])
    AC_CHECK_HEADERS([libintl.h])
    AC_PATH_PROG([GLIB_COMPILE_RESOURCES], [glib-compile-resources])
    AC_PATH_PROG([MSGFMT], [msgfmt])
    AS_IF([test "$have_gtk" = yes && test "$ac_cv_header_libintl_h" = yes &&
           test -n "$GLIB_COMPILE_RESOURCES" && test -n "$MSGFMT"],
        [enable_darksnow=yes],
        [test "$enable_darksnow" = yes || test "$enable_darkice" = no],
        [AC_MSG_ERROR([DarkSnow needs GTK 4.10+, GLib 2.68+, glib-compile-resources and gettext])],
        [enable_darksnow=no])
])
AS_IF([test "$enable_darkice" = no && test "$enable_darksnow" = no],
      [AC_MSG_ERROR([enable at least one of DarkIce or DarkSnow])])
AM_CONDITIONAL([BUILD_DARKICE], [test "$enable_darkice" = yes])
AM_CONDITIONAL([BUILD_DARKSNOW], [test "$enable_darksnow" = yes])

AS_IF([test "$enable_darkice" = yes], [
AC_ARG_WITH([openssl],
    AS_HELP_STRING([--with-openssl], [require OpenSSL for Icecast 2 TLS @<:@check@:>@]),
    [], [with_openssl=check])
AS_CASE([$with_openssl],
    [check], [PKG_CHECK_MODULES([OPENSSL], [openssl >= 1.1.1], [], [:])],
    [yes], [PKG_CHECK_MODULES([OPENSSL], [openssl >= 1.1.1])],
    [no], [AC_MSG_NOTICE([building without Icecast 2 TLS])],
    [AC_MSG_ERROR([use --with-openssl or --without-openssl])])
AS_IF([test -n "$OPENSSL_LIBS"],
    [AC_DEFINE([HAVE_OPENSSL], [1], [build with OpenSSL for Icecast 2 TLS])])

dnl AC_STDC_HEADERS
AC_CHECK_HEADERS(errno.h fcntl.h stdio.h stdlib.h string.h unistd.h limits.h)
AC_CHECK_HEADERS(signal.h time.h sys/time.h sys/types.h sys/wait.h math.h)
AC_CHECK_HEADERS(netdb.h netinet/in.h sys/ioctl.h sys/socket.h sys/stat.h)
AC_CHECK_HEADERS(sched.h pthread.h termios.h)
AC_CHECK_HEADERS(sys/soundcard.h sys/audio.h sys/audioio.h)
AC_HEADER_SYS_WAIT()

AC_TYPE_PID_T()
AC_TYPE_SIZE_T()
AC_C_BIGENDIAN()

AC_CHECK_LIB(socket, socket)
AC_CHECK_LIB(nsl, gethostbyname)
AC_CHECK_LIB(rt, sched_getscheduler)

AC_CHECK_FUNC(getaddrinfo, AC_DEFINE(HAVE_GETADDRINFO, 1, [Does function getaddrinfo exist?] ))

dnl-----------------------------------------------------------------------------
dnl funky posix threads checking, thanks to
dnl Steven G. Johnson <stevenj@alum.mit.edu>
dnl and Alejandro Forero Cuervo <bachue@bachue.com>
dnl see http://www.gnu.org/software/ac-archive/htmldoc/acx_pthread.html
dnl-----------------------------------------------------------------------------
ACX_PTHREAD(, AC_MSG_ERROR( [pthread library not found] ))

SYSTEM_INCLUDE=/usr/include

dnl Match the linker target even when building with -m32 on a 64-bit host.
AC_MSG_CHECKING([for the C++ compiler multiarch directory])
darkice_multiarch=$($CXX $CXXFLAGS -print-multiarch 2>/dev/null) || darkice_multiarch=
AS_IF([test -z "$darkice_multiarch"], [
    AS_CASE([$host_os],
        [linux-gnueabihf], [darkice_multiarch=arm-linux-gnueabihf],
        [linux-gnu], [AS_CASE([$host_cpu], [i?86], [darkice_multiarch=i386-linux-gnu],
                              [darkice_multiarch=$host_cpu-$host_os])])
])
AC_MSG_RESULT([${darkice_multiarch:-none}])


dnl-----------------------------------------------------------------------------
dnl link the lame library if requested
dnl-----------------------------------------------------------------------------
AC_SUBST(LAME_CFLAGS)
AC_SUBST(LAME_LIBS)

AC_ARG_WITH(lame,
    AS_HELP_STRING([--with-lame], [use lame for encoding mp3 streams @<:@check@:>@]),
    [], with_lame=check)
AC_ARG_WITH(lame-prefix,
    AS_HELP_STRING([--with-lame-prefix=DIR],
        [alternate location for lame @<:@/usr@:>@.
        Look for libraries in LAME-PREFIX/lib,
        for headers in LAME-PREFIX/include]),
    CONFIG_LAME_PREFIX="${withval}", CONFIG_LAME_PREFIX="/usr")

if test "x$with_lame" != xno ; then
    AC_MSG_CHECKING( [for lame library at ${CONFIG_LAME_PREFIX}] )
    LA_SEARCH_LIB( LAME_LIB_LOC, LAME_INC_LOC, libmp3lame.a libmp3lame.so, lame/lame.h,
                   ${CONFIG_LAME_PREFIX})
    if test "x${LAME_LIB_LOC}" != "x" ; then
        AC_DEFINE( HAVE_LAME_LIB, 1, [build with lame library] )
        if test "x${LAME_INC_LOC}" != "x${SYSTEM_INCLUDE}" ; then
            LAME_CFLAGS="-I${LAME_INC_LOC}"
        fi
        LAME_LIBS="-L${LAME_LIB_LOC} -lmp3lame"
        AC_MSG_RESULT( [found at ${CONFIG_LAME_PREFIX}] )
    elif test "x$with_lame" = xyes ; then
        AC_MSG_ERROR([unable to find lame library])
    else
        AC_MSG_WARN( [not found, building without lame])
    fi
else
    AC_MSG_RESULT( [building without lame] )
fi


dnl-----------------------------------------------------------------------------
dnl link the ogg vorbis libraries if requested
dnl-----------------------------------------------------------------------------
AC_ARG_WITH(vorbis,
    AS_HELP_STRING([--with-vorbis], [use Ogg Vorbis for encoding vorbis streams @<:@check@:>@]),
    [], with_vorbis=check)
AS_CASE([$with_vorbis],
    check, [PKG_CHECK_MODULES(VORBIS, [ogg vorbis vorbisenc], [], true)],
    yes,   [PKG_CHECK_MODULES(VORBIS, [ogg vorbis vorbisenc])],
    AC_MSG_RESULT([building without Ogg Vorbis]))
AS_IF(test -n "$VORBIS_LIBS",
    AC_DEFINE(HAVE_VORBIS_LIB, 1, [build with Ogg Vorbis library]))

dnl-----------------------------------------------------------------------------
dnl link the ogg / opus libraries if requested
dnl-----------------------------------------------------------------------------
AC_ARG_WITH(opus,
    AS_HELP_STRING([--with-opus], [use Ogg Opus for encoding opus streams @<:@check@:>@]),
    [], with_opus=check)
AS_CASE([$with_opus],
    check, [PKG_CHECK_MODULES(OPUS, [ogg opus], [], true)],
    yes,   [PKG_CHECK_MODULES(OPUS, [ogg opus])],
    AC_MSG_RESULT([building without Ogg Opus]))
AS_IF(test -n "$OPUS_LIBS",
    AC_DEFINE(HAVE_OPUS_LIB, 1, [build with Ogg Opus library]))

dnl-----------------------------------------------------------------------------
dnl link the ogg / FLAC libraries if requested
dnl-----------------------------------------------------------------------------
AC_ARG_WITH(flac,
    AS_HELP_STRING([--with-flac], [use Ogg FLAC for encoding flac streams @<:@check@:>@]),
    [], with_flac=check)
AS_CASE([$with_flac],
    check, [PKG_CHECK_MODULES(FLAC, [ogg flac], [], true)],
    yes,   [PKG_CHECK_MODULES(FLAC, [ogg flac])],
    AC_MSG_RESULT([building without Ogg FLAC]))
AS_IF(test -n "$FLAC_LIBS",
    AC_DEFINE(HAVE_FLAC_LIB, 1, [build with Ogg FLAC library]))

dnl-----------------------------------------------------------------------------
dnl link the faac library if requested
dnl-----------------------------------------------------------------------------
AC_SUBST(FAAC_CFLAGS)
AC_SUBST(FAAC_LIBS)

AC_ARG_WITH(faac,
    AS_HELP_STRING([--with-faac], [use faac for encoding AAC streams @<:@check@:>@]),
    [], with_faac=check)
AC_ARG_WITH(faac-prefix,
    AS_HELP_STRING([--with-faac-prefix=DIR],
        [alternate location for faac @<:@/usr@:>@.
        Look for libraries in FAAC-PREFIX/lib,
        for headers in FAAC-PREFIX/include]),
    CONFIG_FAAC_PREFIX="${withval}", CONFIG_FAAC_PREFIX="/usr")

if test "x$with_faac" != xno ; then
    AC_MSG_CHECKING( [for faac library at ${CONFIG_FAAC_PREFIX}] )
    LA_SEARCH_LIB( FAAC_LIB_LOC, FAAC_INC_LOC, libfaac.a libfaac.so, faac.h,
                   ${CONFIG_FAAC_PREFIX})
    if test "x${FAAC_LIB_LOC}" != "x" ; then
        AC_DEFINE( HAVE_FAAC_LIB, 1, [build with faac library] )
        if test "x${FAAC_INC_LOC}" != "x${SYSTEM_INCLUDE}" ; then
            FAAC_CFLAGS="-I${FAAC_INC_LOC}"
        fi
        FAAC_LIBS="-L${FAAC_LIB_LOC} -lfaac"
        AC_MSG_RESULT( [found at ${CONFIG_FAAC_PREFIX}] )
    elif test "x$with_faac" = yes ; then
        AC_MSG_ERROR([unable to find faac library])
    else
        AC_MSG_WARN( [not found, building without faac])
    fi
else
    AC_MSG_RESULT( [building without faac] )
fi


dnl-----------------------------------------------------------------------------
dnl FDK-AAC provides separate libraries for AAC+ and xHE-AAC.
dnl-----------------------------------------------------------------------------
AC_ARG_WITH(fdkaac,
    AS_HELP_STRING([--with-fdkaac], [use fdk-aac for AAC-LC and HE-AAC streams @<:@check@:>@]),
    [], with_fdkaac=check)
AS_CASE([$with_fdkaac],
    check, [PKG_CHECK_MODULES(FDKAAC, fdk-aac, [], true)],
    yes,   [PKG_CHECK_MODULES(FDKAAC, fdk-aac)],
    AC_MSG_RESULT([building without fdk-aac]))
AS_IF(test -n "$FDKAAC_LIBS",
    AC_DEFINE(HAVE_FDKAAC_LIB, 1, [build with fdk-aac library]))

AC_ARG_WITH(fdk-xhe-aac,
    AS_HELP_STRING([--with-fdk-xhe-aac], [use fdk-xhe-aac for xHE-AAC streams @<:@check@:>@]),
    [], with_fdk_xhe_aac=check)
AS_CASE([$with_fdk_xhe_aac],
    check, [PKG_CHECK_MODULES(FDKXHEAAC, [fdk-xhe-aac >= 3.0.0], [], true)],
    yes,   [PKG_CHECK_MODULES(FDKXHEAAC, [fdk-xhe-aac >= 3.0.0])],
    AC_MSG_RESULT([building without fdk-xhe-aac]))
AS_IF(test -n "$FDKXHEAAC_LIBS",
    AC_DEFINE(HAVE_FDKXHEAAC_LIB, 1, [build with fdk-xhe-aac library]))

dnl-----------------------------------------------------------------------------
dnl link the twolame library if requested
dnl-----------------------------------------------------------------------------
AC_ARG_WITH(twolame,
    AS_HELP_STRING([--with-twolame], [use twolame for encoding MP2 streams @<:@check@:>@]),
    [], with_twolame=check)
AS_CASE([$with_twolame],
    check, [PKG_CHECK_MODULES(TWOLAME, twolame, [], true)],
    yes,   [PKG_CHECK_MODULES(TWOLAME, twolame)],
    AC_MSG_RESULT([building without twolame]))
AS_IF(test -n "$TWOLAME_LIBS",
    AC_DEFINE(HAVE_TWOLAME_LIB, 1, [build with twolame library]))

dnl-----------------------------------------------------------------------------
dnl make sure at least one encoder is present
dnl-----------------------------------------------------------------------------
if test -z "${LAME_LIBS}" \
     -a -z "${VORBIS_LIBS}" \
     -a -z "${OPUS_LIBS}" \
     -a -z "${FLAC_LIBS}" \
     -a -z "${FAAC_LIBS}" \
     -a -z "${FDKAAC_LIBS}" \
     -a -z "${FDKXHEAAC_LIBS}" \
     -a -z "${TWOLAME_LIBS}" ; then
    AC_MSG_ERROR([no encoder configured (lame, Ogg Vorbis, opus, FLAC, faac, fdk-aac, fdk-xhe-aac or twolame)])
fi


dnl-----------------------------------------------------------------------------
dnl link ALSA sound system if requested 
dnl-----------------------------------------------------------------------------
AC_ARG_WITH(alsa,
    AS_HELP_STRING([--with-alsa], [use ALSA sound system @<:@check@:>@]),
    [], with_alsa=check)
AS_CASE([$with_alsa],
    check, [PKG_CHECK_MODULES(ALSA, alsa, [], true)],
    yes,   [PKG_CHECK_MODULES(ALSA, alsa)],
    AC_MSG_RESULT([building without ALSA support]))
AS_IF(test -n "$ALSA_LIBS",
    AC_DEFINE(HAVE_ALSA_LIB, 1, [build with ALSA sound system]))

dnl-----------------------------------------------------------------------------
dnl link PULSEAUDIO sound system if requested 
dnl-----------------------------------------------------------------------------
AC_ARG_WITH(pulseaudio,
    AS_HELP_STRING([--with-pulseaudio], [use PULSEAUDIO sound system @<:@check@:>@]),
    [], with_pulseaudio=check)
AS_CASE([$with_pulseaudio],
    check, [PKG_CHECK_MODULES(PULSEAUDIO, libpulse-simple libpulse, [], true)],
    yes,   [PKG_CHECK_MODULES(PULSEAUDIO, libpulse-simple libpulse)],
    AC_MSG_RESULT([building without PULSEAUDIO support]))
AS_IF(test -n "$PULSEAUDIO_LIBS",
    AC_DEFINE(HAVE_PULSEAUDIO_LIB, 1, [build with PULSEAUDIO sound system]))

dnl-----------------------------------------------------------------------------
dnl link JACK sound server if requested 
dnl-----------------------------------------------------------------------------
AC_ARG_WITH(jack,
    AS_HELP_STRING([--with-jack], [use JACK sound system @<:@check@:>@]),
    [], with_jack=check)
AS_CASE([$with_jack],
    check, [PKG_CHECK_MODULES(JACK, jack, [], true)],
    yes,   [PKG_CHECK_MODULES(JACK, jack)],
    AC_MSG_RESULT([building without JACK support]))
AS_IF(test -n "$JACK_LIBS",
    AC_DEFINE(HAVE_JACK_LIB, 1, [build with JACK audio server support]))

dnl-----------------------------------------------------------------------------
dnl link Secret Rabbit Code (aka libsamplerate) if requested 
dnl-----------------------------------------------------------------------------
AC_ARG_WITH(samplerate,
    AS_HELP_STRING([--with-samplerate], [use Secret Rabbit Code (aka libsamplerate) for samplerate conversion @<:@check@:>@]),
    [], with_samplerate=check)
AS_CASE([$with_samplerate],
    check, [PKG_CHECK_MODULES(SRC, samplerate, [], true)],
    yes,   [PKG_CHECK_MODULES(SRC, samplerate)],
    AC_MSG_RESULT([building without libsamplerate support]))
AS_IF(test -n "$SRC_LIBS",
    AC_DEFINE(HAVE_SRC_LIB, 1, [build with samplerate conversion through libsamplerate]))

dnl-----------------------------------------------------------------------------
dnl check for MSG_NOSIGNAL for the send() function in libsocket
dnl-----------------------------------------------------------------------------
AC_MSG_CHECKING(for MSG_NOSIGNAL)
AC_COMPILE_IFELSE([AC_LANG_PROGRAM([[#include <sys/socket.h>]], [[int f = MSG_NOSIGNAL;]])], [
    # Yes, we have it...
    AC_MSG_RESULT(yes)
    AC_DEFINE(HAVE_MSG_NOSIGNAL, 1, [use MSG_NOSIGNAL for send()])
], [
    # We'll have to use signals
    AC_MSG_RESULT(no)
])


dnl-----------------------------------------------------------------------------
dnl check for POSIX real-time scheduling
dnl-----------------------------------------------------------------------------
AC_CHECK_FUNCS( sched_getscheduler sched_getparam )


dnl-----------------------------------------------------------------------------
dnl enable compilation with debug flags
dnl-----------------------------------------------------------------------------
AC_SUBST(DEBUG_CXXFLAGS)

AC_ARG_ENABLE(debug,
  AS_HELP_STRING([--enable-debug], [enable debug mode @<:@no@:>@]),
  [], enable_debug=no)
AS_IF([test "x$enable_debug" = xyes],
    [DEBUG_CXXFLAGS="-g"
     AC_MSG_RESULT([compiling in debug mode])],
    AC_MSG_RESULT([not compiling in debug mode]))

])
AM_CONDITIONAL(HAVE_SRC_LIB, test -n "${SRC_LIBS}")

AC_PATH_PROG([PYTHON3], [python3])
AM_CONDITIONAL([TEST_JACK], [test -n "$PYTHON3" && test -n "$JACK_LIBS" && test -n "$VORBIS_LIBS"])
AM_CONDITIONAL([TEST_ALSA], [test -n "$ALSA_LIBS"])
AM_CONDITIONAL([TEST_STDIN], [test -n "$PYTHON3" && test -n "$FLAC_LIBS$VORBIS_LIBS$OPUS_LIBS"])
AM_CONDITIONAL([TEST_STOP], [test -n "$PYTHON3" && test -n "$ALSA_LIBS" &&
    test -n "$FLAC_LIBS$VORBIS_LIBS$OPUS_LIBS$FDKXHEAAC_LIBS"])
AM_CONDITIONAL([TEST_PCM24], [test -n "$PYTHON3" && test -n "$ALSA_LIBS" &&
    test -n "$FLAC_LIBS$VORBIS_LIBS"])
AM_CONDITIONAL([TEST_OPUS], [test -n "$PYTHON3" && test -n "$ALSA_LIBS" && test -n "$OPUS_LIBS"])
AM_CONDITIONAL([TEST_AAC], [test -n "$PYTHON3" && test -n "$ALSA_LIBS" &&
    test -n "$FAAC_LIBS$FDKAAC_LIBS$FDKXHEAAC_LIBS"])

AC_CONFIG_FILES([Makefile darkice/Makefile darkice/src/Makefile darkice/man/Makefile
                 darkice-gui/Makefile])
AC_OUTPUT
AC_MSG_NOTICE([DarkIce $PACKAGE_VERSION: $enable_darkice])
AC_MSG_NOTICE([DarkSnow $DARKSNOW_VERSION (GTK 4): $enable_darksnow])
