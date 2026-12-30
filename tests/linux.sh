#!/bin/bash
# Run only in an isolated CI session with Xvfb and a private PulseAudio server.
set -euo pipefail
: "${CI:?This changes the default audio sink. Use an isolated CI runner.}"
mkdir -p native/shots
export XDG_CONFIG_HOME="$PWD/native/test-config"
mkdir -p "$XDG_CONFIG_HOME"
pulseaudio --start --exit-idle-time=-1
pactl load-module module-null-sink sink_name=meters rate=48000 channels=2
pactl set-default-sink meters
python3 - <<'PY'
import math, struct, wave
with wave.open("native/tones.wav","wb") as f:
    f.setparams((2,2,48000,0,"NONE",""))
    block = bytearray()
    for i in range(48000):
        t = i/48000
        def channel(freq):
            return int(6500*(math.sin(2*math.pi*freq*t)+.6*math.sin(2*math.pi*110*t))*(1+.5*math.cos(8*math.pi*t)))
        block.extend(struct.pack("<hh",channel(440),channel(880)))
    f.writeframes(block*25)
PY
export GDK_BACKEND=x11
compact-spectrum &
pid=$!
trap 'kill "$pid" 2>/dev/null || true; pulseaudio -k || true' EXIT
win=$(xdotool search --sync --onlyvisible --pid "$pid" --name 'Compact Spectrum' | head -1)
xdotool windowfocus "$win"
sleep 1
capture() { import -window "$win" "native/shots/$1.png"; }
capture quiet
paplay native/tones.wav &
sleep 1
pactl list short source-outputs
for key in 1 2 3 4 6 7; do
    xdotool key "$key"
    sleep .45
    capture "$key"
done
xdotool key 1
sleep .4
xdotool key space
sleep .2
capture frozen
sleep .3
capture still
xdotool key space
xdotool key Tab
sleep .3
import -window root native/shots/menu.png
xdotool key Escape
sleep .2
xdotool key 4
sleep .2
xdotool key q
wait "$pid"
grep -q 'view=3' "$XDG_CONFIG_HOME/compact-spectrum/settings.ini"
python3 - <<'PY'
from PIL import Image, ImageChops
def read(name):
    return Image.open("native/shots/"+str(name)+".png").convert("RGB")
quiet=read("quiet")
for view in [1,2,3,4,6,7]:
    shot=read(view)
    w,h=shot.size
    lit=sum(max(p)-min(p)>35 for p in shot.crop((0,0,w-40,h)).getdata())
    print(view,lit)
    assert lit>100, (view,lit)
assert ImageChops.difference(read("still"),read("frozen")).getbbox() is None
assert ImageChops.difference(read(1),quiet).getbbox()
PY
