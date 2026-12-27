#!/bin/sh
# Run in the build directory under the same Xvfb setup as test-gui.
set -eu
unset DARKICE_BIN
exec ./test-gui --combined
