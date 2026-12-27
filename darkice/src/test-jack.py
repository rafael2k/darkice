#!/usr/bin/env python3
"""Exercise jack_auto on isolated JACK2 dummy servers without audio hardware."""
import os
from pathlib import Path
import shutil
import subprocess
import tempfile
import time


def check(root, ports):
    env = dict(os.environ, JACK_DEFAULT_SERVER=f"darkice_test_{os.getpid()}_{ports}",
               JACK_NO_START_SERVER="1")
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
    server = subprocess.Popen(["jackd", "-r", "-n", env["JACK_DEFAULT_SERVER"],
                               "-d", "dummy", "-r", "48000", "-p", "1024",
                               "-C", str(ports), "-P", "0"], env=env)
    try:
        # Retry only during startup. A crash or any other error must fail.
        deadline = time.monotonic() + 10
        while True:
            time.sleep(0.25)
            assert server.poll() is None, "dummy JACK server exited"
            result = subprocess.run(["./darkice", "-v", "3", "-c", cfg], env=env,
                                    stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
                                    text=True, timeout=10)
            if "JACK server not running?" not in result.stdout or time.monotonic() >= deadline:
                break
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
    finally:
        server.terminate()
        try:
            server.wait(timeout=5)
        except subprocess.TimeoutExpired:
            server.kill()
            server.wait()


if not shutil.which("jackd") or "jackdmp" not in subprocess.getoutput("jackd --version"):
    print("Skipping jack_auto test (requires JACK2 dummy backend)")
    raise SystemExit(77)

with tempfile.TemporaryDirectory() as tmp:
    for count in (0, 2):
        check(Path(tmp), count)
