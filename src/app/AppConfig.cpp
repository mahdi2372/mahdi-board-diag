#include "app/AppConfig.hpp"

#include <ShlObj.h>
#include <Windows.h>
#include <fstream>
#include <nlohmann/json.hpp>

namespace mahdi::app {

namespace {
std::filesystem::path ResolveLocalAppDataDir() {
    PWSTR raw_path = nullptr;
    std::filesystem::path result;
    if (SUCCEEDED(SHGetKnownFolderPath(FOLDERID_LocalAppData, 0, nullptr, &raw_path)) && raw_path) {
        result = std::filesystem::path(raw_path) / "MahdiBoardDiag";
        CoTaskMemFree(raw_path);
    } else {
        result = std::filesystem::current_path() / "MahdiBoardDiagData";
    }
    return result;
}
} // namespace

bool AppConfig::LoadFromExeDir(const std::filesystem::path& exe_dir) {
    exe_dir_ = exe_dir;

    const auto config_dir = exe_dir_ / "config";
    const auto default_cfg_path = config_dir / "default_settings.json";
    const auto safety_cfg_path = config_dir / "safety_limits.json";
    const auto scpi_cfg_path = config_dir / "scpi_profiles.json";

    // Check portable override flag next to EXE
    if (std::filesystem::exists(exe_dir_ / "portable.flag")) {
        settings_.portable_mode = true;
    }

    if (std::filesystem::exists(default_cfg_path)) {
        std::ifstream f(default_cfg_path);
        if (f.is_open()) {
            nlohmann::json j;
            try {
                f >> j;
                settings_.ui_scale = j.value("ui_scale", settings_.ui_scale);
                settings_.prefer_directml = j.value("prefer_directml", settings_.prefer_directml);
                settings_.portable_mode = settings_.portable_mode || j.value("portable_mode", false);
                settings_.database_path = j.value("database_path", settings_.database_path);
                settings_.onnx_model_path = j.value("onnx_model_path", settings_.onnx_model_path);
                settings_.onnx_model_sha256 = j.value("onnx_model_sha256", settings_.onnx_model_sha256);
                settings_.default_diode_current_ma = j.value("default_diode_current_ma", settings_.default_diode_current_ma);
                settings_.thermal_emissivity = j.value("thermal_emissivity", settings_.thermal_emissivity);
                settings_.thermal_ambient_c = j.value("thermal_ambient_c", settings_.thermal_ambient_c);
                settings_.auto_connect_scpi_baud = j.value("auto_connect_scpi_baud", settings_.auto_connect_scpi_baud);
                settings_.technician_default_name = j.value("technician_default_name", settings_.technician_default_name);
            } catch (...) {
            }
        }
    }

    data_root_ = settings_.portable_mode ? (exe_dir_ / "data") : ResolveLocalAppDataDir();
    std::error_code ec;
    std::filesystem::create_directories(data_root_, ec);
    std::filesystem::create_directories(ReportsDir(), ec);
    std::filesystem::create_directories(CapturesDir(), ec);
    std::filesystem::create_directories(LogsDir(), ec);

    user_settings_path_ = data_root_ / "user_settings.json";
    if (std::filesystem::exists(user_settings_path_)) {
        std::ifstream uf(user_settings_path_);
        if (uf.is_open()) {
            try {
                nlohmann::json j;
                uf >> j;
                settings_.ui_scale = j.value("ui_scale", settings_.ui_scale);
                settings_.prefer_directml = j.value("prefer_directml", settings_.prefer_directml);
                settings_.database_path = j.value("database_path", settings_.database_path);
                settings_.onnx_model_path = j.value("onnx_model_path", settings_.onnx_model_path);
                settings_.onnx_model_sha256 = j.value("onnx_model_sha256", settings_.onnx_model_sha256);
                settings_.default_diode_current_ma = j.value("default_diode_current_ma", settings_.default_diode_current_ma);
                settings_.thermal_emissivity = j.value("thermal_emissivity", settings_.thermal_emissivity);
                settings_.thermal_ambient_c = j.value("thermal_ambient_c", settings_.thermal_ambient_c);
                settings_.auto_connect_scpi_baud = j.value("auto_connect_scpi_baud", settings_.auto_connect_scpi_baud);
                settings_.technician_default_name = j.value("technician_default_name", settings_.technician_default_name);
            } catch (...) {
            }
        }
    }

    if (std::filesystem::exists(safety_cfg_path)) {
        std::ifstream sf(safety_cfg_path);
        if (sf.is_open()) {
            try {
                nlohmann::json j;
                sf >> j;
                safety_limits_.cold_test_max_open_voltage_v = j.value("cold_test_max_open_voltage_v", safety_limits_.cold_test_max_open_voltage_v);
                safety_limits_.cold_short_threshold_vbat_ohm = j.value("cold_short_threshold_vbat_ohm", safety_limits_.cold_short_threshold_vbat_ohm);
                safety_limits_.cold_short_threshold_vph_ohm = j.value("cold_short_threshold_vph_ohm", safety_limits_.cold_short_threshold_vph_ohm);
                safety_limits_.vbat_hard_ovp_v = j.value("vbat_hard_ovp_v", safety_limits_.vbat_hard_ovp_v);
                safety_limits_.vbat_default_inject_v = j.value("vbat_default_inject_v", safety_limits_.vbat_default_inject_v);
                safety_limits_.vbat_default_current_limit_a = j.value("vbat_default_current_limit_a", safety_limits_.vbat_default_current_limit_a);
                safety_limits_.thermal_tracer_max_v = j.value("thermal_tracer_max_v", safety_limits_.thermal_tracer_max_v);
                safety_limits_.thermal_tracer_max_a = j.value("thermal_tracer_max_a", safety_limits_.thermal_tracer_max_a);
                safety_limits_.thermal_emergency_cutoff_c = j.value("thermal_emergency_cutoff_c", safety_limits_.thermal_emergency_cutoff_c);
                safety_limits_.heartbeat_timeout_ms = j.value("heartbeat_timeout_ms", safety_limits_.heartbeat_timeout_ms);
                safety_limits_.calibration_max_age_days = j.value("calibration_max_age_days", safety_limits_.calibration_max_age_days);
            } catch (...) {
            }
        }
    }

    scpi_profiles_.clear();
    if (std::filesystem::exists(scpi_cfg_path)) {
        std::ifstream pf(scpi_cfg_path);
        if (pf.is_open()) {
            try {
                nlohmann::json j;
                pf >> j;
                if (j.contains("profiles") && j["profiles"].is_array()) {
                    for (const auto& item : j["profiles"]) {
                        ScpiProfile p;
                        p.name = item.value("name", "Generic SCPI");
                        p.baud = item.value("baud", 115200);
                        p.idn_cmd = item.value("idn_cmd", "*IDN?");
                        p.set_volt_fmt = item.value("set_volt_fmt", "VOLT {:.3f}");
                        p.set_curr_fmt = item.value("set_curr_fmt", "CURR {:.3f}");
                        p.outp_on = item.value("outp_on", "OUTP ON");
                        p.outp_off = item.value("outp_off", "OUTP OFF");
                        p.meas_volt_cmd = item.value("meas_volt_cmd", "MEAS:VOLT?");
                        p.meas_curr_cmd = item.value("meas_curr_cmd", "MEAS:CURR?");
                        scpi_profiles_.push_back(std::move(p));
                    }
                }
            } catch (...) {
            }
        }
    }
    if (scpi_profiles_.empty()) {
        scpi_profiles_.push_back(ScpiProfile{});
    }
    return true;
}

bool AppConfig::SaveUserSettings() const {
    if (user_settings_path_.empty()) {
        return false;
    }
    nlohmann::json j;
    j["ui_scale"] = settings_.ui_scale;
    j["prefer_directml"] = settings_.prefer_directml;
    j["database_path"] = settings_.database_path;
    j["onnx_model_path"] = settings_.onnx_model_path;
    j["onnx_model_sha256"] = settings_.onnx_model_sha256;
    j["default_diode_current_ma"] = settings_.default_diode_current_ma;
    j["thermal_emissivity"] = settings_.thermal_emissivity;
    j["thermal_ambient_c"] = settings_.thermal_ambient_c;
    j["auto_connect_scpi_baud"] = settings_.auto_connect_scpi_baud;
    j["technician_default_name"] = settings_.technician_default_name;

    std::ofstream out(user_settings_path_, std::ios::trunc);
    if (!out.is_open()) {
        return false;
    }
    out << j.dump(2);
    return out.good();
}

std::filesystem::path AppConfig::ResolvedDbPath() const {
    if (!settings_.database_path.empty()) {
        return std::filesystem::path(settings_.database_path);
    }
    return data_root_ / "mahdi_diag.db";
}

} // namespace mahdi::app
