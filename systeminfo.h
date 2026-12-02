#ifndef SYSTEMINFO_H
#define SYSTEMINFO_H

#include <QString>

// Reads local system telemetry used to populate the DeepCool LCD display.
// All values are returned in the requested unit (Celsius by default).

float getCPUTemperature(bool useFahrenheit);
float getCPUUsage();
float getGPUTemperature(bool useFahrenheit);
float getGPUUsage();
float getRAMUsage();

// Human-readable labels for the current telemetry.
QString getCpuName();

#endif // SYSTEMINFO_H
