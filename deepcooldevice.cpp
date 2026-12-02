#include "deepcooldevice.h"
#include <QDir>
#include <QFile>
#include <QTextStream>
#include <QFileInfo>
#include <QImage>
#include <QTransform>
#include <QPainter>
#include <QBuffer>
#include <QImageReader>
#include <fcntl.h>
#include <unistd.h>
#include <errno.h>
#include <string.h>
#include <linux/hidraw.h>
#include <sys/ioctl.h>

DeepCoolDevice::DeepCoolDevice()
    : deviceType(DEVICE_TYPE_UNKNOWN)
    , usbContext(nullptr)
    , deviceHandle(nullptr)
    , interfaceNumber(0)
    , endpointOut(0x02)
    , endpointIn(0x82)
    , fd(-1)
    , currentMode(MODE_CPU_INFO)
    , currentRotation(ROTATION_0)
{
    libusb_init(&usbContext);
}

DeepCoolDevice::~DeepCoolDevice()
{
    close();
    if (usbContext) {
        libusb_exit(usbContext);
        usbContext = nullptr;
    }
}

bool DeepCoolDevice::open(const DeviceInfo &devInfo)
{
    if (isOpen()) {
        close();
    }

    deviceInfo = devInfo;
    deviceType = devInfo.type;
    deviceName = devInfo.displayName;

    if (devInfo.type == DEVICE_TYPE_HID) {
        fd = ::open(devInfo.devicePath.toUtf8().constData(), O_RDWR | O_NONBLOCK);
        if (fd < 0) {
            return false;
        }
    }
    else if (devInfo.type == DEVICE_TYPE_USB_VENDOR) {
        if (!usbContext) {
            return false;
        }

        libusb_device **devList;
        ssize_t cnt = libusb_get_device_list(usbContext, &devList);
        if (cnt < 0) {
            return false;
        }

        libusb_device *targetDevice = nullptr;
        for (ssize_t i = 0; i < cnt; i++) {
            struct libusb_device_descriptor desc;
            if (libusb_get_device_descriptor(devList[i], &desc) == 0) {
                if (desc.idVendor == devInfo.vendorId && desc.idProduct == devInfo.productId) {
                    targetDevice = devList[i];
                    break;
                }
            }
        }

        if (!targetDevice) {
            libusb_free_device_list(devList, 1);
            return false;
        }

        int ret = libusb_open(targetDevice, &deviceHandle);
        libusb_free_device_list(devList, 1);

        if (ret < 0) {
            return false;
        }

        if (libusb_kernel_driver_active(deviceHandle, interfaceNumber) == 1) {
            libusb_detach_kernel_driver(deviceHandle, interfaceNumber);
        }

        ret = libusb_claim_interface(deviceHandle, interfaceNumber);
        if (ret < 0) {
            close();
            return false;
        }
    }
    else {
        return false;
    }

    if (!verifyDevice()) {
        close();
        return false;
    }

    return true;
}

void DeepCoolDevice::close()
{
    if (deviceType == DEVICE_TYPE_HID && fd >= 0) {
        ::close(fd);
        fd = -1;
    }
    else if (deviceType == DEVICE_TYPE_USB_VENDOR && deviceHandle) {
        libusb_release_interface(deviceHandle, interfaceNumber);
        libusb_close(deviceHandle);
        deviceHandle = nullptr;
    }

    deviceType = DEVICE_TYPE_UNKNOWN;
}

bool DeepCoolDevice::verifyDevice()
{
    if (!isOpen()) {
        return false;
    }

    uint16_t vendor = 0;
    uint16_t product = 0;

    if (deviceInfo.type == DEVICE_TYPE_HID) {
        struct hidraw_devinfo info;
        if (ioctl(fd, HIDIOCGRAWINFO, &info) < 0) {
            return false;
        }
        vendor = info.vendor;
        product = info.product;
    } else if (deviceInfo.type == DEVICE_TYPE_USB_VENDOR) {
        vendor = deviceInfo.vendorId;
        product = deviceInfo.productId;
    } else {
        return false;
    }

    if (vendor == DEEPCOOL_VENDOR_ID) {
        switch (product) {
            case 0x0001: deviceName = "DeepCool AK400 DIGITAL"; break;
            case 0x0002: deviceName = "DeepCool AK620 DIGITAL"; break;
            case 0x0003: deviceName = "DeepCool AK500 DIGITAL"; break;
            case 0x0004: deviceName = "DeepCool AK500S DIGITAL"; break;
            case 0x0005: deviceName = "DeepCool CH560 DIGITAL"; break;
            case 0x0006: deviceName = "DeepCool LS520/LS720 SE DIGITAL"; break;
            case 0x0007: deviceName = "DeepCool MORPHEUS"; break;
            case 0x0008: deviceName = "DeepCool AG400/AG620 DIGITAL"; break;
            case 0x0009: deviceName = "DeepCool MYSTIQUE 240/360"; break;
            case 0x000A: deviceName = "DeepCool LD240/LD360"; break;
            case 0x000C: deviceName = "DeepCool LP240/LP360"; break;
            case 0x000D: deviceName = "DeepCool LQ240/LQ360"; break;
            case 0x000F: deviceName = "DeepCool ASSASSIN IV VC VISION"; break;
            case 0x0010: deviceName = "DeepCool AK400 DIGITAL PRO"; break;
            case 0x0011: deviceName = "DeepCool AK500 DIGITAL PRO"; break;
            case 0x0012: deviceName = "DeepCool AK620 DIGITAL PRO"; break;
            case 0x0013: deviceName = "DeepCool CH170 DIGITAL"; break;
            case 0x0015: deviceName = "DeepCool CH360 DIGITAL"; break;
            case 0x0016: deviceName = "DeepCool CH270 DIGITAL"; break;
            case 0x001B: deviceName = "DeepCool CH690 DIGITAL"; break;
            default:
                deviceName = QString("DeepCool Device (PID: 0x%1)").arg(product, 4, 16, QChar('0'));
                break;
        }
        return true;
    }

    if (vendor == 0x34D3 && product == 0x1100) {
        deviceName = "DeepCool CH510 MESH DIGITAL";
        return true;
    }

    return false;
}

QString DeepCoolDevice::getDeviceInfo() const
{
    if (!isOpen()) {
        return "Device not open";
    }

    return QString("Name: %1\nVendor ID: 0x%2\nProduct ID: 0x%3\nPath: %4")
        .arg(deviceName)
        .arg(deviceInfo.vendorId, 4, 16, QChar('0'))
        .arg(deviceInfo.productId, 4, 16, QChar('0'))
        .arg(deviceInfo.devicePath);
}

bool DeepCoolDevice::sendData(const QByteArray &data)
{
    if (!isOpen()) {
        return false;
    }

    if (deviceInfo.type == DEVICE_TYPE_HID) {
        int bytesWritten = ::write(fd, data.constData(), data.size());
        return (bytesWritten == data.size());
    } else if (deviceInfo.type == DEVICE_TYPE_USB_VENDOR) {
        int bytesWritten = 0;
        int ret = libusb_bulk_transfer(
            deviceHandle, endpointOut,
            (unsigned char*)data.constData(), data.size(),
            &bytesWritten, 1000
        );
        return (ret >= 0);
    }

    return false;
}

QByteArray DeepCoolDevice::receiveData(int length)
{
    if (!isOpen()) {
        return QByteArray();
    }

    QByteArray buffer(length, 0);

    if (deviceInfo.type == DEVICE_TYPE_HID) {
        int bytesRead = ::read(fd, buffer.data(), length);
        if (bytesRead < 0) {
            return QByteArray();
        }
        buffer.resize(bytesRead);
        return buffer;
    } else if (deviceInfo.type == DEVICE_TYPE_USB_VENDOR) {
        int bytesRead = 0;
        int ret = libusb_bulk_transfer(
            deviceHandle, endpointIn,
            (unsigned char*)buffer.data(), length,
            &bytesRead, 1000
        );
        if (ret < 0) {
            return QByteArray();
        }
        buffer.resize(bytesRead);
        return buffer;
    }

    return QByteArray();
}

QByteArray DeepCoolDevice::buildPacket(quint8 command, const QByteArray &payload)
{
    QByteArray packet(PACKET_SIZE, 0);

    packet[0] = 0xAA;
    packet[1] = 0x2E;
    packet[2] = command;

    if (!payload.isEmpty() && payload.size() <= 39) {
        for (int i = 0; i < payload.size(); ++i) {
            packet[3 + i] = payload[i];
        }
    }

    packet[42] = 0x48;  // 'H'
    packet[43] = 0x49;  // 'I'
    packet[44] = 0x44;  // 'D'
    packet[45] = 0x43;  // 'C'

    quint16 checksum = 0;
    for (int i = 0; i < 46; ++i) {
        checksum += static_cast<quint8>(packet[i]);
    }
    packet[46] = static_cast<quint8>(checksum & 0xFF);
    packet[47] = static_cast<quint8>((checksum >> 8) & 0xFF);

    return packet;
}

bool DeepCoolDevice::initMachineInfoMode()
{
    if (!isOpen()) {
        return false;
    }

    qDebug() << "Sending initialization sequence (captured from Windows)...";

    // Init sequence uses endpoint 0x01, not 0x02!
    auto sendInitPacket = [this](quint8 cmd, const QByteArray& payload) -> QByteArray {
        QByteArray packet(48, 0);
        packet[0] = static_cast<char>(0xAA);
        packet[1] = 0x2E;
        packet[2] = cmd;

        for (int i = 0; i < payload.size() && i < 39; i++) {
            packet[3 + i] = payload[i];
        }

        packet[42] = 0x48;
        packet[43] = 0x49;
        packet[44] = 0x44;
        packet[45] = 0x43;

        quint16 checksum = 0;
        for (int j = 0; j < 46; ++j) {
            checksum += static_cast<quint8>(packet[j]);
        }
        packet[46] = static_cast<char>(checksum & 0xFF);
        packet[47] = static_cast<char>((checksum >> 8) & 0xFF);

        int transferred = 0;
        libusb_bulk_transfer(deviceHandle, 0x01, (unsigned char*)packet.data(), 48, &transferred, 1000);

        QByteArray response(64, 0);
        libusb_bulk_transfer(deviceHandle, 0x81, (unsigned char*)response.data(), 64, &transferred, 1000);

        return response;
    };

    // 1. Command 0x12 - Device info
    qDebug() << "  Cmd 0x12...";
    QByteArray resp = sendInitPacket(0x12, QByteArray());
    qDebug() << "    Resp:" << resp.left(20).toHex();
    usleep(10000);

    // 2. Command 0x02 - Config (includes rotation)
    qDebug() << "  Cmd 0x02...";
    {
        QByteArray configPayload;
        configPayload.append(static_cast<char>(0x01));
        configPayload.append(static_cast<char>(0x00));
        configPayload.append(static_cast<char>(currentRotation & 0x03));
        configPayload.append(static_cast<char>(0x01));
        configPayload.append(static_cast<char>(0x24));
        sendInitPacket(0x02, configPayload);
    }
    usleep(10000);

    // 3-9. Setup commands
    qDebug() << "  Cmd 0x03-0x06...";
    sendInitPacket(0x03, QByteArray::fromHex("01"));
    sendInitPacket(0x04, QByteArray::fromHex("05000001"));
    sendInitPacket(0x07, QByteArray::fromHex("0002"));
    sendInitPacket(0x08, QByteArray::fromHex("0004"));
    sendInitPacket(0x05, QByteArray::fromHex("0101"));
    sendInitPacket(0x0B, QByteArray());
    sendInitPacket(0x06, QByteArray::fromHex("01"));
    usleep(10000);

    // 10-12. Commands 0x15-0x17
    qDebug() << "  Cmd 0x15-0x17...";
    sendInitPacket(0x15, QByteArray::fromHex("2d2d"));
    sendInitPacket(0x16, QByteArray::fromHex("2d2d"));
    sendInitPacket(0x17, QByteArray::fromHex("2d2d"));
    usleep(10000);

    // 13. Command 0x0A - Mode switch!
    qDebug() << "  Cmd 0x0A (mode)...";
    resp = sendInitPacket(0x0A, QByteArray::fromHex("ea07020202272100"));
    qDebug() << "    Resp:" << resp.left(10).toHex();
    usleep(100000);

    // 14. Status check
    qDebug() << "  Cmd 0x10 (status)...";
    resp = sendInitPacket(0x10, QByteArray());
    qDebug() << "    Status:" << resp.left(10).toHex();

    if (resp.size() >= 6 && static_cast<quint8>(resp[5]) == 0xFF) {
        qDebug() << "  SUCCESS!";
        return true;
    }

    return false;
}

bool DeepCoolDevice::setDisplayMode(DisplayMode mode)
{
    currentMode = mode;
    return true;
}

bool DeepCoolDevice::setRotation(ScreenRotation rotation)
{
    if (!isOpen()) {
        return false;
    }

    // Rotation is sent via command 0x02 on endpoint 0x01
    // Payload: 01 00 <rotation> 01 24
    // rotation: 0x00=0°, 0x01=90°, 0x02=180°, 0x03=270°
    QByteArray payload;
    payload.append(static_cast<char>(0x01));
    payload.append(static_cast<char>(0x00));
    payload.append(static_cast<char>(rotation & 0x03));
    payload.append(static_cast<char>(0x01));
    payload.append(static_cast<char>(0x24));

    QByteArray packet = buildPacket(CMD_CONFIG, payload);

    if (deviceInfo.type == DEVICE_TYPE_USB_VENDOR && deviceHandle) {
        // Must be sent on endpoint 0x01 (init endpoint), not 0x02
        int transferred = 0;
        int ret = libusb_bulk_transfer(deviceHandle, 0x01,
            (unsigned char*)packet.data(), packet.size(),
            &transferred, 1000);

        if (ret < 0) {
            qDebug() << "setRotation: send failed:" << libusb_error_name(ret);
            return false;
        }

        // Read response from endpoint 0x81
        QByteArray response(64, 0);
        libusb_bulk_transfer(deviceHandle, 0x81,
            (unsigned char*)response.data(), 64,
            &transferred, 1000);
    } else if (deviceInfo.type == DEVICE_TYPE_HID) {
        if (!sendData(packet)) {
            return false;
        }
        receiveData(64);
    } else {
        return false;
    }

    currentRotation = rotation;
    qDebug() << "Screen rotation set to" << (rotation * 90) << "degrees";
    return true;
}

bool DeepCoolDevice::updateDisplay(const SystemData &data)
{
    if (!isOpen()) {
        return false;
    }

    // Send status request first
    QByteArray statusPacket(48, 0);
    statusPacket[0] = static_cast<char>(0xAA);
    statusPacket[1] = 0x2E;
    statusPacket[2] = 0x10;
    statusPacket[42] = 0x48;
    statusPacket[43] = 0x49;
    statusPacket[44] = 0x44;
    statusPacket[45] = 0x43;
    quint16 statusChecksum = 0;
    for (int i = 0; i < 46; ++i) {
        statusChecksum += static_cast<quint8>(statusPacket[i]);
    }
    statusPacket[46] = static_cast<char>(statusChecksum & 0xFF);
    statusPacket[47] = static_cast<char>((statusChecksum >> 8) & 0xFF);

    if (!sendData(statusPacket)) {
        return false;
    }
    receiveData(48);

    // Get CPU frequency (max across all cores)
    quint16 cpuMhz = 0;
    QDir cpuDir("/sys/devices/system/cpu");
    QStringList cpus = cpuDir.entryList(QDir::Dirs | QDir::NoDotAndDotDot);
    for (const QString& cpu : cpus) {
        if (!cpu.startsWith("cpu") || cpu.length() < 4 || !cpu[3].isDigit()) {
            continue;
        }
        QString freqPath = QString("/sys/devices/system/cpu/%1/cpufreq/scaling_cur_freq").arg(cpu);
        QFile cpuFreqFile(freqPath);
        if (cpuFreqFile.open(QIODevice::ReadOnly)) {
            QString freqStr = QTextStream(&cpuFreqFile).readAll().trimmed();
            quint32 freqKhz = freqStr.toUInt();
            quint16 freq = static_cast<quint16>(freqKhz / 1000);
            cpuFreqFile.close();
            if (freq > cpuMhz) {
                cpuMhz = freq;
            }
        }
    }
    if (cpuMhz == 0) {
        cpuMhz = 3500;
    }

    // Get sensor values
    quint8 cpuTemp = static_cast<quint8>(qBound(0.0f, data.cpuTemp, 127.0f));
    quint8 cpuUsage = static_cast<quint8>(qBound(0.0f, data.cpuUsage, 100.0f));
    quint8 gpuTemp = static_cast<quint8>(qBound(0.0f, data.gpuTemp, 127.0f));

    // In GPU_FOCUS mode, swap CPU and GPU temps
    quint8 mainTemp = cpuTemp;
    quint8 bottomTemp = gpuTemp;

    if (currentMode == MODE_GPU_FOCUS) {
        mainTemp = gpuTemp;
        bottomTemp = cpuTemp;
    }

    // RAM usage (rounded)
    float ramBounded = qBound(0.0f, data.ramUsage, 100.0f);
    quint8 memUsage = static_cast<quint8>(qRound(ramBounded));

    // Bottom display value
    quint8 displayInteger = 0;
    quint16 displayDecimal = 0;

    if (currentMode == MODE_GPU_INFO) {
        displayInteger = gpuTemp;
        displayDecimal = 0;
    } else if (currentMode == MODE_GPU_FOCUS) {
        displayInteger = bottomTemp;
        displayDecimal = 0;
    } else {
        float ghz = cpuMhz / 1000.0f;
        displayInteger = static_cast<quint8>(ghz);
        displayDecimal = static_cast<quint16>((ghz - displayInteger) * 100);
    }

    // Calculate helper bytes
    quint8 byte9 = memUsage;
    quint8 byte11 = (gpuTemp < 35) ? 0x05 : ((gpuTemp < 38) ? 0x06 : 0x09);
    quint8 byte17 = 0x06;
    quint8 byte23 = 0;
    if (currentMode != MODE_GPU_INFO && currentMode != MODE_GPU_FOCUS) {
        byte23 = static_cast<quint8>((cpuMhz % 1000) / 10);
        if (byte23 < 10) byte23 = 0x0a;
    }

    // Build display packet
    QByteArray displayPacket(48, 0);
    displayPacket[0] = static_cast<char>(0xAA);
    displayPacket[1] = 0x2E;
    displayPacket[2] = 0x01;
    displayPacket[3] = mainTemp;
    displayPacket[6] = cpuUsage;
    displayPacket[9] = byte9;
    displayPacket[11] = byte11;
    displayPacket[12] = 0x03;
    displayPacket[14] = gpuTemp;
    displayPacket[15] = 0x05;
    displayPacket[17] = byte17;
    displayPacket[18] = 0x0c;
    displayPacket[20] = 0x07;
    displayPacket[21] = displayInteger;
    displayPacket[23] = byte23;
    displayPacket[24] = static_cast<char>(displayDecimal & 0xFF);
    displayPacket[25] = static_cast<char>((displayDecimal >> 8) & 0xFF);
    displayPacket[27] = static_cast<char>(displayDecimal & 0xFF);
    displayPacket[28] = static_cast<char>((displayDecimal >> 8) & 0xFF);
    displayPacket[42] = 0x48;
    displayPacket[43] = 0x49;
    displayPacket[44] = 0x44;
    displayPacket[45] = 0x43;

    quint16 checksum = 0;
    for (int i = 0; i < 46; ++i) {
        checksum += static_cast<quint8>(displayPacket[i]);
    }
    displayPacket[46] = static_cast<char>(checksum & 0xFF);
    displayPacket[47] = static_cast<char>((checksum >> 8) & 0xFF);

    if (!sendData(displayPacket)) {
        return false;
    }
    receiveData(48);

    return true;
}

bool DeepCoolDevice::initImageMode()
{
    if (!isOpen()) {
        return false;
    }

    QByteArray packet = buildPacket(CMD_MODE, QByteArray(1, 2));

    if (deviceType == DEVICE_TYPE_USB_VENDOR && deviceHandle) {
        int transferred = 0;
        int ret = libusb_bulk_transfer(deviceHandle, 0x01,
            (unsigned char*)packet.data(), packet.size(),
            &transferred, 1000);
        if (ret < 0) {
            qDebug() << "initImageMode: send failed:" << libusb_error_name(ret);
            return false;
        }
        qDebug() << "initImageMode: packet sent," << transferred << "bytes transferred";
        usleep(100000);
        QByteArray response(64, 0);
        libusb_bulk_transfer(deviceHandle, 0x81,
            (unsigned char*)response.data(), 64,
            &transferred, 1000);
        qDebug() << "initImageMode: response:" << response.left(10).toHex();
    } else if (deviceType == DEVICE_TYPE_HID) {
        if (!sendData(packet)) {
            return false;
        }
        receiveData(64);
    } else {
        return false;
    }

    if (isOpen()) {
        qDebug() << "initImageMode: CMD_MODE(0x03) sent, payload=mode 2 (images)";
        return true;
    }
    return false;
}

bool DeepCoolDevice::removeImage(int slot)
{
    if (!isOpen()) return false;
    if (slot < 0 || slot >= IMAGE_MAX_SLOTS) return false;

    QByteArray payload;
    payload.append(static_cast<char>(0x00));  // type 0 = still
    payload.append(static_cast<char>(slot & 0xFF));
    QByteArray packet = buildPacket(CMD_DELETE_SLOT, payload);

    if (deviceType == DEVICE_TYPE_USB_VENDOR && deviceHandle) {
        int transferred = 0;
        int ret = libusb_bulk_transfer(deviceHandle, 0x01,
            (unsigned char*)packet.data(), packet.size(),
            &transferred, 1000);
        if (ret < 0 || transferred != packet.size()) {
            qDebug() << "removeImage: send failed:" << libusb_error_name(ret);
            return false;
        }
        usleep(50000);
        QByteArray response(64, 0);
        libusb_bulk_transfer(deviceHandle, 0x81,
            (unsigned char*)response.data(), 64,
            &transferred, 1000);
    } else if (deviceType == DEVICE_TYPE_HID) {
        if (!sendData(packet)) return false;
        receiveData(64);
    } else {
        return false;
    }

    qDebug() << "removeImage: slot" << slot << "removed";
    return true;
}

bool DeepCoolDevice::uploadImageData(const QByteArray &imageData, int slot)
{
    qDebug() << "uploadImageData: starting upload with" << imageData.size() << "bytes to slot" << slot;

    if (!isOpen()) {
        qDebug() << "uploadImageData: device not open";
        return false;
    }

    if (imageData.isEmpty()) {
        qDebug() << "uploadImageData: empty data";
        return false;
    }
    if (imageData.size() > IMAGE_MAX_SIZE) {
        qDebug() << "uploadImageData: image too large:" << imageData.size()
                 << "max:" << IMAGE_MAX_SIZE;
        return false;
    }
    if (slot < 0 || slot >= IMAGE_MAX_SLOTS) {
        qDebug() << "uploadImageData: invalid slot:" << slot;
        return false;
    }

    // Not a JPEG?
    if (imageData.size() < 2 || static_cast<quint8>(imageData[0]) != 0xFF || static_cast<quint8>(imageData[1]) != 0xD8) {
        qDebug() << "uploadImageData: data is not a JPEG (expected \xFF\xD8 start)";
        return false;
    }

    if (!initImageMode()) {
        qDebug() << "uploadImageData: FAILED to enter Image mode, aborting upload";
        return false;
    }

    // file_id: 32-char ASCII id derived from slot (re-using id overwrites in place)
    const char kIdPrefix[32] = "DeepCool-Image";
    QByteArray fileId;
    fileId.resize(32);
    QString idStr = QString::fromUtf8(kIdPrefix, 32);
    idStr = idStr.left(16) + QString::number(slot);  // e.g. "DeepCool-Image0"
    idStr = idStr.left(32);
    while (idStr.size() < 32) idStr += QChar(0x00);
    fileId = idStr.toUtf8();
    fileId.resize(32);

    // sum16 of the JPEG payload (matches deephack upload_header)
    quint32 sum16Data = 0;
    for (int i = 0; i < imageData.size(); ++i) sum16Data += static_cast<quint8>(imageData[i]);
    sum16Data &= 0xFFFF;

    // 64-byte DCLd header
    QByteArray header(64, 0);
    header[0] = 'D'; header[1] = 'C'; header[2] = 'L'; header[3] = 'd';
    header[4] = 1;  // file type: 1 = still
    header[5] = static_cast<char>(imageData.size() & 0xFF);
    header[6] = static_cast<char>((imageData.size() >> 8) & 0xFF);
    header[7] = static_cast<char>((imageData.size() >> 16) & 0xFF);
    header[8] = static_cast<char>((imageData.size() >> 24) & 0xFF);
    header[9] = static_cast<char>(sum16Data & 0xFF);
    header[10] = static_cast<char>((sum16Data >> 8) & 0xFF);
    // third u32 = 0 (frame fields are zero for stills)
    header[11] = 0; header[12] = 0;
    header[13] = 0; header[14] = 0; header[15] = 0; header[16] = 0;  // frame_count=0, duration=0, index=0
    // 32-char id at offset 20
    for (int i = 0; i < 32; ++i) header[20 + i] = fileId[i];
    // checksum of header[:62] at offset 62
    quint16 headerSum = 0;
    for (int i = 0; i < 62; ++i) headerSum += static_cast<quint8>(header[i]);
    headerSum &= 0xFFFF;
    header[62] = static_cast<char>(headerSum & 0xFF);
    header[63] = static_cast<char>((headerSum >> 8) & 0xFF);

    // 1. 0x0F start download
    QByteArray startPacket = buildPacket(CMD_START_DOWNLOAD, QByteArray());
    if (deviceType == DEVICE_TYPE_USB_VENDOR && deviceHandle) {
        int transferred = 0;
        int ret = libusb_bulk_transfer(deviceHandle, 0x01,
            (unsigned char*)startPacket.data(), startPacket.size(),
            &transferred, 1000);
        if (ret < 0 || transferred != startPacket.size()) {
            qDebug() << "uploadImageData: start send failed:" << libusb_error_name(ret);
            return false;
        }
        usleep(50000);
        QByteArray reply(64, 0);
        int replyBytes = 0;
        libusb_bulk_transfer(deviceHandle, 0x81,
            (unsigned char*)reply.data(), 64,
            &replyBytes, 1000);
        qDebug() << "uploadImageData: start reply:" << reply.left(10).toHex();
    } else if (deviceType == DEVICE_TYPE_HID) {
        if (!sendData(startPacket)) return false;
        receiveData(64);
    } else {
        return false;
    }

    // 2. send the 64-byte header
    if (deviceType == DEVICE_TYPE_USB_VENDOR && deviceHandle) {
        int transferred = 0;
        int ret = libusb_bulk_transfer(deviceHandle, 0x01,
            (unsigned char*)header.data(), header.size(),
            &transferred, 1000);
        if (ret < 0 || transferred != header.size()) {
            qDebug() << "uploadImageData: header send failed:" << libusb_error_name(ret);
            return false;
        }
        usleep(10000);
    } else if (deviceType == DEVICE_TYPE_HID) {
        if (!sendData(header)) return false;
    } else {
        return false;
    }

    // 3. send JPEG in 64-byte packets
    int sent = 0;
    while (sent < imageData.size()) {
        int thisChunk = qMin(64, imageData.size() - sent);
        QByteArray chunk = imageData.mid(sent, thisChunk);
        if (deviceType == DEVICE_TYPE_USB_VENDOR && deviceHandle) {
            int transferred = 0;
            int ret = libusb_bulk_transfer(deviceHandle, 0x01,
                (unsigned char*)chunk.data(), chunk.size(),
                &transferred, 1000);
            if (ret < 0 || transferred != chunk.size()) {
                qDebug() << "uploadImageData: chunk" << (sent / 64) << "failed:"
                         << libusb_error_name(ret);
                return false;
            }
        } else if (deviceType == DEVICE_TYPE_HID) {
            if (!sendData(chunk)) return false;
        } else {
            return false;
        }
        sent += thisChunk;
        if (sent % (64 * 50) == 0) {
            qDebug() << "uploadImageData: progress" << (sent * 100 / imageData.size()) << "%";
        }
    }

    // 4. "dcldfinish" zero-padded to 55 bytes (no reply)
    QByteArray finish(55, 0);
    QByteArray marker = QByteArray("dcldfinish");
    finish.replace(0, marker.size(), marker);
    if (deviceType == DEVICE_TYPE_USB_VENDOR && deviceHandle) {
        int transferred = 0;
        int ret = libusb_bulk_transfer(deviceHandle, 0x01,
            (unsigned char*)finish.data(), finish.size(),
            &transferred, 1000);
        if (ret < 0 || transferred != finish.size()) {
            qDebug() << "uploadImageData: dcldfinish send failed:" << libusb_error_name(ret);
            return false;
        }
    } else if (deviceType == DEVICE_TYPE_HID) {
        if (!sendData(finish)) return false;
    } else {
        return false;
    }

    qDebug() << "uploadImageData: sent" << imageData.size() << "bytes to slot" << slot
             << "; waiting for flash write";
    usleep(1000000);  // device writes to flash
    return true;
}

QByteArray DeepCoolDevice::encodeImageToJpeg(const QImage &img) const
{
    // Rotate locally (the stock firmware cannot rotate the screen; the 0x02
    // screenRotate byte shows no effect).
    QImage rotated = img;
    if (currentRotation != ROTATION_0) {
        rotated = img.transformed(QTransform().rotate(currentRotation * 90), Qt::SmoothTransformation);
    }

    // Scale to LCD (480x640 portrait), keeping aspect ratio, centered on a black canvas
    QImage scaled = rotated.scaled(JPEG_WIDTH, JPEG_HEIGHT, Qt::KeepAspectRatio, Qt::SmoothTransformation);
    QImage canvas(JPEG_WIDTH, JPEG_HEIGHT, QImage::Format_RGB32);
    canvas.fill(QColor(0, 0, 0));
    QPainter painter(&canvas);
    int startX = (JPEG_WIDTH - scaled.width()) / 2;
    int startY = (JPEG_HEIGHT - scaled.height()) / 2;
    painter.drawImage(startX, startY, scaled);
    painter.end();

    // Encode baseline JPEG via Qt (4:2:0 by default)
    QBuffer buffer;
    canvas.save(&buffer, "JPEG", 92);
    return buffer.data();
}

bool DeepCoolDevice::uploadImage(const QString &imagePath, int slot)
{
    qDebug() << "uploadImage: loading image from:" << imagePath;

    QFileInfo fileInfo(imagePath);
    if (!fileInfo.exists()) {
        qDebug() << "uploadImage: file not found:" << imagePath;
        return false;
    }

    QImage img;
    if (!img.load(imagePath)) {
        qDebug() << "uploadImage: failed to load image file";
        return false;
    }

    QByteArray jpeg = encodeImageToJpeg(img);
    if (jpeg.isEmpty() || jpeg.size() < 2 || static_cast<quint8>(jpeg[0]) != 0xFF) {
        qDebug() << "uploadImage: JPEG encoding failed";
        return false;
    }

    qDebug() << "uploadImage: encoded JPEG" << jpeg.size() << "bytes";
    return uploadImageData(jpeg, slot);
}

bool DeepCoolDevice::uploadGif(const QString &gifPath, int slot)
{
    qDebug() << "uploadGif: loading GIF from:" << gifPath;

    QFileInfo fileInfo(gifPath);
    if (!fileInfo.exists()) {
        qDebug() << "uploadGif: file not found:" << gifPath;
        return false;
    }

    QImageReader reader(gifPath);
    if (!reader.canRead()) {
        qDebug() << "uploadGif: cannot read GIF file:" << gifPath;
        return false;
    }

    int frameCount = reader.imageCount();
    if (frameCount == 0) {
        qDebug() << "uploadGif: no frames in GIF";
        return false;
    }

    if (!initImageMode()) {
        qDebug() << "uploadGif: FAILED to enter Image mode, aborting upload";
        return false;
    }

    qDebug() << "uploadGif: GIF has" << frameCount << "frames";

    // Approximate each frame duration as 100ms (total clamped to u16)
    int totalMs = frameCount * 100;
    if (totalMs > 0xFFFF) totalMs = 0xFFFF; // clamp to u16
    qDebug() << "uploadGif: total duration" << totalMs << "ms";

    // file_id (32 chars)
    const char kIdPrefix[32] = "DeepCool-Anim";
    QByteArray fileId;
    fileId.resize(32);
    QString idStr = QString::fromUtf8(kIdPrefix, 32);
    idStr = idStr.left(16) + QString::number(slot);
    idStr = idStr.left(32);
    while (idStr.size() < 32) idStr += QChar(0x00);
    fileId = idStr.toUtf8();

    // 1. 0x0F start download (acked)
    QByteArray startPacket = buildPacket(CMD_START_DOWNLOAD, QByteArray());
    if (deviceType == DEVICE_TYPE_USB_VENDOR && deviceHandle) {
        int transferred = 0;
        int ret = libusb_bulk_transfer(deviceHandle, 0x01,
            (unsigned char*)startPacket.data(), startPacket.size(),
            &transferred, 1000);
        if (ret < 0 || transferred != startPacket.size()) {
            qDebug() << "uploadGif: start send failed:" << libusb_error_name(ret);
            return false;
        }
        usleep(50000);
        QByteArray reply(64, 0);
        int replyBytes = 0;
        libusb_bulk_transfer(deviceHandle, 0x81,
            (unsigned char*)reply.data(), 64, &replyBytes, 1000);
    } else if (deviceType == DEVICE_TYPE_HID) {
        if (!sendData(startPacket)) return false;
        receiveData(64);
    } else {
        return false;
    }

    // 2. per-frame header + JPEG, then dcldfinish
    for (int i = 0; i < frameCount; ++i) {
        QImage frame = reader.read();
        if (frame.isNull()) {
            qDebug() << "uploadGif: frame" << i << "is null, skipping";
            continue;
        }

        QByteArray jpeg = encodeImageToJpeg(frame);
        if (jpeg.isEmpty() || jpeg.size() < 2 || static_cast<quint8>(jpeg[0]) != 0xFF) {
            qDebug() << "uploadGif: frame" << i << " JPEG encoding failed, skipping";
            continue;
        }
        if (jpeg.size() > IMAGE_MAX_SIZE) {
            qDebug() << "uploadGif: frame" << i << " too large, skipping";
            continue;
        }

        quint32 sum16Data = 0;
        for (int j = 0; j < jpeg.size(); ++j) sum16Data += static_cast<quint8>(jpeg[j]);
        sum16Data &= 0xFFFF;

        // 64-byte DCLd header, file type 2 (animation)
        QByteArray header(64, 0);
        header[0] = 'D'; header[1] = 'C'; header[2] = 'L'; header[3] = 'd';
        header[4] = 2;  // animation
        header[5] = static_cast<char>(jpeg.size() & 0xFF);
        header[6] = static_cast<char>((jpeg.size() >> 8) & 0xFF);
        header[7] = static_cast<char>((jpeg.size() >> 16) & 0xFF);
        header[8] = static_cast<char>((jpeg.size() >> 24) & 0xFF);
        header[9] = static_cast<char>(sum16Data & 0xFF);
        header[10] = static_cast<char>((sum16Data >> 8) & 0xFF);
        header[11] = 0; header[12] = 0;
        // frame fields at offset 13: frame_count u16, duration_ms u16, frame_index u16
        header[13] = static_cast<char>(frameCount & 0xFF);
        header[14] = static_cast<char>((frameCount >> 8) & 0xFF);
        header[15] = static_cast<char>(totalMs & 0xFF);
        header[16] = static_cast<char>((totalMs >> 8) & 0xFF);
        header[17] = static_cast<char>(i & 0xFF);
        header[18] = static_cast<char>((i >> 8) & 0xFF);
        for (int j = 0; j < 32; ++j) header[20 + j] = fileId[j];
        quint16 headerSum = 0;
        for (int j = 0; j < 62; ++j) headerSum += static_cast<quint8>(header[j]);
        headerSum &= 0xFFFF;
        header[62] = static_cast<char>(headerSum & 0xFF);
        header[63] = static_cast<char>((headerSum >> 8) & 0xFF);

        // send header
        if (deviceType == DEVICE_TYPE_USB_VENDOR && deviceHandle) {
            int transferred = 0;
            int ret = libusb_bulk_transfer(deviceHandle, 0x01,
                (unsigned char*)header.data(), header.size(),
                &transferred, 1000);
            if (ret < 0 || transferred != header.size()) {
                qDebug() << "uploadGif: header send failed:" << libusb_error_name(ret);
                return false;
            }
        } else if (deviceType == DEVICE_TYPE_HID) {
            if (!sendData(header)) return false;
        } else {
            return false;
        }

        // send JPEG in 64-byte packets
        int sent = 0;
        while (sent < jpeg.size()) {
            int thisChunk = qMin(64, jpeg.size() - sent);
            QByteArray chunk = jpeg.mid(sent, thisChunk);
            if (deviceType == DEVICE_TYPE_USB_VENDOR && deviceHandle) {
                int transferred = 0;
                int ret = libusb_bulk_transfer(deviceHandle, 0x01,
                    (unsigned char*)chunk.data(), chunk.size(),
                    &transferred, 1000);
                if (ret < 0 || transferred != chunk.size()) {
                    qDebug() << "uploadGif: chunk" << (sent / 64) << "failed:"
                             << libusb_error_name(ret);
                    return false;
                }
            } else if (deviceType == DEVICE_TYPE_HID) {
                if (!sendData(chunk)) return false;
            } else {
                return false;
            }
            sent += thisChunk;
        }
    }

    // 3. dcldfinish marker
    QByteArray finish(55, 0);
    QByteArray marker = QByteArray("dcldfinish");
    finish.replace(0, marker.size(), marker);
    if (deviceType == DEVICE_TYPE_USB_VENDOR && deviceHandle) {
        int transferred = 0;
        int ret = libusb_bulk_transfer(deviceHandle, 0x01,
            (unsigned char*)finish.data(), finish.size(),
            &transferred, 1000);
        if (ret < 0 || transferred != finish.size()) {
            qDebug() << "uploadGif: dcldfinish send failed:" << libusb_error_name(ret);
            return false;
        }
    } else if (deviceType == DEVICE_TYPE_HID) {
        if (!sendData(finish)) return false;
    } else {
        return false;
    }

    qDebug() << "uploadGif: sent" << frameCount << "frames";
    usleep(1000000);
    return true;
}

bool DeepCoolDevice::displayImage(int slot, bool gif)
{
    if (!isOpen()) {
        qDebug() << "displayImage: device not open";
        return false;
    }

    if (slot < 0 || slot >= IMAGE_MAX_SLOTS) {
        qDebug() << "displayImage: invalid slot:" << slot;
        return false;
    }

    qDebug() << "displayImage: showing slot" << slot;

    QByteArray payload;
    payload.append(static_cast<char>(gif ? 0x01 : 0x00));  // type 1 = gif, 0 = still
    payload.append(static_cast<char>(slot & 0xFF));
    QByteArray packet = buildPacket(CMD_SHOW_SLOT, payload);

    if (deviceType == DEVICE_TYPE_USB_VENDOR && deviceHandle) {
        int transferred = 0;
        int ret = libusb_bulk_transfer(deviceHandle, 0x01,
            (unsigned char*)packet.data(), packet.size(),
            &transferred, 1000);
        if (ret < 0 || transferred != packet.size()) {
            qDebug() << "displayImage: send failed:" << libusb_error_name(ret);
            return false;
        }
        usleep(100000);
        QByteArray response(64, 0);
        libusb_bulk_transfer(deviceHandle, 0x81,
            (unsigned char*)response.data(), 64, &transferred, 1000);
        qDebug() << "displayImage: show response:" << response.left(10).toHex();
    } else if (deviceType == DEVICE_TYPE_HID) {
        if (!sendData(packet)) return false;
        QByteArray response = receiveData(64);
        qDebug() << "displayImage: show response:" << response.left(10).toHex();
    } else {
        qDebug() << "displayImage: unknown device type";
        return false;
    }

    qDebug() << "displayImage: slot" << slot << "shown";
    return true;
}
