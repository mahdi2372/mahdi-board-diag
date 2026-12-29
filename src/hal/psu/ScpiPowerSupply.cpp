#include "hal/psu/ScpiPowerSupply.hpp"
#include "core/Logger.hpp"

#include <cstdio>
#include <cstdlib>

namespace mahdi::hal::psu {

ScpiPowerSupply::ScpiPowerSupply(std::vector<app::ScpiProfile> profiles)
    : profiles_(std::move(profiles)) {
    if (!profiles_.empty()) {
        active_profile_ = profiles_.front();
    }
}

ScpiPowerSupply::~ScpiPowerSupply() {
    Disconnect();
}

std::string ScpiPowerSupply::FormatValCmd(const std::string& tmpl, double val) const {
    char buf[64]{};
    // Support "{:.3f}" or "{:.2f}" templates from config/scpi_profiles.json
    const auto pos = tmpl.find('{');
    if (pos == std::string::npos) {
        snprintf(buf, sizeof(buf), "%s %.3f", tmpl.c_str(), val);
        return buf;
    }
    const auto end_pos = tmpl.find('}', pos);
    const std::string prefix = tmpl.substr(0, pos);
    const std::string suffix = (end_pos != std::string::npos) ? tmpl.substr(end_pos + 1) : "";
    const bool two_dec = tmpl.find(".2f") != std::string::npos;
    snprintf(buf, sizeof(buf), two_dec ? "%s%.2f%s" : "%s%.3f%s", prefix.c_str(), val, suffix.c_str());
    return buf;
}

bool ScpiPowerSupply::Connect(const std::string& com_port, int baud_rate, const std::string& profile_name) {
    Disconnect();
    std::lock_guard<std::mutex> lock(mutex_);

    for (const auto& p : profiles_) {
        if (p.name == profile_name) {
            active_profile_ = p;
            break;
        }
    }

    const int effective_baud = baud_rate > 0 ? baud_rate : active_profile_.baud;
    if (!serial_.Open(com_port, effective_baud)) {
        last_error_ = serial_.LastError();
        return false;
    }

    std::string reply;
    if (!serial_.WriteLine(active_profile_.idn_cmd) || !serial_.ReadLine(reply, 500) || reply.empty()) {
        last_error_ = "No SCPI *IDN? response from " + com_port;
        serial_.Close();
        return false;
    }

    idn_string_ = reply;
    // Always force output OFF on initial connection for safety
    serial_.WriteLine(active_profile_.outp_off);
    output_enabled_ = false;
    connected_.store(true);
    core::Logger::Instance().Log(core::LogLevel::Info, "SCPI_PSU",
        "Connected to SCPI PSU on " + com_port + ": " + idn_string_);
    return true;
}

void ScpiPowerSupply::Disconnect() {
    std::lock_guard<std::mutex> lock(mutex_);
    if (connected_.load() && serial_.IsOpen()) {
        serial_.WriteLine(active_profile_.outp_off);
    }
    connected_.store(false);
    output_enabled_ = false;
    serial_.Close();
    idn_string_.clear();
}

bool ScpiPowerSupply::IsConnected() const {
    return connected_.load();
}

std::string ScpiPowerSupply::Identification() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return idn_string_;
}

bool ScpiPowerSupply::ConfigureOutput(double voltage_v, double current_limit_a) {
    std::lock_guard<std::mutex> lock(mutex_);
    if (!connected_.load()) {
        last_error_ = "SCPI PSU not connected.";
        return false;
    }
    const std::string vcmd = FormatValCmd(active_profile_.set_volt_fmt, voltage_v);
    const std::string icmd = FormatValCmd(active_profile_.set_curr_fmt, current_limit_a);
    if (!serial_.WriteLine(vcmd) || !serial_.WriteLine(icmd)) {
        last_error_ = serial_.LastError();
        return false;
    }
    setpoint_v_ = voltage_v;
    current_lim_a_ = current_limit_a;
    return true;
}

bool ScpiPowerSupply::SetOutputEnabled(bool enable) {
    std::lock_guard<std::mutex> lock(mutex_);
    if (!connected_.load()) {
        last_error_ = "SCPI PSU not connected.";
        return false;
    }
    const std::string& cmd = enable ? active_profile_.outp_on : active_profile_.outp_off;
    if (!serial_.WriteLine(cmd)) {
        last_error_ = serial_.LastError();
        return false;
    }
    output_enabled_ = enable;
    core::Logger::Instance().Log(core::LogLevel::Safety, "SCPI_PSU",
        enable ? "SCPI PSU output ENABLED" : "SCPI PSU output DISABLED");
    return true;
}

bool ScpiPowerSupply::PollTelemetry(PsuTelemetry& out_telemetry) {
    std::lock_guard<std::mutex> lock(mutex_);
    out_telemetry = PsuTelemetry{};
    if (!connected_.load()) {
        return false;
    }
    std::string vstr, istr;
    if (!serial_.WriteLine(active_profile_.meas_volt_cmd) || !serial_.ReadLine(vstr, 250)) {
        last_error_ = "Failed reading SCPI voltage.";
        return false;
    }
    if (!serial_.WriteLine(active_profile_.meas_curr_cmd) || !serial_.ReadLine(istr, 250)) {
        last_error_ = "Failed reading SCPI current.";
        return false;
    }

    char* vend = nullptr;
    char* iend = nullptr;
    const double mv = std::strtod(vstr.c_str(), &vend);
    const double mi = std::strtod(istr.c_str(), &iend);
    if (vend == vstr.c_str() || iend == istr.c_str()) {
        last_error_ = "Unparseable SCPI telemetry reply.";
        return false;
    }

    out_telemetry.valid = true;
    out_telemetry.output_enabled = output_enabled_;
    out_telemetry.measured_voltage_v = mv;
    out_telemetry.measured_current_a = mi;
    out_telemetry.setpoint_voltage_v = setpoint_v_;
    out_telemetry.current_limit_a = current_lim_a_;
    return true;
}

bool ScpiPowerSupply::SendRawCommand(const std::string& cmd, std::string& out_reply) {
    std::lock_guard<std::mutex> lock(mutex_);
    out_reply.clear();
    if (!connected_.load()) {
        last_error_ = "SCPI PSU not connected.";
        return false;
    }
    if (!serial_.WriteLine(cmd)) {
        last_error_ = serial_.LastError();
        return false;
    }
    if (cmd.find('?') != std::string::npos) {
        serial_.ReadLine(out_reply, 400);
    }
    return true;
}

std::string ScpiPowerSupply::LastError() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return last_error_;
}

} // namespace mahdi::hal::psu
