#pragma once
#include <array>
#include <cstdint>
#include <optional>
#include <span>
#include <vector>
#include "CoopCustomization.h"
#include "CoopCharacters.h"

namespace Coop {
constexpr uint32_t ProtocolVersion = 34;
constexpr size_t MaxPacketSize = 1200;
constexpr size_t PacketOverhead = 69;
enum class PacketType : uint8_t {
    Hello = 1, Start, StartAck, Input, Replica, InputAck, Leave, Ping, Pong, Shot, ShotAck, ShotState, ShotStateAck, JoinWaiting, JoinBegin, JoinRecord, JoinRecordAck, JoinReady, JoinCommit, JoinCommitAck, PilotName, Roster, Kick
};
struct Input {
    uint16_t held = 0;
    uint16_t pressed = 0;
    int8_t rawX = 0, rawY = 0, x = 0, y = 0;
    uint8_t settings = 0; // Each human's invert-Y, rapid fire, L-to-charge preferences.
    uint8_t ship = COOP_SHIP_DEFAULT;
    uint8_t character = COOP_CHARACTER_DEFAULT;
    bool operator==(const Input&) const = default;
};
struct Packet {
    PacketType type = PacketType::Hello;
    uint32_t epoch = 0, frame = 0, checksum = 0;
    std::array<Input, 4> inputs{};
    std::vector<uint8_t> data;
};
std::vector<uint8_t> Encode(const Packet& packet);
std::optional<Packet> Decode(std::span<const uint8_t> bytes);
uint32_t Hash(std::span<const uint8_t> bytes, uint32_t seed = 2166136261u);
}
