# Preparing DarkIce and DarkSnow releases

Build from a clean checkout of the commit to be tagged. Check the version in
`darkice/configure.in` and `darkice-gui/configure.ac`. Update the change logs,
`darkice/NEWS`, download links, website and any development-only notes.
Keep `website/htdocs/ChangeLog` in sync with `darkice/ChangeLog`.

## Build and test both archives

Install the [Git build dependencies](README.md#build-from-git-on-linux) and
[DarkSnow dependencies](darkice-gui/README). Include Python 3, FFmpeg,
OpenSSL, Xvfb and xauth for the audio, TLS and headless GUI tests.
Run from the repository root.

```sh
(cd darkice && ./autogen.sh && make -j4 && make check && make distcheck)
(cd darkice-gui && ./autogen.sh && make -j4 && make check && make distcheck)
```

Check which tests ran. Optional libraries affect coverage. With FDK installed,
set `FDK_AAC_DEC` to the absolute path of `aac-dec` for the USAC decode check.
Test a build with `--without-openssl` as well. Check playback before and after
an Icecast restart and verify capture after unplugging and reconnecting a USB
device when hardware is available.

## Package the release assets

Copy the two archives produced by `make distcheck` to an empty staging directory.
Use their actual version numbers. In that directory run

```sh
sha256sum darkice-*.tar.gz darksnow-*.tar.gz > SHA256SUMS
sha256sum --check SHA256SUMS
for archive in *.tar.gz; do
    tar -xzf "$archive" && (cd "${archive%.tar.gz}" && test -x configure && ./configure && make && make check) || exit 1
done
```

Attach the two project tarballs and `SHA256SUMS` to the release for the tested
tag. Link directly to those assets in the release notes. GitHub's automatic
source downloads require Autotools and contain both projects. Download the
published files into a fresh directory and verify their checksums again.
