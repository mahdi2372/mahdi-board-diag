#pragma once

#include "app/AppConfig.hpp"
#include "core/EpistemicTypes.hpp"
#include "core/SafetyStateMachine.hpp"
#include "db/DatabaseManager.hpp"
#include "db/DeviceRepository.hpp"
#include "db/SessionRepository.hpp"
#include "engines/CalibrationEngine.hpp"
#include "engines/ComponentTestEngine.hpp"
#include "engines/FaultDetectionEngine.hpp"
#include "engines/MeasurementEngine.hpp"
#include "engines/PowerFlowEngine.hpp"
#include "hal/cameras/MfMicroscopeCapture.hpp"
#include "hal/cameras/ThermalFrameCapture.hpp"
#include "hal/pod/MahdiPodV1Driver.hpp"
#include "hal/psu/ScpiPowerSupply.hpp"
#include "vision/BoardRegistration.hpp"
#include "vision/ComponentDetector.hpp"
#include "vision/ImageIo.hpp"
#include "vision/OnnxEngine.hpp"
#include "vision/SchematicBuilder.hpp"

#include <atomic>
#include <filesystem>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

namespace mahdi::core {

class DiagnosticSession {
public:
    explicit DiagnosticSession(app::AppConfig& config);
    ~DiagnosticSession();

    bool Initialize();
    void Shutdown();

    // Hardware control
    bool ConnectPod(const std::string& port_or_path, std::string& out_msg);
    void DisconnectPod();
    bool ConnectPsu(const std::string& com_port, int baud, const std::string& profile, std::string& out_msg);
    void DisconnectPsu();
    bool OpenMicroscope(const std::string& sym_link);
    void CloseMicroscope();
    bool OpenThermalCamera(const std::string& sym_link);
    void CloseThermalCamera();

    void EmergencyStopAll(const std::string& reason);

    // Active device / revision selection
    bool SelectBoardRevision(int64_t model_id, int64_t board_rev_id);
    bool EnsureActiveDbSession();
    void RefreshRevisionData();

    // Safe initial cold check + power arming
    bool RunColdPrimaryShortCheck(double& out_vbat_ohm, std::string& out_msg);
    bool ArmPowerOutput(double voltage_v, double current_a, bool thermal_tracer_override, std::string& out_msg);
    void DisarmPowerOutput();

    // Diagnostic analysis & AI
    void RunFaultAnalysis();
    bool RunComponentTest(engines::ComponentTestModule mod,
                          bool in_circuit,
                          uint16_t channel,
                          double nominal,
                          double tol_pct,
                          bool has_ref,
                          engines::ComponentTestResult& out_res);

    bool LoadBoardImageFromFile(const std::filesystem::path& path, const std::string& side, std::string& out_err);
    bool RunAiComponentDetection(float conf_thresh, std::string& out_err);

    // Accessors
    app::AppConfig& Config() { return config_; }
    db::DatabaseManager& Db() { return db_; }
    db::DeviceRepository& Devices() { return *device_repo_; }
    db::SessionRepository& Sessions() { return *session_repo_; }
    SafetyStateMachine& Safety() { return safety_; }
    engines::MeasurementEngine& Measurements() { return measurements_; }
    engines::PowerFlowEngine& PowerFlow() { return power_flow_; }
    engines::ComponentTestEngine& ComponentTester() { return comp_tester_; }
    vision::OnnxEngine& Onnx() { return onnx_; }
    vision::SchematicBuilder& Schematic() { return schematic_; }

    hal::pod::MahdiPodV1Driver& Pod() { return pod_; }
    hal::psu::ScpiPowerSupply& Psu() { return *psu_; }
    hal::cameras::MfMicroscopeCapture& Microscope() { return microscope_; }
    hal::cameras::ThermalFrameCapture& Thermal() { return thermal_; }

    hal::PodIdentity PodId() const;
    int64_t ActiveModelId() const { return active_model_id_; }
    int64_t ActiveBoardRevId() const { return active_rev_id_; }
    int64_t ActiveDbSessionId() const { return active_session_db_id_; }
    std::string ActiveDeviceDisplay() const;
    std::string ActiveBoardRevDisplay() const;

    bool IsBoardMounted() const { return board_mounted_; }
    void SetBoardMounted(bool v) { board_mounted_ = v; }
    bool IsFixtureVerified() const { return fixture_verified_; }
    void SetFixtureVerified(bool v) { fixture_verified_ = v; }
    bool ColdShortPassed() const { return cold_short_passed_; }

    // Thread-safe snapshots of media & analysis data
    bool CopyLatestMicroscopeFrame(hal::RgbaFrame& out_frame) const;
    bool CopyLatestThermalFrame(hal::ThermalMatrixFrame& out_frame) const;
    vision::ImageBuffer ActiveBoardTopImage() const;
    std::vector<vision::DetectedSmdComponent> AiDetections() const;
    std::vector<DiagnosticFinding> Findings() const;
    std::vector<db::PowerRailRecord> ActiveRails() const;
    std::vector<db::ComponentRecord> ActiveComponents() const;
    std::vector<db::ReferenceMeasurementRecord> ActiveReferences() const;

    std::string TechnicianName() const;
    void SetTechnicianName(const std::string& name);
    std::string CustomerRef() const;
    void SetCustomerRef(const std::string& ref);
    std::string ReportedSymptom() const;
    void SetReportedSymptom(const std::string& symp);

private:
    void TelemetryLoop();

    app::AppConfig& config_;
    db::DatabaseManager db_;
    std::unique_ptr<db::DeviceRepository> device_repo_;
    std::unique_ptr<db::SessionRepository> session_repo_;

    SafetyStateMachine safety_;
    engines::MeasurementEngine measurements_;
    engines::PowerFlowEngine power_flow_;
    engines::ComponentTestEngine comp_tester_;
    vision::OnnxEngine onnx_;
    vision::SchematicBuilder schematic_;

    hal::pod::MahdiPodV1Driver pod_;
    std::unique_ptr<hal::psu::ScpiPowerSupply> psu_;
    hal::cameras::MfMicroscopeCapture microscope_;
    hal::cameras::ThermalFrameCapture thermal_;

    mutable std::mutex state_mutex_;
    hal::PodIdentity pod_identity_;
    int64_t active_model_id_ = 0;
    int64_t active_rev_id_ = 0;
    int64_t active_cal_db_id_ = 0;
    int64_t active_session_db_id_ = 0;
    std::string active_device_display_ = "No Device Selected";
    std::string active_rev_display_ = "None";

    bool board_mounted_ = false;
    bool fixture_verified_ = false;
    bool cold_short_passed_ = false;

    std::string technician_name_;
    std::string customer_ref_;
    std::string reported_symptom_;

    hal::RgbaFrame latest_scope_frame_;
    hal::ThermalMatrixFrame latest_thermal_frame_;
    vision::ImageBuffer board_top_img_;
    std::vector<vision::DetectedSmdComponent> ai_detections_;
    std::vector<DiagnosticFinding> findings_;
    std::vector<db::PowerRailRecord> active_rails_;
    std::vector<db::ComponentRecord> active_components_;
    std::vector<db::ReferenceMeasurementRecord> active_references_;

    std::atomic<bool> running_{false};
    std::thread worker_thread_;
};

} // namespace mahdi::core
