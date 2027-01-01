#!/usr/bin/env python3
"""Check Opus packet duration and downmixing with hardware-free ALSA capture."""
import array
import math
import os
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile


def check(path, channels):
    data = path.read_bytes()
    assert data.startswith(b"OggS")
    header = data.index(b"OpusHead")
    assert data[header + 9] == channels
    page = data.rindex(b"OggS")
    assert data[page + 5] & 4  # End of stream
    frames = int.from_bytes(data[page + 6:page + 14], "little")
    frames -= int.from_bytes(data[header + 10:header + 12], "little")
    assert abs(frames - 48000) <= 1440, frames
    if not shutil.which("ffmpeg"):
        return
    audio = subprocess.check_output(["ffmpeg", "-v", "error", "-xerror", "-i", path,
                                     "-f", "s16le", "-"], timeout=10)
    pcm = array.array("h", audio)
    if sys.byteorder != "little":
        pcm.byteswap()
    assert len(pcm) == frames * channels
    for channel in range(channels):
        samples = pcm[channel::channels][4800:43200]
        for i, freq in enumerate((440, 880)):
            tone = sum(s * math.sin(2 * math.pi * freq * j / 48000)
                       for j, s in enumerate(samples))
            quad = sum(s * math.cos(2 * math.pi * freq * j / 48000)
                       for j, s in enumerate(samples))
            amplitude = 2 * math.hypot(tone, quad) / len(samples)
            if channels == 1 or i == channel:
                assert amplitude > 1200, (path, channel, freq, amplitude)
            else:
                assert amplitude < 700, (path, channel, freq, amplitude)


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
    for rate in (192000, 44100, 48000):
        print("Testing", rate, "Hz", flush=True)
        pcm = array.array("h", (int(6000 * math.sin(2 * math.pi * freq * i / rate))
                               for i in range(rate + 4096) for freq in (440, 880)))
        (root / "tone.raw").write_bytes(pcm.tobytes())
        cfg = root / "darkice.cfg"
        cfg.write_text(f"""[general]
duration = 1
bufferSecs = 1
realtime = no
reconnect = no
[input]
device = synth
sampleRate = {rate}
bitsPerSample = 16
channel = 2
""" + "".join(f"""
[file-{channels - 1}]
format = opus
bitrateMode = cbr
bitrate = 96
sampleRate = 48000
channel = {channels}
fileName = {root}/{rate}-{channels}.opus
""" for channels in (1, 2)))
        subprocess.run(["./darkice", "-c", cfg], check=True, timeout=15,
                       env=dict(os.environ, ALSA_CONFIG_PATH=str(alsa)))
        for channels in (1, 2):
            check(root / f"{rate}-{channels}.opus", channels)
