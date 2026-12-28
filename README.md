# DarkIce

[![DarkIce build](https://github.com/rafael2k/darkice/actions/workflows/darkice.yml/badge.svg?branch=master)](https://github.com/rafael2k/darkice/actions/workflows/darkice.yml)
[![DarkSnow build](https://github.com/rafael2k/darkice/actions/workflows/darkice-gui.yml/badge.svg?branch=master)](https://github.com/rafael2k/darkice/actions/workflows/darkice-gui.yml)

**DarkIce** captures live audio, encodes it, and sends it to Icecast or Shoutcast. A single input can feed several stations and a local recording at the same time. Run DarkIce from the command line or use [DarkSnow](#darksnow), its GTK desktop interface.

[Record a test clip](#record-a-test-clip) · [Stream to Icecast](#stream-to-icecast) · [Choose a codec](#choose-a-codec) · [Configuration reference](darkice/man/darkice.cfg.5)

## Download and build

[DarkIce 1.8](https://github.com/rafael2k/darkice/releases/download/v1.8/darkice-1.8.tar.gz) · [DarkSnow 0.8.1](https://github.com/rafael2k/darkice/releases/download/v1.8/darksnow-0.8.1.tar.gz) · [SHA-256 checksums](https://github.com/rafael2k/darkice/releases/download/v1.8/SHA256SUMS) · [Release notes](https://github.com/rafael2k/darkice/releases/tag/v1.8)

Each project tarball includes an executable `configure` script. GitHub’s automatic “Source code” downloads require Autotools. At the v1.8 tag, run `./autogen.sh` separately in each project directory. Current Git uses one build at the repository root.

For ALSA capture and Ogg Opus on Debian or Ubuntu, download the DarkIce tarball and checksums, then run

```sh
sha256sum --check --ignore-missing SHA256SUMS
sudo apt install build-essential pkg-config libasound2-dev libogg-dev libopus-dev
tar -xzf darkice-1.8.tar.gz
(cd darkice-1.8 && ./configure --with-alsa --with-opus && make -j4)
```

The executable is `darkice-1.8/src/darkice`. Use that path in the examples below. To build the released DarkSnow 0.8.1 (GTK 3), install `libgtk-3-dev` and `gettext`, unpack the DarkSnow tarball and run `./configure && make` in its directory. Put the DarkIce executable on your `PATH` before starting DarkSnow.

## Build from Git on Linux

This example uses ALSA capture and Ogg Opus. On Debian or Ubuntu, install the build tools and development libraries, then run these commands from the repository root.

```sh
sudo apt install build-essential autoconf automake libtool pkg-config libasound2-dev libogg-dev libopus-dev
./autogen.sh --with-alsa --with-opus
make -j4
./darkice/src/darkice --capabilities
```

This builds `darkice/src/darkice` and, when GTK 4.10+, GLib 2.68+, `glib-compile-resources` and gettext are available, `darkice-gui/darksnow`. The configure summary lists both programs and their versions. Use `--disable-darksnow` for a headless installation, `--enable-darksnow` to require the GUI or `--disable-darkice` to build only DarkSnow for an installed DarkIce.

The build detects other installed audio and codec libraries. For Icecast 2 over TLS and both 24-bit output codecs, install `libssl-dev libflac-dev libvorbis-dev` and add `--with-openssl --with-flac --with-vorbis` to the Git build. Run `make check` to test the enabled features. With DarkSnow enabled, install `xvfb` and `xauth` for the GUI tests. See the [build notes](darkice/README) for optional AAC support.

For the C++ API reference, install Doxygen and Graphviz and run `(cd darkice && doxygen etc/doxygen.config)`. Open `darkice/doc/html/index.html`.

## Record a test clip

Copy [darkice.cfg](darkice/darkice.cfg) to `radio.cfg` or save the following example. It records ten seconds from the default ALSA input to `test.opus` without a streaming server. Choose a new filename if you want to keep an existing recording.

```ini
[general]
duration = 10
bufferSecs = 2
realtime = no

[input]
device = default
sampleRate = 48000
bitsPerSample = 16
channel = 2

[file-0]
format = opus
bitrateMode = cbr
bitrate = 96
fileName = test.opus
```

```sh
./darkice/src/darkice -v 3 -c radio.cfg
```

Play `test.opus` to check the input and levels. For a mono microphone, set `channel = 1`. For JACK, build with JACK support, use `device = jack_auto` and match the JACK server's sample rate. Run DarkIce as the user who owns the audio session.

### Capture changes in Git

ALSA capture now requires the configured sample rate. If the device runs at 48 kHz, set `sampleRate = 48000` in `[input]`. Choose a different rate in the output section if the encoder supports conversion. With `reconnect = yes`, DarkIce waits for JACK to return at the original rate. `jack_auto` reconnects the first available audio outputs. Reconnect manual `jack` routes in your patchbay.

To pipe audio into the command-line encoder, use `device = stdin` in the example above and set `duration = 0` to record until EOF. This command generates a five-second test tone.

```sh
ffmpeg -v error -f lavfi -i sine=frequency=440:duration=5 -ar 48000 -ac 2 -f s16le - |
  ./darkice/src/darkice -c radio.cfg
```

The input is headerless, interleaved, signed little-endian PCM. Use `s16le` for 16 bits or `s24le` for packed 24 bits with Vorbis or FLAC. The producer controls timing. Use FFmpeg’s `-re` before `-i` when streaming a file at playback speed.

## Stream to Icecast

Keep the `[general]` and `[input]` sections, set `duration = 0` for continuous streaming, and replace `[file-0]` with the section below. Replace `YOUR_SOURCE_PASSWORD` with your Icecast source password and keep the configuration private.

```ini
[icecast2-0]
server = 127.0.0.1
port = 8000
password = YOUR_SOURCE_PASSWORD
mountPoint = radio.opus
name = Studio Radio
public = no
format = opus
bitrateMode = cbr
bitrate = 96
```

Run the same command and open `http://127.0.0.1:8000/radio.opus` in an Opus player. This example sends credentials and audio in plain text. For remote streaming, use the TLS settings below with a compatible build. The listener URL may use a different port or hostname. To archive the outgoing stream, add `localDumpFile = archive.opus` to the Icecast section.

### What’s new in DarkIce 1.8 and DarkSnow 0.8.1

* **Finishing a recording** — Press Ctrl+C, send `SIGTERM` or click **Stop Streaming** in DarkSnow. Wait for DarkIce to exit so it can write the final audio packets.

* **Icecast 2 over TLS** — Install `libssl-dev` and add `--with-openssl` when building. Set `server = tls://radio.example.org` and use the server’s TLS source port. DarkSnow offers **Icecast 2 (TLS)**. See the [build notes](darkice/README) for private CAs.
* **24-bit ALSA capture** — Use `bitsPerSample = 24` with `format = vorbis` or `format = flac`. DarkIce detects the ALSA layout. Set `sampleFormat = S24_LE` or `sampleFormat = S24_3LE` to choose it explicitly.
* **Recovery** — With `reconnect = yes` in `[general]`, DarkIce retries a disconnected ALSA device by name and restarts failed network outputs independently. Use a stable device name such as `hw:CARD=Audio,DEV=1`.

## Choose a codec

These are the `format` values for Icecast 2. Available codecs depend on the libraries found at build time.

| Format | Audio | Encoder |
| --- | --- | --- |
| `opus` | Ogg Opus | libopus |
| `vorbis` | Ogg Vorbis | libvorbis |
| `flac` | Ogg FLAC | libFLAC |
| `mp3` | MP3 | LAME |
| `mp2` | MP2 | TwoLAME |
| `aac` | AAC-LC or HE-AAC v1 | FAAC |
| `aacp` | AAC-LC, HE-AAC v1 or HE-AAC v2 | FDK-AAC |
| `xaac` | xHE-AAC (USAC in LOAS/LATM) | fdk-xhe-aac from FDK-AAC 3 or newer |

For **xHE-AAC**, build with `--with-fdk-xhe-aac` and try `format = xaac`, `bitrate = 32` and `mountPoint = radio.loas` in the Icecast example. Use a player that supports USAC in LOAS/LATM, such as [aac-play](https://github.com/Drm-tools/fdk-aac_drm#live-icecast-player). The [AAC guide](darkice/README) covers loudness, SBR and parametric stereo.

## DarkSnow

DarkSnow starts DarkIce as a separate process, shows its log and saves station profiles. You can leave a stream running when you close the GUI.

DarkSnow checks `DARKICE_BIN` first, then looks for DarkIce next to the GUI, in the combined build tree and finally on `PATH`. Hover over **Start Streaming** to see the selected path. With current DarkIce, DarkSnow shows the encoder version, offers presets based on `--capabilities` and receives startup and reconnect events over a private pipe, even at verbosity zero. Older DarkIce versions keep the editable presets and basic process status.

### Try a CI package

Open a successful [DarkSnow workflow run](https://github.com/rafael2k/darkice/actions/workflows/darkice-gui.yml) for a commit you trust. Under **Artifacts**, download the package matching your distribution (Debian 13 or Ubuntu 24.04) and architecture (`dpkg --print-architecture`). Extract the ZIP into an empty directory and run

```sh
sha256sum --check SHA256SUMS
sudo apt install ./darksnow_*.deb
```

These are development builds. APT installs the distribution's DarkIce package if needed. Features such as TLS and 24-bit capture require a recent DarkIce executable. Use `DARKICE_BIN=/path/to/darkice darksnow` to select one. The **darkice-suite-source** artifact contains the tested source tarball and its checksum.

### Build DarkSnow from Git

DarkSnow from Git requires GTK 4.10 or newer and reads existing station profiles. With the Git build dependencies above, run these commands from the repository root on Debian 13 or Ubuntu 24.04.

```sh
sudo apt install libgtk-4-dev gettext
./autogen.sh --enable-darksnow --with-alsa --with-opus
make -j4
./darkice-gui/darksnow
```

Choose the server under **Server Options**, then select the capture device and encoder under **Audio Options**. Click **Start Streaming** and use **Show Details** to see DarkIce's output. DarkSnow saves its own profiles separately from the configuration passed to DarkIce. See the [DarkSnow guide](darkice-gui/README) or [manual em português](darkice-gui/documentation/README.pt_BR).

![DarkSnow Audio Options during a stereo Ogg Opus stream](darkice-gui/documentation/darksnow.png)

## Documentation and support

- [Frequently asked questions](darkice/FAQ) · [Changes](darkice/ChangeLog) · [Building release archives](RELEASING.md)
- [Command-line options](darkice/man/darkice.1) · [Configuration reference](darkice/man/darkice.cfg.5) · [Example configurations](darkice/darkice.cfg)
- [Report an issue](https://github.com/rafael2k/darkice/issues) with your OS, DarkIce version, input device, codec and log output. Remove passwords from configs and logs before posting.
- [DarkIce contributors](darkice/AUTHORS) · [DarkSnow credits](darkice-gui/documentation/CREDITS) · [DarkIce license](darkice/COPYING) · [DarkSnow license](darkice-gui/documentation/LICENSE)
