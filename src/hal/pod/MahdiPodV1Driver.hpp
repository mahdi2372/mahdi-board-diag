#pragma once

#include "hal/IMeasurementPod.hpp"
#include "hal/usb/ProtocolCodec.hpp"
#include "hal/usb/SerialTransport.hpp"
#include "hal/usb/WinUsbTransport.hpp"
#include <atomic>
#include <mutex>
#include <string>
#include <vector>

namespace mahdi::hal::pod {

// Host driver for MAHDI Diag Pod V1 (STM32G474RET6 firmware).
// Supports WinUSB Bulk paths ("\\\\?\\usb#...") or CDC COM ports ("COMx").
// Never simulates readings: returns false when hardware is absent or unresponsive.
class MahdiPodV1Driver final : public IMeasurementPod {
public:
    MahdiPodV1Driver() = default;
    ~MahdiPodV1Driver() override;

    bool Connect(const std::string& port_or_device_path) override;
    void Disconnect() override;
    bool IsConnected() const override;

    bool QueryIdentity(PodIdentity& out_id) override;
    bool SendHeartbeat() override;
    bool TriggerEmergencyStop() override;

    bool SetMeasurementMode(PodMode mode, double aux_param = 0.0) override;
    bool ConfigurePowerStage(const PodPowerRequest& req) override;

    bool ReadDcVoltage(uint16_t channel, core::MeasurementSample& out_sample) override;
    bool ReadResistance4W(uint16_t channel, core::MeasurementSample& out_sample) override;
    bool ReadDiodeDrop(uint16_t channel, double current_ma, core::MeasurementSample& out_sample) override;
    bool ReadLcr(double freq_hz, LcrReading& out_lcr) override;
    bool ReadCurrent(core::MeasurementSample& out_sample) override;

    bool WriteCalibrationZero(uint8_t mode_code) override;
    std::string LastError() const override;
    std::string LastSafetyTripEvent() const override;

private:
    bool Transact(usb::MsgType req_type,
                  const std::vector<uint8_t>& req_payload,
                  uint8_t flags,
                  usb::MsgType expected_reply,
                  usb::ProtocolFrame& out_reply,
                  DWORD timeout_ms = 250);

    bool ReadQuantity(uint8_t cmd_subtype, uint16_t channel, double aux,
                      core::QuantityType qty, core::MeasurementSample& out_sample);

    mutable std::mutex io_mutex_;
    usb::SerialTransport serial_;
    usb::WinUsbTransport winusb_;
    bool use_winusb_ = false;
    std::atomic<bool> connected_{false};
    std::atomic<uint16_t> seq_{1};

    PodIdentity cached_identity_;
    usb::StreamFrameExtractor extractor_;
    std::string last_error_;
    std::string last_safety_trip_;
};

} // namespace mahdi::hal::pod
