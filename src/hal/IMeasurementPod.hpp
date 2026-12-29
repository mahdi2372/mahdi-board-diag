#pragma once

#include "core/EpistemicTypes.hpp"
#include <cstdint>
#include <string>
#include <vector>

namespace mahdi::hal {

enum class PodMode : uint8_t {
    Idle = 0,
    ColdResistance4W = 1,
    DiodeSweep = 2,
    LcrAc = 3,
    VoltageMonitor = 4,
    PowerInjectCcCv = 5
};

struct PodIdentity {
    std::string hardware_uid;
    std::string firmware_version;
    uint8_t protocol_version = 0;
    uint32_t capability_mask = 0;
    uint32_t calibration_crc32 = 0;
    bool calibration_valid = false;
    bool hardware_estop_ok = false;
};

struct PodPowerRequest {
    double voltage_v = 0.0;
    double current_limit_a = 0.0;
    double ovp_v = 4.55;
    bool enable = false;
};

struct LcrReading {
    bool valid = false;
    double capacitance_f = 0.0;
    double inductance_h = 0.0;
    double esr_ohm = 0.0;
    double impedance_mag_ohm = 0.0;
    double phase_deg = 0.0;
    double test_freq_hz = 1000.0;
    double uncertainty_pct = 1.5;
};

class IMeasurementPod {
public:
    virtual ~IMeasurementPod() = default;

    virtual bool Connect(const std::string& port_or_device_path) = 0;
    virtual void Disconnect() = 0;
    virtual bool IsConnected() const = 0;

    virtual bool QueryIdentity(PodIdentity& out_id) = 0;
    virtual bool SendHeartbeat() = 0;
    virtual bool TriggerEmergencyStop() = 0;

    virtual bool SetMeasurementMode(PodMode mode, double aux_param = 0.0) = 0;
    virtual bool ConfigurePowerStage(const PodPowerRequest& req) = 0;

    virtual bool ReadDcVoltage(uint16_t channel, core::MeasurementSample& out_sample) = 0;
    virtual bool ReadResistance4W(uint16_t channel, core::MeasurementSample& out_sample) = 0;
    virtual bool ReadDiodeDrop(uint16_t channel, double current_ma, core::MeasurementSample& out_sample) = 0;
    virtual bool ReadLcr(double freq_hz, LcrReading& out_lcr) = 0;
    virtual bool ReadCurrent(core::MeasurementSample& out_sample) = 0;

    virtual bool WriteCalibrationZero(uint8_t mode_code) = 0;
    virtual std::string LastError() const = 0;
    virtual std::string LastSafetyTripEvent() const = 0;
};

} // namespace mahdi::hal
