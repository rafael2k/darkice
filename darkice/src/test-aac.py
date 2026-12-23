#!/usr/bin/env python3
"""Exercise DarkIce through ALSA's file plugin without capture hardware."""
import array
import math
import os
from pathlib import Path
import subprocess
import sys
import tempfile
import wave


def check_stream(path, channels):
    data = path.read_bytes()
    offset = 0
    configs = []
    while offset < len(data):
        assert data[offset] == 0x56 and data[offset + 1] & 0xe0 == 0xe0
        size = ((data[offset + 1] & 31) << 8) | data[offset + 2]
        # AudioMuxElement.useSameStreamMux is clear at a random access point.
        if not data[offset + 3] & 0x80:
            # Single-program LATM v0. The escaped audioObjectType is 32 + 10 (USAC).
            aot = int.from_bytes(data[offset + 5:offset + 7], "big") >> 5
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

    def run(fmt, channels, bitrate, extra="", error=None):
        mode = "abr" if fmt == "aac" else "cbr"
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
fileName = {root}/test.loas
{extra}
""")
        result = subprocess.run(["./darkice", "-c", cfg], timeout=30, stdout=subprocess.PIPE,
                                env=dict(os.environ, ALSA_CONFIG_PATH=str(alsa)), text=True)
        if error:
            assert result.returncode == 1 and error in result.stdout, result.stdout
        else:
            assert result.returncode == 0, result.stdout
        return root / "test.loas"

    for channels, fmt in [(1, "xheaac"), (2, "xaac")]:
        pcm = array.array("h", (int(5000 * math.sin(2 * math.pi * freq * i / 48000))
                               for i in range(5 * 48000)
                               for freq in (440, 880)[:channels]))
        (root / "tone.raw").write_bytes(pcm.tobytes())
        if "#define HAVE_FDKXHEAAC_LIB 1" in build:
            check_stream(run(fmt, channels, 16 * channels), channels)

    if "#define HAVE_FDKXHEAAC_LIB 1" in build:
        run("xaac", 2, 32, "sbr = yes", "sbr applies only")
        run("xaac", 2, 32, "liveLoudness = -9", "liveLoudness")
        run("xaac", 2, 32, "sampleRate = 44100", "must match input")
    else:
        run("xaac", 2, 32, error="not compiled with xHE-AAC")

    # The ADTS sample rate index identifies the core rate. SBR doubles it.
    def check_adts(fmt, bitrate, sbr, expected_index):
        data = run(fmt, 2, bitrate, sbr).read_bytes()
        assert len(data) > 7 and data[0] == 0xff and data[1] & 0xf0 == 0xf0
        assert ((data[2] >> 2) & 15) == expected_index, (fmt, bitrate, sbr)

    if "#define HAVE_FDKAAC_LIB 1" in build:
        check_adts("aacp", 32, "", 6)
        check_adts("aacp", 32, "sbr = no", 3)
        check_adts("aacp", 64, "sbr = yes", 6)
        run("aacp", 2, 32, "sbr = invalid", "sbr must be yes or no")
    if "#define HAVE_FAAC_LIB 1" in build:
        check_adts("aac", 32, "", 3)
        check_adts("aac", 32, "sbr = no", 3)
        if os.environ.get("TEST_FAAC_SBR") == "0":
            run("aac", 2, 64, "sbr = yes", "requires FAAC 2.0")
        elif os.environ.get("TEST_FAAC_SBR") == "1":
            check_adts("aac", 64, "sbr = yes", 6)
