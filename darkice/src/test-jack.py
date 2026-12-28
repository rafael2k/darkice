#!/usr/bin/env python3
"""Exercise jack_auto on isolated JACK2 dummy servers without audio hardware."""
import os
import select
import signal
from contextlib import contextmanager
from pathlib import Path
import shutil
import subprocess
import tempfile
import time


def check(root, env, ports):
    out = root / "test.ogg"
    cfg = root / "test.cfg"
    cfg.write_text(f"""[general]
duration = 1
bufferSecs = 1
realtime = no
[input]
device = jack_auto
sampleRate = 48000
bitsPerSample = 16
channel = 2
[file-0]
format = vorbis
bitrateMode = abr
bitrate = 128
fileName = {out}
""")
    with dummy(env, ports):
        result = subprocess.run(["./darkice", "-v", "3", "-c", cfg], env=env,
                                stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
                                text=True, timeout=10)
        print(result.stdout)
        if ports == 0:
            assert result.returncode == 1
            assert "No JACK audio output ports available" in result.stdout
        else:
            assert result.returncode == 0
            assert result.stdout.count("Connecting system:capture_") == ports
            assert "192000 bytes transferred" in result.stdout
            data = out.read_bytes()
            assert data[data.rindex(b"OggS") + 5] & 4
            if '#define HAVE_ALSA_LIB 1' in Path('config.h').read_text():
                fixed_rate(root, env, cfg)


def fixed_rate(root, env, cfg):
    # The JACK ALSA plugin is a fixed-rate source. Convert format only.
    alsa = root / 'asound.conf'
    alsa.write_text("""pcm.fixed {
    type lfloat
    slave.format FLOAT_LE
    slave.pcm {
        type jack
        capture_ports { 0 system:capture_1 1 system:capture_2 }
    }
}
""")
    text = cfg.read_text().replace('jack_auto', 'fixed')
    for rate in ('48000', '44100'):
        cfg.write_text(text.replace('48000', rate))
        result = subprocess.run(['./darkice', '-c', cfg], timeout=10,
                                env=dict(env, ALSA_CONFIG_PATH=str(alsa), LC_ALL='C'),
                                text=True, stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
        if 'libasound_module_pcm_jack.so' in result.stdout and 'Cannot open' in result.stdout:
            print('Skipping fixed-rate check (requires ALSA JACK plugin)')
            return
        if rate == '48000':
            assert result.returncode == 0, result.stdout
        else:
            assert result.returncode == 1 and 'unsupported ALSA sample rate' in result.stdout, result.stdout


@contextmanager
def dummy(env, ports=2, rate=48000):
    # Keep Python's ignored SIGPIPE in jackd so a disconnect during shutdown
    # cannot kill it before it unregisters its shared memory.
    server = subprocess.Popen(["jackd", "-r", "-n", env["JACK_DEFAULT_SERVER"],
                               "-d", "dummy", "-r", str(rate), "-p", "1024",
                               "-C", str(ports), "-P", "0"], env=env,
                              restore_signals=False)
    try:
        if shutil.which('jack_lsp'):
            deadline = time.monotonic() + 10
            while subprocess.run(['jack_lsp'], env=env, timeout=5,
                                 stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL).returncode:
                assert server.poll() is None and time.monotonic() < deadline
                time.sleep(0.1)
        else:
            time.sleep(1)
        assert server.poll() is None, "dummy JACK server exited"
        yield server
    finally:
        server.terminate()
        try:
            server.wait(timeout=5)
        except subprocess.TimeoutExpired:
            server.kill()
            server.wait()


def event(reader, expected):
    assert select.select([reader], [], [], 10)[0], f'timed out waiting for {expected}'
    line = reader.readline()
    assert line == expected + b'\n', (expected, line)


def restart(root, env, mode):
    cfg = root / 'restart.cfg'
    out = root / 'restart.ogg'
    cfg.write_text(f"""[general]
duration = 0
bufferSecs = 1
realtime = no
reconnect = {'no' if mode == 'fail' else 'yes'}
[input]
device = jack_auto
sampleRate = 48000
bitsPerSample = 16
channel = 2
[file-0]
format = vorbis
bitrateMode = abr
bitrate = 128
fileName = {out}
""")
    r, w = os.pipe()
    proc = None
    with os.fdopen(r, 'rb', buffering=0) as events, (root / 'jack.log').open('w+') as log:
        try:
            with os.fdopen(w, 'wb') as status, dummy(env) as server:
                proc = subprocess.Popen(['./darkice', '-v', '2', '-c', cfg,
                                         '-s', str(status.fileno())],
                                        pass_fds=(status.fileno(),), env=env,
                                        stdout=log, stderr=subprocess.STDOUT)
                event(events, b'ready')
                time.sleep(0.4)
                if mode == 'resume':
                    # A temporary stall longer than the old one-second
                    # canRead timeout must not be interpreted as EOF.
                    server.send_signal(signal.SIGSTOP)
                    try:
                        time.sleep(1.3)
                        assert proc.poll() is None
                    finally:
                        server.send_signal(signal.SIGCONT)
                    time.sleep(0.25)
            if mode == 'fail':
                assert proc.wait(timeout=6) == 1
                assert 'reconnect is disabled' in (root / 'jack.log').read_text()
                return
            event(events, b'input-retrying')
            if mode == 'resume':
                with dummy(env, rate=44100):
                    deadline = time.monotonic() + 6
                    while 'JACK server sample rate' not in (root / 'jack.log').read_text():
                        assert proc.poll() is None and time.monotonic() < deadline
                        time.sleep(0.1)
                with dummy(env):
                    event(events, b'input-ready')
                    time.sleep(1.25)
                    proc.terminate()
                    assert proc.wait(timeout=5) == 0
                text = (root / 'jack.log').read_text()
                assert text.count('Connecting system:capture_') == 4, text
                data = out.read_bytes()
                assert data[data.rindex(b'OggS') + 5] & 4
                # Last Ogg granule counts samples before and after the gap.
                pos = data.rindex(b'OggS') + 6
                assert int.from_bytes(data[pos:pos+8], 'little') > 48000
            else:
                proc.terminate()
                assert proc.wait(timeout=5) == 0
        finally:
            if proc and proc.poll() is None:
                proc.kill()
                proc.wait()
            print((root / 'jack.log').read_text())


if not shutil.which("jackd") or "jackdmp" not in subprocess.getoutput("jackd --version"):
    print("Skipping jack_auto test (requires JACK2 dummy backend)")
    raise SystemExit(77)

with tempfile.TemporaryDirectory() as tmp:
    # Reuse a single isolated server name, ending with a normal shutdown
    # after all clients exit. JACK2 can retain a slot after forced loss.
    env = dict(os.environ, JACK_DEFAULT_SERVER=f'darkice_test_{os.getpid()}',
               JACK_NO_START_SERVER='1')
    for mode in ('resume', 'fail', 'stop'):
        restart(Path(tmp), env, mode)
    for count in (0, 2):
        check(Path(tmp), env, count)
