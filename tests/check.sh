#!/bin/sh
set -eu
cd "$(dirname "$0")/.."
work=$(mktemp -d)
pod=c5-feeder-pod/main
shared=aqua-proto
python3 tests/pairing.py

compile() {
    clang -std=c11 -Wall -Wextra -Werror -O1 -fsanitize=address,undefined \
        -fno-omit-frame-pointer -I "$shared/include" -I "$pod" "$@" -lm
}

compile tests/transfer.c "$shared/aqua_transfer.c" "$shared/aqua_proto.c" -o "$work/transfer"
"$work/transfer"
compile tests/care.c "$pod/care.c" "$shared/aqua_proto.c" -o "$work/care"
"$work/care"
compile tests/feed_jar.c "$pod/feed_jar.c" -o "$work/feed"
"$work/feed"
compile tests/pod_preview.c "$pod/pod_physics.c" "$pod/feed_jar.c" \
    "$shared/aqua_canvas.c" "$shared/aqua_proto.c" -o "$work/preview"
(cd "$work" && ./preview > /dev/null)
echo "Handheld preview passed. Snapshots in $work"
sh c5-cyber-tank-5inch/tests/check.sh
