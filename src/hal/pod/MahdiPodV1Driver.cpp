#include "hal/pod/MahdiPodV1Driver.hpp"
#include "core/Logger.hpp"

#include <chrono>
#include <cstring>

namespace mahdi::hal::pod {

namespace {
void AppendU16(std::vector<uint8_t>& buf, uint16_t v) {
    buf.push_back(static_cast<uint8_t>(v & 0xFF));
    buf.push_back(static_cast<uint8_t>((v >> 8) & 0xFF));
}

void AppendI32(std::vector<uint8_t>& buf, int32_t v) {
    const auto u = static_cast<uint32_t>(v);
    buf.push_back(static_cast<uint8_t>(u & 0xFF));
    buf.push_back(static_cast<uint8_t>((u >> 8) & 0xFF));
    buf.push_back(static_cast<uint8_t>((u >> 16) & 0xFF));
    buf.push_back(static_cast<uint8_t>((u >> 24) & 0xFF));
}

void AppendF32(std::vector<uint8_t>& buf, float v) {
    uint32_t bits = 0;
    std::memcpy(&bits, &v, sizeof(bits));
    AppendI32(buf, static_cast<int32_t>(bits));
}

uint32_t ReadU32(const uint8_t* p) {
    return static_cast<uint32_t>(p[0]) |
           (static_cast<uint32_t>(p[1]) << 8) |
           (static_cast<uint32_t>(p[2]) << 16) |
           (static_cast<uint32_t>(p[3]) << 24);
}

float ReadF32(const uint8_t* p) {
    uint32_t bits = ReadU32(p);
    float v = 0.0f;
    std::memcpy(&v, &bits, sizeof(v));
    return v;
}

uint64_t NowMicros() {
    return static_cast<uint64_t>(
        std::chrono::duration_cast<std::chrono::microseconds>(
            std::chrono::steady_clock::now().time_since_epoch()).count());
}
} // namespace

MahdiPodV1Driver::~MahdiPodV1Driver() {
    Disconnect();
}

bool MahdiPodV1Driver::Connect(const std::string& port_or_device_path) {
    Disconnect();
    std::lock_guard<std::mutex> lock(io_mutex_);

    extractor_.Reset();
    last_safety_trip_.clear();
    cached_identity_ = PodIdentity{};

    const bool is_winusb_path = port_or_device_path.rfind("\\\\?\\", 0) == 0;
    bool opened = false;
    if (is_winusb_path) {
        use_winusb_ = true;
        opened = winusb_.Open(port_or_device_path);
        if (!opened) last_error_ = winusb_.LastError();
    } else {
        use_winusb_ = false;
        opened = serial_.Open(port_or_device_path, 115200);
        if (!opened) last_error_ = serial_.LastError();
    }

    if (!opened) {
        connected_.store(false);
        return false;
    }

    connected_.store(true);
    core::Logger::Instance().Log(core::LogLevel::Info, "PodHAL",
        "Transport opened on " + port_or_device_path + "; verifying hardware handshake...");
    return true;
}

void MahdiPodV1Driver::Disconnect() {
    std::lock_guard<std::mutex> lock(io_mutex_);
    connected_.store(false);
    serial_.Close();
    winusb_.Close();
    extractor_.Reset();
}

bool MahdiPodV1Driver::IsConnected() const {
    return connected_.load();
}

bool MahdiPodV1Driver::Transact(usb::MsgType req_type,
                                const std::vector<uint8_t>& req_payload,
                                uint8_t flags,
                                usb::MsgType expected_reply,
                                usb::ProtocolFrame& out_reply,
                                DWORD timeout_ms) {
    std::lock_guard<std::mutex> lock(io_mutex_);
    if (!connected_.load()) {
        last_error_ = "Measurement pod not connected.";
        return false;
    }

    usb::ProtocolFrame req;
    req.version = usb::kProtocolVersion;
    req.type = req_type;
    req.flags = flags;
    req.seq_id = seq_.fetch_add(1);
    req.payload = req_payload;

    std::vector<uint8_t> wire;
    if (!usb::ProtocolCodec::EncodeFrame(req, wire)) {
        last_error_ = "Failed to encode protocol frame.";
        return false;
    }

    const bool write_ok = use_winusb_
        ? winusb_.WriteBulk(wire.data(), wire.size())
        : serial_.WriteBytes(wire.data(), wire.size());

    if (!write_ok) {
        last_error_ = use_winusb_ ? winusb_.LastError() : serial_.LastError();
        return false;
    }

    const DWORD start = GetTickCount();
    std::vector<uint8_t> rx_chunk;
    std::vector<usb::ProtocolFrame> frames;

    while (GetTickCount() - start < timeout_ms) {
        const bool read_ok = use_winusb_
            ? winusb_.ReadBulk(rx_chunk)
            : serial_.ReadAvailable(rx_chunk, 25);

        if (!read_ok) {
            last_error_ = use_winusb_ ? winusb_.LastError() : serial_.LastError();
            return false;
        }

        if (!rx_chunk.empty()) {
            frames.clear();
            extractor_.PushBytes(rx_chunk.data(), rx_chunk.size(), frames);
            for (const auto& f : frames) {
                if (f.type == usb::MsgType::EvtSafetyTrip) {
                    std::string trip(f.payload.begin(), f.payload.end());
                    last_safety_trip_ = trip.empty() ? "Hardware safety trip asserted" : trip;
                    core::Logger::Instance().Log(core::LogLevel::Safety, "PodHAL", last_safety_trip_);
                    last_error_ = last_safety_trip_;
                    return false;
                }
                if (f.type == usb::MsgType::AckErr && f.seq_id == req.seq_id) {
                    last_error_ = "Pod rejected command (AckErr).";
                    return false;
                }
                if (f.type == expected_reply && f.seq_id == req.seq_id) {
                    out_reply = f;
                    return true;
                }
            }
        }
    }

    last_error_ = "Timed out waiting for Pod response.";
    return false;
}

bool MahdiPodV1Driver::QueryIdentity(PodIdentity& out_id) {
    usb::ProtocolFrame reply;
    if (!Transact(usb::MsgType::CmdGetIdentity, {}, usb::FrameFlags::AckRequired,
                  usb::MsgType::TlmIdentity, reply, 400)) {
        return false;
    }

    // Binary TlmIdentity layout (>= 26 bytes):
    // [0..11] 96-bit STM32 UID (12 bytes)
    // [12..14] fw major, minor, patch (3 bytes)
    // [15] protocol_version (1 byte)
    // [16..19] capability_mask (4 bytes LE)
    // [20..23] calibration_crc32 (4 bytes LE)
    // [24] cal_valid (1 byte)
    // [25] estop_ok (1 byte)
    if (reply.payload.size() < 26) {
        last_error_ = "Invalid TlmIdentity payload length.";
        return false;
    }

    const auto& p = reply.payload;
    char uid_hex[32]{};
    snprintf(uid_hex, sizeof(uid_hex), "%02X%02X%02X%02X-%02X%02X%02X%02X-%02X%02X%02X%02X",
             p[0], p[1], p[2], p[3], p[4], p[5], p[6], p[7], p[8], p[9], p[10], p[11]);

    PodIdentity id;
    id.hardware_uid = uid_hex;
    id.firmware_version = std::to_string(p[12]) + "." + std::to_string(p[13]) + "." + std::to_string(p[14]);
    id.protocol_version = p[15];
    id.capability_mask = ReadU32(&p[16]);
    id.calibration_crc32 = ReadU32(&p[20]);
    id.calibration_valid = (p[24] != 0);
    id.hardware_estop_ok = (p[25] != 0);

    cached_identity_ = id;
    out_id = id;
    return true;
}

bool MahdiPodV1Driver::SendHeartbeat() {
    usb::ProtocolFrame reply;
    return Transact(usb::MsgType::CmdHeartbeat, {}, usb::FrameFlags::AckRequired,
                    usb::MsgType::AckOk, reply, 120);
}

bool MahdiPodV1Driver::TriggerEmergencyStop() {
    usb::ProtocolFrame reply;
    return Transact(usb::MsgType::CmdEmergencyStop, {},
                    usb::FrameFlags::PrioritySafety | usb::FrameFlags::AckRequired,
                    usb::MsgType::AckOk, reply, 100);
}

bool MahdiPodV1Driver::SetMeasurementMode(PodMode mode, double aux_param) {
    std::vector<uint8_t> payload;
    payload.push_back(static_cast<uint8_t>(mode));
    AppendF32(payload, static_cast<float>(aux_param));
    usb::ProtocolFrame reply;
    return Transact(usb::MsgType::CmdSetMode, payload, usb::FrameFlags::AckRequired,
                    usb::MsgType::AckOk, reply, 250);
}

bool MahdiPodV1Driver::ConfigurePowerStage(const PodPowerRequest& req) {
    std::vector<uint8_t> payload;
    payload.push_back(req.enable ? 1 : 0);
    AppendF32(payload, static_cast<float>(req.voltage_v));
    AppendF32(payload, static_cast<float>(req.current_limit_a));
    AppendF32(payload, static_cast<float>(req.ovp_v));
    usb::ProtocolFrame reply;
    return Transact(usb::MsgType::CmdConfigPower, payload,
                    usb::FrameFlags::PrioritySafety | usb::FrameFlags::AckRequired,
                    usb::MsgType::AckOk, reply, 250);
}

bool MahdiPodV1Driver::ReadQuantity(uint8_t cmd_subtype, uint16_t channel, double aux,
                                    core::QuantityType qty, core::MeasurementSample& out_sample) {
    std::vector<uint8_t> payload;
    payload.push_back(cmd_subtype);
    AppendU16(payload, channel);
    AppendF32(payload, static_cast<float>(aux));

    usb::ProtocolFrame reply;
    if (!Transact(usb::MsgType::CmdReadSample, payload, usb::FrameFlags::AckRequired,
                  usb::MsgType::TlmSample, reply, 350)) {
        return false;
    }

    // TlmSample layout (16 bytes):
    // [0..3] float32 calibrated_value
    // [4..7] float32 uncertainty_abs
    // [8] range_index
    // [9] flags (bit0: cal_valid, bit1: open_limit_OL)
    // [10..11] uint16 channel
    if (reply.payload.size() < 12) {
        last_error_ = "Malformed TlmSample payload.";
        return false;
    }
    const auto& p = reply.payload;
    out_sample.timestamp_us = NowMicros();
    out_sample.channel_id = channel;
    out_sample.quantity = qty;
    out_sample.value = ReadF32(&p[0]);
    out_sample.uncertainty_abs = ReadF32(&p[4]);
    out_sample.range_index = p[8];
    out_sample.calibration_valid = (p[9] & 0x01) != 0;
    out_sample.is_open_limit = (p[9] & 0x02) != 0;
    out_sample.instrument_uid = cached_identity_.hardware_uid.empty() ? "MAHDI_POD_V1" : cached_identity_.hardware_uid;
    out_sample.range_label = "R" + std::to_string(out_sample.range_index);
    return true;
}

bool MahdiPodV1Driver::ReadDcVoltage(uint16_t channel, core::MeasurementSample& out_sample) {
    return ReadQuantity(0x01, channel, 0.0, core::QuantityType::DcVoltage, out_sample);
}

bool MahdiPodV1Driver::ReadResistance4W(uint16_t channel, core::MeasurementSample& out_sample) {
    return ReadQuantity(0x02, channel, 0.0, core::QuantityType::Resistance4W, out_sample);
}

bool MahdiPodV1Driver::ReadDiodeDrop(uint16_t channel, double current_ma, core::MeasurementSample& out_sample) {
    return ReadQuantity(0x03, channel, current_ma, core::QuantityType::DiodeVf, out_sample);
}

bool MahdiPodV1Driver::ReadCurrent(core::MeasurementSample& out_sample) {
    return ReadQuantity(0x04, 0, 0.0, core::QuantityType::DcCurrent, out_sample);
}

bool MahdiPodV1Driver::ReadLcr(double freq_hz, LcrReading& out_lcr) {
    std::vector<uint8_t> payload;
    AppendF32(payload, static_cast<float>(freq_hz));
    usb::ProtocolFrame reply;
    if (!Transact(usb::MsgType::CmdReadLcr, payload, usb::FrameFlags::AckRequired,
                  usb::MsgType::TlmLcrSample, reply, 500)) {
        return false;
    }
    if (reply.payload.size() < 24) {
        last_error_ = "Malformed TlmLcrSample payload.";
        return false;
    }
    const auto& p = reply.payload;
    out_lcr.valid = true;
    out_lcr.capacitance_f = ReadF32(&p[0]);
    out_lcr.inductance_h = ReadF32(&p[4]);
    out_lcr.esr_ohm = ReadF32(&p[8]);
    out_lcr.impedance_mag_ohm = ReadF32(&p[12]);
    out_lcr.phase_deg = ReadF32(&p[16]);
    out_lcr.test_freq_hz = ReadF32(&p[20]);
    return true;
}

bool MahdiPodV1Driver::WriteCalibrationZero(uint8_t mode_code) {
    usb::ProtocolFrame reply;
    return Transact(usb::MsgType::CmdCalWriteZero, {mode_code}, usb::FrameFlags::AckRequired,
                    usb::MsgType::AckOk, reply, 600);
}

std::string MahdiPodV1Driver::LastError() const {
    std::lock_guard<std::mutex> lock(io_mutex_);
    return last_error_;
}

std::string MahdiPodV1Driver::LastSafetyTripEvent() const {
    std::lock_guard<std::mutex> lock(io_mutex_);
    return last_safety_trip_;
}

} // namespace mahdi::hal::pod
