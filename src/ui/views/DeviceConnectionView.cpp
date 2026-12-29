#include "ui/views/DeviceConnectionView.hpp"
#include "ui/Theme.hpp"
#include <imgui.h>

namespace mahdi::ui::views {

void DeviceConnectionView::RefreshDevices(UiRenderContext& ctx) {
    serial_ports_ = hal::usb::DeviceEnumerator::EnumerateSerialPorts();
    winusb_devs_ = hal::usb::DeviceEnumerator::EnumerateMahdiWinUsbDevices();
    cameras_ = ctx.session.Microscope().EnumerateDevices();
    scanned_once_ = true;
}

void DeviceConnectionView::Render(UiRenderContext& ctx) {
    if (!scanned_once_) {
        RefreshDevices(ctx);
    }

    auto& sess = ctx.session;
    if (ImGui::Button("Rescan USB / COM / Cameras")) {
        RefreshDevices(ctx);
        status_banner_ = "Hardware bus scan completed.";
    }
    if (!status_banner_.empty()) {
        ImGui::SameLine();
        ImGui::TextColored(LabPalette::MeasuredTeal, "%s", status_banner_.c_str());
    }
    ImGui::Spacing();

    ImGui::Columns(2, "conn_cols", true);

    // 1. MAHDI Diag Pod V1
    ImGui::BeginChild("card_pod", ImVec2(0, 230), true);
    ImGui::Text("1. MAHDI Diag Pod V1 (STM32G474 Metrology Unit)");
    ImGui::Separator();

    std::vector<std::string> pod_targets;
    for (const auto& w : winusb_devs_) pod_targets.push_back(w.device_path);
    for (const auto& s : serial_ports_) pod_targets.push_back(s.port_name + " (" + s.friendly_name + ")");

    if (pod_targets.empty()) {
        ImGui::TextColored(LabPalette::TextMuted, "No WinUSB or COM devices detected.");
    } else {
        if (sel_pod_idx_ >= static_cast<int>(pod_targets.size())) sel_pod_idx_ = 0;
        if (ImGui::BeginCombo("Pod Port / Path", pod_targets[sel_pod_idx_].c_str())) {
            for (int i = 0; i < static_cast<int>(pod_targets.size()); ++i) {
                if (ImGui::Selectable(pod_targets[i].c_str(), i == sel_pod_idx_)) sel_pod_idx_ = i;
            }
            ImGui::EndCombo();
        }
        if (!sess.Pod().IsConnected()) {
            if (ImGui::Button("Connect & Verify Pod")) {
                std::string target = (sel_pod_idx_ < static_cast<int>(winusb_devs_.size()))
                    ? winusb_devs_[static_cast<size_t>(sel_pod_idx_)].device_path
                    : serial_ports_[static_cast<size_t>(sel_pod_idx_) - winusb_devs_.size()].port_name;
                sess.ConnectPod(target, status_banner_);
            }
        } else {
            if (ImGui::Button("Disconnect Pod")) {
                sess.DisconnectPod();
                status_banner_ = "Diag Pod disconnected.";
            }
        }
    }

    if (sess.Pod().IsConnected()) {
        const auto id = sess.PodId();
        ImGui::TextColored(LabPalette::MeasuredTeal, "CONNECTED | UID: %s | FW: %s",
                           id.hardware_uid.c_str(), id.firmware_version.c_str());
        ImGui::Text("Cal CRC: 0x%08X (%s) | E-Stop Loop: %s",
                    id.calibration_crc32,
                    id.calibration_valid ? "VALID" : "EXPIRED/WARN",
                    id.hardware_estop_ok ? "INTACT" : "OPEN");
    } else {
        ImGui::TextColored(LabPalette::UnknownSlate, "Status: Disconnected (Measurements Locked)");
    }
    ImGui::EndChild();
    ImGui::NextColumn();

    // 2. External SCPI Bench PSU
    ImGui::BeginChild("card_psu", ImVec2(0, 230), true);
    ImGui::Text("2. External Programmable Bench PSU (SCPI / Serial)");
    ImGui::Separator();

    const auto& profiles = sess.Config().ScpiProfiles();
    if (!profiles.empty()) {
        if (sel_psu_profile_idx_ >= static_cast<int>(profiles.size())) sel_psu_profile_idx_ = 0;
        if (ImGui::BeginCombo("SCPI Driver Profile", profiles[sel_psu_profile_idx_].name.c_str())) {
            for (int i = 0; i < static_cast<int>(profiles.size()); ++i) {
                if (ImGui::Selectable(profiles[i].name.c_str(), i == sel_psu_profile_idx_)) sel_psu_profile_idx_ = i;
            }
            ImGui::EndCombo();
        }
    }

    if (serial_ports_.empty()) {
        ImGui::TextColored(LabPalette::TextMuted, "No COM ports detected.");
    } else {
        if (sel_psu_port_idx_ >= static_cast<int>(serial_ports_.size())) sel_psu_port_idx_ = 0;
        if (ImGui::BeginCombo("PSU COM Port", serial_ports_[sel_psu_port_idx_].friendly_name.c_str())) {
            for (int i = 0; i < static_cast<int>(serial_ports_.size()); ++i) {
                if (ImGui::Selectable(serial_ports_[i].friendly_name.c_str(), i == sel_psu_port_idx_)) sel_psu_port_idx_ = i;
            }
            ImGui::EndCombo();
        }
        if (!sess.Psu().IsConnected()) {
            if (ImGui::Button("Connect SCPI PSU")) {
                const auto& p = profiles[sel_psu_profile_idx_];
                sess.ConnectPsu(serial_ports_[sel_psu_port_idx_].port_name, p.baud, p.name, status_banner_);
            }
        } else {
            if (ImGui::Button("Disconnect SCPI PSU")) {
                sess.DisconnectPsu();
                status_banner_ = "SCPI PSU disconnected.";
            }
        }
    }
    if (sess.Psu().IsConnected()) {
        ImGui::TextColored(LabPalette::MeasuredTeal, "IDN: %s", sess.Psu().Identification().c_str());
    } else {
        ImGui::TextColored(LabPalette::UnknownSlate, "Status: Disconnected");
    }
    ImGui::EndChild();
    ImGui::Columns(1);
    ImGui::Spacing();

    // 3. Microscope & Thermal Cameras
    ImGui::Columns(2, "cam_cols", true);

    ImGui::BeginChild("card_scope", ImVec2(0, 180), true);
    ImGui::Text("3. Trinocular UVC Microscope Camera (MediaFoundation)");
    ImGui::Separator();
    if (cameras_.empty()) {
        ImGui::TextColored(LabPalette::TextMuted, "No UVC cameras detected on Windows.");
    } else {
        if (sel_scope_idx_ >= static_cast<int>(cameras_.size())) sel_scope_idx_ = 0;
        if (ImGui::BeginCombo("Microscope Device", cameras_[sel_scope_idx_].friendly_name.c_str())) {
            for (int i = 0; i < static_cast<int>(cameras_.size()); ++i) {
                if (ImGui::Selectable(cameras_[i].friendly_name.c_str(), i == sel_scope_idx_)) sel_scope_idx_ = i;
            }
            ImGui::EndCombo();
        }
        if (!sess.Microscope().IsOpen()) {
            if (ImGui::Button("Start Microscope Stream")) {
                if (!sess.OpenMicroscope(cameras_[sel_scope_idx_].symbolic_link)) {
                    status_banner_ = sess.Microscope().LastError();
                } else {
                    status_banner_ = "Microscope stream started.";
                }
            }
        } else {
            if (ImGui::Button("Stop Microscope")) sess.CloseMicroscope();
        }
    }
    ImGui::EndChild();
    ImGui::NextColumn();

    ImGui::BeginChild("card_therm", ImVec2(0, 180), true);
    ImGui::Text("4. Radiometric LWIR Thermal Camera (Y16 / UVC)");
    ImGui::Separator();
    if (cameras_.empty()) {
        ImGui::TextColored(LabPalette::TextMuted, "No USB video/thermal cameras detected.");
    } else {
        if (sel_therm_idx_ >= static_cast<int>(cameras_.size())) sel_therm_idx_ = 0;
        if (ImGui::BeginCombo("Thermal Device", cameras_[sel_therm_idx_].friendly_name.c_str())) {
            for (int i = 0; i < static_cast<int>(cameras_.size()); ++i) {
                if (ImGui::Selectable(cameras_[i].friendly_name.c_str(), i == sel_therm_idx_)) sel_therm_idx_ = i;
            }
            ImGui::EndCombo();
        }
        if (!sess.Thermal().IsOpen()) {
            if (ImGui::Button("Start Thermal Capture")) {
                if (!sess.OpenThermalCamera(cameras_[sel_therm_idx_].symbolic_link)) {
                    status_banner_ = sess.Thermal().LastError();
                } else {
                    status_banner_ = "Thermal capture started.";
                }
            }
        } else {
            if (ImGui::Button("Stop Thermal")) sess.CloseThermalCamera();
        }
    }
    ImGui::EndChild();
    ImGui::Columns(1);
}

} // namespace mahdi::ui::views
