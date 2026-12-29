#pragma once

#include <string>

namespace mahdi::hal {

struct PsuTelemetry {
    bool valid = false;
    bool output_enabled = false;
    double measured_voltage_v = 0.0;
    double measured_current_a = 0.0;
    double setpoint_voltage_v = 0.0;
    double current_limit_a = 0.0;
};

class IPowerSupply {
public:
    virtual ~IPowerSupply() = default;

    virtual bool Connect(const std::string& com_port, int baud_rate, const std::string& profile_name) = 0;
    virtual void Disconnect() = 0;
    virtual bool IsConnected() const = 0;

    virtual std::string Identification() const = 0;
    virtual bool ConfigureOutput(double voltage_v, double current_limit_a) = 0;
    virtual bool SetOutputEnabled(bool enable) = 0;
    virtual bool PollTelemetry(PsuTelemetry& out_telemetry) = 0;
    virtual bool SendRawCommand(const std::string& cmd, std::string& out_reply) = 0;
    virtual std::string LastError() const = 0;
};

} // namespace mahdi::hal
