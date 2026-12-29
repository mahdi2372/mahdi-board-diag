#pragma once

#include <filesystem>
#include <string>
#include <vector>

namespace mahdi::app {

struct SafetyLimitsConfig {
    double cold_test_max_open_voltage_v = 0.45;
    double cold_short_threshold_vbat_ohm = 15.0;
    double cold_short_threshold_vph_ohm = 15.0;
    double vbat_hard_ovp_v = 4.55;
    double vbat_default_inject_v = 3.85;
    double vbat_default_current_limit_a = 1.50;
    double thermal_tracer_max_v = 1.00;
    double thermal_tracer_max_a = 2.00;
    double thermal_emergency_cutoff_c = 95.0;
    int heartbeat_timeout_ms = 750;
    int calibration_max_age_days = 180;
};

struct ScpiProfile {
    std::string name;
    int baud = 115200;
    std::string idn_cmd = "*IDN?";
    std::string set_volt_fmt = "VOLT {:.3f}";
    std::string set_curr_fmt = "CURR {:.3f}";
    std::string outp_on = "OUTP ON";
    std::string outp_off = "OUTP OFF";
    std::string meas_volt_cmd = "MEAS:VOLT?";
    std::string meas_curr_cmd = "MEAS:CURR?";
};

struct AppSettings {
    float ui_scale = 1.0f;
    bool prefer_directml = true;
    bool portable_mode = false;
    std::string database_path;
    std::string onnx_model_path;
    std::string onnx_model_sha256;
    double default_diode_current_ma = 1.0;
    double thermal_emissivity = 0.92;
    double thermal_ambient_c = 25.0;
    int auto_connect_scpi_baud = 115200;
    std::string technician_default_name = "Lab Technician";
};

class AppConfig {
public:
    bool LoadFromExeDir(const std::filesystem::path& exe_dir);
    bool SaveUserSettings() const;

    const AppSettings& Settings() const { return settings_; }
    AppSettings& MutableSettings() { return settings_; }
    const SafetyLimitsConfig& SafetyLimits() const { return safety_limits_; }
    const std::vector<ScpiProfile>& ScpiProfiles() const { return scpi_profiles_; }

    std::filesystem::path DataRoot() const { return data_root_; }
    std::filesystem::path ResolvedDbPath() const;
    std::filesystem::path ReportsDir() const { return data_root_ / "reports"; }
    std::filesystem::path CapturesDir() const { return data_root_ / "captures"; }
    std::filesystem::path LogsDir() const { return data_root_ / "logs"; }

private:
    std::filesystem::path exe_dir_;
    std::filesystem::path data_root_;
    std::filesystem::path user_settings_path_;
    AppSettings settings_;
    SafetyLimitsConfig safety_limits_;
    std::vector<ScpiProfile> scpi_profiles_;
};

} // namespace mahdi::app
