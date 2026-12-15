#!/bin/sh
set -eu
cd "$(dirname "$0")/.."
work=$(mktemp -d)
clang -std=c11 -Wall -Wextra -Werror -O1 -fsanitize=address,undefined -fno-omit-frame-pointer \
    -I tests -I main -I ../aqua-proto/include tests/verify.c main/tank_frame.c main/tank_engine.c \
    ../aqua-proto/aqua_canvas.c ../aqua-proto/aqua_proto.c ../aqua-proto/aqua_transfer.c -lz -lm -o "$work/verify"
pack="$PWD/main/lagoon.pack"
(cd "$work" && ./verify "$pack" "$@")
if [ "$#" -eq 0 ]; then echo "$work"; fi
