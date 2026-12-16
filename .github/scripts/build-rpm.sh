#!/bin/bash
# Runs inside the Sailfish OS platform SDK container.
# Builds the RPMs for $SFOS_TARGET and copies them to /workspace/RPMS.
set -euxo pipefail

src="$HOME/src"
rm -rf "$src"
cp -r /workspace "$src"
cd "$src"
rm -rf RPMS

mb2 -t "$SFOS_TARGET" build

mkdir -p /workspace/RPMS
cp RPMS/*.rpm /workspace/RPMS/
