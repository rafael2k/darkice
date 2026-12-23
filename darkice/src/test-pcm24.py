#!/usr/bin/env python3
"""Exercise both ALSA 24-bit layouts without a sound card."""
import math
import os
from pathlib import Path
import shutil
import subprocess
import tempfile


def run(root, layout, codec, channels, error=None):
    raw = root / 'tone.raw'
    alsa = root / 'asound.conf'
    alsa.write_text(f'''pcm.synth {{
    type file
    slave.pcm {{ type null }}
    file "/dev/null"
    infile "{raw}"
    format "raw"
}}
''')
    output = root / f'{layout}-{codec}-{channels}.ogg'
    cfg = root / 'darkice.cfg'
    cfg.write_text(f'''[general]
duration = 1
bufferSecs = 1
realtime = no
reconnect = no
[input]
device = synth
sampleRate = 48000
bitsPerSample = 24
channel = {channels}
{f"sampleFormat = {layout}" if layout else ""}
[file-0]
format = {codec}
bitrateMode = abr
bitrate = 128
fileName = {output}
''')
    signal = [int(5000000 * math.sin(2 * math.pi * 440 * (c + 1) * i / 48000))
              for i in range(50000) for c in range(channels)]
    signal[:8] = [-8388608, 8388607, -1, 0, 1, -257, 257, 255]
    samples = [v.to_bytes(3, 'little', signed=True) for v in signal]
    raw.write_bytes(b''.join(samples) if layout == 'S24_3LE' else
                    b''.join(v + b'\x5a' for v in samples))
    result = subprocess.run(['./darkice', '-v', '2', '-c', cfg], timeout=15,
                            env=dict(os.environ, ALSA_CONFIG_PATH=str(alsa)),
                            stdout=subprocess.PIPE, text=True)
    if error:
        assert result.returncode == 1 and error in result.stdout, result.stdout
        return
    assert result.returncode == 0, result.stdout
    assert f'ALSA capture format {layout or "S24_LE"}' in result.stdout, result.stdout
    assert output.read_bytes().startswith(b'OggS')
    if not shutil.which('ffmpeg'):
        return
    pcm = subprocess.check_output(['ffmpeg', '-v', 'error', '-xerror', '-i', output,
                                   '-f', 's24le', '-'], timeout=10)
    assert 47000 <= len(pcm) // (3 * channels) <= 50000, len(pcm)
    if codec == 'flac':
        assert pcm == b''.join(samples[:48000 * channels]), '24-bit samples or duration changed'
    else:
        for c in range(channels):
            ch = [int.from_bytes(pcm[i:i+3], 'little', signed=True)
                  for i in range(3*c, len(pcm), 3*channels)][4800:43200]
            crossings = sum(a < 0 <= b for a, b in zip(ch, ch[1:]))
            assert abs(crossings - 352 * (c+1)) <= 5, crossings


with tempfile.TemporaryDirectory() as tmp:
    root = Path(tmp)
    build = Path('config.h').read_text()
    for layout in ('S24_LE', 'S24_3LE', None):
        if '#define HAVE_FLAC_LIB 1' in build:
            for n in (1, 2):
                run(root, layout, 'flac', n)
        if '#define HAVE_VORBIS_LIB 1' in build:
            run(root, layout, 'vorbis', 2)
    run(root, 'S24_LE', 'opus', 2, '24-bit input requires Vorbis or FLAC')
    run(root, 'invalid', 'flac', 2, 'sampleFormat must be')
