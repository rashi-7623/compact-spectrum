#!/bin/sh
set -eu
cd "$(dirname "$0")/.."
mkdir -p native
for test in audio_history meter_core fft; do
    cc -std=c11 -O2 "tests/$test.c" -o "native/$test" -lm
    "native/$test"
done
cc -std=c11 -O2 -Wall -Wextra -Wno-unused-function -Wno-unused-parameter \
    -Wno-missing-field-initializers -Werror=implicit-function-declaration \
    linux/main.c -o native/compact-spectrum $(pkg-config --cflags --libs gtk+-3.0 libpulse-mainloop-glib libpulse) -lm
