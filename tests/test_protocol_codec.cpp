#include <catch2/catch_test_macros.hpp>
#include "hal/usb/ProtocolCodec.hpp"
#include <vector>

using namespace mahdi::hal::usb;

TEST_CASE("ProtocolCodec COBS & CRC32C round-trip", "[protocol]") {
    std::vector<uint8_t> payload = {0x00, 0x11, 0x00, 0x00, 0xAA, 0xBB, 0x00, 0xFF};
    ProtocolFrame tx;
    tx.version = kProtocolVersion;
    tx.type = MsgType::CmdConfigPower;
    tx.flags = FrameFlags::PrioritySafety | FrameFlags::AckRequired;
    tx.seq_id = 4242;
    tx.payload = payload;

    std::vector<uint8_t> wire;
    REQUIRE(ProtocolCodec::EncodeFrame(tx, wire));
    REQUIRE(wire.back() == 0x00);
    // Ensure zero delimiter never appears inside COBS encoded payload
    for (size_t i = 0; i + 1 < wire.size(); ++i) {
        REQUIRE(wire[i] != 0x00);
    }

    ProtocolFrame rx;
    REQUIRE(ProtocolCodec::DecodePacket(wire.data(), wire.size() - 1, rx));
    REQUIRE(rx.version == tx.version);
    REQUIRE(rx.type == tx.type);
    REQUIRE(rx.flags == tx.flags);
    REQUIRE(rx.seq_id == tx.seq_id);
    REQUIRE(rx.payload == tx.payload);
}

TEST_CASE("ProtocolCodec rejects bit-flipped CRC corruption", "[protocol]") {
    ProtocolFrame tx;
    tx.type = MsgType::CmdReadSample;
    tx.seq_id = 99;
    tx.payload = {0x01, 0x02, 0x03, 0x04};

    std::vector<uint8_t> wire;
    REQUIRE(ProtocolCodec::EncodeFrame(tx, wire));

    // Flip 1 bit inside encoded packet
    wire[3] ^= 0x04;
    if (wire[3] == 0x00) wire[3] = 0x01;

    ProtocolFrame rx;
    REQUIRE_FALSE(ProtocolCodec::DecodePacket(wire.data(), wire.size() - 1, rx));
}

TEST_CASE("StreamFrameExtractor reassembles fragmented frames and recovers from garbage", "[protocol]") {
    ProtocolFrame f1{kProtocolVersion, MsgType::CmdHeartbeat, 0, 1, {0x00}};
    ProtocolFrame f2{kProtocolVersion, MsgType::CmdGetIdentity, 1, 2, {0xDE, 0xAD, 0xBE, 0xEF}};

    std::vector<uint8_t> w1, w2;
    REQUIRE(ProtocolCodec::EncodeFrame(f1, w1));
    REQUIRE(ProtocolCodec::EncodeFrame(f2, w2));

    std::vector<uint8_t> stream = {0x12, 0x34, 0x00}; // Leading corrupt frame
    stream.insert(stream.end(), w1.begin(), w1.end());
    stream.insert(stream.end(), w2.begin(), w2.end());

    StreamFrameExtractor ex;
    std::vector<ProtocolFrame> out;
    // Feed in 3-byte chunks
    for (size_t i = 0; i < stream.size(); i += 3) {
        size_t chunk = std::min<size_t>(3, stream.size() - i);
        ex.PushBytes(stream.data() + i, chunk, out);
    }

    REQUIRE(ex.CrcErrorCount() == 1);
    REQUIRE(out.size() == 2);
    REQUIRE(out[0].seq_id == 1);
    REQUIRE(out[1].seq_id == 2);
    REQUIRE(out[1].payload == std::vector<uint8_t>({0xDE, 0xAD, 0xBE, 0xEF}));
}
