#pragma once

#include <cstdint>
#include <vector>

namespace mahdi::hal::usb {

constexpr uint8_t kProtocolVersion = 0x01;
constexpr size_t kMaxPayloadBytes = 1024;

enum class MsgType : uint8_t {
    // Commands (0x01 - 0x3F)
    CmdGetIdentity    = 0x01,
    CmdHeartbeat      = 0x02,
    CmdEmergencyStop  = 0x03,
    CmdSetMode        = 0x10,
    CmdConfigPower    = 0x11,
    CmdReadSample     = 0x12,
    CmdReadLcr        = 0x13,
    CmdCalWriteZero   = 0x20,

    // Telemetry (0x40 - 0x7F)
    TlmIdentity       = 0x41,
    TlmSample         = 0x42,
    TlmLcrSample      = 0x43,

    // Events / Faults (0x80 - 0xBF)
    EvtSafetyTrip     = 0x80,

    // Ack / Nack (0xC0 - 0xFF)
    AckOk             = 0xC0,
    AckErr            = 0xC1
};

namespace FrameFlags {
constexpr uint8_t AckRequired   = 0x01;
constexpr uint8_t PrioritySafety = 0x02;
} // namespace FrameFlags

struct ProtocolFrame {
    uint8_t version = kProtocolVersion;
    MsgType type = MsgType::CmdHeartbeat;
    uint8_t flags = 0;
    uint16_t seq_id = 0;
    std::vector<uint8_t> payload;
};

class ProtocolCodec {
public:
    static uint32_t ComputeCrc32C(const uint8_t* data, size_t len) noexcept;

    static std::vector<uint8_t> CobsEncode(const uint8_t* input, size_t len);
    static bool CobsDecode(const uint8_t* input, size_t len, std::vector<uint8_t>& out);

    // Encodes frame -> [COBS(header + payload + CRC32C)] + [0x00 delimiter]
    static bool EncodeFrame(const ProtocolFrame& frame, std::vector<uint8_t>& out_wire_bytes);

    // Decodes one COBS packet (without the trailing 0x00 delimiter) and verifies CRC32C
    static bool DecodePacket(const uint8_t* cobs_packet, size_t len, ProtocolFrame& out_frame);
};

// Incremental byte-stream framer for continuous serial/USB reads
class StreamFrameExtractor {
public:
    void PushBytes(const uint8_t* data, size_t len, std::vector<ProtocolFrame>& out_frames);
    size_t CrcErrorCount() const noexcept { return crc_errors_; }
    void Reset();

private:
    std::vector<uint8_t> rx_buf_;
    size_t crc_errors_ = 0;
};

} // namespace mahdi::hal::usb
