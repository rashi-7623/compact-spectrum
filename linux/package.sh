#!/bin/sh
set -eu
cd "$(dirname "$0")/.."
version=0.1.1
arch=$(dpkg --print-architecture)
prefix=compact-spectrum-$version-alpha-linux-$arch
root=$(mktemp -d)
trap 'rm -rf "$root"' EXIT
mkdir -p native/dist
install -Dm755 native/compact-spectrum "$root/usr/bin/compact-spectrum"
install -Dm644 LICENSE "$root/usr/share/doc/compact-spectrum/copyright"
install -Dm644 linux/README.txt "$root/usr/share/doc/compact-spectrum/README"
install -Dm644 linux/compact-spectrum.desktop "$root/usr/share/applications/compact-spectrum.desktop"
install -Dm644 linux/compact-spectrum.png "$root/usr/share/pixmaps/compact-spectrum.png"
mkdir "$root/DEBIAN"
cat > "$root/DEBIAN/control" <<EOF
Package: compact-spectrum
Version: $version~alpha
Architecture: $arch
Section: sound
Priority: optional
Maintainer: rashi-7623 <375553334+rashi-7623@users.noreply.github.com>
Depends: libc6 (>= 2.35), libgtk-3-0, libpulse0, libpulse-mainloop-glib0, librsvg2-common
Homepage: https://github.com/rashi-7623/compact-spectrum
Description: Desktop audio visualizer (early alpha)
 Displays the monitor stream of the default PulseAudio or PipeWire
 output in a GTK window.
EOF
chmod 755 "$root"
dpkg-deb --root-owner-group -Zxz --build "$root" "native/dist/$prefix.deb"
mkdir "$root/Compact-Spectrum"
cp native/compact-spectrum LICENSE linux/README.txt "$root/Compact-Spectrum/"
tar -C "$root" -czf "native/dist/$prefix.tar.gz" Compact-Spectrum
