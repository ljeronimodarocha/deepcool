# AGENTS.md — deepcool (DeepCool MYSTIQUE 360)

C++17 Qt6 CLI/GUI for controlling a DeepCool MYSTIQUE AIO cooler LCD (Linux, vendor-specific USB). No tests, no lint config, no CI.

## Build & run

```bash
sudo apt install build-essential cmake qt6-base-dev libusb-1.0-0-dev libudev-dev  # deps
cmake -B build -S . && cmake --build build                                          # configure + build
sudo ./build/bin/deepcool-cli --list                                                # list devices
sudo ./build/bin/deepcool-cli --mode cpu --interval 1000 -V                         # run
```

Binaries land in `build/bin/` (`deepcool-cli`, `deepcool-gui`). GUI needs Qt6 Widgets; CLI links Core+Gui.
- The GUI (`deepcool-gui`) runs the same application logic: connect/refresh/modes, image/GIF upload, rotation and removal — use it for interactive use instead of the CLI when a live desktop session is available.
- Clean rebuild: `rm -rf build && cmake -B build -S . && cmake --build build`
- The `build/` dir is a tracked build artifact (kept locally); do not `rm -rf build` without permission. `compile_commands.json` is generated.
- `.deb` packaging: `./build_deb.sh --rebuild` (produces `deepcool_1.0.0_amd64.deb`; no root needed for build).

## Device access

Requires root (`sudo`) or udev rules in `/etc/udev/rules.d/` (`99-deepcool.rules`) + `plugdev` group membership. `deepcool-cli` also needs udev device detection.

## Architecture

- `device.h/cpp` — `Device` abstract base: detection, open/close, send/receive (HID + USB vendor-specific).
- `deepcooldevice.h/cpp` — `DeepCoolDevice` protocol implementation (48-byte packets: header `0xAA 0x2E` + command + 39-byte payload + footer `HIDC` + LE checksum).
- `main_cli.cpp` — CLI entry; `main_gui.cpp`/`mainwindow.cpp` — GUI entry.
- `systeminfo.h/cpp` — CPU/GPU/RAM telemetry.
- VID `0x3633`, PID `0x0009` (MYSTIQUE 360). Protocol details: `PROTOCOL.md`. Stale/inaccurate claims in `.kiro/steering/*` may exist — verify against `deepcooldevice.cpp`.

## Gotchas

- Qt6 (not Qt5); `CMAKE_AUTOMOC` enabled. Install rules put udev rules in `etc/udev/rules.d` and the service in `lib/systemd/system`.
- `deepcool-cli.service` (systemd) auto-starts the CLI; check it when changing CLI behavior.
- Packets must stay 48 bytes; checksum is LE sum of bytes 0–45.

## Files not to trust blindly

`.kiro/steering/*` and `build_instructions.md` are informal; config/code are the source of truth.
