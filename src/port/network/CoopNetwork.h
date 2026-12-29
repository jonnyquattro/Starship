#pragma once
#include <stdbool.h>
#include <stdint.h>
#include "CoopReplica.h"
#ifdef __cplusplus
extern "C" {
#endif
// Reserved controller bit transported with ordinary per-player input packets.
enum { COOP_SECONDARY_CYCLE = 0x0040, COOP_CARRIER_SHOT_MARKER = 0x4346, COOP_RING_SHOT_MARKER = 0x4347, COOP_ELECTRIC_SHOT_MARKER = 0x4348, COOP_LAVA_SHOT_MARKER = 0x4349, COOP_MISSILE_SHOT_MARKER = 0x434A, COOP_CANNON_SHOT_MARKER = 0x434B, COOP_PLASMA_SHOT_MARKER = 0x434C, COOP_BEAM_SHOT_MARKER = 0x434D };
void PlayerShot_ResetSecondaryHits(int slot);
void PlayerShot_StartSecondarySound(int slot);
void PlayerShot_ResetSecondarySounds(void);
void CoopGame_RemapSecondaryInput(void* pads);
static inline bool CoopSecondary_IsMarker(int marker) {
    return marker>=COOP_CARRIER_SHOT_MARKER && marker<=COOP_BEAM_SHOT_MARKER;
}
int CoopGame_SecondaryWeapon(int role);
const char* CoopGame_SecondaryWeaponName(int role);
int CoopGame_SecondaryWeaponDuration(int weapon);
uint32_t CoopGame_SecondaryWeaponSound(int marker);
void CoopGame_CycleSecondaryWeapon(int role);
void CoopNetwork_Pump(void);
bool CoopNetwork_BeforeFrame(void);
void CoopNetwork_AfterFrame(void);
bool CoopNetwork_IsPlaying(void);
bool CoopNetwork_HumanPresent(int human);
bool CoopGame_StableScene(void);
bool CoopGame_PrepareLateJoinScene(int level, int phase, int mode);
void CoopGame_SpawnPeer(void);
void CoopGame_HidePeer(void);
bool CoopNetwork_IsClient(void);
// Name-based access for online test weapons and unlimited bomb ammo.
bool CoopNetwork_ExtraWeaponsAllowed(int playerRole);
void Play_CoopEnterAndrossEscape(bool active);
int CoopNetwork_LocalView(void);
// Guests wait through Venom 2 entry; only the host presents its Star Wolf scene.
int CoopNetwork_PresenceMask(void);
void CoopNetwork_SetPresenceMask(int mask);
int CoopNetwork_RemoteRole(void);
int CoopNetwork_LocalHuman(void);
int CoopNetwork_PlayerSetting(int playerRole, const char* name, int fallback);
int CoopNetwork_GameSetting(const char* name, int fallback);
void CoopNetwork_Shutdown(void);
void CoopNetwork_RecordGameTransition(int from, int to);
// Engine adapter; no sockets or menus in this layer.
void CoopGame_Start(int level, bool expert, const uint8_t* save, uint32_t seed);
void CoopGame_Stop(void);
void CoopGame_Capture(uint16_t* held, uint16_t* pressed, int8_t* rawX, int8_t* rawY, int8_t* x, int8_t* y);
void CoopGame_Apply(const uint16_t* held, const uint16_t* pressed, const int8_t* rawX,
                    const int8_t* rawY, const int8_t* x, const int8_t* y, uint32_t seed);
void CoopGame_MapRumble(void);
#ifdef __cplusplus
}
#include "CoopProtocol.h"
#include <string>
#include <vector>
namespace CoopNetwork {
struct Lobby { uint64_t id; uint16_t players, capacity; std::string host, version, description; };
enum class State { Offline, Connecting, Browsing, Hosting, Joining, Lobby, Starting, Playing, WaitingScene, Loading, Failed };
struct Status {
    State state;
    bool host, peerReady;
    uint64_t lobby;
    uint32_t frame;
    std::string message;
    uint32_t roundTripMs = 0;
    float simulationHz = 0;
    bool findingGames = false;
    int playerNumber = 0; // Zero until the host assigns a guest slot.
};
Status GetStatus();
struct PlayerInfo {
    uint64_t id = 0;
    int number = 0;
    std::string name;
    bool ready = false, active = false, isHost = false, isLocal = false;
    uint32_t pingMs = 0; // Guest round-trip time to the host.
};
std::vector<PlayerInfo> GetPlayers();
bool KickPlayer(uint64_t id);
const char* GetBuildVersion();
const std::vector<Lobby>& GetLobbies();
void Host(const char* name, const char* password);
void Browse(const char* name, const char* password);
void Join(const char* name, uint64_t lobby, const char* password);
void Start(int level, bool expert);
void Leave();
void DrawMenu();
}
#endif
