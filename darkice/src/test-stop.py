#!/usr/bin/env python3
"""Stop a live DarkIce process and verify the encoder tails and Ogg end pages."""
import os
from pathlib import Path
import re
import shutil
import signal
import subprocess
import tempfile
import threading
import time
import wave


def check_output(path, codec, frames):
    data = path.read_bytes()
    if codec == "xaac":
        decoder = os.environ.get("FDK_AAC_DEC")
        assert data.startswith(b"\x56")
        if not decoder:
            return
        wav = path.with_suffix(".wav")
        subprocess.run([decoder, path, wav], check=True, timeout=10)
        with wave.open(str(wav)) as audio:
            assert audio.getnchannels() == 2 and audio.getframerate() == 48000
            decoded = audio.getnframes()
    else:
        page = data.rindex(b"OggS")
        assert data[page + 5] & 4, f"{codec} missing end-of-stream marker"
        if not shutil.which("ffmpeg"):
            return
        pcm = subprocess.check_output(["ffmpeg", "-v", "error", "-xerror", "-i", path,
                                       "-f", "s16le", "-"], timeout=10)
        decoded = len(pcm) // 4
    # AAC and Opus can pad to the next packet. FLAC must preserve every sample.
    tolerance = {"xaac": 4800, "opus": 1440, "vorbis": 256, "flac": 0}
    assert abs(decoded - frames) <= tolerance[codec], (codec, decoded, frames)


def stop(root, codecs, sig):
    alsa = root / "asound.conf"
    alsa.write_text('pcm.synth { type file slave.pcm { type null } '
                    'file "/dev/null" infile "/dev/stdin" format "raw" }\n')
    cfg = root / "darkice.cfg"
    text = """[general]
duration = 0
bufferSecs = 1
realtime = no
[input]
device = synth
sampleRate = 48000
bitsPerSample = 16
channel = 2
"""
    outputs = {}
    for i, codec in enumerate(codecs):
        path = root / f"{sig.name}-{codec}.{'loas' if codec == 'xaac' else 'ogg'}"
        outputs[codec] = path
        text += f"""[file-{i}]
format = {codec}
bitrateMode = {'abr' if codec == 'vorbis' else 'cbr'}
bitrate = {32 if codec == 'xaac' else 128}
fileName = {path}
"""
    cfg.write_text(text)
    proc = subprocess.Popen(["./darkice", "-c", cfg], stdin=subprocess.PIPE,
                            stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
                            env=dict(os.environ, ALSA_CONFIG_PATH=str(alsa)))
    ready = threading.Event()

    def feed():
        try:
            # Keep the pipe open until DarkIce exits. EOF would mask a broken signal handler.
            with proc.stdin:
                block = bytes(4096)
                for _ in range(120):
                    proc.stdin.write(block)
                proc.stdin.flush()
                ready.set()
                while proc.poll() is None:
                    time.sleep(0.01)
                    proc.stdin.write(block)
                    proc.stdin.flush()
        except BrokenPipeError:
            pass

    writer = threading.Thread(target=feed, daemon=True)
    writer.start()
    try:
        assert ready.wait(10), "DarkIce failed to start capture"
        proc.send_signal(sig)
        assert proc.wait(timeout=5) == 0, proc.stdout.read()
        log = proc.stdout.read().decode()
        print(log)
        count = int(re.search(r"(\d+) bytes transferred to the encoders", log)[1])
        assert count >= 2 * 48000 * 4, count
        for codec, path in outputs.items():
            check_output(path, codec, count // 4)
    finally:
        proc.kill()
        proc.wait()
        writer.join(timeout=2)


build = Path("config.h").read_text()
libraries = {"OPUS": "opus", "FLAC": "flac", "VORBIS": "vorbis", "FDKXHEAAC": "xaac"}
codecs = [v for k, v in libraries.items() if f"#define HAVE_{k}_LIB 1" in build]
with tempfile.TemporaryDirectory() as tmp:
    for sig in (signal.SIGTERM, signal.SIGINT):
        stop(Path(tmp), codecs, sig)
