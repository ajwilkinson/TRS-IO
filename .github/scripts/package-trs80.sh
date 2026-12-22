#!/usr/bin/env bash
# Collect the TRS-80 programs and examples after they have been built.
#
# Usage: package-trs80.sh VERSION OUTPUT_DIR
set -euo pipefail

version=${1//\//-}   # Pull request refs contain a slash.
mkdir -p "$2"
out=$(cd "$2" && pwd)

cd "$(dirname "$0")/../.."
name="trs80-software-$version"
stage=$(mktemp -d)
trap 'rm -rf "$stage"' EXIT
mkdir "$stage/$name"

cp src/trs/wsdrv/wsdrv.cmd \
   src/trs/xfer/xfer.cmd \
   examples/websocket/c/chat.cmd \
   examples/websocket/asm/wsdemo.cmd \
   examples/websocket/basic/*.BAS \
   examples/websocket/fortran/WSF80.MAC \
   examples/websocket/fortran/WSTEST.FOR \
   examples/trs-nic/*.BAS \
   examples/trs-fs/*.BAS \
   "$stage/$name/"

(cd "$stage" && zip -qr "$out/$name.zip" "$name")
ls -l "$out"
