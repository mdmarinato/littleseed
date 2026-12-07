#pragma once

#include <cstdint>
#include <cmath>
#include <M5Cardputer.h>
#include "../../../lib/mdma_core/src/Fixed.h"

namespace mdma {

struct ImuData {
    float accel_x = 0, accel_y = 0, accel_z = 0; // g
    float gyro_x = 0, gyro_y = 0, gyro_z = 0;    // deg/s
    float roll = 0, pitch = 0;                    // radians
    bool calibrated = false;
};

class Imu {
public:
    Imu() : data_(), cal_offset_{0,0,0}, cal_samples_(0), calibrating_(false) {}

    bool begin() {
        // BMI270 is initialized by M5Cardputer
        M5.Imu.begin();
        return true;
    }

    void update() {
        // Read raw data
        float ax, ay, az, gx, gy, gz;
        M5.Imu.getAccel(&ax, &ay, &az);
        M5.Imu.getGyro(&gx, &gy, &gz);

        data_.accel_x = ax;
        data_.accel_y = ay;
        data_.accel_z = az;
        data_.gyro_x = gx;
        data_.gyro_y = gy;
        data_.gyro_z = gz;

        // Apply calibration offset
        ax -= cal_offset_[0];
        ay -= cal_offset_[1];
        az -= cal_offset_[2];

        // Calculate roll/pitch from accelerometer
        // roll = atan2(ay, az)
        // pitch = atan2(-ax, sqrt(ay*ay + az*az))
        data_.roll = atan2f(ay, az);
        data_.pitch = atan2f(-ax, sqrtf(ay*ay + az*az));

        // If calibrating, accumulate offset
        if (calibrating_) {
            cal_offset_[0] = (cal_offset_[0] * cal_samples_ + ax) / (cal_samples_ + 1);
            cal_offset_[1] = (cal_offset_[1] * cal_samples_ + ay) / (cal_samples_ + 1);
            cal_offset_[2] = (cal_offset_[2] * cal_samples_ + az) / (cal_samples_ + 1);
            cal_samples_++;
            if (cal_samples_ >= 200) { // ~2 seconds at 100 Hz
                calibrating_ = false;
                data_.calibrated = true;
            }
        }
    }

    const ImuData& get_data() const { return data_; }

    // Start calibration - hold device flat for 2 seconds
    void start_calibration() {
        cal_offset_[0] = cal_offset_[1] = cal_offset_[2] = 0;
        cal_samples_ = 0;
        calibrating_ = true;
        data_.calibrated = false;
    }

    bool is_calibrating() const { return calibrating_; }
    uint16_t get_cal_progress() const { return calibrating_ ? cal_samples_ : 0; }

    // Get roll/pitch in degrees
    float get_roll_deg() const { return data_.roll * 180.0f / 3.14159265359f; }
    float get_pitch_deg() const { return data_.pitch * 180.0f / 3.14159265359f; }

    // Get gyro Z rate (for LFO modulation)
    float get_gyro_z() const { return data_.gyro_z; }

    // Get smoothed roll/pitch for modulation (one-pole filter)
    float get_smooth_roll(float alpha = 0.1f) {
        smooth_roll_ = smooth_roll_ * (1.0f - alpha) + data_.roll * alpha;
        return smooth_roll_;
    }

    float get_smooth_pitch(float alpha = 0.1f) {
        smooth_pitch_ = smooth_pitch_ * (1.0f - alpha) + data_.pitch * alpha;
        return smooth_pitch_;
    }

private:
    ImuData data_;
    float cal_offset_[3];
    uint16_t cal_samples_;
    bool calibrating_;
    float smooth_roll_ = 0;
    float smooth_pitch_ = 0;
};

} // namespace mdma