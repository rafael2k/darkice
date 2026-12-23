#!/usr/bin/env python3
"""Exercise source login, forced disconnects and retries on loopback."""
import base64
import os
from pathlib import Path
import shutil
import socket
import struct
import subprocess
import tempfile


def listen():
    server = socket.socket()
    server.bind(('127.0.0.1', 0))
    server.listen(4)
    server.settimeout(12)
    return server


def start(server, retry, extra='', host='127.0.0.1'):
    cfg = root / 'darkice.cfg'
    cfg.write_text(f'''# Keep the password private
[general]
duration = 8
bufferSecs = 1
realtime = no
reconnect = {retry}
[input]
device = synth
sampleRate = 48000
bitsPerSample = 16
channel = 2
[icecast2-0]
format = opus
bitrateMode = cbr
bitrate = 128
server = {host}
port = {server.getsockname()[1]}
mountPoint = test.opus  # password follows
password = test#123
localDumpFile = {root}/dump.ogg
{extra}''')
    return subprocess.Popen(['./darkice', '-c', cfg], stdout=subprocess.PIPE,
                            stderr=subprocess.STDOUT, text=True,
                            env=dict(os.environ, ALSA_CONFIG_PATH=str(alsa)))


def login(conn, status=200):
    data = b''
    while not data.endswith(b'\r\n\r\n'):
        block = conn.recv(4096)
        assert block and len(data) < 16384, data
        data += block
    assert data.startswith(b'SOURCE /test.opus HTTP/1.0')
    assert b'Authorization: Basic ' + base64.b64encode(b'source:test#123') in data
    conn.sendall(b'HTTP/1.')
    conn.sendall(f'0 {status} Test\r\n\r\n'.encode())


def audio(conn, end=True):
    data = bytearray()
    while end or len(data) < 4096:
        block = conn.recv(8192)
        if not block:
            break
        data.extend(block)
    assert data.startswith(b'OggS') and b'OpusHead' in data[:100], data[:100]
    assert len(data) > 4096
    if end and shutil.which('ffmpeg'):
        subprocess.run(['ffmpeg', '-v', 'error', '-xerror', '-i', '-', '-f', 'null', '-'],
                       input=data, timeout=10, check=True)
    return bytes(data)


def accept(server):
    conn, _ = server.accept()
    conn.settimeout(8)
    return conn


def reconnect(retry):
    with listen() as server:
        proc = start(server, retry)
        try:
            with accept(server) as conn:
                login(conn)
                first = audio(conn, end=False)
                conn.setsockopt(socket.SOL_SOCKET, socket.SO_LINGER, struct.pack('ii', 1, 0))
            if retry == 'yes':
                with accept(server) as conn:
                    login(conn, 403)
                with accept(server) as conn:
                    login(conn)
                    last = audio(conn)
            log = proc.communicate(timeout=10)[0]
            print(log)
            if retry == 'yes':
                assert proc.returncode == 0 and 'Output reconnected' in log, log
                dump = (root / 'dump.ogg').read_bytes()
                assert dump.startswith(first) and dump.endswith(last)
                assert dump.count(b'OpusHead') == 2
            else:
                assert proc.returncode == 1 and 'reconnect is disabled' in log, log
        finally:
            proc.kill()
            proc.wait()


def test_tls():
    import ssl

    with listen() as server:
        proc = start(server, 'no', 'tls = invalid')
        log = proc.communicate(timeout=10)[0]
        assert proc.returncode == 1 and 'tls = yes or no' in log, log

    if '#define HAVE_OPENSSL 1' not in Path('config.h').read_text():
        for host, option in [('localhost', 'tls = yes'), ('tls://localhost', '')]:
            with listen() as server:
                proc = start(server, 'no', option, host)
                log = proc.communicate(timeout=10)[0]
                assert proc.returncode == 1 and 'built with OpenSSL' in log, log
        return
    if not shutil.which('openssl'):
        return

    cert = root / 'cert.pem'
    key = root / 'key.pem'
    subprocess.run(['openssl', 'req', '-new', '-x509', '-newkey', 'rsa:2048',
                    '-nodes', '-days', '1', '-subj', '/CN=localhost',
                    '-addext', 'subjectAltName=DNS:localhost',
                    '-keyout', key, '-out', cert], check=True, stderr=subprocess.PIPE)
    ctx = ssl.SSLContext(ssl.PROTOCOL_TLS_SERVER)
    ctx.load_cert_chain(cert, key)
    names = []
    ctx.set_servername_callback(lambda conn, name, ctx: names.append(name))
    for host, trusted in [('localhost', False), ('127.0.0.1', True), ('localhost', True),
                          ('tls://localhost', True)]:
        with listen() as server:
            extra = '' if host.startswith('tls://') else 'tls = yes'
            if trusted:
                extra += f'\ntlsCaFile = {cert}'
            proc = start(server, 'no', extra, host)
            try:
                success = trusted and host.endswith('localhost')
                with accept(server) as raw:
                    try:
                        with ctx.wrap_socket(raw, server_side=True) as conn:
                            assert success, 'untrusted peer accepted'
                            login(conn)
                            audio(conn)
                    except ssl.SSLError:
                        if success:
                            raise
                log = proc.communicate(timeout=10)[0]
                print(log)
                if success:
                    assert proc.returncode == 0 and names[-1] == 'localhost', log
                else:
                    assert proc.returncode == 1 and 'TLS certificate verification failed' in log, log
            finally:
                proc.kill()
                proc.wait()


with tempfile.TemporaryDirectory() as tmp:
    root = Path(tmp)
    alsa = root / 'asound.conf'
    alsa.write_text('pcm.synth { type null }\n')
    test_tls()
    reconnect('yes')
    reconnect('no')

    # A slow reconnect must not block a healthy local recording.
    with listen() as server:
        recording = root / 'local.opus'
        proc = start(server, 'yes', f"""
[file-0]
format = opus
bitrateMode = cbr
bitrate = 128
fileName = {recording}""")
        try:
            with accept(server) as conn:
                login(conn)
                audio(conn, end=False)
                conn.setsockopt(socket.SOL_SOCKET, socket.SO_LINGER, struct.pack('ii', 1, 0))
            log = proc.communicate(timeout=10)[0]
            assert proc.returncode == 0 and 'Output failed' in log, log
            assert recording.stat().st_size >= 8 * 16000
        finally:
            proc.kill()
            proc.wait()
