#ifndef DEEPCOOLDEVICE_H
#define DEEPCOOLDEVICE_H

#include <QString>
#include <QByteArray>
#include <QImage>
#include <libusb-1.0/libusb.h>
#include <linux/hidraw.h>
#include <sys/ioctl.h>
#include "device.h"

enum DisplayMode {
    MODE_CPU_INFO = 0,      // CPU temp main, CPU GHz bottom
    MODE_GPU_INFO = 1,      // CPU temp main, GPU temp bottom
    MODE_SYSTEM_OVERVIEW = 2,
    MODE_CUSTOM = 3,
    MODE_GPU_FOCUS = 4      // GPU temp main (with LED), CPU temp bottom
};
enum ScreenRotation {
    ROTATION_0   = 0,   // 0° (no rotation)
    ROTATION_90  = 1,   // 90° clockwise
    ROTATION_180 = 2,   // 180°
    ROTATION_270 = 3    // 270° clockwise
};
enum ImageMode {
    IMAGE_MODE_MACHINE_INFO = 0xFF,
    IMAGE_MODE_IMAGE = 0x00
};


struct SystemData {
    float cpuTemp;
    float cpuUsage;
    float gpuTemp;
    float gpuUsage;
    float ramUsage;
    bool useFahrenheit;
};

class DeepCoolDevice : public Device
{
public:
    DeepCoolDevice();
    ~DeepCoolDevice() override;

    // Implement Device interface
    bool open(const DeviceInfo &deviceInfo) override;
    void close() override;
    bool isOpen() const override {
        return (deviceType == DEVICE_TYPE_HID && fd >= 0) ||
               (deviceType == DEVICE_TYPE_USB_VENDOR && deviceHandle != nullptr);
    }

    bool sendData(const QByteArray &data) override;
    QByteArray receiveData(int length) override;
    QString getDeviceName() const override { return deviceName; }
    QString getDeviceInfo() const override;

    // High-level DeepCool-specific commands
    bool initMachineInfoMode();  // Try to switch device to Machine Info mode
    bool initImageMode();  // Try to switch device to Image/GIF mode
    bool setDisplayMode(DisplayMode mode);
    bool updateDisplay(const SystemData &data);
    bool setRotation(ScreenRotation rotation);

    // Image/GIF upload commands
    bool uploadImage(const QString &imagePath, int slot = 0);  // Upload an image file
    bool uploadGif(const QString &gifPath, int slot = 0);  // Upload an animated GIF
    bool removeImage(int slot = 0);  // Remove uploaded image from slot
    bool uploadImageData(const QByteArray &imageData, int slot = 0);  // Upload raw image bytes
    bool displayImage(int slot, bool gif=false);  // Display image from slot on screen

    // Device verification
    bool verifyDevice();

private:
    DeviceType deviceType;

    // For USB vendor-specific devices
    libusb_context *usbContext;
    libusb_device_handle *deviceHandle;
    int interfaceNumber;
    int endpointOut;
    int endpointIn;

    // For HID devices
    int fd;  // File descriptor for HID device

    // Common
    QString devicePath;
    QString deviceName;
    DisplayMode currentMode;
    ScreenRotation currentRotation;

    // Protocol helpers
    QByteArray buildPacket(quint8 command, const QByteArray &payload);
    QByteArray encodeImageToJpeg(const QImage &img) const;  // rotate + fit 480x640 + baseline JPEG

    // Command bytes (reverse-engineered from USB capture)
    static const quint8 CMD_UPDATE_DISPLAY = 0x01;  // Send display data
    static const quint8 CMD_CONFIG = 0x02;           // Configuration (rotation, etc.)
    static const quint8 CMD_STATUS_REQUEST = 0x10;   // Status/handshake request

    // Real MYSTIQUE wire commands (deephack, reverse-engineered from the official app)
    static const quint8 CMD_MODE = 0x03;              // Display mode (1 dashboard, 2 images, 3 recorder)
    static const quint8 CMD_SHOW_SLOT = 0x08;         // Show stored slot (type 0=jpg, 1=gif)
    static const quint8 CMD_DELETE_SLOT = 0x09;       // Delete stored slot (type 0=jpg, 1=gif)
    static const quint8 CMD_START_DOWNLOAD = 0x0F;    // Begin an image upload
    static const quint8 CMD_ROTATE_QUERY = 0x10;      // Rotation/info query

    static const int PACKET_SIZE = 48;  // MYSTIQUE command frames are 48 bytes
    static const int IMAGE_MAX_SLOTS = 9;  // 9 stills + 9 animations, addressed by 32-char file id
    static const int IMAGE_MAX_SIZE = 2 * 1024 * 1024;  // 2 MiB max per image (upload heap)
    static const int JPEG_WIDTH = 480;                  // LCD is portrait, 480x640
    static const int JPEG_HEIGHT = 640;
};

#endif // DEEPCOOLDEVICE_H
