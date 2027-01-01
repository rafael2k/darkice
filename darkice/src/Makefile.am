bin_PROGRAMS = darkice

darkice_CXXFLAGS = \
 -O2 -pedantic -Wall \
 $(DEBUG_CXXFLAGS) \
 $(OPENSSL_CFLAGS) \
 $(PTHREAD_CFLAGS) \
 $(LAME_CFLAGS) \
 $(VORBIS_CFLAGS) \
 $(OPUS_CFLAGS) \
 $(FLAC_CFLAGS) \
 $(FAAC_CFLAGS) \
 $(FDKAAC_CFLAGS) \
 $(FDKXHEAAC_CFLAGS) \
 $(TWOLAME_CFLAGS) \
 $(ALSA_CFLAGS) \
 $(PULSEAUDIO_CFLAGS) \
 $(JACK_CFLAGS) \
 $(SRC_CFLAGS)

darkice_LDADD = \
 $(OPENSSL_LIBS) \
 $(PTHREAD_LIBS) \
 $(LAME_LIBS) \
 $(VORBIS_LIBS) \
 $(OPUS_LIBS) \
 $(FLAC_LIBS) \
 $(FAAC_LIBS) \
 $(FDKAAC_LIBS) \
 $(FDKXHEAAC_LIBS) \
 $(TWOLAME_LIBS) \
 $(ALSA_LIBS) \
 $(PULSEAUDIO_LIBS) \
 $(JACK_LIBS) \
 $(SRC_LIBS)

if HAVE_SRC_LIB
AFLIB_SOURCE = 
else
AFLIB_SOURCE = aflibDebug.h\
                aflibDebug.cc\
                aflibConverter.h\
                aflibConverter.cc\
                aflibConverterLargeFilter.h\
                aflibConverterSmallFilter.h
endif

darkice_SOURCES =   OggDump.h\
                    AudioEncoder.h\
                    AudioSource.h\
                    StdinSource.h\
                    StdinSource.cpp\
                    AudioSource.cpp\
                    BufferedSink.cpp\
                    BufferedSink.h\
                    CastSink.cpp\
                    CastSink.h\
                    FileSink.h\
                    FileSink.cpp\
                    Connector.cpp\
                    Connector.h\
                    MultiThreadedConnector.cpp\
                    MultiThreadedConnector.h\
                    DarkIce.cpp\
                    DarkIce.h\
                    Exception.cpp\
                    Exception.h\
                    IceCast.cpp\
                    IceCast.h\
                    IceCast2.cpp\
                    IceCast2.h\
                    ShoutCast.cpp\
                    ShoutCast.h\
                    FileCast.h\
                    FileCast.cpp\
                    LameLibEncoder.cpp\
                    LameLibEncoder.h\
                    TwoLameLibEncoder.cpp\
                    TwoLameLibEncoder.h\
                    VorbisLibEncoder.cpp\
                    VorbisLibEncoder.h\
                    OpusLibEncoder.cpp\
                    OpusLibEncoder.h\
                    FlacLibEncoder.cpp\
                    FlacLibEncoder.h\
                    FaacEncoder.cpp\
                    FaacEncoder.h\
                    aacPlusEncoder.cpp\
                    aacPlusEncoder.h\
                    XheAacEncoder.cpp\
                    XheAacEncoder.h\
                    OssDspSource.cpp\
                    OssDspSource.h\
                    SerialUlaw.cpp\
                    SerialUlaw.h\
                    SolarisDspSource.cpp\
                    SolarisDspSource.h\
                    Ref.h\
                    Referable.h\
                    Sink.h\
                    Source.h\
                    TcpSocket.cpp\
                    TcpSocket.h\
                    Util.cpp\
                    Util.h\
                    ConfigSection.h\
                    ConfigSection.cpp\
                    DarkIceConfig.h\
                    DarkIceConfig.cpp\
                    Reporter.h\
                    Reporter.cpp\
                    AlsaDspSource.h\
                    AlsaDspSource.cpp\
                    PulseAudioDspSource.h\
                    PulseAudioDspSource.cpp\
                    JackDspSource.h\
                    JackDspSource.cpp\
                    main.cpp \
                    $(AFLIB_SOURCE)

EXTRA_darkice_SOURCES = aflibDebug.h\
                        aflibDebug.cc\
                        aflibConverter.h\
                        aflibConverter.cc\
                        aflibConverterLargeFilter.h\
                        aflibConverterSmallFilter.h

EXTRA_DIST = test-aac.py test-opus.py test-pcm24.py test-stream.py test-stop.py test-jack.py test-stdin.py test-cut.py
check_PROGRAMS = test-buffered test-transfer test-util
test_transfer_SOURCES = test-transfer.cpp Connector.cpp MultiThreadedConnector.cpp Util.cpp Exception.cpp Reporter.cpp
test_transfer_CXXFLAGS = $(PTHREAD_CFLAGS)
test_transfer_LDADD = $(PTHREAD_LIBS)
test_buffered_SOURCES = test-buffered.cpp BufferedSink.cpp Exception.cpp Reporter.cpp
test_util_SOURCES = test-util.cpp Util.cpp Exception.cpp Reporter.cpp
TESTS = test-buffered test-transfer test-util
TEST_EXTENSIONS = .py
PY_LOG_COMPILER = $(PYTHON3)
if TEST_JACK
TESTS += test-jack.py
endif
if TEST_STDIN
TESTS += test-stdin.py test-cut.py
endif
if TEST_STOP
TESTS += test-stop.py
endif
if TEST_AAC
TESTS += test-aac.py
endif
if TEST_OPUS
TESTS += test-opus.py test-stream.py
endif

if TEST_ALSA
check_PROGRAMS += test-alsa
test_alsa_SOURCES = test-alsa.cpp AlsaDspSource.cpp Util.cpp Exception.cpp Reporter.cpp
test_alsa_CXXFLAGS = $(ALSA_CFLAGS)
test_alsa_LDADD = $(ALSA_LIBS)
TESTS += test-alsa
endif
if TEST_PCM24
TESTS += test-pcm24.py
endif
