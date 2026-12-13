#!/bin/sh
# Make a Debian/Ubuntu package of the built imterm (run ./build/m first):   packaging/make_deb.sh <version>   e.g. 0.2.0-alpha
# Result: build/imterm_<version>_<arch>.deb.   Install it with:   sudo apt install ./imterm_*.deb   (that brings the libraries it needs)
set -e
HERE=$(cd "$(dirname "$0")" && pwd)
ROOT=$HERE/..
VERSION=${1:?usage: make_deb.sh <version>}
BIN=$ROOT/build/imterm
[ -x "$BIN" ] || { echo "make_deb: $BIN is not built (run ./build/m first)" >&2; exit 1; }
command -v dpkg-deb >/dev/null 2>&1 || { echo "make_deb: dpkg-deb is needed" >&2; exit 1; }

ARCH=$(dpkg --print-architecture)
DEBVERSION=$(printf '%s' "$VERSION" | sed 's/^v//; s/-/~/')      # 0.2.0-alpha is before 0.2.0: ~ sorts it so
WORK=$(mktemp -d)
trap 'rm -rf "$WORK"' EXIT
PKG=$WORK/imterm_${DEBVERSION}_$ARCH

install -Dm755 "$BIN" "$PKG/usr/bin/imterm"
strip --strip-unneeded "$PKG/usr/bin/imterm" 2>/dev/null || true
install -Dm644 "$HERE/imterm.desktop" "$PKG/usr/share/applications/imterm.desktop"
install -Dm644 "$HERE/imterm-256.png" "$PKG/usr/share/icons/hicolor/256x256/apps/imterm.png"
install -Dm644 "$HERE/imterm-48.png" "$PKG/usr/share/icons/hicolor/48x48/apps/imterm.png"
install -Dm644 "$ROOT/README.md" "$PKG/usr/share/doc/imterm/README.md"

# the copyright file: imterm's own licence, and Dear ImGui's, which is compiled in
{
  echo "Format: https://www.debian.org/doc/packaging-manuals/copyright-format/1.0/"
  echo "Upstream-Name: imterm"
  echo "Source: https://github.com/briefnotion/imterm"
  echo
  echo "Files: *"
  echo "Copyright: the imterm authors"
  echo "License: GPL-3"
  echo " On Debian systems the full text is in /usr/share/common-licenses/GPL-3."
  echo
  echo "Files: third_party/imgui/*"
  echo "Copyright: 2014-2026 Omar Cornut"
  echo "License: MIT"
  sed 's/^$/./; s/^/ /' "$ROOT/third_party/imgui/LICENSE.txt"
} > "$WORK/copyright"
install -Dm644 "$WORK/copyright" "$PKG/usr/share/doc/imterm/copyright"

# what the program needs of the system: the libraries it was linked to (dpkg-shlibdeps), else the usual names
DEPENDS=
if command -v dpkg-shlibdeps >/dev/null 2>&1; then
  mkdir -p "$WORK/debian"
  printf 'Source: imterm\n\nPackage: imterm\nArchitecture: any\n' > "$WORK/debian/control"
  DEPENDS=$(cd "$WORK" && dpkg-shlibdeps -O -e"$PKG/usr/bin/imterm" 2>/dev/null | sed -n 's/^shlibs:Depends=//p') || DEPENDS=
fi
[ -n "$DEPENDS" ] || DEPENDS="libc6, libstdc++6, libglfw3, libgl1"
DEPENDS="$DEPENDS, fonts-dejavu-mono | fonts-dejavu-core"

SIZE=$(du -sk "$PKG" | cut -f1)
mkdir -p "$PKG/DEBIAN"
cat > "$PKG/DEBIAN/control" <<CONTROL
Package: imterm
Version: $DEBVERSION
Section: x11
Priority: optional
Architecture: $ARCH
Installed-Size: $SIZE
Depends: $DEPENDS
Recommends: fonts-noto-core, fonts-noto-cjk
Maintainer: imterm <noreply@github.com>
Homepage: https://github.com/briefnotion/imterm
Description: Dear ImGui terminal that can draw ImGui apps from other machines
 A terminal emulator built with Dear ImGui: several consoles, Sixel and ReGIS
 pictures, a radial menu, and a layer that draws ImGui programs run in it,
 also over ssh from another machine.  Alpha software.
CONTROL

chmod -R go-w "$PKG"
OUT=$ROOT/build/imterm_${DEBVERSION}_$ARCH.deb
dpkg-deb --root-owner-group --build "$PKG" "$OUT" >/dev/null
echo "made: $OUT"
