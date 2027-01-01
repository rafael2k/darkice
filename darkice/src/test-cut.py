#!/usr/bin/env python3
"""Exercise SIGUSR1 on dated Ogg files, a local dump and an uninterrupted source."""
import array
from concurrent.futures import ThreadPoolExecutor
import math
from pathlib import Path
import shutil
import signal
import socket
import subprocess
import sys
import tempfile
import time


def receive(server):
    conn, _ = server.accept()
    with conn:
        conn.settimeout(10)
        header = b''
        while not header.endswith(b'\r\n\r\n'):
            block = conn.recv(4096)
            assert block and len(header) < 16384
            header += block
        assert header.startswith(b'SOURCE /test.opus ')
        conn.sendall(b'HTTP/1.0 200 OK\r\n\r\n')
        return conn.makefile('rb').read()


def check(data, seconds):
    assert data.startswith(b'OggS') and data[5] & 2
    assert data[data.rindex(b'OggS') + 5] & 4
    if shutil.which('ffmpeg'):
        pcm = subprocess.check_output(['ffmpeg', '-v', 'error', '-xerror', '-i', '-',
                                       '-f', 's16le', '-'], input=data, timeout=10)
        assert abs(len(pcm) // 4 - 48000 * seconds) <= 256, len(pcm)


with tempfile.TemporaryDirectory() as tmp, socket.socket() as server, ThreadPoolExecutor(1) as pool:
    root = Path(tmp) / 'radio.d'
    root.mkdir()
    cfg = root / 'test.cfg'
    binary = Path('./darkice').resolve()
    caps = subprocess.check_output([binary, '--capabilities'], text=True)
    formats = [fmt for fmt in ('opus', 'vorbis', 'flac') if fmt + ';' in caps]
    text = """[general]
duration = 0
bufferSecs = 1
realtime = no
reconnect = no
[input]
device = stdin
sampleRate = 48000
bitsPerSample = 16
channel = 2
"""
    # A constant date collides at cut time and must keep the original file.
    for i, codec in enumerate(formats + [formats[0]]):
        text += f"""[file-{i}]
format = {codec}
bitrateMode = {'cbr' if codec == 'opus' else 'abr'}
bitrate = 128
fileName = ./{'keep' if i == len(formats) else codec}
fileAddDate = yes
"""
    text += 'fileDateFormat = -fixed\n'
    if 'opus' in formats:
        server.settimeout(10)
        server.bind(('127.0.0.1', 0))
        server.listen(1)
        stream = pool.submit(receive, server)
        text += f"""[icecast2-0]
format = opus
bitrateMode = cbr
bitrate = 128
server = 127.0.0.1
port = {server.getsockname()[1]}
mountPoint = test.opus
password = test
localDumpFile = ./dump
fileAddDate = yes
"""
    cfg.write_text(text)
    pcm = array.array('h', (int(8000*math.sin(2*math.pi*440*i/48000))
                             for i in range(48000) for _ in range(2)))
    if sys.byteorder != 'little':
        pcm.byteswap()
    block = pcm.tobytes() * 2
    with subprocess.Popen([binary, '-c', cfg], cwd=root, stdin=subprocess.PIPE,
                          stdout=subprocess.PIPE, stderr=subprocess.STDOUT) as proc:
        try:
            proc.stdin.write(block)
            proc.stdin.flush()
            time.sleep(1.1)  # default fileDateFormat resolves to one second
            before = set(root.iterdir())
            proc.send_signal(signal.SIGUSR1)
            log = proc.communicate(block, timeout=12)[0]
            assert proc.returncode == 0 and b'destination already exists' in log, log
        finally:
            proc.kill()
    check((root / 'keep-fixed').read_bytes(), 4)
    for name in formats + (['dump'] if 'opus' in formats else []):
        files = sorted(root.glob(name + '*'), key=lambda p: p not in before)
        assert len(files) == 2, (files, log)
        first, second = [f.read_bytes() for f in files]
        check(first, 2)
        check(second, 2)
        assert first[14:18] != second[14:18]
        if name == 'dump':
            assert stream.result() == first + second
