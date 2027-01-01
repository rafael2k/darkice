#!/usr/bin/env python3
"""Exercise DarkIce through ALSA's file plugin without capture hardware."""
import array
import math
import os
import shutil
from pathlib import Path
import subprocess
import sys
import tempfile
import wave


def check_stream(path, channels, faac=False):
    data = path.read_bytes()
    offset = 0
    configs = []
    while offset < len(data):
        assert data[offset] == 0x56 and data[offset + 1] & 0xe0 == 0xe0
        size = ((data[offset + 1] & 31) << 8) | data[offset + 2]
        # AudioMuxElement.useSameStreamMux is clear at a random access point.
        if not data[offset + 3] & 0x80:
            # FDK emits LATM v0. FAAC's byte-padded ASC uses LATM v1
            # with a 10-bit taraBufferFullness and an 18-bit ascLen.
            assert bool(data[offset + 3] & 0x40) == faac
            bits = 45 if faac else 16
            head = int.from_bytes(data[offset + 3:offset + 11], "big")
            aot = (head >> (64 - bits - 11)) & 2047
            assert aot == ((31 << 6) | 10)
            configs.append(offset)
        offset += 3 + size
    assert offset == len(data) and len(configs) >= 3 and configs[0] == 0

    # FDK's example decoder is optional outside the codec CI job.
    decoder = os.environ.get("FDK_AAC_DEC")
    if not decoder:
        return
    for start in configs[:2]:
        stream = path.with_name("listen.loas")
        stream.write_bytes(data[start:])
        wav = path.with_name(f"listen-{channels}-{start}.wav")
        subprocess.run([decoder, stream, wav], check=True, timeout=15)
        with wave.open(str(wav)) as audio:
            assert audio.getnchannels() == channels and audio.getframerate() == 48000
            if not start:
                assert abs(audio.getnframes() - 4 * 48000) < 4800
            audio.setpos(48000)
            pcm = array.array("h", audio.readframes(48000))
            if sys.byteorder != "little":
                pcm.byteswap()
            for c in range(channels):
                signal = pcm[c::channels]
                crossings = sum(a < 0 <= b for a, b in zip(signal, signal[1:]))
                assert abs(crossings - 440 * (c + 1)) < 10, crossings


with tempfile.TemporaryDirectory() as tmp:
    root = Path(tmp)
    alsa = root / "asound.conf"
    alsa.write_text(f'''pcm.synth {{
    type file
    slave.pcm {{ type null }}
    file "/dev/null"
    infile "{root}/tone.raw"
    format "raw"
}}
''')
    build = Path("config.h").read_text()
    cfg = root / "darkice.cfg"
    caps = subprocess.check_output(["./darkice", "--capabilities"], text=True).splitlines()
    usac = "faac_usac=true" in caps
    ps = "faac_ps=true" in caps
    if os.environ.get("TEST_FAAC_USAC"):
        assert usac, caps
    if os.environ.get("TEST_FAAC_PS"):
        assert ps, caps

    def run(fmt, channels, bitrate, extra="", error=None, allow_fallback=False):
        mode = "abr" if fmt == "aac" else "cbr"
        path = root / ("test.loas" if fmt in ("xaac", "xheaac") else "test.aac")
        cfg.write_text(f"""[general]
duration = 4
bufferSecs = 1
realtime = no
reconnect = no
[input]
device = synth
sampleRate = 48000
bitsPerSample = 16
channel = {channels}
[file-0]
format = {fmt}
bitrateMode = {mode}
bitrate = {bitrate}
fileName = {path}
{extra}
""")
        result = subprocess.run(["./darkice", "-c", cfg], timeout=30, stdout=subprocess.PIPE,
                                env=dict(os.environ, ALSA_CONFIG_PATH=str(alsa)), text=True)
        if error:
            assert result.returncode == 1 and error in result.stdout, result.stdout
        else:
            assert result.returncode == 0, result.stdout
            if "aacEncoder = faac" in extra:
                assert "Using faac codec" in result.stdout, result.stdout
            elif fmt in ("aac", "aacp") and "#define HAVE_FDKAAC_LIB 1" in build:
                assert "Using fdk-aac codec" in result.stdout, result.stdout
            elif fmt in ("xaac", "xheaac") and "#define HAVE_FDKXHEAAC_LIB 1" in build:
                assert "Using fdk-xhe-aac" in result.stdout, result.stdout
        if "falling back to AAC-LC" in result.stdout:
            assert allow_fallback and not os.environ.get("TEST_FULL_FDK"), result.stdout
            assert (path.read_bytes()[2] >> 2) & 15 == 3  # 48 kHz AAC-LC
            return None
        return path

    for channels, fmt in [(1, "xheaac"), (2, "xaac")]:
        pcm = array.array("h", (int(5000 * math.sin(2 * math.pi * freq * i / 48000))
                               for i in range(5 * 48000)
                               for freq in (440, 880)[:channels]))
        (root / "tone.raw").write_bytes(pcm.tobytes())
        if "#define HAVE_FDKXHEAAC_LIB 1" in build:
            check_stream(run(fmt, channels, 16 * channels), channels)
        if usac:
            check_stream(run(fmt, channels, 16 * channels, "aacEncoder = faac"), channels, True)
            if "#define HAVE_FDKXHEAAC_LIB 1" not in build:
                check_stream(run(fmt, channels, 16 * channels), channels, True)

    run("xaac", 2, 32, "aacEncoder = typo", "aacEncoder must be")
    if usac:
        run("xaac", 2, 32, "aacEncoder = faac\nliveLoudness = -20", "liveLoudness requires")
        run("xaac", 2, 32, "aacEncoder = faac\nps = yes", "ps applies only")
    else:
        run("xaac", 2, 32, "aacEncoder = faac", "not compiled with xHE-AAC")

    if "#define HAVE_FDKXHEAAC_LIB 1" in build:
        run("xaac", 2, 32, "sbr = yes", "sbr applies only")
        run("xaac", 2, 32, "ps = yes", "ps applies only")
        run("xaac", 2, 32, "liveLoudness = -9", "liveLoudness")
        run("xaac", 2, 32, "sampleRate = 44100", "must match input")
    else:
        run("xaac", 2, 32, "aacEncoder = fdk", "not compiled with xHE-AAC")

    # The ADTS sample rate index identifies the core rate. SBR doubles it.
    def check_adts(fmt, bitrate, options, expected_index, core_channels=2):
        path = run(fmt, 2, bitrate, options)
        data = path.read_bytes()
        assert len(data) > 7 and data[0] == 0xff and data[1] & 0xf0 == 0xf0
        assert ((data[2] >> 2) & 15) == expected_index, (fmt, bitrate, options)
        assert ((data[2] & 1) << 2 | data[3] >> 6) == core_channels
        return path

    def check_short_pipe(bitrate, options):
        # Less than a single AAC frame. All output depends on EOF draining.
        path = root / 'tail.aac'
        cfg.write_text(f"""[general]
duration = 0
bufferSecs = 1
realtime = no
[input]
device = stdin
sampleRate = 48000
bitsPerSample = 16
channel = 2
[file-0]
format = aacp
bitrateMode = cbr
bitrate = {bitrate}
fileName = {path}
{options}
""")
        samples = array.array('h', pcm[:800])
        if sys.byteorder != 'little':
            samples.byteswap()
        subprocess.run(['./darkice', '-c', cfg], input=samples.tobytes(), timeout=10, check=True)
        assert path.stat().st_size > 7
        if shutil.which('ffmpeg'):
            audio = subprocess.check_output(['ffmpeg', '-v', 'error', '-xerror', '-f', 'aac',
                                             '-i', path, '-f', 's16le', '-'], timeout=10)
            decoded = array.array('h', audio)
            if sys.byteorder != 'little':
                decoded.byteswap()
            assert max(map(abs, decoded)) > 500, options

    if "#define HAVE_FDKAAC_LIB 1" in build:
        check_adts("aac", 64, "", 3)
        check_adts("aac", 64, "aacEncoder = fdk", 3)
        check_adts("aacp", 64, "aacEncoder = fdk-aac", 3)
        check_short_pipe(128, 'sbr = no')
        if "#define HAVE_SRC_LIB 1" in build:
            check_short_pipe(128, 'sbr = no\nsampleRate = 44100')
        full_fdk = run("aacp", 2, 32, allow_fallback=True) is not None
        check_adts("aacp", 32, "sbr = no", 3)
        run("aacp", 2, 32, "sbr = invalid", "sbr must be yes or no")
        run("aacp", 2, 24, "ps = invalid", "ps must be yes or no")
        run("aacp", 1, 24, "ps = yes", "requires stereo")
        run("aacp", 2, 24, "ps = yes\nsbr = no", "requires SBR")
        run("aacp", 2, 24, "ps = yes\nchannel = 1", "requires stereo")
        if not full_fdk:
            run("aacp", 2, 64, "sbr = yes", "does not support SBR")
            run("aacp", 2, 24, "ps = yes", "does not support PS")
        else:
            check_short_pipe(32, 'sbr = yes')
            check_short_pipe(24, 'ps = yes')
            check_adts("aacp", 32, "", 6)
            check_adts("aacp", 64, "sbr = yes", 6)
            check_adts("aacp", 24, "ps = no", 6)
            check_adts("aacp", 24, "ps = yes\nsbr = yes", 6, core_channels=1)
            # Alternate hard-panned tones. PS carries a mono AAC core in ADTS.
            for i in range(len(pcm) // 2):
                silent_channel = 1 if i < 96000 else 0
                pcm[2 * i + silent_channel] = 0
            (root / "tone.raw").write_bytes(pcm.tobytes())
            path = check_adts("aacp", 24, "ps = yes", 6, core_channels=1)
            decoder = os.environ.get("FDK_AAC_DEC")
            if decoder:
                wav = root / "ps.wav"
                subprocess.run([decoder, path, wav], check=True, timeout=15)
                with wave.open(str(wav)) as audio:
                    assert audio.getnchannels() == 2 and audio.getframerate() == 48000
                    for active in (0, 1):
                        audio.setpos(24000 + active * 96000)
                        samples = array.array("h", audio.readframes(48000))
                        if sys.byteorder != "little":
                            samples.byteswap()
                        power = [sum(x*x for x in samples[c::2]) for c in (0, 1)]
                        assert power[active] > 100 * power[1 - active], power
    if "#define HAVE_FAAC_LIB 1" in build:
        faac = "aacEncoder = faac\n"
        check_adts("aac", 32, faac, 3)
        check_adts("aacp", 32, faac + "sbr = no", 3)
        if ps:
            run("aac", 1, 24, faac + "ps = yes", "requires stereo")
            path = check_adts("aac", 24, faac + "ps = yes", 6, core_channels=1)
            if os.environ.get("FDK_AAC_DEC"):
                wav = root / "faac-ps.wav"
                subprocess.run([os.environ["FDK_AAC_DEC"], path, wav], check=True, timeout=15)
                with wave.open(str(wav)) as audio:
                    assert audio.getnchannels() == 2 and audio.getframerate() == 48000
                    assert abs(audio.getnframes() - 4 * 48000) < 4800
        else:
            run("aac", 2, 32, faac + "ps = yes", "encoder-ps")
        if os.environ.get("TEST_FAAC_SBR") == "0":
            check_adts("aacp", 32, faac, 3)
            run("aac", 2, 64, faac + "sbr = yes", "requires FAAC 2.0")
        elif os.environ.get("TEST_FAAC_SBR") == "1":
            check_adts("aacp", 32, faac, 6)
            check_adts("aac", 64, faac + "sbr = yes", 6)
    else:
        run("aac", 2, 32, "aacEncoder = faac", "not compiled with FAAC")
