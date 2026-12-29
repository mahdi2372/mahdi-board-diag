#pragma once

#include "app/AppConfig.hpp"
#include "hal/IPowerSupply.hpp"
#include "hal/usb/SerialTransport.hpp"
#include <atomic>
#include <mutex>
#include <vector>

namespace mahdi::hal::psu {

class ScpiPowerSupply final : public IPowerSupply {
public:
    explicit ScpiPowerSupply(std::vector<app::ScpiProfile> profiles);
    ~ScpiPowerSupply() override;

    bool Connect(const std::string& com_port, int baud_rate, const std::string& profile_name) override;
    void Disconnect() override;
    bool IsConnected() const override;

    std::string Identification() const override;
    bool ConfigureOutput(double voltage_v, double current_limit_a) override;
    bool SetOutputEnabled(bool enable) override;
    bool PollTelemetry(PsuTelemetry& out_telemetry) override;
    bool SendRawCommand(const std::string& cmd, std::string& out_reply) override;
    std::string LastError() const override;

private:
    std::string FormatValCmd(const std::string& tmpl, double val) const;

    mutable std::mutex mutex_;
    std::vector<app::ScpiProfile> profiles_;
    app::ScpiProfile active_profile_;
    usb::SerialTransport serial_;
    std::atomic<bool> connected_{false};
    bool output_enabled_ = false;
    double setpoint_v_ = 0.0;
    double current_lim_a_ = 0.0;
    std::string idn_string_;
    std::string last_error_;
};

} // namespace mahdi::hal::psu
