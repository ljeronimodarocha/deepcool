#include "systeminfo.h"

#include <QFile>
#include <QDir>
#include <QTextStream>
#include <QRegularExpression>

// Previous CPU stats for usage delta calculation (file-local state).
static long long s_prev_idle = 0;
static long long s_prev_total = 0;

static float toFahrenheit(float celsius) {
    return celsius * 9.0f / 5.0f + 32.0f;
}

// Reads the highest package temperature from coretemp (Intel) or k10temp (AMD),
// falling back to thermal zones. Returns Celsius (or Fahrenheit if requested).
float getCPUTemperature(bool useFahrenheit) {
    float celsius = 0.0f;

    QDir hwmonDir("/sys/class/hwmon");
    QStringList hwmons = hwmonDir.entryList(QDir::Dirs | QDir::NoDotAndDotDot);

    for (const QString& hwmon : hwmons) {
        QString namePath = QString("/sys/class/hwmon/%1/name").arg(hwmon);
        QFile nameFile(namePath);
        if (nameFile.open(QIODevice::ReadOnly)) {
            QString name = QTextStream(&nameFile).readAll().trimmed();
            nameFile.close();

            if (name == "coretemp" || name == "k10temp") {
                float maxTemp = 0.0f;
                for (int i = 1; i <= 20; i++) {
                    QString tempPath = QString("/sys/class/hwmon/%1/temp%2_input").arg(hwmon).arg(i);
                    QFile tempFile(tempPath);
                    if (tempFile.open(QIODevice::ReadOnly)) {
                        float temp = QTextStream(&tempFile).readAll().trimmed().toFloat() / 1000.0f;
                        tempFile.close();
                        if (temp > maxTemp && temp < 150) {
                            maxTemp = temp;
                        }
                    }
                }
                if (maxTemp > 0) {
                    celsius = maxTemp;
                    break;
                }
            }
        }
    }

    if (celsius <= 0) {
        QStringList thermalPaths = {
            "/sys/class/thermal/thermal_zone0/temp",
            "/sys/class/thermal/thermal_zone1/temp",
            "/sys/class/thermal/thermal_zone2/temp"
        };
        for (const QString& path : thermalPaths) {
            QFile tempFile(path);
            if (tempFile.open(QIODevice::ReadOnly)) {
                QTextStream in(&tempFile);
                QString temp = in.readAll().trimmed();
                float tempCelsius = temp.toFloat() / 1000.0f;
                tempFile.close();
                if (tempCelsius > celsius && tempCelsius < 150) {
                    celsius = tempCelsius;
                }
            }
        }
    }

    return celsius > 0 ? (useFahrenheit ? toFahrenheit(celsius) : celsius) : 0.0f;
}

float getCPUUsage() {
    QFile statFile("/proc/stat");
    if (!statFile.open(QIODevice::ReadOnly)) {
        return 0.0f;
    }
    QTextStream in(&statFile);
    QString line = in.readLine();
    statFile.close();

    if (!line.startsWith("cpu ")) {
        return 0.0f;
    }

    QStringList parts = line.split(QRegularExpression("\\s+"), Qt::SkipEmptyParts);
    if (parts.size() < 5) {
        return 0.0f;
    }

    long long user = parts[1].toLongLong();
    long long nice = parts[2].toLongLong();
    long long system = parts[3].toLongLong();
    long long idle = parts[4].toLongLong();
    long long iowait = parts.size() > 5 ? parts[5].toLongLong() : 0;
    long long irq = parts.size() > 6 ? parts[6].toLongLong() : 0;
    long long softirq = parts.size() > 7 ? parts[7].toLongLong() : 0;
    long long steal = parts.size() > 8 ? parts[8].toLongLong() : 0;

    long long total_idle = idle + iowait;
    long long total = user + nice + system + idle + iowait + irq + softirq + steal;

    float usage = 0.0f;
    if (s_prev_total > 0) {
        long long diff_idle = total_idle - s_prev_idle;
        long long diff_total = total - s_prev_total;
        if (diff_total > 0) {
            usage = (1.0f - (float)diff_idle / (float)diff_total) * 100.0f;
        }
    }

    s_prev_idle = total_idle;
    s_prev_total = total;
    return usage;
}

float getGPUTemperature(bool useFahrenheit) {
    float celsius = 0.0f;

    QFile nvidiaSmi("/usr/bin/nvidia-smi");
    if (nvidiaSmi.exists()) {
        FILE* pipe = popen("nvidia-smi --query-gpu=temperature.gpu --format=csv,noheader,nounits 2>/dev/null", "r");
        if (pipe) {
            char buffer[128];
            if (fgets(buffer, sizeof(buffer), pipe) != nullptr) {
                celsius = atof(buffer);
            }
            pclose(pipe);
            if (celsius > 0) {
                return useFahrenheit ? toFahrenheit(celsius) : celsius;
            }
        }
    }

    QDir hwmonDir("/sys/class/hwmon");
    QStringList hwmons = hwmonDir.entryList(QDir::Dirs | QDir::NoDotAndDotDot);
    for (const QString& hwmon : hwmons) {
        QString namePath = QString("/sys/class/hwmon/%1/name").arg(hwmon);
        QFile nameFile(namePath);
        if (nameFile.open(QIODevice::ReadOnly)) {
            QString name = QTextStream(&nameFile).readAll().trimmed();
            nameFile.close();
            if (name == "amdgpu" || name == "radeon") {
                QString tempPath = QString("/sys/class/hwmon/%1/temp1_input").arg(hwmon);
                QFile tempFile(tempPath);
                if (tempFile.open(QIODevice::ReadOnly)) {
                    celsius = QTextStream(&tempFile).readAll().trimmed().toFloat() / 1000.0f;
                    tempFile.close();
                    if (celsius > 0) {
                        return useFahrenheit ? toFahrenheit(celsius) : celsius;
                    }
                }
            }
        }
    }

    return 0.0f;
}

float getGPUUsage() {
    QFile nvidiaSmi("/usr/bin/nvidia-smi");
    if (nvidiaSmi.exists()) {
        FILE* pipe = popen("nvidia-smi --query-gpu=utilization.gpu --format=csv,noheader,nounits 2>/dev/null", "r");
        if (pipe) {
            char buffer[128];
            float usage = -1.0f;
            if (fgets(buffer, sizeof(buffer), pipe) != nullptr) {
                usage = atof(buffer);
            }
            pclose(pipe);  // exactly once, on every path
            if (usage >= 0) {
                return usage;
            }
        }
    }

    QFile amdUsage("/sys/class/drm/card0/device/gpu_busy_percent");
    if (amdUsage.open(QIODevice::ReadOnly)) {
        float usage = QTextStream(&amdUsage).readAll().trimmed().toFloat();
        amdUsage.close();
        return usage;
    }

    return 0.0f;
}

float getRAMUsage() {
    QFile meminfoFile("/proc/meminfo");
    if (!meminfoFile.open(QIODevice::ReadOnly)) {
        return 0.0f;
    }
    QTextStream in(&meminfoFile);
    QString content = in.readAll();
    meminfoFile.close();

    qint64 memTotal = 0, memAvailable = 0;
    QStringList lines = content.split('\n');
    QRegularExpression whitespaceRegex("\\s+");
    for (const QString& line : lines) {
        if (line.startsWith("MemTotal:")) {
            memTotal = line.split(whitespaceRegex)[1].toLongLong();
        } else if (line.startsWith("MemAvailable:")) {
            memAvailable = line.split(whitespaceRegex)[1].toLongLong();
        }
    }
    if (memTotal > 0) {
        return ((memTotal - memAvailable) / (float)memTotal) * 100.0f;
    }
    return 0.0f;
}

QString getCpuName() {
    QFile cpuinfo("/proc/cpuinfo");
    if (cpuinfo.open(QIODevice::ReadOnly)) {
        QTextStream in(&cpuinfo);
        QString line;
        while (in.readLineInto(&line)) {
            if (line.startsWith("model name")) {
                auto parts = line.split(':');
                if (parts.size() >= 2) {
                    return parts[1].trimmed();
                }
            }
        }
        cpuinfo.close();
    }
    return "CPU";
}
