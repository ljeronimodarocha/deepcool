# DeepCool MYSTIQUE 360 CLI

Linux command-line tool for controlling DeepCool MYSTIQUE 360 AIO cooler LCD display.

![License](https://img.shields.io/badge/license-MIT-blue.svg)

## Features

- Display real-time CPU/GPU temperature, usage, and RAM on the LCD screen
- Headless operation for servers (no GUI required)
- Automatic device initialization after cold boot
- Multiple display modes: CPU focus, GPU focus, GPU temperature
- Upload custom images and animated GIFs to the device LCD screen
- Systemd service support for auto-start

## Supported Devices

- DeepCool MYSTIQUE 360 (VID: 0x3633, PID: 0x0009)

## Requirements

- Linux (tested on Ubuntu 24.04)
- Qt 6 Core
- libusb-1.0
- libudev

## Installation

### Dependencies

Ubuntu/Debian:
```bash
sudo apt install build-essential cmake qt6-base-dev libusb-1.0-0-dev libudev-dev
```

Arch Linux:
```bash
sudo pacman -S base-devel cmake qt6-base libusb
```

Fedora:
```bash
sudo dnf install gcc-c++ cmake qt6-qtbase-devel libusb1-devel systemd-devel
```

### Build

```bash
cmake -B build -S .
cmake --build build
```

### Install (Optional)

```bash
sudo cmake --install build
```

## Usage

### GUI

The GUI (`deepcool-gui`) provides the same controls interactively: connect/refresh, display modes, rotation, and image/GIF upload/removal.

```bash
sudo ./build/bin/deepcool-gui
```

### Display Monitoring (default)
```bash
sudo ./build/bin/deepcool-cli --mode cpu --interval 1000
```

### Upload an Image
```bash
# Upload an image to slot 0 (max 2 MiB, supports BMP/JPG/PNG)
sudo ./build/bin/deepcool-cli -I /path/to/image.jpg --slot 0

# Upload to a specific slot (0-8)
sudo ./build/bin/deepcool-cli --upload-image /home/user/photo.png -s 2
```

### Upload a GIF
```bash
# Upload a GIF to slot 1 (max 2 MiB per frame)
sudo ./build/bin/deepcool-cli -G /path/to/animation.gif --slot 1

# Short form
sudo ./build/bin/deepcool-cli --upload-gif /home/user/anim.gif -s 1
```

### Image Management Commands

```bash
# Upload an image to slot 0 (max 2 MiB, supports BMP/JPG/PNG)
sudo deepcool-cli -I /path/to/image.jpg --slot 0

# Upload a GIF to slot 1 (max 2 MiB per frame)
sudo deepcool-cli -G /path/to/anim.gif -s 1

# Rotation (applied locally before encoding, and via the 0x02 packet)
sudo deepcool-cli -I /path/to/image.jpg --rotate 90

# Remove an image from slot 0
sudo deepcool-cli -R -s 0
```

### Options

| Option | Description |
|--------|-------------|
| `-l, --list` | List available devices and exit |
| `-d, --device <path>` | Device path or index (default: 0) |
| `-i, --interval <ms>` | Update interval in milliseconds (default: 1000) |
| `-m, --mode <mode>` | Display mode: cpu, gpu, gpu_focus, image |
| `-f, --fahrenheit` | Use Fahrenheit instead of Celsius |
| `-I, --upload-image <path>` | Upload an image file to the device |
| `-G, --upload-gif <path>` | Upload a GIF file to the device |
| `-s, --slot <slot>` | Image slot number (0-8, default: 0) |
| `-R, --remove-image` | Remove an uploaded image from slot |
| `-r, --rotate <degrees>` | Screen rotation: 0, 90, 180, 270 |
| `-V, --verbose` | Enable verbose output |
| `-D, --daemon` | Run as daemon (fork to background) |
| `-h, --help` | Show help message |

## Running Without sudo

Install udev rules:
```bash
sudo cp 99-deepcool.rules /etc/udev/rules.d/
sudo udevadm control --reload-rules
sudo udevadm trigger
sudo usermod -aG plugdev $USER
# Log out and back in
```

## Systemd Service

```bash
sudo cp deepcool-cli.service /etc/systemd/system/
sudo systemctl daemon-reload
sudo systemctl enable --now deepcool-cli
```

## Protocol

See [PROTOCOL.md](PROTOCOL.md) for USB protocol documentation.

## Credits

Inspired by [Qt-deepcool-digital](https://gitlab.com/public_projects5782906/Qt-deepcool-digital) by public_projects5782906.

## License

MIT License - see [LICENSE](LICENSE) for details.
