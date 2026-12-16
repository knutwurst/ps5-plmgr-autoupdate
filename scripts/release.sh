#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (C) 2026 Knutwurst
# Additional terms under section 7 of the GPL apply, see the NOTICE file.
#
# Local release build. Without --publish it only builds into dist/.
#   PS5_PAYLOAD_SDK=/path/to/sdk scripts/release.sh [--publish]
# LLVM_CONFIG may point to llvm-config of an LLVM that has lld.
set -eu

ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)
cd "$ROOT"
REPO=Knutwurst/ps5-plmgr-autoupdate
VER=$(sed -n 's/^#define AU_VERSION "\(.*\)"/\1/p' src/version.h)
[ -n "$VER" ] || { echo "no AU_VERSION in src/version.h" >&2; exit 1; }
[ -n "${PS5_PAYLOAD_SDK:-}" ] || { echo "PS5_PAYLOAD_SDK is not set" >&2; exit 1; }

if [ -n "${LLVM_CONFIG:-}" ]; then
  PATH="$PS5_PAYLOAD_SDK/bin:$(dirname -- "$LLVM_CONFIG"):$PATH"
else
  PATH="$PS5_PAYLOAD_SDK/bin:$PATH"
fi
export PATH PS5_PAYLOAD_SDK

make test
make clean all

rm -rf dist
mkdir dist
ELF="dist/ps5-plmgr-autoupdate_${VER}.elf"
cp ps5-plmgr-autoupdate.elf "$ELF"
SHA=$(python3 scripts/gen_payloads_json.py --version "$VER" --tag "v$VER" \
  --repo "$REPO" --elf "$ELF" --out dist/payloads.json)
printf 'SHA-256 of the ELF:\n\n%s\n' "$SHA" > dist/notes.md
echo "built $ELF"
echo "sha256 $SHA"

[ "${1:-}" = "--publish" ] || { echo "not published (pass --publish)"; exit 0; }

[ -z "$(git status --porcelain)" ] || { echo "working tree is not clean" >&2; exit 1; }
git fetch -q origin main
[ "$(git rev-parse HEAD)" = "$(git rev-parse origin/main)" ] \
  || { echo "HEAD is not the pushed origin/main" >&2; exit 1; }
gh release create "v$VER" "$ELF" dist/payloads.json \
  --repo "$REPO" --target main \
  --title "ps5-plmgr-autoupdate $VER" --notes-file dist/notes.md
