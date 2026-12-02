#!/usr/bin/env bash
#
# Build a Debian (.deb) package for the DeepCool MYSTIQUE Linux app.
#
# Produces a non-root-installable .deb that places:
#   /usr/bin/deepcool-cli
#   /usr/bin/deepcool-gui
#   /usr/share/applications/deepcool-gui.desktop
#   /etc/udev/rules.d/99-deepcool.rules
#   /lib/systemd/system/deepcool-cli.service
#
# Usage:
#   ./build_deb.sh            # build from a pre-existing build/ dir
#   ./build_deb.sh --rebuild  # configure + build + package
#
# The .deb itself is built WITHOUT root (dpkg-deb only needs the local user).
# Installing it (sudo apt install ./deepcool_*.deb) and the udev reload
# require root, which the user runs by hand.

set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
cd "$ROOT"

BUILD_TYPE="${BUILD_TYPE:-Release}"
export BUILD_TYPE

# ---------------------------------------------------------------------------
# 1. Configure + build (needs a compiler toolchain; user installs via apt)
# ---------------------------------------------------------------------------
if [[ "${1:-}" == "--rebuild" ]]; then
    echo "==> Configuring CMake..."
    rm -rf build
    cmake -B build -S . -DCMAKE_BUILD_TYPE="$BUILD_TYPE"
fi

echo "==> Building..."
cmake --build build -j"$(nproc)"

CLI_BIN="$ROOT/build/bin/deepcool-cli"
GUI_BIN="$ROOT/build/bin/deepcool-gui"
[[ -x "$CLI_BIN" ]] || { echo "ERROR: deepcool-cli not built"; exit 1; }
[[ -x "$GUI_BIN" ]] || { echo "ERROR: deepcool-gui not built"; exit 1; }

# ---------------------------------------------------------------------------
# 2. Stage the package tree
# ---------------------------------------------------------------------------
STAGE="$ROOT/build/pkg"
rm -rf "$STAGE"
mkdir -p \
    "$STAGE/DEBIAN" \
    "$STAGE/usr/bin" \
    "$STAGE/usr/share/applications" \
    "$STAGE/etc/udev/rules.d" \
    "$STAGE/lib/systemd/system"

install -m 0755 "$CLI_BIN" "$STAGE/usr/bin/deepcool-cli"
install -m 0755 "$GUI_BIN"  "$STAGE/usr/bin/deepcool-gui"
install -m 0644 "$ROOT/deepcool-gui.desktop" "$STAGE/usr/share/applications/deepcool-gui.desktop"
install -m 0644 "$ROOT/99-deepcool.rules"   "$STAGE/etc/udev/rules.d/99-deepcool.rules"
install -m 0644 "$ROOT/deepcool-cli.service" "$STAGE/lib/systemd/system/deepcool-cli.service"

# ---------------------------------------------------------------------------
# 3. control metadata
# ---------------------------------------------------------------------------
ARCH="$(dpkg --print-architecture)"

# Resolve each required shared library to the package that provides it on this
# system (Ubuntu 26.04 renames some Qt6 runtime libs, e.g. libqt6core6 ->
# libqt6core6t64 and libqt6db6 -> libqt6dbus6). This keeps Depends accurate.
resolve_dep() {
    local soname="$1"
    local pkg
    pkg="$(dpkg -S "/usr/lib/x86_64-linux-gnu/${soname}" 2>/dev/null \
        | cut -d: -f1 | head -1)"
    if [[ -z "$pkg" ]]; then
        pkg="$(dpkg -S "${soname}" 2>/dev/null | cut -d: -f1 | head -1)"
    fi
    echo "${pkg:-${soname}}"
}

DEPS="libc6"
for soname in libusb-1.0.so.0 libudev.so.1 \
              libQt6Core.so.6 libQt6Gui.so.6 libQt6Widgets.so.6 libQt6DBus.so.6; do
    dep="$(resolve_dep "$soname")"
    DEPS="${DEPS}, ${dep}"
done

cat > "$STAGE/DEBIAN/control" <<EOF
Package: deepcool
Version: 1.0.0
Section: utility
Priority: optional
Architecture: $ARCH
Maintainer: DeepCool Linux Maintainer <maint@deepcool.local>
Installed-Size: $(du -s "$STAGE" | cut -f1)
Depends: ${DEPS}
Description: Native Linux controller for DeepCool MYSTIQUE AIO LCD
 DeepCool Digital controller for the DeepCool MYSTIQUE 240/360 AIO
 coolers with an on-cooler LCD display.
 .
 Provides:
  * deepcool-gui  - a native Qt GUI to view live telemetry and control
                    the cooler's display (modes, rotation, image/GIF).
  * deepcool-cli  - a headless controller for servers/daemon use, with a
                    matching systemd service.
 .
 After installing, grant USB access by reloading udev rules:
   sudo udevadm control --reload-rules && sudo udevadm trigger
EOF

# ---------------------------------------------------------------------------
# 4. Build the .deb (no root needed)
# ---------------------------------------------------------------------------
OUT="$ROOT/deepcool_1.0.0_${ARCH}.deb"
echo "==> Building $OUT"
dpkg-deb --root-owner-group --build "$STAGE" "$OUT"

echo
echo "==> Done. Package: $OUT"
echo
echo "Install (requires root, run by hand):"
echo "   sudo apt install '$OUT'"
echo
echo "Then reload udev for non-root device access:"
echo "   sudo udevadm control --reload-rules && sudo udevadm trigger"
