// QMI8658 6-axis IMU (system I2C, 0x6B): only the accelerometer, for which way up the
// stick is held.
#pragma once
#include <stdbool.h>

bool imu_init();                   // false if the IMU is not there
// Gravity along the long (portrait) axis in g, +1 = one end up, -1 = the other.
// Returns false if it could not be read.
bool imu_read(float *ax, float *ay, float *az);
