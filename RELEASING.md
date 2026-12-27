# Preparing DarkIce and DarkSnow releases

Build from a clean checkout of the commit to be tagged. Check both
`AC_INIT` and `DARKSNOW_VERSION` in the root `configure.ac`. Update the change logs,
`darkice/NEWS`, download links, website and any development-only notes.
Keep `website/htdocs/ChangeLog` in sync with `darkice/ChangeLog`.

## Build and test the suite archive

Install the [Git build dependencies](README.md#build-from-git-on-linux) and
[DarkSnow dependencies](darkice-gui/README). Include Python 3, FFmpeg,
OpenSSL, Xvfb and xauth for the audio, TLS and headless GUI tests.
Run from the repository root.

```sh
flags="--enable-darksnow --with-alsa --with-opus --with-openssl"
./autogen.sh $flags
make -j4
make check VERBOSE=1
make distcheck VERBOSE=1 DISTCHECK_CONFIGURE_FLAGS="$flags"
```

Check which tests ran. Optional libraries affect coverage. With FDK installed,
set `FDK_AAC_DEC` to the absolute path of `aac-dec` for the USAC decode check.
Test a build with `--without-openssl` as well. Check playback before and after
an Icecast restart and verify capture after unplugging and reconnecting a USB
device when hardware is available.

## Package the release assets

Copy `darkice-suite-<version>.tar.gz` from `make distcheck` to an empty staging
directory. The archive version follows DarkIce. In that directory run

```sh
sha256sum darkice-suite-*.tar.gz > SHA256SUMS
sha256sum --check SHA256SUMS
tar -xzf darkice-suite-*.tar.gz
cd darkice-suite-*/
test -x configure
mkdir headless gui
(cd headless && ../configure --disable-darksnow && make -j4 && make check)
(cd gui && ../configure --disable-darkice && make -j4 && make check)
```

Attach the suite tarball and `SHA256SUMS` to the release for the tested
tag. Link directly to those assets in the release notes. GitHub's automatic
source downloads require Autotools and contain both projects. Download the
published files into a fresh directory and verify their checksums again.
