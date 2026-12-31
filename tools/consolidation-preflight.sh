#!/bin/sh
# SPDX-License-Identifier: MIT
# Clean committed-tree host-only rehearsal; no fetch, hardware or flash.
set -eu
if [ "$#" -lt 1 ] || [ "$#" -gt 2 ]; then
    echo "Usage: $0 BASELINE_COMMIT [CANDIDATE_COMMIT]" >&2; exit 2
fi
root=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)
base=$(git -C "$root" rev-parse --verify "$1^{commit}")
candidate=$(git -C "$root" rev-parse --verify "${2:-HEAD}^{commit}")
git -C "$root" merge-base --is-ancestor "$base" "$candidate" ||
    { echo 'Reference must be an ancestor of the candidate' >&2; exit 2; }
tmp=$(mktemp -d);trap 'rm -rf "$tmp"' EXIT
for role in reference candidate; do
    git clone --quiet --no-hardlinks --no-checkout "$root" "$tmp/$role"
    git -C "$tmp/$role" remote set-url --push origin DISABLED
done
git -C "$tmp/reference" checkout --quiet --detach "$base"
git -C "$tmp/candidate" checkout --quiet --detach "$candidate"
printf 'Reference: %s\nCandidate: %s\n' "$base" "$candidate"
# Clean builds, never reuse the active checkout's timestamps or binaries.
make -C "$tmp/reference" -j2 build/benchmark build/library-test
(cd "$tmp/reference" && ./build/library-test)
make -C "$tmp/candidate" -j2 test check-sources build/benchmark
cmp "$tmp/reference/build/factory_data.h" "$tmp/candidate/build/factory_data.h"
cmp "$tmp/reference/build/library.bin" "$tmp/candidate/build/library.bin"
(cd "$tmp/candidate"
 python3 tools/compare-scenes.py "$tmp/reference/build/benchmark" "$tmp/candidate/build/benchmark" --rounds 1)
echo 'Clean host preflight PASS; stock and experimental target links, real browser/CI and physical timing remain separate.'
