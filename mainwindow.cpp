#include "mainwindow.h"

#include <QApplication>
#include <QBoxLayout>
#include <QComboBox>
#include <QCheckBox>
#include <QGroupBox>
#include <QLabel>
#include <QPushButton>
#include <QSpinBox>
#include <QTextEdit>
#include <QFileDialog>
#include <QMessageBox>
#include <QHeaderView>
#include <QStatusBar>

#include "systeminfo.h"

namespace {
    const int REFRESH_INTERVAL_MS = 1000;
}

MainWindow::MainWindow(QWidget *parent)
    : QMainWindow(parent)
{
    setWindowTitle("DeepCool MYSTIQUE Controller");
    resize(720, 640);

    buildUi();

    // Populate the device combo from detected hardware, then auto-connect.
    if (populateDeviceCombo() > 0) {
        m_deviceCombo->setCurrentIndex(0);
        if (connectToDevice()) {
            m_updateTimer.start(REFRESH_INTERVAL_MS);
        }
    }
}

MainWindow::~MainWindow()
{
    disconnectDevice();
}

void MainWindow::buildUi()
{
    QWidget *central = new QWidget(this);
    setCentralWidget(central);
    auto *root = new QVBoxLayout(central);
    root->setContentsMargins(12, 12, 12, 12);
    root->setSpacing(10);

    // ---- Device connection ----
    QGroupBox *deviceBox = new QGroupBox("Device", central);
    auto *deviceLayout = new QHBoxLayout(deviceBox);
    m_deviceCombo = new QComboBox(deviceBox);
    m_deviceCombo->setMinimumWidth(260);
    m_connectBtn = new QPushButton("Connect", deviceBox);
    m_refreshBtn = new QPushButton("Refresh", deviceBox);
    m_statusLabel = new QLabel("Not connected", deviceBox);
    m_statusLabel->setStyleSheet("color: #888;");

    deviceLayout->addWidget(m_deviceCombo);
    deviceLayout->addWidget(m_connectBtn);
    deviceLayout->addWidget(m_refreshBtn);
    deviceLayout->addStretch(1);
    deviceLayout->addWidget(m_statusLabel);
    root->addWidget(deviceBox);

    connect(m_connectBtn, &QPushButton::clicked, this, &MainWindow::onConnect);
    connect(m_refreshBtn, &QPushButton::clicked, this, &MainWindow::onRefresh);

    // ---- Live stats ----
    QGroupBox *statsBox = new QGroupBox("Live Telemetry", central);
    auto *statsLayout = new QHBoxLayout(statsBox);
    statsLayout->setSpacing(18);

    m_cpuName = new QLabel("CPU", statsBox);
    m_cpuName->setStyleSheet("font-weight: bold;");
    statsLayout->addWidget(m_cpuName);

    m_cpuTemp = new QLabel("-- °C", statsBox);
    m_cpuUsage = new QLabel("--%", statsBox);
    m_gpuTemp = new QLabel("-- °C", statsBox);
    m_gpuUsage = new QLabel("--%", statsBox);
    m_ramUsage = new QLabel("--%", statsBox);
    for (auto *l : {m_cpuUsage, m_gpuUsage, m_ramUsage}) {
        l->setStyleSheet("color: #888;");
    }

    auto addStat = [&](QLabel *value, const QString &label) {
        auto *v = new QVBoxLayout;
        auto *t = new QLabel(label);
        t->setStyleSheet("color: #888;");
        v->addWidget(value);
        v->addWidget(t);
        statsLayout->addLayout(v);
    };
    addStat(m_cpuTemp, "CPU Temp");
    addStat(m_cpuUsage, "CPU Usage");
    addStat(m_gpuTemp, "GPU Temp");
    addStat(m_gpuUsage, "GPU Usage");
    addStat(m_ramUsage, "RAM Usage");
    root->addWidget(statsBox);

    // ---- Controls ----
    QGroupBox *controlsBox = new QGroupBox("Display Controls", central);
    auto *controlsLayout = new QHBoxLayout(controlsBox);

    auto makeLabel = [](const QString &text) {
        auto *l = new QLabel(text);
        l->setFixedWidth(110);
        return l;
    };

    controlsLayout->addWidget(makeLabel("Mode:"));
    m_modeCombo = new QComboBox(controlsBox);
    populateModeCombo();
    controlsLayout->addWidget(m_modeCombo);

    controlsLayout->addWidget(makeLabel("Rotation:"));
    m_rotationCombo = new QComboBox(controlsBox);
    m_rotationCombo->setMinimumWidth(130);
    populateRotationCombo(m_rotationCombo);
    controlsLayout->addWidget(m_rotationCombo);

    controlsLayout->addWidget(makeLabel("Units:"));
    m_fahrenheitBox = new QCheckBox("Fahrenheit", controlsBox);
    controlsLayout->addWidget(m_fahrenheitBox);

    controlsLayout->addStretch(1);
    root->addWidget(controlsBox);

    connect(m_modeCombo, QOverload<int>::of(&QComboBox::currentIndexChanged),
            this, [&]() { if (m_connected) applyMode(); });
    connect(m_fahrenheitBox, &QCheckBox::toggled, this, [&](bool checked) {
        m_fahrenheitBox->setChecked(checked);
    });

    // ---- Media ----
    QGroupBox *mediaBox = new QGroupBox("Image / GIF", central);
    auto *mediaLayout = new QHBoxLayout(mediaBox);
    mediaLayout->addWidget(makeLabel("Rotation:"));
    m_mediaRotationCombo = new QComboBox(mediaBox);
    m_mediaRotationCombo->setMinimumWidth(130);
    populateRotationCombo(m_mediaRotationCombo);
    mediaLayout->addWidget(m_mediaRotationCombo);

    mediaLayout->addWidget(makeLabel("Slot:"));
    m_slotSpin = new QSpinBox(mediaBox);
    m_slotSpin->setRange(0, 8);
    m_slotSpin->setValue(0);
    mediaLayout->addWidget(m_slotSpin);

    m_uploadImageBtn = new QPushButton("Upload Image...", mediaBox);
    m_uploadGifBtn = new QPushButton("Upload GIF...", mediaBox);
    m_removeImageBtn = new QPushButton("Remove", mediaBox);
    mediaLayout->addWidget(m_uploadImageBtn);
    mediaLayout->addWidget(m_uploadGifBtn);
    mediaLayout->addWidget(m_removeImageBtn);
    mediaLayout->addStretch(1);
    root->addWidget(mediaBox);

    connect(m_rotationCombo, QOverload<int>::of(&QComboBox::currentIndexChanged),
            this, [&]() {
                if (m_mediaRotationCombo->currentData() != m_rotationCombo->currentData()) {
                    m_mediaRotationCombo->setCurrentIndex(m_rotationCombo->currentIndex());
                }
                if (m_connected) applyRotation();
            });
    connect(m_mediaRotationCombo, QOverload<int>::of(&QComboBox::currentIndexChanged),
            this, [&]() {
                if (m_rotationCombo->currentData() != m_mediaRotationCombo->currentData()) {
                    m_rotationCombo->setCurrentIndex(m_mediaRotationCombo->currentIndex());
                }
                if (m_connected) applyRotation();
            });
    connect(m_uploadImageBtn, &QPushButton::clicked, this, &MainWindow::onUploadImage);
    connect(m_uploadGifBtn, &QPushButton::clicked, this, &MainWindow::onUploadGif);
    connect(m_removeImageBtn, &QPushButton::clicked, this, &MainWindow::onRemoveImage);

    // ---- Log ----
    m_logView = new QTextEdit(central);
    m_logView->setReadOnly(true);
    m_logView->setMaximumHeight(140);
    m_logView->setStyleSheet("QTextEdit { background: #1e1e1e; color: #d4d4d4; font-family: monospace; }");
    root->addWidget(m_logView, 1);

    // Status bar
    statusBar()->showMessage("Ready");
}

void MainWindow::populateModeCombo()
{
    m_modeCombo->addItem("CPU Focus", static_cast<int>(MODE_CPU_INFO));
    m_modeCombo->addItem("GPU Focus", static_cast<int>(MODE_GPU_INFO));
    m_modeCombo->addItem("System Overview", static_cast<int>(MODE_SYSTEM_OVERVIEW));
    m_modeCombo->addItem("GPU (temp main)", static_cast<int>(MODE_GPU_FOCUS));
}

void MainWindow::populateRotationCombo(QComboBox *combo)
{
    combo->addItem("0°", static_cast<int>(ROTATION_0));
    combo->addItem("90°", static_cast<int>(ROTATION_90));
    combo->addItem("180°", static_cast<int>(ROTATION_180));
    combo->addItem("270°", static_cast<int>(ROTATION_270));
}

int MainWindow::populateDeviceCombo()
{
    QVector<DeviceInfo> devices = Device::detectDevices();
    m_deviceCombo->clear();
    if (devices.isEmpty()) {
        m_deviceCombo->addItem("No devices found");
        return 0;
    }
    for (int i = 0; i < devices.size(); ++i) {
        m_deviceCombo->addItem(QString("[%1] %2 (%3)")
                               .arg(i).arg(devices[i].displayName).arg(devices[i].devicePath));
    }
    return devices.size();
}

bool MainWindow::connectToDevice()
{
    QVector<DeviceInfo> devices = Device::detectDevices();
    if (devices.isEmpty()) {
        log("No DeepCool devices found.");
        statusBar()->showMessage("No device found");
        return false;
    }

    int idx = m_deviceCombo->currentIndex();
    if (idx < 0 || idx >= devices.size()) {
        idx = 0;
    }
    const DeviceInfo &info = devices[idx];
    if (!m_device.open(info)) {
        log(QString("Failed to open device: %1 (permission? run udev rules / sudo)").arg(info.devicePath));
        statusBar()->showMessage("Connection failed");
        return false;
    }

    m_device.setDisplayMode(static_cast<DisplayMode>(m_modeCombo->currentData().toInt()));
    if (!m_device.initMachineInfoMode()) {
        log("Warning: device init returned false (display may not update).");
    } else {
        log(QString("Connected to %1 (%2)").arg(info.displayName).arg(info.devicePath));
    }

    m_device.setRotation(static_cast<ScreenRotation>(m_rotationCombo->currentData().toInt()));
    m_connected = true;
    m_statusLabel->setText("Connected");
    m_statusLabel->setStyleSheet("color: #2ec27e;");
    m_connectBtn->setText("Disconnect");
    statusBar()->showMessage(QString("Connected: %1").arg(info.displayName));
    updateStats();
    return true;
}

void MainWindow::disconnectDevice()
{
    if (m_connected) {
        m_device.close();
        m_connected = false;
        m_statusLabel->setText("Not connected");
        m_statusLabel->setStyleSheet("color: #888;");
        m_connectBtn->setText("Connect");
    }
}

void MainWindow::onConnect()
{
    if (m_connected) {
        disconnectDevice();
        m_updateTimer.stop();
        return;
    }
    if (connectToDevice()) {
        if (m_autoUpdate) {
            m_updateTimer.start(REFRESH_INTERVAL_MS);
        }
    }
}

void MainWindow::onRefresh()
{
    if (!m_connected) {
        log("Connect to a device first.");
        return;
    }
    populateDeviceCombo();
    m_autoUpdate = false;
    m_updateTimer.stop();
    updateStats();
    log("Manual refresh complete.");
}

void MainWindow::updateStats()
{
    if (!m_connected) {
        return;
    }

    SystemData data;
    data.cpuTemp = getCPUTemperature(m_fahrenheitBox->isChecked());
    data.cpuUsage = getCPUUsage();
    data.gpuTemp = getGPUTemperature(m_fahrenheitBox->isChecked());
    data.gpuUsage = getGPUUsage();
    data.ramUsage = getRAMUsage();
    data.useFahrenheit = m_fahrenheitBox->isChecked();

    bool ok = m_device.updateDisplay(data);

    m_cpuTemp->setText(QString("%1 °C").arg(data.cpuTemp, 0, 'f', 1));
    m_cpuUsage->setText(QString("%1%").arg(data.cpuUsage, 0, 'f', 1));
    m_gpuTemp->setText(QString("%1 °C").arg(data.gpuTemp, 0, 'f', 1));
    m_gpuUsage->setText(QString("%1%").arg(data.gpuUsage, 0, 'f', 1));
    m_ramUsage->setText(QString("%1%").arg(data.ramUsage, 0, 'f', 1));

    statusBar()->showMessage(QString("CPU %1%2 | GPU %3%2 | RAM %4%3 %5")
        .arg(data.cpuTemp, 0, 'f', 1).arg("%")
        .arg(data.gpuTemp, 0, 'f', 1)
        .arg(data.ramUsage, 0, 'f', 1)
        .arg(ok ? "OK" : "FAIL"));
}

void MainWindow::applyMode()
{
    if (m_device.setDisplayMode(static_cast<DisplayMode>(m_modeCombo->currentData().toInt()))) {
        log(QString("Display mode: %1").arg(m_modeCombo->currentText()));
    }
}

void MainWindow::applyRotation()
{
    auto rotation = static_cast<ScreenRotation>(m_rotationCombo->currentData().toInt());
    // The stock firmware has no rotation command (0x02 screenRotate shows no effect),
    // so rotation is applied to the image before upload/display.
    if (m_device.setRotation(rotation)) {
        log(QString("Rotation: %1 (applied locally before upload)").arg(m_rotationCombo->currentText()));
    }
}

void MainWindow::onUploadImage()
{
    if (!m_connected) { log("Connect to a device first."); return; }
    QString path = QFileDialog::getOpenFileName(this, "Upload Image", QString(),
        "Images (*.png *.jpg *.jpeg *.bmp)");
    if (path.isEmpty()) {
        return;
    }
    int slot = m_slotSpin->value();
    if (m_device.uploadImage(path, slot)) {
        log(QString("Image uploaded to slot %1").arg(slot));
        if (m_device.displayImage(slot)) {
            log("Image displayed on screen.");
        }
    } else {
        log("Failed to upload image.");
    }
}

void MainWindow::onUploadGif()
{
    if (!m_connected) { log("Connect to a device first."); return; }
    QString path = QFileDialog::getOpenFileName(this, "Upload GIF", QString(),
        "GIF (*.gif)");
    if (path.isEmpty()) {
        return;
    }
    int slot = m_slotSpin->value();
    if (m_device.uploadGif(path, slot)) {
        log(QString("GIF uploaded to slot %1").arg(slot));
        if (m_device.displayImage(slot, true)) {
            log("GIF displayed on screen.");
        }
    } else {
        log("Failed to upload GIF.");
    }
}

void MainWindow::onRemoveImage()
{
    if (!m_connected) { log("Connect to a device first."); return; }
    int slot = m_slotSpin->value();
    if (m_device.removeImage(slot)) {
        log(QString("Image removed from slot %1").arg(slot));
    } else {
        log("Failed to remove image.");
    }
}

void MainWindow::log(const QString &message)
{
    QString line = QString("[%1] %2")
        .arg(QDateTime::currentDateTime().toString("hh:mm:ss"))
        .arg(message);
    m_logView->append(line);
    qInfo().noquote() << message;
}
