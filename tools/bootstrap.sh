#!/bin/sh
# Fetches pret/pmd-red at the pinned commit (upstream.lock) into build/upstream
# and applies patches/pmd-red.patch (the 3DS port's changes and the PSP's).
set -e
cd "$(dirname "$0")/.."
COMMIT=$(sed -n 's/^commit = "\(.*\)"/\1/p' upstream.lock)
REPO=$(sed -n 's/^repository = "\(.*\)"/\1/p' upstream.lock)
if [ -d build/upstream/.git ]; then
    echo "build/upstream already exists; delete it to bootstrap again."
    exit 0
fi
mkdir -p build
git clone -q "$REPO" build/upstream
git -C build/upstream checkout -q "$COMMIT"
git -C build/upstream apply ../../patches/pmd-red.patch
echo "pret/pmd-red $COMMIT in build/upstream"
