#ifndef MAINWINDOW_H
#define MAINWINDOW_H

#include <QMainWindow>
#include <QTimer>
#include <QFutureWatcher>
#include "deepcooldevice.h"

QT_BEGIN_NAMESPACE
class QLabel;
class QComboBox;
class QCheckBox;
class QPushButton;
class QSpinBox;
class QTextEdit;
class QGroupBox;
QT_END_NAMESPACE

/**
 * DeepCool Digital - GUI Version
 *
 * A native Linux Qt GUI that controls the DeepCool MYSTIQUE AIO cooler's LCD
 * display. Reuses the reverse-engineered USB protocol implementation from
 * deepcooldevice.cpp.
 */
class MainWindow : public QMainWindow
{
    Q_OBJECT

public:
    explicit MainWindow(QWidget *parent = nullptr);
    ~MainWindow() override;

private slots:
    void onConnect();
    void onRefresh();               // force a single stats refresh

    void onUploadImage();
    void onUploadGif();
    void onRemoveImage();
    void onUploadFinished();        // background upload result

    void log(const QString &message);

private:
    bool connectToDevice();
    void disconnectDevice();
    void populateModeCombo();
    void populateRotationCombo(QComboBox *combo);
    int populateDeviceCombo();
    void buildUi();
    void updateStats();              // read telemetry + push to device
    void applyMode();
    void applyRotation();
    void startBackgroundUpload(bool gif, const QString &path);
    void setControlsBusy(bool busy); // block UI while a worker owns the device

    DeepCoolDevice m_device;
    QTimer m_updateTimer;
    QFutureWatcher<bool> m_uploadWatcher;
    bool m_connected = false;
    bool m_autoUpdate = true;

    // Device panel
    QLabel *m_statusLabel = nullptr;
    QComboBox *m_deviceCombo = nullptr;
    QPushButton *m_connectBtn = nullptr;
    QPushButton *m_refreshBtn = nullptr;

    // Live stats
    QLabel *m_cpuTemp = nullptr;
    QLabel *m_cpuUsage = nullptr;
    QLabel *m_gpuTemp = nullptr;
    QLabel *m_gpuUsage = nullptr;
    QLabel *m_ramUsage = nullptr;
    QLabel *m_cpuName = nullptr;

    // Controls
    QComboBox *m_modeCombo = nullptr;
    QComboBox *m_rotationCombo = nullptr;
    QComboBox *m_mediaRotationCombo = nullptr;
    QCheckBox *m_fahrenheitBox = nullptr;
    QSpinBox *m_slotSpin = nullptr;

    // Media
    QPushButton *m_uploadImageBtn = nullptr;
    QPushButton *m_uploadGifBtn = nullptr;
    QPushButton *m_removeImageBtn = nullptr;

    QTextEdit *m_logView = nullptr;
};

#endif // MAINWINDOW_H
