#include <spdlog/spdlog.h>
#ifdef STARSHIP_COOPNET
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include "utils.hpp"
#include "CoopNetwork.h"
#include "CoopRandomizer.h"
#include "CoopProgression.h"
#include "libcoopnet.h"
#include <libultraship.h>
#include <algorithm>
#include <chrono>
#include <cstring>
#include <map>
#include <set>
#include <random>
#include <fstream>
#include <sstream>
extern "C" {
#include "sf64context.h"
s32 Play_GetPlayerCount(void);
s32 Play_GetCameraCount(void);
s32 Play_GetHumanPlayerNumber(s32);
bool Play_IsPlayerFlying(s32);
}
namespace {
using Clock = std::chrono::steady_clock;
constexpr const char* GameName = "Starship";
constexpr const char* BuildVersion = "starship-coop-78";
struct SharedSetting {
    const char* name;
    int32_t fallback;
    constexpr SharedSetting(const char* name, int32_t fallback = 0) : name(name), fallback(fallback) {}
};
constexpr SharedSetting SharedKeys[] = {
    "gCoopRandomComms", "gCoopRandomEncounters", "gCoopRandomRewards",
    "gForceExpertMode", "gHit64FalcoDead", "gHit64PeppyDead", "gHit64SlippyDead",
    "gHyperLaser", "gInfiniteBombs", "gInfiniteBoost", "gInfiniteLives", "gInvincible",
    "gUnbreakableWings", { "gLaserRangeMult", 100 }, "gRestoreBetaBombExplosion", "gSzActorFix", "gSzMissileBug",
    "gDebugJumpToAllRange", "gDebugJumpToMap", "gDebugLevelComplete", "gDebugNoCollision",
    "gDebugPause", "gDebugSpeedControl", "gDebugWarpZone", "gLToDebugPause", "gLToFrameAdvance",
    "gScoreEditor", "gScoreEditValue", "gSpawnerMod", "gLevelSelector", "gMaCameraFix"
};
std::array<int32_t, std::size(SharedKeys)> sharedSettings{};
constexpr size_t SettingsEnd = 22 + 4 * std::size(SharedKeys);
constexpr size_t StartSize = SettingsEnd+1;
CoopNetwork::State state = CoopNetwork::State::Offline;
bool host = false, gameStarted = false;
int localSlot = 0;
uint8_t advertisedPresence = 1;
bool requestPending = false, queryPending = false;
uint64_t userId = 0, ownerId = 0, lobbyId = 0, requestedLobby = 0;
uint32_t epoch = 0, frame = 0, seed = 0;
uint32_t rateFrame = 0, sceneGeneration = 0;



float simulationHz = 0;
std::string name, password, message = "Offline", buildIdentity;
std::vector<CoopNetwork::Lobby> lobbies;
bool findingGames = false;


using ShotKey = std::pair<int, uint32_t>;
struct PeerSession {
    uint64_t peerId = 0; int slot = 1;
    std::string pilotName;
    bool peerReady = false, peerActive = false, remoteInputSeen = false, snapshotApplied = false, startAcknowledged = false;
    uint32_t roundTripMs = 0, probeId = 0, remoteInputFrame = 0, acceptedShotSequence = 0, shotSequence = 0;
    std::array<std::set<uint32_t>,4> relayedInputEdges;
    std::map<uint32_t,Coop::Packet> pendingInputs, pendingShots, receivedShots, shotHistory;
    std::array<std::optional<ShotKey>,16> shotSlots{};
    std::map<ShotKey,Coop::Packet> pendingShotStates, receivedShotStates;
    std::set<ShotKey> sentShotStates, seenShotStates;
    std::set<uint32_t> inputEdges, seenShots;
    std::map<std::pair<int,int>,Coop::Packet> replicas;
    std::map<std::pair<int,int>,uint32_t> receivedReplicaFrames;
    std::map<std::pair<int,int>,std::vector<uint8_t>> sentReplicas;
    uint32_t joinId = 0, joinGeneration = 0, joinFrame = 0, joinDigest = 0;
    int joinLevel = 0, joinPhase = 0, joinMode = 0, stableFrames = 0;
    size_t joinCursor = 0;
    std::vector<Coop::Packet> joinRecords;
    std::vector<bool> joinAcknowledged;
    std::vector<std::optional<std::vector<uint8_t>>> joinIncoming;
    Coop::Packet joinBeginPacket, joinCommitPacket;
    Clock::time_point joinSend{}, joinStarted{}, lastSend{}, lastReceive{}, probeSent{}, lastProbe{}, connectedAt{};
};
std::array<PeerSession,3> peers{};
PeerSession* selectedPeer = &peers[0];
PeerSession& CurrentPeer() { return *selectedPeer; }
struct PeerScope { PeerSession* saved; explicit PeerScope(PeerSession& peer):saved(selectedPeer){selectedPeer=&peer;} ~PeerScope(){selectedPeer=saved;} };
template<class Function> void ForPeers(Function function) { for(auto& peer:peers) if(peer.peerId) { PeerScope scope(peer); function(); } }
PeerSession* FindPeer(uint64_t id) { for(auto& peer:peers) if(id && peer.peerId==id) return &peer; return nullptr; }
int RemoteSlot() { return host ? CurrentPeer().slot : 0; }
uint8_t Presence() { if(!host) return advertisedPresence; uint8_t mask=1;for(auto& peer:peers)if(peer.peerId&&peer.peerActive)mask|=uint8_t(1u<<peer.slot);return mask; }

std::vector<CoopNetwork::PlayerInfo> receivedRoster;
void Send(const Coop::Packet& packet);
uint32_t rosterRevision = 0, receivedRosterRevision = 0;
Clock::time_point lastRosterSend{};
std::set<uint64_t> kickedUsers;
struct KickRetry { Clock::time_point started{}, sent{}; };
std::map<uint64_t, KickRetry> kickRetries;
bool ValidPilotName(const std::string& value) {
    return !value.empty() && value.size() <= 31 &&
        std::none_of(value.begin(), value.end(), [](unsigned char c) { return c < 32 || c == 127; });
}
void SendKick(uint64_t id) {
    Coop::Packet packet; packet.type = Coop::PacketType::Kick;
    auto bytes = Coop::Encode(packet);
    coopnet_send_to(id, bytes.data(), bytes.size());
}
Coop::Packet RosterPacket() {
    Coop::Packet packet; packet.type = Coop::PacketType::Roster; packet.frame = ++rosterRevision;
    auto players = CoopNetwork::GetPlayers(); packet.data.push_back(uint8_t(players.size()));
    for (const auto& player : players) {
        packet.data.push_back(uint8_t(player.number - 1));
        packet.data.push_back(uint8_t((player.ready ? 1 : 0) | (player.active ? 2 : 0)));
        for (int i = 0; i < 8; i++) packet.data.push_back(uint8_t(player.id >> (i * 8)));
        for (int i = 0; i < 4; i++) packet.data.push_back(uint8_t(player.pingMs >> (i * 8)));
        packet.data.push_back(uint8_t(player.name.size()));
        packet.data.insert(packet.data.end(), player.name.begin(), player.name.end());
    }
    return packet;
}
bool ReadRoster(const Coop::Packet& packet) {
    if (host || !CurrentPeer().peerReady || packet.frame <= receivedRosterRevision ||
        packet.data.empty() || packet.data[0] < 1 || packet.data[0] > 4) return false;
    std::vector<CoopNetwork::PlayerInfo> players; std::set<uint64_t> ids; unsigned slots = 0;
    size_t offset = 1;
    for (int n = 0; n < packet.data[0]; n++) {
        if (packet.data.size() - offset < 15) return false;
        CoopNetwork::PlayerInfo player;
        int slot = packet.data[offset++]; uint8_t flags = packet.data[offset++];
        if (slot > 3 || (slots & (1u << slot)) || flags > 3) return false;
        slots |= 1u << slot; player.number = slot + 1; player.ready = flags & 1; player.active = flags & 2;
        for (int i = 0; i < 8; i++) player.id |= uint64_t(packet.data[offset++]) << (i * 8);
        for (int i = 0; i < 4; i++) player.pingMs |= uint32_t(packet.data[offset++]) << (i * 8);
        size_t length = packet.data[offset++];
        if (!player.id || !ids.insert(player.id).second || length > packet.data.size() - offset) return false;
        player.name.assign(packet.data.begin() + offset, packet.data.begin() + offset + length); offset += length;
        if (!ValidPilotName(player.name)) return false;
        player.isHost = slot == 0; player.isLocal = player.id == userId;
        if ((player.isHost && player.id != ownerId) || (player.isLocal && slot != localSlot)) return false;
        players.push_back(std::move(player));
    }
    if (offset != packet.data.size() || !(slots & 1)) return false;
    receivedRoster = std::move(players); receivedRosterRevision = packet.frame; return true;
}
void PumpRoster(Clock::time_point now) {
    if (lobbyId && now - lastRosterSend >= std::chrono::seconds(1)) {
        lastRosterSend = now;
        if (host) { auto packet = RosterPacket(); ForPeers([&] { if (CurrentPeer().peerReady) Send(packet); }); }
        else ForPeers([&] { if (CurrentPeer().peerReady) {
            Coop::Packet packet; packet.type = Coop::PacketType::PilotName;
            auto pilot = ValidPilotName(name) ? name : "Pilot";
            packet.data.assign(pilot.begin(), pilot.end()); Send(packet);
        } });
    }
    for (auto it = kickRetries.begin(); it != kickRetries.end();) {
        if (now - it->second.started >= std::chrono::seconds(5)) {
            coopnet_unpeer(it->first); it = kickRetries.erase(it);
        } else { if (now - it->second.sent >= std::chrono::milliseconds(250)) {
            SendKick(it->first); it->second.sent = now;
        } ++it; }
    }
}








std::array<Coop::Input, 4> appliedInputs{};
Coop::Packet startPacket;
// One immutable native baseline, bounded by the existing replica pool capacities.
constexpr std::array<int, COOP_REPLICA_KINDS> JoinCounts{1,4,60,4,20,100,0,50,40,200,100,1,1,1,4,COOP_STAGE_PAGES,1,1};
constexpr size_t MaxJoinRecords = [] { size_t total = 0; for (int count : JoinCounts) total += count; return total; }();









void ResetJoin() {
    CurrentPeer().joinRecords.clear(); CurrentPeer().joinAcknowledged.clear(); CurrentPeer().joinIncoming.clear();
    CurrentPeer().joinBeginPacket = {}; CurrentPeer().joinCommitPacket = {}; CurrentPeer().snapshotApplied = false;
    CurrentPeer().stableFrames = 0; CurrentPeer().joinCursor = 0; CurrentPeer().joinSend = {};
}
void DropPeer(const char* reason, bool notify = true);
bool ReceiveJoin(const Coop::Packet& packet);
void PumpJoin();
void UpdateHostJoin();
bool PrepareClientJoin();
void RelayShot(int slot);
std::array<uint8_t, 3> sceneDescription{};
bool sceneObserved = false;
int nativeSceneInitialization = 0, receivedSceneInitialization = 0;
Clock::time_point operationStart{}, rateStart{};
void Send(const Coop::Packet& packet) {
    if (!CurrentPeer().peerId) return;
    const auto bytes = Coop::Encode(packet);
    if (!bytes.empty()) coopnet_send_to(CurrentPeer().peerId, bytes.data(), bytes.size());
}
void StopGame() {
    CurrentPeer().peerActive = false; ResetJoin();
    if (gameStarted) {
        SPDLOG_WARN("[Coop session stop] host={} level={} phase={} frame={} state={} next={}",
            host, int(gCurrentLevel), gLevelPhase, frame, int(gGameState), int(gNextGameState));
        gameStarted = false; CoopGame_Stop();
    }
ForPeers([&] {
    CurrentPeer().pendingInputs.clear(); CurrentPeer().pendingShots.clear(); CurrentPeer().receivedShots.clear(); CurrentPeer().shotHistory.clear(); CurrentPeer().inputEdges.clear(); for(auto& edges:CurrentPeer().relayedInputEdges)edges.clear(); CurrentPeer().seenShots.clear();
    CurrentPeer().replicas.clear(); CurrentPeer().receivedReplicaFrames.clear(); CurrentPeer().sentReplicas.clear(); appliedInputs = {};
    CurrentPeer().shotSlots = {}; CurrentPeer().pendingShotStates.clear(); CurrentPeer().receivedShotStates.clear(); CurrentPeer().sentShotStates.clear(); CurrentPeer().seenShotStates.clear();
});
        frame = sceneGeneration = 0;
    ForPeers([&]{CurrentPeer().shotSequence=CurrentPeer().remoteInputFrame=CurrentPeer().acceptedShotSequence=0;CurrentPeer().remoteInputSeen=false;CurrentPeer().peerActive=false;ResetJoin();});
    sceneObserved = false; simulationHz = 0;
    nativeSceneInitialization = receivedSceneInitialization = 0;
}
void BeginGame(int level, bool expert, const uint8_t* planets, bool activePeer = true) {
    CurrentPeer().peerActive = activePeer;
    gameStarted = true; state = CoopNetwork::State::Playing;
    CurrentPeer().lastReceive = rateStart = Clock::now(); rateFrame = 0;
    CoopGame_Start(level, expert, planets, seed);
}
void Fail(const std::string& reason) {
    SPDLOG_ERROR("[Coop session failure] reason={} host={} playing={} level={} phase={} frame={} state={} next={}",
        reason, host, gameStarted, int(gCurrentLevel), gLevelPhase, frame, int(gGameState), int(gNextGameState));
    if (auto logger = spdlog::default_logger()) logger->flush();
    StopGame(); state = CoopNetwork::State::Failed; message = reason;
    requestPending = queryPending = findingGames = false; coopnet_shutdown();
}
void DropPeer(const char* reason, bool notify) {
    if (!host) { Fail(reason); return; }
    if (notify) { Coop::Packet leave; leave.type = Coop::PacketType::Leave; Send(leave); }
    CurrentPeer().peerId = 0; CurrentPeer().peerReady = CurrentPeer().peerActive = false; ++CurrentPeer().joinId; ResetJoin();
    CurrentPeer().pendingInputs.clear(); CurrentPeer().pendingShots.clear(); CurrentPeer().receivedShots.clear(); CurrentPeer().shotHistory.clear(); CurrentPeer().inputEdges.clear(); for(auto& edges:CurrentPeer().relayedInputEdges)edges.clear(); CurrentPeer().seenShots.clear();
    CurrentPeer().replicas.clear(); CurrentPeer().receivedReplicaFrames.clear(); CurrentPeer().sentReplicas.clear(); appliedInputs[RemoteSlot()] = {};
    CurrentPeer().shotSlots = {}; CurrentPeer().pendingShotStates.clear(); CurrentPeer().receivedShotStates.clear(); CurrentPeer().sentShotStates.clear(); CurrentPeer().seenShotStates.clear();
    CurrentPeer().shotSequence = CurrentPeer().acceptedShotSequence = CurrentPeer().remoteInputFrame = 0; CurrentPeer().remoteInputSeen = false;
    if (gameStarted) CoopGame_HidePeer();
    CurrentPeer().roundTripMs = 0; CurrentPeer().probeSent = {};
    lastRosterSend = {};
    message = std::string(reason) + (gameStarted ? " Your mission continues; another player can join." : " Another player can join the lobby.");
}
void Hello(bool acknowledgement = false) {
    Coop::Packet packet; packet.checksum = acknowledgement ? 1 : 0;
    packet.frame = host ? CurrentPeer().slot : localSlot;
    packet.data.assign(buildIdentity.begin(), buildIdentity.end()); Send(packet);
}
void Receive(uint64_t from, const uint8_t* bytes, uint64_t size) {
    if (host && kickedUsers.contains(from)) { SendKick(from); return; }
    auto* sender = FindPeer(from); if (!sender || size > Coop::MaxPacketSize) return;
    PeerScope scope(*sender);
    auto decoded = Coop::Decode({ bytes, static_cast<size_t>(size) });
    if (!decoded) return;
    auto& packet = *decoded; CurrentPeer().lastReceive = Clock::now();
    if (packet.type == Coop::PacketType::Kick) {
        if (!host && from == ownerId) Fail("The host removed you from the game.");
        return;
    }
    if (packet.type == Coop::PacketType::PilotName) {
        std::string pilot(packet.data.begin(), packet.data.end());
        if (host && CurrentPeer().peerReady && ValidPilotName(pilot) && pilot != CurrentPeer().pilotName) {
            CurrentPeer().pilotName = std::move(pilot); lastRosterSend = {};
        }
        return;
    }
    if (packet.type == Coop::PacketType::Roster) { ReadRoster(packet); return; }
    if (packet.type == Coop::PacketType::Ping) {
        Coop::Packet reply; reply.type = Coop::PacketType::Pong; reply.frame = packet.frame; Send(reply); return;
    }
    if (packet.type == Coop::PacketType::Pong) {
        if (packet.frame == CurrentPeer().probeId && CurrentPeer().probeSent != Clock::time_point{}) {
            CurrentPeer().roundTripMs = std::chrono::duration_cast<std::chrono::milliseconds>(Clock::now() - CurrentPeer().probeSent).count();
            CurrentPeer().probeSent = {};
        }
        return;
    }
    if (packet.type == Coop::PacketType::Hello) {
        if (std::string(packet.data.begin(), packet.data.end()) != buildIdentity) {
            DropPeer("The other player has a different multiplayer build or game archives."); return;
        }
        if (!host) { if(packet.frame<1 || packet.frame>3) return; localSlot=int(packet.frame); }
        if (!packet.checksum) Hello(true);
        bool newlyReady = !CurrentPeer().peerReady;
        CurrentPeer().peerReady = true;
        lastRosterSend = {};
        if (host && gameStarted && !CurrentPeer().peerActive && newlyReady) { ResetJoin(); message = "Player "+std::to_string(CurrentPeer().slot+1)+" connected. Waiting for stable scene..."; }
        if (!gameStarted && state != CoopNetwork::State::Starting && state != CoopNetwork::State::WaitingScene) {
            state = CoopNetwork::State::Lobby;
            message = host ? "A player connected. Ready to start." : "Connected as player "+std::to_string(localSlot+1)+". Waiting for the host.";
        }
        return;
    }
    if (packet.type == Coop::PacketType::Leave) { DropPeer("The other player left the session."); return; }
    if (ReceiveJoin(packet)) return;
    if (!host && packet.type == Coop::PacketType::Start) {
        if (packet.data.size() != StartSize || packet.data[0] >= LEVEL_VERSUS || packet.data[1] > 1 ||
            !packet.epoch) return;
        if (gameStarted && packet.epoch != epoch) return;
        if (!gameStarted) {
            StopGame(); epoch = packet.epoch;
            seed = uint32_t(packet.data[2]) | uint32_t(packet.data[3]) << 8 |
                   uint32_t(packet.data[4]) << 16 | uint32_t(packet.data[5]) << 24;
            for (size_t i = 0; i < sharedSettings.size(); ++i) {
                size_t offset = 22 + 4 * i;
                sharedSettings[i] = uint32_t(packet.data[offset]) | uint32_t(packet.data[offset + 1]) << 8 |
                                    uint32_t(packet.data[offset + 2]) << 16 | uint32_t(packet.data[offset + 3]) << 24;
            }
            if(packet.data[SettingsEnd]<1 || packet.data[SettingsEnd]>15)return;
            advertisedPresence=packet.data[SettingsEnd];
            BeginGame(packet.data[0], packet.data[1], packet.data.data() + 6);
            message = "Online co-op - player "+std::to_string(localSlot+1);
        }
        Coop::Packet ack; ack.type = Coop::PacketType::StartAck; ack.epoch = epoch; Send(ack); return;
    }
    if (packet.epoch != epoch || !epoch) return;
    if(host && packet.type==Coop::PacketType::StartAck){CurrentPeer().startAcknowledged=true;return;}
    if (state != CoopNetwork::State::Playing && state != CoopNetwork::State::Loading) return;
    if (!CurrentPeer().peerActive && packet.type != Coop::PacketType::Replica) return;
    int remote = RemoteSlot();
    if (packet.type == Coop::PacketType::Input) {
        bool anyEdges=false;
        for(const auto& value:packet.inputs)anyEdges|=value.pressed!=0;
        if(!host)for(int i=0;i<4;i++)if(i!=localSlot && i!=remote){
            uint16_t accumulated=appliedInputs[i].pressed;
            if(!CurrentPeer().remoteInputSeen || packet.frame>CurrentPeer().remoteInputFrame){appliedInputs[i]=packet.inputs[i];appliedInputs[i].pressed=accumulated;}
            auto& seen=CurrentPeer().relayedInputEdges[i];
            if(packet.inputs[i].pressed && uint64_t(packet.frame)+256>=CurrentPeer().remoteInputFrame && seen.insert(packet.frame).second)appliedInputs[i].pressed|=packet.inputs[i].pressed;
            while(seen.size()>256)seen.erase(seen.begin());
        }
        if(!host && anyEdges && !packet.inputs[remote].pressed){Coop::Packet ack;ack.type=Coop::PacketType::InputAck;ack.epoch=epoch;ack.frame=packet.frame;Send(ack);}
        auto& input = packet.inputs[remote];
        uint16_t edges = appliedInputs[remote].pressed;
        if (!CurrentPeer().remoteInputSeen || packet.frame > CurrentPeer().remoteInputFrame) {
            appliedInputs[remote] = input; appliedInputs[remote].pressed = edges;
            CurrentPeer().remoteInputFrame = packet.frame; CurrentPeer().remoteInputSeen = true;
        }
        if (input.pressed) {
            Coop::Packet ack; ack.type = Coop::PacketType::InputAck; ack.epoch = epoch; ack.frame = packet.frame; Send(ack);
            if (uint64_t(packet.frame) + 256 >= CurrentPeer().remoteInputFrame && CurrentPeer().inputEdges.insert(packet.frame).second)
                appliedInputs[remote].pressed |= input.pressed;
            while (CurrentPeer().inputEdges.size() > 256) CurrentPeer().inputEdges.erase(CurrentPeer().inputEdges.begin());
        }
    } else if (packet.type == Coop::PacketType::InputAck) CurrentPeer().pendingInputs.erase(packet.frame);
    else if (packet.type == Coop::PacketType::ShotAck) {
        if (packet.checksum == sceneGeneration) CurrentPeer().pendingShots.erase(packet.frame);
    }
    else if (packet.type == Coop::PacketType::ShotStateAck) {
        if (packet.checksum == sceneGeneration) CurrentPeer().pendingShotStates.erase({ packet.inputs[0].settings, packet.frame });
    }
    else if (packet.type == Coop::PacketType::ShotState) {
        if (packet.checksum != sceneGeneration || !CoopGame_ValidateReplica(packet.data.data(), packet.data.size()) ||
            packet.data[0] != COOP_SHOT || (host && packet.data[1] != remote)) return;
        ShotKey key{ packet.data[1], packet.frame };
        if (CurrentPeer().seenShotStates.contains(key)) {
            Coop::Packet ack; ack.type = Coop::PacketType::ShotStateAck; ack.epoch = epoch;
            ack.checksum = sceneGeneration; ack.frame = packet.frame; ack.inputs[0].settings = key.first; Send(ack);
        } else if (CurrentPeer().receivedShotStates.size() < 128) CurrentPeer().receivedShotStates.try_emplace(key, std::move(packet));
    }
    else if (packet.type == Coop::PacketType::Shot) {
        if (!CoopGame_ValidateReplica(packet.data.data(), packet.data.size()) ||
            packet.data[0] != COOP_SHOT || (host ? packet.data[1] != remote : packet.data[1] == localSlot)) return;
        if ((packet.checksum == sceneGeneration && (packet.frame <= CurrentPeer().acceptedShotSequence || CurrentPeer().seenShots.contains(packet.frame))) ||
            packet.checksum < sceneGeneration) {
            Coop::Packet ack; ack.type = Coop::PacketType::ShotAck; ack.epoch = epoch;
            ack.frame = packet.frame; ack.checksum = packet.checksum; Send(ack);
        } else if (packet.checksum == sceneGeneration && CurrentPeer().receivedShots.size() < 128)
            CurrentPeer().receivedShots.try_emplace(packet.frame, packet);
    } else if (packet.type == Coop::PacketType::Replica) {
        if (state == CoopNetwork::State::Loading) {
            if (packet.checksum != CurrentPeer().joinGeneration || packet.frame <= CurrentPeer().joinFrame ||
                !CoopGame_ValidateReplica(packet.data.data(), packet.data.size())) return;
            auto key = std::make_pair(packet.data[0], packet.data[1]);
            if (!CurrentPeer().receivedReplicaFrames.contains(key) || packet.frame > CurrentPeer().receivedReplicaFrames[key]) {
                CurrentPeer().receivedReplicaFrames[key] = packet.frame; CurrentPeer().replicas[key] = std::move(packet);
            }
            return;
        }

        if (!CoopGame_ValidateReplica(packet.data.data(), packet.data.size()) || packet.data[0] == COOP_SHOT) return;
        int kind = packet.data[0], index = packet.data[1];
        if (host && (kind != COOP_PLAYER || index != remote)) return;
        if (!host && kind == COOP_WORLD) {
            if (packet.checksum < sceneGeneration) return;
            if (packet.checksum > sceneGeneration) {
                std::array<uint8_t, 3> description{ packet.data[2], packet.data[3], packet.data[4] };
                int initialization = CoopGame_ReadSceneInitialization(packet.data.data(), packet.data.size());
                // Mode changes can return to an earlier scene label. Only native PLAY_INIT
                // advances this counter; repeated labels alone never imply a restart.
                bool restart = sceneObserved && initialization != receivedSceneInitialization &&
                               description[0] == sceneDescription[0] && description[1] == sceneDescription[1];
                receivedSceneInitialization = initialization;
                sceneDescription = description;
                sceneObserved = true;
                sceneGeneration = packet.checksum;
                CurrentPeer().replicas.clear(); CurrentPeer().receivedReplicaFrames.clear(); CurrentPeer().receivedShots.clear(); CurrentPeer().seenShots.clear();
                CurrentPeer().pendingShots.clear(); CurrentPeer().shotHistory.clear(); CurrentPeer().shotSequence = CurrentPeer().acceptedShotSequence = 0;
                CurrentPeer().shotSlots = {}; CurrentPeer().pendingShotStates.clear(); CurrentPeer().receivedShotStates.clear(); CurrentPeer().sentShotStates.clear(); CurrentPeer().seenShotStates.clear();
                CoopGame_ReadSceneMetadata(packet.data.data(), packet.data.size());
                CoopGame_EnterScene(packet.data[2], packet.data[3], packet.data[4], restart);
            }
        }
        if (!sceneGeneration || packet.checksum != sceneGeneration) return;
        auto key = std::make_pair(kind, index);
        auto previous = CurrentPeer().receivedReplicaFrames.find(key);
        if (previous != CurrentPeer().receivedReplicaFrames.end() && packet.frame <= previous->second) return;
        CurrentPeer().receivedReplicaFrames[key] = packet.frame;
        CurrentPeer().replicas[key] = std::move(packet);
    }
}
void Connected(uint64_t id) { userId = id; }
void Disconnected(bool intentional) {
    if (!intentional && state != CoopNetwork::State::Offline && state != CoopNetwork::State::Failed)
        Fail("Lost the CoopNet connection. Reopen Multiplayer to reconnect.");
}
void LobbyCreated(uint64_t id, const char*, const char*, const char*, const char*, uint16_t) {
    lobbyId = id; ownerId = userId; state = CoopNetwork::State::Hosting;
    message = "Lobby created. Share the lobby code or ask your friend to refresh the list.";
}
void LobbyJoined(uint64_t id,uint64_t joined,uint64_t owner,uint64_t) {
    lobbyId=id;ownerId=owner;
    uint64_t remote = host ? (joined==userId ? 0 : joined) : owner;
    if (host && kickedUsers.contains(remote)) {
        kickRetries[remote] = {Clock::now(), {}}; SendKick(remote); return;
    }
    if(!remote || remote==userId || FindPeer(remote)) return;
    PeerSession* added=nullptr;
    if(host){for(size_t i=0;i<peers.size();i++)if(!peers[i].peerId){added=&peers[i];*added={};added->slot=int(i)+1;break;}}
    else { added=&peers[0];*added={};added->slot=0; }
    if(!added)return;
    added->peerId=remote;added->connectedAt=added->lastReceive=Clock::now();
    PeerScope scope(*added);Hello();message="Connecting to players...";
}
void LobbyLeft(uint64_t id,uint64_t left){if(id!=lobbyId)return;kickRetries.erase(left);if(auto* peer=FindPeer(left)){PeerScope scope(*peer);DropPeer("A player left the lobby.");}}
void PeerConnected(uint64_t id){if(auto* peer=FindPeer(id)){PeerScope scope(*peer);peer->lastReceive=Clock::now();Hello();}}
void PeerDisconnected(uint64_t id){if(auto* peer=FindPeer(id)){PeerScope scope(*peer);DropPeer("Lost connection to a player.");}}
void Error(MPacketErrorNumber error, uint64_t tag) {
    if (host && error == MERR_PEER_FAILED) {
        if (auto* peer = FindPeer(tag)) { PeerScope scope(*peer); DropPeer("Could not connect to this player."); }
        return;
    }
    const char* errors[] = { "CoopNet error", "Lobby not found", "Lobby is full", "Could not join lobby",
                            "Incorrect lobby password", "CoopNet protocol mismatch", "Could not connect to the other player" };
    Fail(error >= 0 && error < MERR_MAX ? errors[error] : "CoopNet error");
}
void LobbyListed(uint64_t id, uint64_t, uint16_t count, uint16_t capacity, const char* game,
                 const char* version, const char* hostname, const char*, const char* description) {
    if (strcmp(game, GameName) || lobbies.size() >= 256) return;
    lobbies.push_back({ id, count, capacity, hostname, version, description });
}
void ListFinished() { findingGames = false; message = lobbies.empty() ? "No Starship lobbies found. Host one or enter a lobby code." : "Choose a Starship lobby."; }
void Initialize(const char* playerName) {
    if (coopnet_is_connected()) return;
    gCoopNetCallbacks = {};
    gCoopNetCallbacks.OnConnected = Connected; gCoopNetCallbacks.OnDisconnected = Disconnected;
    gCoopNetCallbacks.OnLobbyCreated = LobbyCreated; gCoopNetCallbacks.OnLobbyJoined = LobbyJoined;
    gCoopNetCallbacks.OnLobbyLeft = LobbyLeft; gCoopNetCallbacks.OnLobbyListGot = LobbyListed;
    gCoopNetCallbacks.OnLobbyListFinish = ListFinished; gCoopNetCallbacks.OnReceive = Receive;
    gCoopNetCallbacks.OnError = Error; gCoopNetCallbacks.OnPeerConnected = PeerConnected;
    gCoopNetCallbacks.OnPeerDisconnected = PeerDisconnected;
    state = CoopNetwork::State::Connecting; operationStart = Clock::now(); message = "Connecting to CoopNet...";
    std::ostringstream identity; identity << BuildVersion << '/' << std::hex << hashFile();
    for (const char* filename : { "sf64.o2r", "starship.o2r" }) {
        std::ifstream input(filename, std::ios::binary); std::array<uint8_t, 65536> buffer;
        uint32_t digest = 2166136261u;
        while (input.read(reinterpret_cast<char*>(buffer.data()), buffer.size()) || input.gcount())
            digest = Coop::Hash({ buffer.data(), static_cast<size_t>(input.gcount()) }, digest);
        identity << '/' << digest;
    }
    buildIdentity = identity.str(); std::random_device random;
    uint64_t instance = uint64_t(random()) << 32 | random();
    if (coopnet_begin("net.coop64.us", 34197, playerName, instance) != COOPNET_OK) Fail("Could not connect to CoopNet.");
}
}
namespace CoopNetwork {
const char* GetBuildVersion() { return BuildVersion; }
Status GetStatus() {
    bool ready=false;uint32_t ping=0;for(const auto& peer:peers)if(peer.peerId){ready|=peer.peerReady;ping=std::max(ping,peer.roundTripMs);}
    return { state, host, ready, lobbyId, frame, message, ping, simulationHz, findingGames, host ? 1 : (ready ? localSlot + 1 : 0) };
}
std::vector<PlayerInfo> GetPlayers() {
    if (!lobbyId || state == State::Failed) return {};
    if (!host) return receivedRoster;
    std::vector<PlayerInfo> players;
    players.push_back({userId, 1, ValidPilotName(name) ? name : "Pilot", true, gameStarted, true, true, 0});
    for (const auto& peer : peers) if (peer.peerId) {
        players.push_back({peer.peerId, peer.slot + 1, peer.pilotName.empty() ? "Connecting pilot" : peer.pilotName,
            peer.peerReady, peer.peerActive, false, false, peer.roundTripMs});
    }
    return players;
}
bool KickPlayer(uint64_t id) {
    if (!host || !lobbyId || !id || id == userId) return false;
    auto* peer = FindPeer(id); if (!peer) return false;
    kickedUsers.insert(id); kickRetries[id] = {Clock::now(), Clock::now()}; SendKick(id);
    PeerScope scope(*peer); DropPeer("The host removed a player.", false); return true;
}
const std::vector<Lobby>& GetLobbies() { return lobbies; }
void Leave() {
    ForPeers([&] { Coop::Packet packet; packet.type = Coop::PacketType::Leave; Send(packet); });
    StopGame(); state = State::Offline; message = "Offline"; CurrentPeer().peerId = lobbyId = 0;
    coopnet_shutdown(); coopnet_update(); gCoopNetCallbacks = {};
    userId = CurrentPeer().peerId = ownerId = lobbyId = requestedLobby = epoch = 0;
    CurrentPeer().peerReady = requestPending = queryPending = findingGames = false; CurrentPeer().joinId = 0; lobbies.clear(); password.clear();
    peers={};selectedPeer=&peers[0];localSlot=0;advertisedPresence=1;
    receivedRoster.clear(); rosterRevision = receivedRosterRevision = 0; lastRosterSend = {};
    kickedUsers.clear(); kickRetries.clear();
}
void Host(const char* playerName, const char* lobbyPassword) {
    Leave(); host = true; name = playerName; password = lobbyPassword; requestPending = true; Initialize(name.c_str());
}
void Browse(const char* playerName, const char* lobbyPassword) {
    if (gameStarted || lobbyId) return;
    if (state == State::Failed) Leave();
    name = playerName; password = lobbyPassword; host = false; lobbies.clear(); queryPending = findingGames = true; operationStart = Clock::now(); Initialize(name.c_str());
}
void Join(const char* playerName, uint64_t lobby, const char* lobbyPassword) {
    if (!lobby) return;
    Leave(); host = false; name = playerName; password = lobbyPassword; requestedLobby = lobby;
    requestPending = true; Initialize(name.c_str());
}
void Start(int level, bool expert) {
    if (!host || (state != State::Lobby && state != State::Hosting) || level < 0 || level >= LEVEL_VERSUS) return;
    std::random_device random; epoch = random(); if (!epoch) epoch = 1; seed = random();
    startPacket = {}; startPacket.type = Coop::PacketType::Start; startPacket.epoch = epoch;
    startPacket.data = { static_cast<uint8_t>(level), static_cast<uint8_t>(expert) };
    for (int i = 0; i < 4; ++i) startPacket.data.push_back(static_cast<uint8_t>(seed >> (8 * i)));
    auto planets = reinterpret_cast<const uint8_t*>(gSaveFile.save.data.planet);
    startPacket.data.insert(startPacket.data.end(), planets, planets + 16);
    for (size_t key = 0; key < sharedSettings.size(); ++key) {
        sharedSettings[key] = CVarGetInteger(SharedKeys[key].name, SharedKeys[key].fallback);
        if (std::string(SharedKeys[key].name).starts_with("gDebug") || std::string(SharedKeys[key].name).starts_with("gLTo") ||
            !strcmp(SharedKeys[key].name, "gSpawnerMod")) sharedSettings[key] = 0;
        for (int byte = 0; byte < 4; ++byte)
            startPacket.data.push_back(static_cast<uint8_t>(uint32_t(sharedSettings[key]) >> (8 * byte)));
    }
    uint8_t startingPresence=1;for(auto& peer:peers)if(peer.peerId && peer.peerReady)startingPresence|=uint8_t(1u<<peer.slot);
    startPacket.data.push_back(startingPresence);
    BeginGame(level,expert,startPacket.data.data()+6,false);
    ForPeers([&]{if(CurrentPeer().peerReady){CurrentPeer().peerActive=true;CurrentPeer().startAcknowledged=false;Send(startPacket);}});
    message="Mission started. Up to three friends can join at a stable scene.";

}
}
extern "C" void CoopNetwork_Pump(void) {
    coopnet_update(); auto now = Clock::now();
    PumpRoster(now);
    if (coopnet_is_connected() && userId) {
        if (queryPending) { queryPending = false; state = CoopNetwork::State::Browsing; message = "Searching for games...";
            if (coopnet_lobby_list_get(GameName, password.c_str()) != COOPNET_OK) Fail("Could not search for games. Try Refresh games again."); }
        if (requestPending) {
            requestPending = false;
            if (host) coopnet_lobby_create(GameName, BuildVersion, name.c_str(), "Four-player co-op", 4,
                                           password.c_str(), "Four-player shared campaign");
            else { state = CoopNetwork::State::Joining; coopnet_lobby_join(requestedLobby, password.c_str()); }
        }
    }
    if ((findingGames || state == CoopNetwork::State::Starting || (!CurrentPeer().peerId &&
         (state == CoopNetwork::State::Connecting || state == CoopNetwork::State::Joining))) &&
        now - operationStart > std::chrono::seconds(30)) {
        Fail("Connection timed out. Retry from Multiplayer."); return;
    }
    if (gameStarted && now - rateStart >= std::chrono::seconds(1)) {
        simulationHz = float(frame - rateFrame) / std::chrono::duration<float>(now - rateStart).count();
        rateStart = now; rateFrame = frame;
    }
    ForPeers([&] {
    if (gameStarted && CurrentPeer().peerId && now - CurrentPeer().lastReceive > std::chrono::seconds(15)) { DropPeer("The other player stopped responding."); return; }
    if (CurrentPeer().peerId && !CurrentPeer().peerReady && now - CurrentPeer().connectedAt > std::chrono::seconds(30)) {
        DropPeer("The other player did not complete the connection. Both players should leave, reopen the same build, and create a fresh lobby. Check that Windows Firewall allows Starship.exe from its current folder.");
        return;
    }
    if (CurrentPeer().peerReady && now - CurrentPeer().lastProbe >= std::chrono::seconds(1) &&
        (CurrentPeer().probeSent == Clock::time_point{} || now - CurrentPeer().probeSent >= std::chrono::seconds(2))) {
        Coop::Packet probe; probe.type = Coop::PacketType::Ping; probe.frame = ++CurrentPeer().probeId;
        CurrentPeer().probeSent = CurrentPeer().lastProbe = now; Send(probe);
    }
    PumpJoin();
    if (now - CurrentPeer().lastSend < std::chrono::milliseconds(25)) return;
    CurrentPeer().lastSend = now;
    if (CurrentPeer().peerId && !CurrentPeer().peerReady) Hello();
    if (state == CoopNetwork::State::Starting || (host && gameStarted && CurrentPeer().peerActive && !CurrentPeer().startAcknowledged)) Send(startPacket);
    if (state == CoopNetwork::State::Playing) {
        for (const auto& [number, packet] : CurrentPeer().pendingInputs) Send(packet);
        for (const auto& [number, packet] : CurrentPeer().pendingShots) Send(packet);
        for (const auto& [key, packet] : CurrentPeer().pendingShotStates) Send(packet);
    }
    });
}
namespace {

void JoinPut(std::vector<uint8_t>& bytes, uint32_t value) {
    for (int i = 0; i < 4; i++) bytes.push_back(uint8_t(value >> (8 * i)));
}
uint32_t JoinGet(const std::vector<uint8_t>& bytes, size_t offset) {
    uint32_t value = 0; for (int i = 0; i < 4; i++) value |= uint32_t(bytes[offset + i]) << (8 * i); return value;
}
void SendJoinControl(Coop::PacketType type, uint32_t ordinal = 0) {
    Coop::Packet packet; packet.type = type; packet.epoch = epoch; packet.checksum = CurrentPeer().joinId; packet.frame = ordinal; Send(packet);
}
void WaitForScene() {
    ++CurrentPeer().joinId; ResetJoin(); CoopGame_HidePeer();
    message = "Player "+std::to_string(CurrentPeer().slot+1)+" is waiting for stable scene...";
    SendJoinControl(Coop::PacketType::JoinWaiting);
}
void CaptureJoin() {
    CoopGame_SpawnPeer();
    ++CurrentPeer().joinId; ResetJoin(); CurrentPeer().joinGeneration = sceneGeneration; CurrentPeer().joinFrame = frame;
    CurrentPeer().joinDigest = 2166136261u;
    std::array<uint8_t, Coop::MaxPacketSize - Coop::PacketOverhead> bytes;
    for (int kind = 0; kind < COOP_REPLICA_KINDS; kind++) for (int index = 0; index < JoinCounts[kind]; index++) {
        size_t count = CoopGame_WriteReplica(kind, index, bytes.data(), bytes.size());
        if (!count) continue;
        if (!CoopGame_ValidateReplica(bytes.data(), count)) { CoopGame_HidePeer(); DropPeer("Could not prepare the current mission for joining."); return; }
        Coop::Packet record; record.type = Coop::PacketType::JoinRecord; record.epoch = epoch;
        record.checksum = CurrentPeer().joinId; record.frame = uint32_t(CurrentPeer().joinRecords.size()); record.data.assign(bytes.begin(), bytes.begin() + count);
        CurrentPeer().joinDigest = Coop::Hash(record.data, CurrentPeer().joinDigest); CurrentPeer().joinRecords.push_back(std::move(record));
    }
    CoopGame_HidePeer();
    if (CurrentPeer().joinRecords.size() < 3) { DropPeer("The mission is not ready for joining."); return; }
    CurrentPeer().joinAcknowledged.assign(CurrentPeer().joinRecords.size(), false);
    CurrentPeer().joinBeginPacket = startPacket; CurrentPeer().joinBeginPacket.type = Coop::PacketType::JoinBegin;
    CurrentPeer().joinBeginPacket.frame = frame; CurrentPeer().joinBeginPacket.checksum = CurrentPeer().joinId;
    CurrentPeer().joinBeginPacket.data[0] = uint8_t(gCurrentLevel); CurrentPeer().joinBeginPacket.data[1] = uint8_t(gExpertMode);
    auto planets = reinterpret_cast<const uint8_t*>(gSaveFile.save.data.planet);
    std::copy(planets, planets + 16, CurrentPeer().joinBeginPacket.data.begin() + 6);
    CurrentPeer().joinBeginPacket.data.push_back(uint8_t(gLevelPhase)); CurrentPeer().joinBeginPacket.data.push_back(uint8_t(gLevelMode));
    JoinPut(CurrentPeer().joinBeginPacket.data, uint32_t(CurrentPeer().joinRecords.size())); JoinPut(CurrentPeer().joinBeginPacket.data, sceneGeneration); JoinPut(CurrentPeer().joinBeginPacket.data, CurrentPeer().joinDigest);
    CurrentPeer().joinStarted = Clock::now(); CurrentPeer().sentReplicas.clear();
    message = "Player "+std::to_string(CurrentPeer().slot+1)+" is loading the current mission..."; Send(CurrentPeer().joinBeginPacket);
}
void UpdateHostJoin() {
    if (!host || !CurrentPeer().peerReady || CurrentPeer().peerActive) return;
    if (!CurrentPeer().joinRecords.empty()) {
        if (CurrentPeer().joinGeneration != sceneGeneration || !CoopGame_StableScene()) WaitForScene();
        return;
    }
    if (CoopGame_StableScene()) { if (++CurrentPeer().stableFrames >= 8) CaptureJoin(); }
    else CurrentPeer().stableFrames = 0;
}
void PumpJoin() {
    if (!CurrentPeer().peerReady) return;
    auto now = Clock::now();
    if (host && gameStarted) {
        if (!CurrentPeer().joinCommitPacket.data.empty()) {
            if (now - CurrentPeer().joinSend >= std::chrono::milliseconds(100)) { CurrentPeer().joinSend = now; Send(CurrentPeer().joinCommitPacket); }
            return;
        }
        if (CurrentPeer().peerActive) return;
        if (CurrentPeer().joinRecords.empty()) {
            if (now - CurrentPeer().joinSend >= std::chrono::milliseconds(500)) { CurrentPeer().joinSend = now; SendJoinControl(Coop::PacketType::JoinWaiting); }
            return;
        }
        if (now - CurrentPeer().joinStarted > std::chrono::seconds(30)) { DropPeer("A player could not finish loading the mission."); return; }
        if (now - CurrentPeer().joinSend < std::chrono::milliseconds(50)) return;
        CurrentPeer().joinSend = now; Send(CurrentPeer().joinBeginPacket);
        size_t examined = 0, sent = 0;
        while (examined++ < CurrentPeer().joinRecords.size() && sent < 16) {
            size_t index = CurrentPeer().joinCursor++ % CurrentPeer().joinRecords.size();
            if (!CurrentPeer().joinAcknowledged[index]) { Send(CurrentPeer().joinRecords[index]); ++sent; }
        }
    } else if (!host && state == CoopNetwork::State::Loading && CurrentPeer().snapshotApplied && now - CurrentPeer().joinSend >= std::chrono::milliseconds(100)) {
        CurrentPeer().joinSend = now; SendJoinControl(Coop::PacketType::JoinReady);
    }
}
bool ReceiveJoin(const Coop::Packet& packet) {
    using Type = Coop::PacketType;
    if (packet.type < Type::JoinWaiting || packet.type > Type::JoinCommitAck) return false;
    if (!CurrentPeer().peerReady) return true;
    if (packet.type == Type::JoinWaiting && !host) {
        if (CurrentPeer().peerActive || packet.checksum < CurrentPeer().joinId || (gameStarted && packet.epoch != epoch)) return true;
        if (state == CoopNetwork::State::Loading) StopGame();
        CurrentPeer().joinId = packet.checksum; state = CoopNetwork::State::WaitingScene; message = "Waiting for stable scene...";
        return true;
    }
    if (packet.type == Type::JoinBegin && !host) {
        if (CurrentPeer().peerActive || !packet.epoch || !packet.checksum || packet.data.size() != StartSize + 14 ||
            packet.data[0] >= LEVEL_VERSUS || packet.data[1] > 1 || packet.data[StartSize] > 10 ||
            packet.data[StartSize + 1] >= LEVELMODE_MAX || packet.checksum < CurrentPeer().joinId) return true;
        if (gameStarted && packet.checksum == CurrentPeer().joinId) return true;
        uint32_t count = JoinGet(packet.data, StartSize + 2), generation = JoinGet(packet.data, StartSize + 6);
        if (count < 3 || count > MaxJoinRecords || !generation) return true;
        StopGame(); epoch = packet.epoch; CurrentPeer().joinId = packet.checksum; CurrentPeer().joinGeneration = generation; CurrentPeer().joinFrame = packet.frame;
        CurrentPeer().joinLevel = packet.data[0]; CurrentPeer().joinPhase = packet.data[StartSize]; CurrentPeer().joinMode = packet.data[StartSize + 1];
        CurrentPeer().joinDigest = JoinGet(packet.data, StartSize + 10); CurrentPeer().joinIncoming.resize(count);
        seed = JoinGet(packet.data, 2);
        for (size_t i = 0; i < sharedSettings.size(); i++) sharedSettings[i] = JoinGet(packet.data, 22 + 4 * i);
        BeginGame(CurrentPeer().joinLevel, packet.data[1], packet.data.data() + 6, false);
        gNextLevelPhase = CurrentPeer().joinPhase;
        state = CoopNetwork::State::Loading; message = "Loading current mission...";
        CurrentPeer().joinStarted = Clock::now(); return true;
    }
    if (packet.epoch != epoch || packet.checksum != CurrentPeer().joinId) return true;
    if (packet.type == Type::JoinRecord && !host && state == CoopNetwork::State::Loading) {
        if (packet.frame >= CurrentPeer().joinIncoming.size() || !CoopGame_ValidateReplica(packet.data.data(), packet.data.size()) ||
            packet.data[2] != CurrentPeer().joinLevel || packet.data[3] != CurrentPeer().joinPhase || packet.data[4] != CurrentPeer().joinMode) return true;
        auto& record = CurrentPeer().joinIncoming[packet.frame];
        if (record && *record != packet.data) { Fail("The joining snapshot changed unexpectedly. Please reconnect."); return true; }
        record = packet.data; SendJoinControl(Type::JoinRecordAck, packet.frame); return true;
    }
    if (packet.type == Type::JoinRecordAck && host && packet.frame < CurrentPeer().joinAcknowledged.size()) {
        CurrentPeer().joinAcknowledged[packet.frame] = true; return true;
    }
    if (packet.type == Type::JoinReady && host) {
        if (!CurrentPeer().joinCommitPacket.data.empty()) { Send(CurrentPeer().joinCommitPacket); return true; }
        if (CurrentPeer().peerActive || CurrentPeer().joinRecords.empty()) return true;
        if (CurrentPeer().joinGeneration != sceneGeneration || !CoopGame_StableScene()) { WaitForScene(); return true; }
        CoopGame_SpawnPeer(); CurrentPeer().peerActive = true;CurrentPeer().startAcknowledged=true; CurrentPeer().sentReplicas.clear();
        CurrentPeer().joinCommitPacket = {}; CurrentPeer().joinCommitPacket.type = Type::JoinCommit; CurrentPeer().joinCommitPacket.epoch = epoch;
        CurrentPeer().joinCommitPacket.checksum = CurrentPeer().joinId; CurrentPeer().joinCommitPacket.frame = frame;
        std::array<uint8_t, Coop::MaxPacketSize - Coop::PacketOverhead> bytes;
        size_t count = CoopGame_WriteReplica(COOP_PLAYER, RemoteSlot(), bytes.data(), bytes.size());
        CurrentPeer().joinCommitPacket.data.assign(bytes.begin(), bytes.begin() + count);
        message = "Online co-op - player 1"; Send(CurrentPeer().joinCommitPacket); return true;
    }
    if (packet.type == Type::JoinCommit && !host) {
        if (CurrentPeer().peerActive) { SendJoinControl(Type::JoinCommitAck); return true; }
        if (state != CoopNetwork::State::Loading || !CurrentPeer().snapshotApplied || packet.data.size() < 5 ||
            packet.data[0] != COOP_PLAYER || packet.data[1] != localSlot || !CoopGame_ValidateReplica(packet.data.data(), packet.data.size())) return true;
        CoopGame_SetBootstrap(true);
        for (const auto& [key, live] : CurrentPeer().replicas) CoopGame_ReadReplica(live.data.data(), live.data.size());
        CurrentPeer().replicas.clear();
        if (!CoopGame_ReadReplica(packet.data.data(), packet.data.size())) { CoopGame_SetBootstrap(false); return true; }
        CurrentPeer().peerActive = true; frame = packet.frame; state = CoopNetwork::State::Playing;
        CoopGame_FinishBootstrap(); message = "Online co-op - player "+std::to_string(localSlot+1);
        CurrentPeer().joinIncoming.clear(); SendJoinControl(Type::JoinCommitAck); return true;
    }
    if (packet.type == Type::JoinCommitAck && host && CurrentPeer().peerActive) {
        ResetJoin(); message = "Online co-op - player 1"; return true;
    }
    return true;
}
bool PrepareClientJoin() {
    if (CurrentPeer().snapshotApplied) return false;
    if (Clock::now() - CurrentPeer().joinStarted > std::chrono::seconds(30)) { Fail("Could not load the current mission. Please reconnect."); return true; }
    bool ready = CoopGame_PrepareLateJoinScene(CurrentPeer().joinLevel, CurrentPeer().joinPhase, CurrentPeer().joinMode);
    size_t complete = std::count_if(CurrentPeer().joinIncoming.begin(), CurrentPeer().joinIncoming.end(), [](const auto& record) { return record.has_value(); });
    message = "Loading current mission... " + std::to_string(complete) + "/" + std::to_string(CurrentPeer().joinIncoming.size());
    if (!ready) {
        uint16_t buttons[4]{}; int8_t sticks[4]{};
        CoopGame_Apply(buttons, buttons, sticks, sticks, sticks, sticks, seed);
        return true; // Only native allocation/setup may run before the baseline is complete.
    }
    if (complete != CurrentPeer().joinIncoming.size()) return false;
    uint32_t digest = 2166136261u;
    std::set<std::pair<int,int>> unique;
    for (const auto& record : CurrentPeer().joinIncoming) {
        digest = Coop::Hash(*record, digest);
        if (!unique.emplace((*record)[0], (*record)[1]).second) { Fail("Duplicate entries in joining snapshot."); return true; }
    }
    if (digest != CurrentPeer().joinDigest || !unique.contains({COOP_WORLD,0}) || !unique.contains({COOP_PLAYER,0}) || !unique.contains({COOP_PLAYER,localSlot})) {
        Fail("The joining snapshot did not match the host. Please reconnect."); return true;
    }
    CoopGame_SetBootstrap(true);
    for (const auto& record : CurrentPeer().joinIncoming) if (!CoopGame_ReadReplica(record->data(), record->size())) {
        CoopGame_SetBootstrap(false); Fail("Could not restore the current mission. Please reconnect."); return true;
    }
    CoopGame_SetBootstrap(false);
    for (const auto& record : CurrentPeer().joinIncoming) if ((*record)[0] == COOP_WORLD)
        receivedSceneInitialization = CoopGame_ReadSceneInitialization(record->data(), record->size());
    sceneGeneration = CurrentPeer().joinGeneration; sceneDescription = {uint8_t(CurrentPeer().joinLevel),uint8_t(CurrentPeer().joinPhase),uint8_t(CurrentPeer().joinMode)}; sceneObserved = true;
    CurrentPeer().snapshotApplied = true; message = "Joining current mission...";
    SendJoinControl(Coop::PacketType::JoinReady); return false;
}

void PublishReplica(int kind, int index, bool force = false) {
    std::array<uint8_t, Coop::MaxPacketSize - Coop::PacketOverhead> buffer;
    size_t size = CoopGame_WriteReplica(kind, index, buffer.data(), buffer.size());
    if (!size || !sceneGeneration) return;
    auto key = std::make_pair(kind, index);
    std::vector<uint8_t> bytes(buffer.begin(), buffer.begin() + size);
    if (!force && CurrentPeer().sentReplicas[key] == bytes) return;
    CurrentPeer().sentReplicas[key] = bytes;
    Coop::Packet packet; packet.type = Coop::PacketType::Replica; packet.epoch = epoch;
    packet.frame = frame; packet.checksum = sceneGeneration; packet.data = std::move(bytes); Send(packet);
}
void ApplyReplicas() {
    for (auto it = CurrentPeer().replicas.begin(); it != CurrentPeer().replicas.end();) {
        auto& packet = it->second;
        if (CoopGame_ReadReplica(packet.data.data(), packet.data.size())) it = CurrentPeer().replicas.erase(it);
        else ++it;
    }
    for (auto it = CurrentPeer().receivedShots.begin(); it != CurrentPeer().receivedShots.end();) {
        auto& packet = it->second;
        if (CoopGame_ReadReplica(packet.data.data(), packet.data.size())) {
            int slot = CoopGame_LastReceivedShotSlot();
            if (slot >= 0 && slot < int(CurrentPeer().shotSlots.size())) {
                if (CurrentPeer().shotSlots[slot]) CurrentPeer().sentShotStates.erase(*CurrentPeer().shotSlots[slot]);
                CurrentPeer().shotSlots[slot] = ShotKey{ packet.data[1], packet.frame };
            }
            if(host && slot>=0) RelayShot(slot);
            CurrentPeer().seenShots.insert(packet.frame);
            while (CurrentPeer().seenShots.contains(CurrentPeer().acceptedShotSequence + 1)) ++CurrentPeer().acceptedShotSequence;
            while (CurrentPeer().seenShots.size() > 256) CurrentPeer().seenShots.erase(CurrentPeer().seenShots.begin());
            Coop::Packet ack; ack.type = Coop::PacketType::ShotAck; ack.epoch = epoch;
            ack.frame = packet.frame; ack.checksum = sceneGeneration; Send(ack);
            it = CurrentPeer().receivedShots.erase(it);
        } else ++it;
    }
    for (auto it = CurrentPeer().receivedShotStates.begin(); it != CurrentPeer().receivedShotStates.end();) {
        int slot = -1;
        for (int i = 0; i < int(CurrentPeer().shotSlots.size()); i++) if (CurrentPeer().shotSlots[i] && *CurrentPeer().shotSlots[i] == it->first) { slot = i; break; }
        bool past = slot < 0 && it->first.second <=
                    (it->first.first == localSlot ? CurrentPeer().shotSequence : CurrentPeer().acceptedShotSequence);
        auto& packet = it->second;
        if (past || (slot >= 0 && CoopGame_ReadShotResult(packet.data.data(), packet.data.size(), slot))) {
            CurrentPeer().seenShotStates.insert(it->first);
            while (CurrentPeer().seenShotStates.size() > 256) CurrentPeer().seenShotStates.erase(CurrentPeer().seenShotStates.begin());
            Coop::Packet ack; ack.type = Coop::PacketType::ShotStateAck; ack.epoch = epoch;
            ack.checksum = sceneGeneration; ack.frame = it->first.second; ack.inputs[0].settings = it->first.first; Send(ack);
            it = CurrentPeer().receivedShotStates.erase(it);
        } else ++it;
    }
}
}
extern "C" bool CoopNetwork_BeforeFrame(void) {
    CoopNetwork_Pump(); if (!gameStarted) return true;
    if (!host && state == CoopNetwork::State::Loading) return PrepareClientJoin();
    ForPeers([&] { ApplyReplicas(); });
    CoopGame_AdvancePresentation();
    int local = localSlot;
    Coop::Input input;
    CoopGame_Capture(&input.held, &input.pressed, &input.rawX, &input.rawY, &input.x, &input.y);
    input.held |= input.pressed;
    input.settings = (CVarGetInteger("gInvertYAxis", 0) ? 1 : 0) |
                     (CVarGetInteger("gRapidFire", 0) ? 2 : 0) | (CVarGetInteger("gLtoCharge", 0) ? 4 : 0);
    input.ship = std::clamp(CVarGetInteger("gCoopShip", COOP_SHIP_DEFAULT), 0, COOP_SHIP_COUNT - 1);
    input.character = std::clamp(CVarGetInteger("gCoopCharacter", COOP_CHARACTER_DEFAULT), 0, COOP_CHARACTER_COUNT - 1);
    if (!CoopProgress_ModelAllowed(input.ship)) input.ship = COOP_SHIP_DEFAULT;
    if (!CoopProgress_AvatarAllowed(input.character)) input.character = COOP_CHARACTER_DEFAULT;
    appliedInputs[local] = input;
    Coop::Packet packet; packet.type = Coop::PacketType::Input; packet.epoch = epoch;
    packet.frame = frame; packet.inputs=appliedInputs;
    // Guests submit only their own controls. Foreign presses are host relays,
    // not guest-owned events for the host to acknowledge a second time.
    if (!host) { packet.inputs = {}; packet.inputs[local] = input; }
    ForPeers([&] { if(CurrentPeer().peerActive) Send(packet); });
    ForPeers([&] {
    bool reliableInput=false;for(const auto& value:packet.inputs)reliableInput|=value.pressed!=0;
    if (CurrentPeer().peerActive && reliableInput) {
        if (CurrentPeer().pendingInputs.size() >= 128) { DropPeer("Control events could not reach this player."); return; }
        CurrentPeer().pendingInputs.emplace(frame, packet);
    }
    });
    uint16_t held[4], pressed[4]; int8_t rawX[4], rawY[4], x[4], y[4];
    for (int i = 0; i < 4; ++i) {
        held[i] = appliedInputs[i].held | appliedInputs[i].pressed; pressed[i] = appliedInputs[i].pressed;
        rawX[i] = appliedInputs[i].rawX; rawY[i] = appliedInputs[i].rawY;
        x[i] = appliedInputs[i].x; y[i] = appliedInputs[i].y;
    }
    CoopGame_Apply(held, pressed, rawX, rawY, x, y, seed ^ (frame * 0x9E3779B9u));
    for(int i=0;i<4;i++)if(i!=local)appliedInputs[i].pressed=0;
    return true; // Network delivery never gates local movement or audio.
}
static void PublishShotToPeer(int index) {
    if (!gameStarted || !CurrentPeer().peerActive) return;
    if (CurrentPeer().pendingShots.size() >= 128 || CurrentPeer().shotHistory.size() >= 128) { DropPeer("Projectiles could not reach this player."); return; }
    std::array<uint8_t, Coop::MaxPacketSize - Coop::PacketOverhead> bytes;
    size_t size = CoopGame_WriteReplica(COOP_SHOT, index, bytes.data(), bytes.size());
    if (!size || !sceneGeneration) return;
    Coop::Packet packet; packet.type = Coop::PacketType::Shot; packet.epoch = epoch;
    packet.frame = ++CurrentPeer().shotSequence; packet.checksum = sceneGeneration;
    packet.data.assign(bytes.begin(), bytes.begin() + size);
    CurrentPeer().pendingShots.emplace(packet.frame, packet);
    if (index >= 0 && index < int(CurrentPeer().shotSlots.size())) CurrentPeer().shotSlots[index] = ShotKey{ packet.data[1], packet.frame };
    if (!host) CurrentPeer().shotHistory.emplace(packet.frame, packet);
    Send(packet);
}
namespace { void RelayShot(int slot) { auto* origin=selectedPeer;ForPeers([&]{if(selectedPeer!=origin)PublishShotToPeer(slot);}); } }
extern "C" void CoopNetwork_PublishShot(int index) { ForPeers([&]{PublishShotToPeer(index);}); }
extern "C" void CoopNetwork_AfterPlayers(void) {
    if (gameStarted) CoopGame_PublishShots();
}
extern "C" int CoopNetwork_SceneInitialization(void) { return nativeSceneInitialization; }
extern "C" void CoopNetwork_SceneReset(void) {
    if (!gameStarted) return;
    CoopRandomizer_ResetRewards();
    if (host) { ++sceneGeneration; nativeSceneInitialization = nativeSceneInitialization == INT32_MAX ? 1 : nativeSceneInitialization + 1; }
    if (host) SPDLOG_INFO("[Coop mission init] level={} phase={} initialization={}", int(gCurrentLevel), gLevelPhase, nativeSceneInitialization);
    CoopGame_ResetSharedAudioScene();
    ForPeers([&]{
    CurrentPeer().pendingShots.clear(); CurrentPeer().receivedShots.clear(); CurrentPeer().shotHistory.clear(); CurrentPeer().seenShots.clear(); CurrentPeer().sentReplicas.clear();
    CurrentPeer().replicas.clear(); CurrentPeer().receivedReplicaFrames.clear();
    CurrentPeer().shotSequence = CurrentPeer().acceptedShotSequence = 0;
    CurrentPeer().shotSlots = {}; CurrentPeer().pendingShotStates.clear(); CurrentPeer().receivedShotStates.clear(); CurrentPeer().sentShotStates.clear(); CurrentPeer().seenShotStates.clear();
    });
}
extern "C" void CoopNetwork_ShotInitialized(int index) {
    ForPeers([&] { if (index >= 0 && index < int(CurrentPeer().shotSlots.size()) && CurrentPeer().shotSlots[index]) {
        CurrentPeer().sentShotStates.erase(*CurrentPeer().shotSlots[index]); CurrentPeer().shotSlots[index].reset();
    } });
}
extern "C" bool CoopNetwork_OwnsPlayer(int role) {
    return !gameStarted || Play_GetHumanPlayerNumber(role) == localSlot+1;
}
extern "C" uint32_t CoopNetwork_LastRemoteShot(int human) { if(host){for(const auto& peer:peers)if(peer.peerId&&peer.slot==human)return peer.acceptedShotSequence;return 0;}return CurrentPeer().acceptedShotSequence; }
extern "C" int CoopNetwork_UnconfirmedBombs(uint32_t acknowledged) {
    int count = 0;
    for (auto it = CurrentPeer().shotHistory.begin(); it != CurrentPeer().shotHistory.end();) {
        if (it->first <= acknowledged) it = CurrentPeer().shotHistory.erase(it);
        else {
            const auto& bytes = it->second.data;
            if (bytes.size() >= 8) {
                int id = bytes[6] | int(bytes[7]) << 8;
                if (id == PLAYERSHOT_BOMB) ++count;
            }
            ++it;
        }
    }
    return count;
}
extern "C" void CoopNetwork_AfterFrame(void) {
    if (!gameStarted || state == CoopNetwork::State::Loading) return;
    if (host) {
        if ((gCurrentLevel == LEVEL_VENOM_ANDROSS || gCurrentLevel == LEVEL_VENOM_2) && gPlayState == PLAY_UPDATE && gPlayer) {
            static std::array<int, 8> previous{-1,-1,-1,-1,-1,-1,-1,-1};
            std::array<int, 8> current{gLevelPhase, gLevelMode, gBosses[0].obj.id, gBosses[0].state,
                gBosses[0].swork[4] < 0, gBosses[0].swork[5] < 0, gPlayer[0].state, gPlayer[1].state};
            if (current != previous) {
                SPDLOG_INFO("[Coop Andross] phase={} mode={} boss={}/{} hands={}/{} players={}/{} shields={}/{} init={} next={}",
                    current[0],current[1],current[2],current[3],current[4],current[5],current[6],current[7],
                    gPlayer[0].shields,gPlayer[1].shields,nativeSceneInitialization,gNextGameState);
                previous = current;
            }
        }
        CoopRandomizer_Update();
        std::array<uint8_t, Coop::MaxPacketSize - Coop::PacketOverhead> metadata;
        if (CoopGame_WriteReplica(COOP_WORLD, 0, metadata.data(), metadata.size()) >= 5) {
            std::array<uint8_t, 3> description{ metadata[2], metadata[3], metadata[4] };
            if (sceneObserved && description != sceneDescription) {
                ++sceneGeneration; ForPeers([&]{
                CurrentPeer().sentReplicas.clear(); CurrentPeer().pendingShots.clear(); CurrentPeer().receivedShots.clear();
                CurrentPeer().replicas.clear(); CurrentPeer().receivedReplicaFrames.clear();
                CurrentPeer().seenShots.clear(); CurrentPeer().shotHistory.clear(); CurrentPeer().shotSequence = CurrentPeer().acceptedShotSequence = 0;
                CurrentPeer().shotSlots = {}; CurrentPeer().pendingShotStates.clear(); CurrentPeer().receivedShotStates.clear(); CurrentPeer().sentShotStates.clear(); CurrentPeer().seenShotStates.clear();
                });
            }
            sceneDescription = description; sceneObserved = true;
        }
    }
    ForPeers([&] {
      if(host) {
        UpdateHostJoin();
        // World metadata goes first so the peer can safely initialize a new scene.
        PublishReplica(COOP_WORLD, 0, true);
        for(int role=0;role<Play_GetPlayerCount();role++)PublishReplica(COOP_PLAYER,role,true);
        bool heartbeat = frame % 20 == 0;
        if (frame % 4 == 0) {
            PublishReplica(COOP_MACBETH, 0, heartbeat);
            PublishReplica(COOP_SOLAR, 0, heartbeat);
            PublishReplica(COOP_METEO_AUDIO, 0, heartbeat);
            for (int i = 0; i < COOP_STAGE_PAGES; i++) PublishReplica(COOP_STAGE_PRESENTATION, i, heartbeat);
            for (int i = 0; i < 4; i++) PublishReplica(COOP_TITANIA_GROUND, i, heartbeat);
            for (int i = 0; i < 60; i++) PublishReplica(COOP_ACTOR, i, heartbeat);
            for (int i = 0; i < 4; i++) PublishReplica(COOP_BOSS, i, heartbeat);
            for (int i = 0; i < 20; i++) PublishReplica(COOP_ITEM, i, heartbeat);
            for (int i = 0; i < 50; i++) PublishReplica(COOP_SCENERY, i, heartbeat);
            for (int i = 0; i < 40; i++) PublishReplica(COOP_SPRITE, i, heartbeat);
            for (int i = 0; i < 200; i++) PublishReplica(COOP_SCENERY360, i, heartbeat);
        }
        if (frame % 2 == 0) PublishReplica(COOP_SHARED_AUDIO, 0, true);
        if (frame % 2 == 0 && gCurrentLevel == LEVEL_KATINA) PublishReplica(COOP_KATINA_AUDIO, 0, true);
        if (frame % 2 == 0) for (int i = 0; i < 100; i++) {
            PublishReplica(COOP_EFFECT, i, heartbeat); PublishReplica(COOP_LINE, i, heartbeat);
        }
    } else PublishReplica(COOP_PLAYER, localSlot, true);
    for (int i = 0; i < int(CurrentPeer().shotSlots.size()); i++) {
        if (!CurrentPeer().shotSlots[i] || CurrentPeer().sentShotStates.contains(*CurrentPeer().shotSlots[i]) || !CoopGame_ShotHasResult(i) ||
            (!host && CurrentPeer().shotSlots[i]->first != localSlot)) continue;
        std::array<uint8_t, Coop::MaxPacketSize - Coop::PacketOverhead> bytes;
        size_t size = CoopGame_WriteReplica(COOP_SHOT, i, bytes.data(), bytes.size());
        if (!size) continue;
        // A client may request its own bomb detonation. Enemy hits are confirmed by the host.
        if (!host && (bytes[6] != PLAYERSHOT_BOMB || bytes[5] != SHOT_ACTIVE)) continue;
        if (CurrentPeer().pendingShotStates.size() >= 128) { DropPeer("Combat events could not reach this player."); return; }
        Coop::Packet result; result.type = Coop::PacketType::ShotState; result.epoch = epoch;
        result.checksum = sceneGeneration; result.frame = CurrentPeer().shotSlots[i]->second; result.data.assign(bytes.begin(), bytes.begin() + size);
        CurrentPeer().pendingShotStates[*CurrentPeer().shotSlots[i]] = result; CurrentPeer().sentShotStates.insert(*CurrentPeer().shotSlots[i]); Send(result);
    }
    });
    ++frame;
}
extern "C" bool CoopNetwork_IsPlaying(void) { return gameStarted; }
extern "C" bool CoopNetwork_HumanPresent(int human) { return !gameStarted || (human>=1 && human<=4 && ((human==localSlot+1 && !host) || (Presence() & (1u<<(human-1))))); }
extern "C" bool CoopNetwork_IsClient(void) { return gameStarted && !host; }
extern "C" bool CoopNetwork_ExtraWeaponsAllowed(int role) {
    if (!gameStarted || role < 0 || role >= Play_GetPlayerCount()) return false;
    const int human = Play_GetHumanPlayerNumber(role);
    auto allowed = [](const std::string& pilot) {
        return pilot == "jonnyquattro" || pilot == "fury_161";
    };
    if (host) {
        if (human == 1) return allowed(name);
        for (const auto& peer : peers)
            if (peer.peerId && peer.peerReady && peer.slot + 1 == human) return allowed(peer.pilotName);
    } else {
        if (human == localSlot + 1) return allowed(name);
        for (const auto& pilot : receivedRoster)
            if (pilot.number == human) return allowed(pilot.name);
    }
    return false;
}
extern "C" int CoopNetwork_LocalHuman(void) { return gameStarted ? localSlot : -1; }
extern "C" int CoopNetwork_PresenceMask(void) { return Presence(); }
extern "C" void CoopNetwork_SetPresenceMask(int mask) { if(!host && mask>=1 && mask<=15) advertisedPresence=uint8_t(mask); }
extern "C" int CoopNetwork_RemoteRole(void) { int human=host ? RemoteSlot()+1 : localSlot+1;for(int i=0;i<Play_GetPlayerCount();i++)if(Play_GetHumanPlayerNumber(i)==human)return i;return human-1; }
extern "C" int CoopNetwork_LocalView(void) {
    if(!gameStarted || !gPlayer || !Play_IsPlayerFlying(0)) return 0;
    for(int i=0;i<Play_GetPlayerCount();i++)if(Play_GetHumanPlayerNumber(i)==localSlot+1 && Play_IsPlayerFlying(i))return i;
    return 0;
}
extern "C" int CoopNetwork_PlayerSetting(int role, const char* key, int fallback) {
    if (!gameStarted) return CVarGetInteger(key, fallback);
    unsigned human = Play_GetHumanPlayerNumber(role) - 1; if (human > 3) return fallback;
    if (!strcmp(key, "gCoopShip")) return appliedInputs[human].ship;
    if (!strcmp(key, "gCoopCharacter")) return appliedInputs[human].character;
    uint8_t bit = !strcmp(key, "gInvertYAxis") ? 1 : !strcmp(key, "gRapidFire") ? 2 : !strcmp(key, "gLtoCharge") ? 4 : 0;
    return bit ? bool(appliedInputs[human].settings & bit) : fallback;
}
extern "C" int CoopNetwork_GameSetting(const char* key, int fallback) {
    if (gameStarted) for (size_t i = 0; i < sharedSettings.size(); ++i)
        if (!strcmp(key, SharedKeys[i].name)) return sharedSettings[i];
    return CVarGetInteger(key, fallback);
}
extern "C" void CoopNetwork_Shutdown(void) { CoopNetwork::Leave(); }
extern "C" void CoopNetwork_RecordGameTransition(int from, int to) {
    if (!gameStarted || (to != GSTATE_BOOT && to != GSTATE_INIT && to != GSTATE_TITLE)) return;
    SPDLOG_WARN("[Coop game reset] build={} human={} host={} from={} to={} level={} phase={} frame={} networkState={} presence={}",
        BuildVersion, localSlot+1, host, from, to, int(gCurrentLevel), gLevelPhase, frame, int(state), int(Presence()));
    ForPeers([&] { SPDLOG_WARN("[Coop reset peer] slot={} ready={} active={} ping={} inputs={} shots={} history={} results={}",
        CurrentPeer().slot+1, CurrentPeer().peerReady, CurrentPeer().peerActive, CurrentPeer().roundTripMs,
        CurrentPeer().pendingInputs.size(), CurrentPeer().pendingShots.size(), CurrentPeer().shotHistory.size(), CurrentPeer().pendingShotStates.size()); });
    if (auto logger = spdlog::default_logger()) logger->flush();
}
#else
#include "CoopNetwork.h"
#include <libultraship.h>
namespace CoopNetwork {
const char* GetBuildVersion() { return "Online unavailable"; }
Status GetStatus() { return { State::Offline, false, false, 0, 0, "Online co-op is available on desktop builds." }; }
std::vector<PlayerInfo> GetPlayers() { return {}; }
bool KickPlayer(uint64_t) { return false; }
const std::vector<Lobby>& GetLobbies() { static const std::vector<Lobby> empty; return empty; }
void Host(const char*, const char*) {}
void Browse(const char*, const char*) {}
void Join(const char*, uint64_t, const char*) {}
void Start(int, bool) {}
void Leave() {}
}
extern "C" void CoopNetwork_Pump(void) {}
extern "C" void CoopNetwork_RecordGameTransition(int, int) {}
extern "C" bool CoopNetwork_BeforeFrame(void) { return true; }
extern "C" void CoopNetwork_AfterFrame(void) {}
extern "C" void CoopNetwork_PublishShot(int) {}
extern "C" void CoopNetwork_AfterPlayers(void) {}
extern "C" int CoopNetwork_SceneInitialization(void) { return 0; }
extern "C" void CoopNetwork_SceneReset(void) {}
extern "C" bool CoopNetwork_OwnsPlayer(int) { return true; }
extern "C" uint32_t CoopNetwork_LastRemoteShot(int) { return 0; }
extern "C" int CoopNetwork_UnconfirmedBombs(uint32_t) { return 0; }
extern "C" void CoopNetwork_ShotInitialized(int) {}
extern "C" bool CoopNetwork_IsPlaying(void) { return false; }
extern "C" bool CoopNetwork_HumanPresent(int) { return true; }
extern "C" bool CoopNetwork_IsClient(void) { return false; }
extern "C" bool CoopNetwork_ExtraWeaponsAllowed(int) { return false; }
extern "C" int CoopNetwork_PresenceMask(void) { return 1; }
extern "C" void CoopNetwork_SetPresenceMask(int) {}
extern "C" int CoopNetwork_RemoteRole(void) { return 1; }
extern "C" int CoopNetwork_LocalView(void) { return 0; }
extern "C" int CoopNetwork_LocalHuman(void) { return -1; }
extern "C" int CoopNetwork_PlayerSetting(int, const char* key, int fallback) { return CVarGetInteger(key, fallback); }
extern "C" int CoopNetwork_GameSetting(const char* key, int fallback) { return CVarGetInteger(key, fallback); }
extern "C" void CoopNetwork_Shutdown(void) {}
#endif
