#include "hal/usb/ProtocolCodec.hpp"

namespace mahdi::hal::usb {

uint32_t ProtocolCodec::ComputeCrc32C(const uint8_t* data, size_t len) noexcept {
    // Castagnoli reflected polynomial 0x82F63B78
    uint32_t crc = 0xFFFFFFFFu;
    for (size_t i = 0; i < len; ++i) {
        crc ^= data[i];
        for (int b = 0; b < 8; ++b) {
            const uint32_t mask = static_cast<uint32_t>(-static_cast<int32_t>(crc & 1u));
            crc = (crc >> 1) ^ (0x82F63B78u & mask);
        }
    }
    return ~crc;
}

std::vector<uint8_t> ProtocolCodec::CobsEncode(const uint8_t* input, size_t len) {
    std::vector<uint8_t> out;
    out.reserve(len + len / 254 + 2);
    out.push_back(0); // Placeholder for first code byte
    size_t code_idx = 0;
    uint8_t code = 1;

    for (size_t i = 0; i < len; ++i) {
        if (input[i] == 0) {
            out[code_idx] = code;
            code_idx = out.size();
            out.push_back(0);
            code = 1;
        } else {
            out.push_back(input[i]);
            ++code;
            if (code == 0xFF) {
                out[code_idx] = code;
                code_idx = out.size();
                out.push_back(0);
                code = 1;
            }
        }
    }
    out[code_idx] = code;
    return out;
}

bool ProtocolCodec::CobsDecode(const uint8_t* input, size_t len, std::vector<uint8_t>& out) {
    out.clear();
    if (!input || len == 0) {
        return false;
    }
    out.reserve(len);

    size_t idx = 0;
    while (idx < len) {
        const uint8_t code = input[idx++];
        if (code == 0) {
            return false; // Unexpected delimiter inside COBS block
        }
        const size_t copy_count = static_cast<size_t>(code - 1);
        if (idx + copy_count > len) {
            return false;
        }
        for (size_t j = 0; j < copy_count; ++j) {
            if (input[idx] == 0) {
                return false;
            }
            out.push_back(input[idx++]);
        }
        if (code < 0xFF && idx < len) {
            out.push_back(0);
        }
    }
    return true;
}

bool ProtocolCodec::EncodeFrame(const ProtocolFrame& frame, std::vector<uint8_t>& out_wire_bytes) {
    if (frame.payload.size() > kMaxPayloadBytes) {
        return false;
    }
    const uint16_t plen = static_cast<uint16_t>(frame.payload.size());
    std::vector<uint8_t> raw;
    raw.reserve(7 + plen + 4);

    raw.push_back(frame.version);
    raw.push_back(static_cast<uint8_t>(frame.type));
    raw.push_back(frame.flags);
    raw.push_back(static_cast<uint8_t>(frame.seq_id & 0xFF));
    raw.push_back(static_cast<uint8_t>((frame.seq_id >> 8) & 0xFF));
    raw.push_back(static_cast<uint8_t>(plen & 0xFF));
    raw.push_back(static_cast<uint8_t>((plen >> 8) & 0xFF));
    raw.insert(raw.end(), frame.payload.begin(), frame.payload.end());

    const uint32_t crc = ComputeCrc32C(raw.data(), raw.size());
    raw.push_back(static_cast<uint8_t>(crc & 0xFF));
    raw.push_back(static_cast<uint8_t>((crc >> 8) & 0xFF));
    raw.push_back(static_cast<uint8_t>((crc >> 16) & 0xFF));
    raw.push_back(static_cast<uint8_t>((crc >> 24) & 0xFF));

    out_wire_bytes = CobsEncode(raw.data(), raw.size());
    out_wire_bytes.push_back(0x00); // Delimiter
    return true;
}

bool ProtocolCodec::DecodePacket(const uint8_t* cobs_packet, size_t len, ProtocolFrame& out_frame) {
    std::vector<uint8_t> raw;
    if (!CobsDecode(cobs_packet, len, raw)) {
        return false;
    }
    // Minimum frame size: 7 header + 4 CRC = 11 bytes
    if (raw.size() < 11) {
        return false;
    }
    const uint16_t plen = static_cast<uint16_t>(raw[5]) | (static_cast<uint16_t>(raw[6]) << 8);
    if (plen > kMaxPayloadBytes || raw.size() != static_cast<size_t>(7 + plen + 4)) {
        return false;
    }

    const size_t crc_offset = 7 + plen;
    const uint32_t expected_crc =
        static_cast<uint32_t>(raw[crc_offset]) |
        (static_cast<uint32_t>(raw[crc_offset + 1]) << 8) |
        (static_cast<uint32_t>(raw[crc_offset + 2]) << 16) |
        (static_cast<uint32_t>(raw[crc_offset + 3]) << 24);
    const uint32_t actual_crc = ComputeCrc32C(raw.data(), crc_offset);
    if (expected_crc != actual_crc) {
        return false;
    }

    out_frame.version = raw[0];
    if (out_frame.version != kProtocolVersion) {
        return false;
    }
    out_frame.type = static_cast<MsgType>(raw[1]);
    out_frame.flags = raw[2];
    out_frame.seq_id = static_cast<uint16_t>(raw[3]) | (static_cast<uint16_t>(raw[4]) << 8);
    out_frame.payload.assign(raw.begin() + 7, raw.begin() + 7 + plen);
    return true;
}

void StreamFrameExtractor::PushBytes(const uint8_t* data, size_t len, std::vector<ProtocolFrame>& out_frames) {
    for (size_t i = 0; i < len; ++i) {
        const uint8_t b = data[i];
        if (b == 0x00) {
            if (!rx_buf_.empty()) {
                ProtocolFrame frame;
                if (ProtocolCodec::DecodePacket(rx_buf_.data(), rx_buf_.size(), frame)) {
                    out_frames.push_back(std::move(frame));
                } else {
                    ++crc_errors_;
                }
                rx_buf_.clear();
            }
        } else {
            if (rx_buf_.size() < 2048) {
                rx_buf_.push_back(b);
            } else {
                // Overflow guard: reset to next 0x00 delimiter
                rx_buf_.clear();
                ++crc_errors_;
            }
        }
    }
}

void StreamFrameExtractor::Reset() {
    rx_buf_.clear();
    crc_errors_ = 0;
}

} // namespace mahdi::hal::usb
