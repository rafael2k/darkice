#!/usr/bin/env python3
"""Exercise source login, forced disconnects and retries on loopback."""
import base64
import configparser
import os
from pathlib import Path
import shutil
import socket
import struct
import subprocess
import tempfile
import threading


def capabilities():
    info = configparser.ConfigParser()
    info.read_string(subprocess.check_output(['./darkice', '--capabilities'], text=True, timeout=5))
    features = info['darkice']
    assert features.getint('protocol') == 1 and features['version']
    assert 'alsa' in features['inputs'].split(';')
    assert 'opus' in features['formats'].split(';')
    assert features.getboolean('tls') == ('#define HAVE_OPENSSL 1' in Path('config.h').read_text())


def listen():
    server = socket.socket()
    server.bind(('127.0.0.1', 0))
    server.listen(4)
    server.settimeout(12)
    return server


def start(server, retry, extra='', host='127.0.0.1', destination='icecast2', codec='opus', stdin=None,
          status_fd=None):
    cfg = root / 'darkice.cfg'
    mount = '' if destination == 'shoutcast' else f'mountPoint = test.{codec}  # password follows'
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
[{destination}-0]
format = {codec}
quality = 0.8
bitrateMode = cbr
bitrate = 128
server = {host}
port = {server.getsockname()[1]}
{mount}
password = test#123-long-secret
localDumpFile = {root}/dump.ogg
{extra}''')
    status = [] if status_fd is None else ['-s', str(status_fd)]
    return subprocess.Popen(['./darkice', *status, '-c', cfg],
                            pass_fds=() if status_fd is None else (status_fd,),
                            stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
                            text=True, stdin=stdin,
                            env=dict(os.environ, ALSA_CONFIG_PATH=str(alsa)))


def login(conn, status=200, codec='opus'):
    data = b''
    while not data.endswith(b'\r\n\r\n'):
        block = conn.recv(4096)
        assert block and len(data) < 16384, data
        data += block
    assert data.startswith(f'SOURCE /test.{codec} HTTP/1.0'.encode())
    assert b'Authorization: Basic ' + base64.b64encode(b'source:test#123-long-secret') in data
    conn.sendall(b'HTTP/1.')
    conn.sendall(f'0 {status} Test\r\n\r\n'.encode())


def audio(conn, end=True, codec='opus'):
    data = bytearray()
    while end or len(data) < 4096:
        block = conn.recv(8192)
        if not block:
            break
        data.extend(block)
    if codec == 'opus':
        assert data.startswith(b'OggS') and b'OpusHead' in data[:100], data[:100]
    else:
        assert data[0] == 0xff and data[1] & 0xfe == 0xfc, data[:10]
    assert len(data) >= 4096
    if end and shutil.which('ffmpeg'):
        subprocess.run(['ffmpeg', '-v', 'error', '-xerror', '-i', '-', '-f', 'null', '-'],
                       input=data, timeout=10, check=True)
    return bytes(data)


def accept(server):
    conn, _ = server.accept()
    conn.settimeout(8)
    return conn


def start_interrupted(server, retry, extra='', codec='opus', status_fd=None):
    # ALSA's null source can finish the entire run before the test server
    # gets scheduled. Feed only the first second until the TCP reset.
    read_fd, write_fd = os.pipe()
    with os.fdopen(read_fd, 'rb') as source:
        proc = start(server, retry, extra, codec=codec, stdin=source, status_fd=status_fd)
    resume = threading.Event()

    def feed():
        second = bytes(48000 * 2 * 2)
        with os.fdopen(write_fd, 'wb', buffering=0) as writer:
            try:
                writer.write(second)
                if resume.wait(12):
                    writer.write(second * 7)
            except BrokenPipeError:
                pass  # Expected with reconnect = no.

    threading.Thread(target=feed, daemon=True).start()
    return proc, resume


def reconnect(retry, codec='opus'):
    reader, writer = os.pipe()
    with listen() as server, os.fdopen(reader) as events:
        with os.fdopen(writer, 'wb') as status:
            proc, resume = start_interrupted(server, retry, codec=codec, status_fd=status.fileno())
        try:
            with accept(server) as conn:
                login(conn, codec=codec)
                first = audio(conn, end=False, codec=codec)
                conn.setsockopt(socket.SOL_SOCKET, socket.SO_LINGER, struct.pack('ii', 1, 0))
            resume.set()
            if retry == 'yes':
                with accept(server) as conn:
                    login(conn, 403, codec)
                with accept(server) as conn:
                    login(conn, codec=codec)
                    last = audio(conn, codec=codec)
            log = proc.communicate(timeout=10)[0]
            print(log)
            if retry == 'yes':
                assert proc.returncode == 0 and 'Output reconnected' in log, log
                assert events.read().splitlines()[:3] == [
                    'ready', 'output-retrying 0', 'output-ready 0']
                dump = (root / 'dump.ogg').read_bytes()
                assert dump.endswith(last)
                if codec == 'opus':
                    # The last complete page before disconnect gets an EOS
                    # flag and a new CRC. No partial page may precede the BOS.
                    previous = dump[:-len(last)]
                    assert previous.startswith(first[:100])
                    assert dump.count(b'OpusHead') == 2
                    end = previous.rindex(b'OggS')
                    assert previous[end+5] & 4
                    if shutil.which('ffmpeg'):
                        subprocess.run(['ffmpeg', '-v', 'error', '-xerror', '-i', '-',
                                        '-f', 'null', '-'], input=dump, check=True, timeout=10)
                else:
                    assert dump.startswith(first)
            else:
                assert proc.returncode == 1 and 'reconnect is disabled' in log, log
        finally:
            proc.kill()
            proc.wait()


def legacy_stream(destination):
    with listen() as server:
        proc = start(server, 'no', destination=destination, codec='mp3')
        try:
            with accept(server) as conn:
                stream = conn.makefile('rb')
                if destination == 'shoutcast':
                    assert stream.readline() == b'test#123-long-secret\n'
                    conn.sendall(b'OK\n')
                else:
                    assert stream.readline() == b'SOURCE test#123-long-secret /test.mp3\n'
                while True:
                    line = stream.readline()
                    assert line
                    if line == b'\n':
                        break
                if destination == 'icecast':
                    conn.sendall(b'OK\n')
                data = stream.read()
                stream.close()
                assert len(data) > 10000
                if shutil.which('ffmpeg'):
                    subprocess.run(['ffmpeg', '-v', 'error', '-xerror', '-f', 'mp3',
                                    '-i', '-', '-f', 'null', '-'],
                                   input=data, timeout=10, check=True)
            log = proc.communicate(timeout=10)[0]
            assert proc.returncode == 0 and 'Output failed' not in log, log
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


capabilities()
with tempfile.TemporaryDirectory() as tmp:
    root = Path(tmp)
    alsa = root / 'asound.conf'
    alsa.write_text('pcm.synth { type null }\n')
    if '#define HAVE_LAME_LIB 1' in Path('config.h').read_text():
        legacy_stream('shoutcast')
        legacy_stream('icecast')
    test_tls()
    alsa.write_text('pcm.synth { type file slave.pcm { type null } '
                    'file "/dev/null" infile "/dev/stdin" format "raw" }\n')
    reconnect('yes')
    reconnect('no')
    if '#define HAVE_TWOLAME_LIB 1' in Path('config.h').read_text():
        reconnect('yes', 'mp2')

    # Stop while the only output is offline and capture is waiting for it.
    reader, writer = os.pipe()
    with listen() as server, os.fdopen(reader) as events:
        with os.fdopen(writer, 'wb') as status:
            proc, resume = start_interrupted(server, 'yes', status_fd=status.fileno())
        try:
            with accept(server) as conn:
                login(conn)
                audio(conn, end=False)
                # Detaching the GUI must not kill the encoder on its next update.
                events.close()
                conn.setsockopt(socket.SOL_SOCKET, socket.SO_LINGER, struct.pack('ii', 1, 0))
            resume.set()
            with accept(server) as conn:
                login(conn, 403)
            proc.terminate()
            log = proc.communicate(timeout=5)[0]
            assert proc.returncode == 0 and 'Output failed' in log, log
        finally:
            proc.kill()
            proc.wait()

    # A slow reconnect must not block a healthy local recording.
    with listen() as server:
        recording = root / 'local.opus'
        proc, resume = start_interrupted(server, 'yes', f"""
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
            resume.set()
            log = proc.communicate(timeout=10)[0]
            assert proc.returncode == 0 and 'Output failed' in log, log
            assert recording.stat().st_size >= 8 * 16000
        finally:
            proc.kill()
            proc.wait()
