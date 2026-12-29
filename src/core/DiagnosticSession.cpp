#include "core/DiagnosticSession.hpp"
#include "core/Logger.hpp"

#include <Windows.h>
#include <objbase.h>
#include <chrono>
#include <cstdio>

namespace mahdi::core {

namespace {
uint64_t SteadyMicros() {
    return static_cast<uint64_t>(
        std::chrono::duration_cast<std::chrono::microseconds>(
            std::chrono::steady_clock::now().time_since_epoch()).count());
}

std::string MakeUuidLite() {
    const auto now = std::chrono::system_clock::now().time_since_epoch().count();
    char buf[48]{};
    snprintf(buf, sizeof(buf), "SES-%llX", static_cast<unsigned long long>(now));
    return buf;
}
} // namespace

DiagnosticSession::DiagnosticSession(app::AppConfig& config)
    : config_(config),
      psu_(std::make_unique<hal::psu::ScpiPowerSupply>(config.ScpiProfiles())),
      technician_name_(config.Settings().technician_default_name) {}

DiagnosticSession::~DiagnosticSession() {
    Shutdown();
}

bool DiagnosticSession::Initialize() {
    if (!db_.Open(config_.ResolvedDbPath())) {
        Logger::Instance().Log(LogLevel::Error, "Session", "DB open failed: " + db_.LastError());
        return false;
    }
    device_repo_ = std::make_unique<db::DeviceRepository>(db_);
    session_repo_ = std::make_unique<db::SessionRepository>(db_);

    if (!config_.Settings().onnx_model_path.empty()) {
        onnx_.LoadModel(config_.Settings().onnx_model_path,
                        config_.Settings().prefer_directml,
                        config_.Settings().onnx_model_sha256);
    }

    power_flow_.RebuildFromRevision({}, {});
    running_.store(true);
    worker_thread_ = std::thread(&DiagnosticSession::TelemetryLoop, this);
    return true;
}

void DiagnosticSession::Shutdown() {
    running_.store(false);
    if (worker_thread_.joinable()) {
        worker_thread_.join();
    }
    DisarmPowerOutput();
    CloseMicroscope();
    CloseThermalCamera();
    DisconnectPsu();
    DisconnectPod();
    if (active_session_db_id_ > 0 && session_repo_) {
        session_repo_->CompleteSession(active_session_db_id_);
    }
    db_.Close();
}

bool DiagnosticSession::ConnectPod(const std::string& port_or_path, std::string& out_msg) {
    if (!pod_.Connect(port_or_path)) {
        out_msg = pod_.LastError();
        return false;
    }
    hal::PodIdentity id;
    if (!pod_.QueryIdentity(id)) {
        out_msg = "Connected port, but Pod identity handshake failed: " + pod_.LastError();
        pod_.Disconnect();
        return false;
    }
    {
        std::lock_guard<std::mutex> lock(state_mutex_);
        pod_identity_ = id;
    }
    const auto cal_rec = engines::CalibrationEngine::BuildRecordFromIdentity(
        id, config_.Settings().thermal_ambient_c);
    if (session_repo_) {
        active_cal_db_id_ = session_repo_->RecordCalibration(cal_rec);
    }
    auto tr = safety_.OnHardwareConnected(true, id.calibration_valid && id.hardware_estop_ok);
    out_msg = tr.reason + " UID=" + id.hardware_uid + " FW=" + id.firmware_version;
    return true;
}

void DiagnosticSession::DisconnectPod() {
    if (pod_.IsConnected()) {
        pod_.ConfigurePowerStage({0.0, 0.0, 4.55, false});
        pod_.Disconnect();
    }
    safety_.OnHardwareDisconnected();
    std::lock_guard<std::mutex> lock(state_mutex_);
    pod_identity_ = hal::PodIdentity{};
}

bool DiagnosticSession::ConnectPsu(const std::string& com_port, int baud, const std::string& profile, std::string& out_msg) {
    if (!psu_->Connect(com_port, baud, profile)) {
        out_msg = psu_->LastError();
        return false;
    }
    out_msg = "Connected SCPI PSU: " + psu_->Identification();
    return true;
}

void DiagnosticSession::DisconnectPsu() {
    if (psu_ && psu_->IsConnected()) {
        psu_->Disconnect();
    }
}

bool DiagnosticSession::OpenMicroscope(const std::string& sym_link) {
    return microscope_.Open(sym_link);
}

void DiagnosticSession::CloseMicroscope() {
    microscope_.Close();
}

bool DiagnosticSession::OpenThermalCamera(const std::string& sym_link) {
    thermal_.SetRadiometricCalibration(
        hal::RadiometricMode::DeciKelvinY16,
        config_.Settings().thermal_emissivity,
        config_.Settings().thermal_ambient_c);
    return thermal_.Open(sym_link);
}

void DiagnosticSession::CloseThermalCamera() {
    thermal_.Close();
}

void DiagnosticSession::EmergencyStopAll(const std::string& reason) {
    if (pod_.IsConnected()) {
        pod_.TriggerEmergencyStop();
    }
    if (psu_ && psu_->IsConnected()) {
        psu_->SetOutputEnabled(false);
    }
    safety_.TripFault(reason);
    if (active_session_db_id_ > 0 && session_repo_) {
        session_repo_->IncrementSafetyEvents(active_session_db_id_);
    }
}

bool DiagnosticSession::SelectBoardRevision(int64_t model_id, int64_t board_rev_id) {
    if (!device_repo_) return false;
    std::string dev_label = "Model #" + std::to_string(model_id);
    std::string rev_label = "Rev #" + std::to_string(board_rev_id);

    auto models = device_repo_->SearchModels("");
    for (const auto& m : models) {
        if (m.id == model_id) {
            dev_label = m.manufacturer_name + " " + m.marketing_name + " (" + m.model_code + ")";
            break;
        }
    }
    auto revs = device_repo_->ListRevisionsForModel(model_id);
    for (const auto& r : revs) {
        if (r.id == board_rev_id) {
            rev_label = r.revision_code;
            break;
        }
    }

    {
        std::lock_guard<std::mutex> lock(state_mutex_);
        active_model_id_ = model_id;
        active_rev_id_ = board_rev_id;
        active_device_display_ = dev_label;
        active_rev_display_ = rev_label;
        cold_short_passed_ = false;
    }

    RefreshRevisionData();
    EnsureActiveDbSession();
    return true;
}

bool DiagnosticSession::EnsureActiveDbSession() {
    if (!session_repo_) return false;
    if (active_session_db_id_ > 0) return true;
    db::DiagnosticSessionRecord s;
    s.session_uuid = MakeUuidLite();
    s.board_rev_id = active_rev_id_;
    s.calibration_id = active_cal_db_id_;
    s.technician_name = technician_name_;
    s.customer_ref = customer_ref_;
    s.reported_symptom = reported_symptom_;
    s.test_mode = fixture_verified_ ? "AUTO_FIXTURE" : "MANUAL_ASSISTED";
    active_session_db_id_ = session_repo_->CreateSession(s);
    return active_session_db_id_ > 0;
}

void DiagnosticSession::RefreshRevisionData() {
    if (!device_repo_ || active_rev_id_ <= 0) return;
    auto rails = device_repo_->ListRailsForRevision(active_rev_id_);
    auto comps = device_repo_->ListComponentsForRevision(active_rev_id_);
    auto pins = device_repo_->ListPinsForRevision(active_rev_id_);
    auto nets = device_repo_->ListNetsForRevision(active_rev_id_);
    auto refs = device_repo_->ListReferenceMeasurements(active_rev_id_);
    auto imgs = device_repo_->ListImagesForRevision(active_rev_id_);

    power_flow_.RebuildFromRevision(rails, refs);
    schematic_.BuildFromBoardData(comps, pins, nets);

    vision::ImageBuffer top_img;
    for (const auto& im : imgs) {
        if (im.side == "TOP" || im.side == "SHIELD_REMOVED_TOP") {
            std::string err;
            if (vision::ImageIo::LoadImageFile(im.image_rel_path, top_img, err)) {
                break;
            }
        }
    }

    std::lock_guard<std::mutex> lock(state_mutex_);
    active_rails_ = std::move(rails);
    active_components_ = std::move(comps);
    active_references_ = std::move(refs);
    if (top_img.Valid()) {
        board_top_img_ = std::move(top_img);
    }
}

bool DiagnosticSession::RunColdPrimaryShortCheck(double& out_vbat_ohm, std::string& out_msg) {
    out_vbat_ohm = 0.0;
    SafetyInterlockInput in;
    in.hardware_connected = pod_.IsConnected();
    in.board_mounted = board_mounted_;
    in.fixture_verified = fixture_verified_;
    auto tr = safety_.EnterColdTest(in);
    if (!tr.allowed) {
        out_msg = tr.reason;
        return false;
    }

    if (!pod_.SetMeasurementMode(hal::PodMode::ColdResistance4W)) {
        out_msg = "Failed entering 4-wire cold test mode: " + pod_.LastError();
        return false;
    }

    MeasurementSample s{};
    if (!pod_.ReadResistance4W(0, s)) {
        out_msg = "Cold impedance read failed: " + pod_.LastError();
        return false;
    }
    measurements_.PushSingleSample(s);
    if (EnsureActiveDbSession() && session_repo_) {
        db::MeasuredSampleDbRecord rec;
        rec.session_id = active_session_db_id_;
        rec.quantity_type = QuantityCode(s.quantity);
        rec.measured_value = s.value;
        rec.uncertainty_abs = s.uncertainty_abs;
        rec.unit = QuantityUnit(s.quantity);
        rec.range_used = s.range_label;
        rec.instrument_uid = s.instrument_uid;
        rec.cal_valid = s.calibration_valid;
        session_repo_->InsertMeasuredSample(rec);
    }

    out_vbat_ohm = s.value;
    const double min_safe = config_.SafetyLimits().cold_short_threshold_vbat_ohm;
    if (!s.is_open_limit && s.value < min_safe) {
        cold_short_passed_ = false;
        out_msg = "SHORT ALERT: Primary rail measured " + std::to_string(s.value) +
                  " Ohm (< " + std::to_string(min_safe) + " Ohm threshold). Normal power blocked.";
        return false;
    }

    cold_short_passed_ = true;
    power_flow_.ApplyRailResistance("VBAT", s.value);
    out_msg = "Cold primary rail check PASSED (" +
              (s.is_open_limit ? std::string("OL / High-Z") : std::to_string(s.value) + " Ohm") + ").";
    return true;
}

bool DiagnosticSession::ArmPowerOutput(double voltage_v, double current_a, bool thermal_tracer_override, std::string& out_msg) {
    SafetyInterlockInput in;
    in.hardware_connected = pod_.IsConnected() || (psu_ && psu_->IsConnected());
    in.board_mounted = board_mounted_;
    in.fixture_verified = fixture_verified_;
    in.cold_short_check_passed = cold_short_passed_;
    in.thermal_tracer_override_acknowledged = thermal_tracer_override;
    in.requested_voltage_v = voltage_v;
    in.requested_current_limit_a = current_a;
    in.max_safe_vbat_v = config_.SafetyLimits().vbat_hard_ovp_v;
    in.thermal_tracer_max_v = config_.SafetyLimits().thermal_tracer_max_v;
    in.thermal_tracer_max_a = config_.SafetyLimits().thermal_tracer_max_a;

    auto tr = safety_.RequestHotArm(in);
    if (!tr.allowed) {
        out_msg = tr.reason;
        return false;
    }

    if (pod_.IsConnected()) {
        hal::PodPowerRequest pr;
        pr.voltage_v = voltage_v;
        pr.current_limit_a = current_a;
        pr.ovp_v = config_.SafetyLimits().vbat_hard_ovp_v;
        pr.enable = true;
        if (!pod_.ConfigurePowerStage(pr)) {
            safety_.DisarmToCold();
            out_msg = "Pod refused power arm: " + pod_.LastError();
            return false;
        }
    }
    if (psu_ && psu_->IsConnected()) {
        if (!psu_->ConfigureOutput(voltage_v, current_a) || !psu_->SetOutputEnabled(true)) {
            safety_.DisarmToCold();
            out_msg = "SCPI PSU arm failed: " + psu_->LastError();
            return false;
        }
    }
    out_msg = tr.reason;
    return true;
}

void DiagnosticSession::DisarmPowerOutput() {
    if (pod_.IsConnected()) {
        pod_.ConfigurePowerStage({0.0, 0.0, 4.55, false});
    }
    if (psu_ && psu_->IsConnected()) {
        psu_->SetOutputEnabled(false);
    }
    safety_.DisarmToCold();
}

void DiagnosticSession::RunFaultAnalysis() {
    engines::FaultAnalysisInput fin;
    {
        std::lock_guard<std::mutex> lock(state_mutex_);
        fin.rails = active_rails_;
        fin.references = active_references_;
    }
    if (device_repo_ && active_rev_id_ > 0) {
        fin.known_faults = device_repo_->ListKnownFaults(active_rev_id_);
    }
    if (session_repo_ && active_session_db_id_ > 0) {
        fin.measured_samples = session_repo_->ListMeasuredSamples(active_session_db_id_);
        fin.thermal_captures = session_repo_->ListThermalCaptures(active_session_db_id_);
    }

    auto res = engines::FaultDetectionEngine::Analyze(fin);
    if (session_repo_ && active_session_db_id_ > 0) {
        for (auto& f : res) {
            f.db_id = session_repo_->InsertFaultFinding(active_session_db_id_, f);
        }
    }
    std::lock_guard<std::mutex> lock(state_mutex_);
    findings_ = std::move(res);
}

bool DiagnosticSession::RunComponentTest(engines::ComponentTestModule mod,
                                         bool in_circuit,
                                         uint16_t channel,
                                         double nominal,
                                         double tol_pct,
                                         bool has_ref,
                                         engines::ComponentTestResult& out_res) {
    SafetyInterlockInput in;
    in.hardware_connected = pod_.IsConnected();
    in.board_mounted = board_mounted_;
    if (pod_.IsConnected()) {
        safety_.EnterColdTest(in);
    }
    out_res = comp_tester_.RunModuleTest(
        pod_.IsConnected() ? &pod_ : nullptr,
        mod, in_circuit, channel, nominal, tol_pct, has_ref,
        config_.Settings().default_diode_current_ma, 1000.0);

    for (const auto& s : out_res.samples) {
        measurements_.PushSingleSample(s);
        if (EnsureActiveDbSession() && session_repo_) {
            db::MeasuredSampleDbRecord rec;
            rec.session_id = active_session_db_id_;
            rec.quantity_type = QuantityCode(s.quantity);
            rec.measured_value = s.value;
            rec.uncertainty_abs = s.uncertainty_abs;
            rec.unit = QuantityUnit(s.quantity);
            rec.range_used = s.range_label;
            rec.instrument_uid = s.instrument_uid;
            rec.cal_valid = s.calibration_valid;
            session_repo_->InsertMeasuredSample(rec);
        }
    }
    return out_res.verdict != engines::ComponentVerdict::IncompleteNoHardware;
}

bool DiagnosticSession::LoadBoardImageFromFile(const std::filesystem::path& path, const std::string& side, std::string& out_err) {
    vision::ImageBuffer img;
    if (!vision::ImageIo::LoadImageFile(path, img, out_err)) {
        return false;
    }
    if (device_repo_ && active_rev_id_ > 0) {
        db::BoardImageRecord rec;
        rec.board_rev_id = active_rev_id_;
        rec.side = side;
        rec.image_rel_path = path.u8string();
        rec.width_px = img.width;
        rec.height_px = img.height;
        rec.sha256 = img.sha256_hex;
        rec.epistemic_tier = EpistemicTier::Verified;
        device_repo_->UpsertBoardImage(rec);
    }
    std::lock_guard<std::mutex> lock(state_mutex_);
    board_top_img_ = std::move(img);
    return true;
}

bool DiagnosticSession::RunAiComponentDetection(float conf_thresh, std::string& out_err) {
    vision::ImageBuffer img_copy;
    {
        std::lock_guard<std::mutex> lock(state_mutex_);
        img_copy = board_top_img_;
    }
    std::vector<vision::DetectedSmdComponent> dets;
    if (!vision::ComponentDetector::DetectOnImage(onnx_, img_copy, conf_thresh, dets, out_err)) {
        return false;
    }
    std::lock_guard<std::mutex> lock(state_mutex_);
    ai_detections_ = std::move(dets);
    return true;
}

void DiagnosticSession::TelemetryLoop() {
    const HRESULT co_hr = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    int consecutive_hb_fail = 0;
    while (running_.load()) {
        LiveTelemetryFrame frame{};
        frame.timestamp_us = SteadyMicros();
        frame.ambient_temp_c = config_.Settings().thermal_ambient_c;

        if (pod_.IsConnected()) {
            if (!pod_.SendHeartbeat()) {
                ++consecutive_hb_fail;
                const std::string trip = pod_.LastSafetyTripEvent();
                if (!trip.empty()) {
                    EmergencyStopAll("Pod reported safety trip: " + trip);
                } else if (consecutive_hb_fail >= 3 && safety_.CanInjectPower()) {
                    EmergencyStopAll("USB Heartbeat Watchdog Lost (3 consecutive misses)");
                }
            } else {
                consecutive_hb_fail = 0;
                MeasurementSample vs{}, cs{};
                if (pod_.ReadDcVoltage(0, vs) && pod_.ReadCurrent(cs)) {
                    frame.pod_valid = true;
                    frame.vbat_v = vs.value;
                    frame.current_a = cs.value;
                    frame.power_w = vs.value * cs.value;
                    frame.calibration_valid = vs.calibration_valid && cs.calibration_valid;
                }
            }
        }

        if (psu_ && psu_->IsConnected()) {
            hal::PsuTelemetry pt{};
            if (psu_->PollTelemetry(pt) && pt.valid) {
                frame.psu_valid = true;
                if (!frame.pod_valid) {
                    frame.vbat_v = pt.measured_voltage_v;
                    frame.current_a = pt.measured_current_a;
                    frame.power_w = pt.measured_voltage_v * pt.measured_current_a;
                }
            }
        }

        if (microscope_.IsOpen()) {
            hal::RgbaFrame rf;
            if (microscope_.GrabLatestFrame(rf)) {
                std::lock_guard<std::mutex> lock(state_mutex_);
                latest_scope_frame_ = std::move(rf);
            }
        }

        if (thermal_.IsOpen()) {
            hal::ThermalMatrixFrame tf;
            if (thermal_.GrabLatestThermalFrame(tf)) {
                frame.thermal_valid = true;
                frame.board_max_temp_c = tf.max_temp_c;
                if (tf.max_temp_c >= config_.SafetyLimits().thermal_emergency_cutoff_c && safety_.CanInjectPower()) {
                    EmergencyStopAll("Thermal runaway cutoff exceeded (" + std::to_string(tf.max_temp_c) + " C)");
                }
                std::lock_guard<std::mutex> lock(state_mutex_);
                latest_thermal_frame_ = std::move(tf);
            }
        }

        if (frame.pod_valid || frame.psu_valid || frame.thermal_valid) {
            measurements_.PushTelemetry(frame);
            power_flow_.ApplyLiveTelemetry(frame);
        }

        std::this_thread::sleep_for(std::chrono::milliseconds(100));
    }
    if (SUCCEEDED(co_hr)) {
        CoUninitialize();
    }
}

hal::PodIdentity DiagnosticSession::PodId() const {
    std::lock_guard<std::mutex> lock(state_mutex_);
    return pod_identity_;
}

std::string DiagnosticSession::ActiveDeviceDisplay() const {
    std::lock_guard<std::mutex> lock(state_mutex_);
    return active_device_display_;
}

std::string DiagnosticSession::ActiveBoardRevDisplay() const {
    std::lock_guard<std::mutex> lock(state_mutex_);
    return active_rev_display_;
}

bool DiagnosticSession::CopyLatestMicroscopeFrame(hal::RgbaFrame& out_frame) const {
    std::lock_guard<std::mutex> lock(state_mutex_);
    if (latest_scope_frame_.pixels.empty()) return false;
    out_frame = latest_scope_frame_;
    return true;
}

bool DiagnosticSession::CopyLatestThermalFrame(hal::ThermalMatrixFrame& out_frame) const {
    std::lock_guard<std::mutex> lock(state_mutex_);
    if (latest_thermal_frame_.colorized_rgba.empty()) return false;
    out_frame = latest_thermal_frame_;
    return true;
}

vision::ImageBuffer DiagnosticSession::ActiveBoardTopImage() const {
    std::lock_guard<std::mutex> lock(state_mutex_);
    return board_top_img_;
}

std::vector<vision::DetectedSmdComponent> DiagnosticSession::AiDetections() const {
    std::lock_guard<std::mutex> lock(state_mutex_);
    return ai_detections_;
}

std::vector<DiagnosticFinding> DiagnosticSession::Findings() const {
    std::lock_guard<std::mutex> lock(state_mutex_);
    return findings_;
}

std::vector<db::PowerRailRecord> DiagnosticSession::ActiveRails() const {
    std::lock_guard<std::mutex> lock(state_mutex_);
    return active_rails_;
}

std::vector<db::ComponentRecord> DiagnosticSession::ActiveComponents() const {
    std::lock_guard<std::mutex> lock(state_mutex_);
    return active_components_;
}

std::vector<db::ReferenceMeasurementRecord> DiagnosticSession::ActiveReferences() const {
    std::lock_guard<std::mutex> lock(state_mutex_);
    return active_references_;
}

std::string DiagnosticSession::TechnicianName() const {
    std::lock_guard<std::mutex> lock(state_mutex_);
    return technician_name_;
}

void DiagnosticSession::SetTechnicianName(const std::string& name) {
    std::lock_guard<std::mutex> lock(state_mutex_);
    technician_name_ = name;
}

std::string DiagnosticSession::CustomerRef() const {
    std::lock_guard<std::mutex> lock(state_mutex_);
    return customer_ref_;
}

void DiagnosticSession::SetCustomerRef(const std::string& ref) {
    std::lock_guard<std::mutex> lock(state_mutex_);
    customer_ref_ = ref;
}

std::string DiagnosticSession::ReportedSymptom() const {
    std::lock_guard<std::mutex> lock(state_mutex_);
    return reported_symptom_;
}

void DiagnosticSession::SetReportedSymptom(const std::string& symp) {
    std::lock_guard<std::mutex> lock(state_mutex_);
    reported_symptom_ = symp;
}

} // namespace mahdi::core
