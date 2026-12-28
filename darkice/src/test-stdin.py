#!/usr/bin/env python3
"""Exercise raw PCM input without capture libraries or audio hardware."""
import os
from pathlib import Path
import select
import shutil
import subprocess
import tempfile
import time


def config(bits, channels, duration=0, extra=''):
    cfg.write_text(f"""[general]
duration = {duration}
bufferSecs = 1
realtime = no
[input]
device = stdin
sampleRate = 48000
bitsPerSample = {bits}
channel = {channels}
{extra}
[file-0]
format = {codec}
bitrateMode = {'cbr' if codec == 'opus' else 'abr'}
bitrate = 128
fileName = {output}
""")


def check(pcm, bits, channels):
    data = output.read_bytes()
    assert data.startswith(b'OggS') and data[data.rindex(b'OggS') + 5] & 4
    if not shutil.which('ffmpeg'):
        return
    decoded = subprocess.check_output(['ffmpeg', '-v', 'error', '-xerror', '-i', output,
                                       '-f', f's{bits}le', '-'], timeout=10)
    if codec == 'flac':
        assert pcm == decoded, 'PCM changed or lost frames'
    else:
        frames = channels * (bits // 8)
        assert abs(len(decoded) - len(pcm)) <= 1440 * frames


def fragmented(bits, channels, pause):
    config(bits, channels)
    frame = channels * (bits // 8)
    pcm = bytes(i % 251 for i in range(48003 * frame))
    with subprocess.Popen(command, stdin=subprocess.PIPE, stdout=subprocess.PIPE,
                          stderr=subprocess.STDOUT, bufsize=0) as proc:
        try:
            # Exercise partial frames on both sides of a producer pause.
            for part in (pcm[:1], pcm[1:4097], pcm[4097:]):
                while part:
                    part = part[proc.stdin.write(part):]
                if pause:
                    time.sleep(1.2)
                    assert proc.poll() is None
                    pause = False
            log = proc.communicate(timeout=10)[0]
            assert proc.returncode == 0, log
            assert f'{len(pcm)} bytes transferred'.encode() in log
            check(pcm, bits, channels)
        finally:
            proc.kill()


with tempfile.TemporaryDirectory() as directory:
    root = Path(directory)
    cfg, output = root / 'stdin.cfg', root / 'out.ogg'
    command = ['./darkice', '-c', cfg]
    features = subprocess.check_output(['./darkice', '--capabilities'], text=True)
    assert 'stdin;' in features
    codec = next(c for c in ('flac', 'opus', 'vorbis') if c + ';' in features)
    fragmented(16, 2, True)
    if codec != 'opus':
        fragmented(24, 1, False)
        fragmented(24, 2, False)

    config(16, 1, duration=1)
    pcm = bytes(48000 * 2)
    with (root / 'raw').open('w+b') as source:
        source.write(pcm + b'extra')
        source.seek(0)
        subprocess.run(command, stdin=source, timeout=10, check=True)
        assert source.read() == b'extra'
        check(pcm, 16, 1)

    for bits, channels, extra, reason in [
        (16, 2, '', b'incomplete PCM frame'),
        (8, 2, '', b'stdin requires'),
        (16, 3, '', b'stdin requires'),
        (16, 1, 'sampleFormat = S24_LE', b'sampleFormat requires ALSA')
    ]:
        config(bits, channels, extra=extra)
        result = subprocess.run(command, input=b'x', stdout=subprocess.PIPE, timeout=5)
        assert result.returncode == 1 and reason in result.stdout, result.stdout

    # An idle producer must not prevent a clean SIGTERM.
    config(16, 2)
    r, w = os.pipe()
    with os.fdopen(r, 'rb') as events, os.fdopen(w, 'wb') as status:
        with subprocess.Popen(command + ['-s', str(w)], stdin=subprocess.PIPE,
                              pass_fds=(w,)) as proc:
            try:
                status.close()
                assert select.select([events], [], [], 5)[0]
                assert events.readline() == b'ready\n'
                proc.terminate()
                assert proc.wait(timeout=3) == 0
            finally:
                proc.kill()
