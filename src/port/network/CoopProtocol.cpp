#include "CoopProtocol.h"

namespace Coop {
uint32_t Hash(std::span<const uint8_t> bytes, uint32_t seed) {
    for (uint8_t byte : bytes) { seed = (seed ^ byte) * 16777619u; }
    return seed;
}
static void Put32(std::vector<uint8_t>& out, uint32_t value) {
    for (int i = 0; i < 4; ++i) out.push_back(static_cast<uint8_t>(value >> (8 * i)));
}
static uint32_t Get32(std::span<const uint8_t> in, size_t offset) {
    uint32_t value = 0;
    for (int i = 0; i < 4; ++i) value |= uint32_t(in[offset + i]) << (8 * i);
    return value;
}
std::vector<uint8_t> Encode(const Packet& packet) {
    if (packet.data.size() > MaxPacketSize - PacketOverhead) return {};
    std::vector<uint8_t> out{ 'S', 'F', 'C', 'N' };
    Put32(out, ProtocolVersion);
    out.push_back(static_cast<uint8_t>(packet.type));
    Put32(out, packet.epoch); Put32(out, packet.frame); Put32(out, packet.checksum);
    for (const auto& input : packet.inputs) {
        out.push_back(input.held & 255); out.push_back(input.held >> 8);
        out.push_back(input.pressed & 255); out.push_back(input.pressed >> 8);
        out.push_back(input.rawX); out.push_back(input.rawY);
        out.push_back(input.x); out.push_back(input.y); out.push_back(input.settings);
        out.push_back(input.ship); out.push_back(input.character);
    }
    out.insert(out.end(), packet.data.begin(), packet.data.end());
    Put32(out, Hash(out));
    return out;
}
std::optional<Packet> Decode(std::span<const uint8_t> bytes) {
    constexpr size_t HeaderSize = PacketOverhead - 4;
    if (bytes.size() < HeaderSize + 4 || bytes.size() > MaxPacketSize ||
        bytes[0] != 'S' || bytes[1] != 'F' || bytes[2] != 'C' || bytes[3] != 'N' ||
        Get32(bytes, 4) != ProtocolVersion || bytes[8] < 1 || bytes[8] > static_cast<uint8_t>(PacketType::Kick) ||
        Get32(bytes, bytes.size() - 4) != Hash(bytes.first(bytes.size() - 4))) return std::nullopt;
    Packet packet;
    packet.type = static_cast<PacketType>(bytes[8]);
    packet.epoch = Get32(bytes, 9); packet.frame = Get32(bytes, 13); packet.checksum = Get32(bytes, 17);
    size_t offset = 21;
    for (auto& input : packet.inputs) {
        input.held = bytes[offset] | uint16_t(bytes[offset + 1]) << 8;
        input.pressed = bytes[offset + 2] | uint16_t(bytes[offset + 3]) << 8;
        input.rawX = static_cast<int8_t>(bytes[offset + 4]); input.rawY = static_cast<int8_t>(bytes[offset + 5]);
        input.x = static_cast<int8_t>(bytes[offset + 6]); input.y = static_cast<int8_t>(bytes[offset + 7]);
        input.settings = bytes[offset + 8];
        input.ship = bytes[offset + 9];
        input.character = bytes[offset + 10];
        if (input.x < -60 || input.x > 60 || input.y < -60 || input.y > 60 || input.settings > 7 || input.ship >= COOP_SHIP_COUNT || input.character >= COOP_CHARACTER_COUNT)
            return std::nullopt;
        offset += 11;
    }
    packet.data.assign(bytes.begin() + HeaderSize, bytes.end() - 4);
    if (packet.type != PacketType::Start && packet.type != PacketType::Hello &&
        packet.type != PacketType::Replica && packet.type != PacketType::Shot &&
        packet.type != PacketType::ShotState && packet.type != PacketType::JoinBegin &&
        packet.type != PacketType::JoinRecord && packet.type != PacketType::JoinCommit &&
        packet.type != PacketType::PilotName && packet.type != PacketType::Roster && !packet.data.empty())
        return std::nullopt;
    return packet;
}
}
