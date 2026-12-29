#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

// Explicit little-endian simulation records. Never ship engine structs or addresses.
enum CoopReplicaKind {
    COOP_WORLD, COOP_PLAYER, COOP_ACTOR, COOP_BOSS, COOP_ITEM, COOP_EFFECT, COOP_SHOT,
    COOP_SCENERY, COOP_SPRITE, COOP_SCENERY360, COOP_LINE, COOP_MACBETH, COOP_SOLAR, COOP_METEO_AUDIO, COOP_TITANIA_GROUND, COOP_STAGE_PRESENTATION, COOP_SHARED_AUDIO, COOP_KATINA_AUDIO, COOP_REPLICA_KINDS
};
// Stage-owned numeric draw data; native pointers and graphics resources stay local.
#define COOP_STAGE_FLOATS 1536
#define COOP_STAGE_INTS 256
#define COOP_STAGE_PAGE_WORDS 256
#define COOP_STAGE_PAGES 7
typedef struct CoopStagePresentation {
    float floats[COOP_STAGE_FLOATS];
    uint8_t angles[COOP_STAGE_FLOATS]; // Local layout metadata; never serialized.
    int integers[COOP_STAGE_INTS];
    int floatCount, intCount, mode; // 0 capture, 1 apply, 2 describe layout
    bool valid;
} CoopStagePresentation;
typedef struct CoopTitaniaGround {
    int heights[28][16];
    float xScale[28], zScale[28];
    float width, depth, scroll, path, originX, originY, originZ;
    int segment, row, mode;
} CoopTitaniaGround;
#ifdef __cplusplus
extern "C" {
#endif
void Aquas_CoopAimTarget(int role, int* actor, int* actorId, int* bossPart, int* locked, float* point);
void Aquas_CoopTorpedoSpawned(int role, int slot, int actor, int actorId, int bossPart, int locked, const float* point);
void CoopGame_StageFloats(CoopStagePresentation* data, float* values, int count);
void CoopGame_StageAngles(CoopStagePresentation* data, float* values, int count);
void CoopGame_StageInts(CoopStagePresentation* data, int* values, int count);
void CoopGame_StageShorts(CoopStagePresentation* data, int16_t* values, int count);
void CoopGame_StageVectors(CoopStagePresentation* data, void* values, int count);
void Meteo_CoopPresentation(CoopStagePresentation* data);
void Corneria_CoopPresentation(CoopStagePresentation* data);
void SectorX_CoopPresentation(CoopStagePresentation* data);
void Area6_CoopPresentation(CoopStagePresentation* data);
void Aquas_CoopPresentation(CoopStagePresentation* data);
void Zoness_CoopPresentation(CoopStagePresentation* data);
int Zoness_CoopAnimationStart(const void* actor);
void Zoness_CoopPreserveAnimation(void* incoming, const void* current);
void Zoness_CoopAdvanceAnimation(void* actor);
void Zoness_CoopResetPresentation(void);
bool Zoness_CoopDodoraDrawPose(int actor, int part, void* pose);
void Bolse_CoopPresentation(CoopStagePresentation* data);
void Bolse_CoopUpdatePresentation(void);
void Titania_CoopPresentation(CoopStagePresentation* data);
void Venom1_CoopPresentation(CoopStagePresentation* data);
void Andross_CoopPresentation(CoopStagePresentation* data);
size_t CoopGame_WriteReplica(int kind, int index, uint8_t* bytes, size_t capacity);
bool CoopGame_ReadReplica(const uint8_t* bytes, size_t size);
bool CoopGame_ValidateReplica(const uint8_t* bytes, size_t size);
void CoopGame_ReadSceneMetadata(const uint8_t* bytes, size_t size);
bool CoopGame_CanLeaveMission(void);
bool CoopGame_CanStartMission(void);
void CoopGame_RadioStarted(int message, int character);
bool CoopGame_CanPlayRadio(void);
void CoopGame_KatinaAudioStarted(int event);
void CoopGame_MeteoAudioStarted(int event, int boss);
void CoopGame_ResetSharedAudioScene(void);
bool CoopGame_PlayerSfxAllowed(int role, uint32_t id);
bool CoopGame_SharedSfx(uint32_t id, const float* source, uint8_t token, float frequency, float volume, int8_t reverb);
void CoopGame_AdvancePresentation(void);
void Solar_CoopPresentation(CoopStagePresentation* data);
int CoopGame_EndingTicks(void);
void CoopGame_BeginObjectDraw(void);
void CoopGame_EndObjectDraw(void);
void Ground_CaptureCoopTerrain(CoopTitaniaGround* terrain);
void Ground_ApplyCoopTerrain(const CoopTitaniaGround* terrain);
void Ground_UpdateCoopTerrainOffset(void);
void CoopGame_ResetPresentation(void);
void CoopGame_SetBootstrap(bool applying);
void CoopGame_FinishBootstrap(void);
void CoopGame_EnterScene(int level, int phase, int mode, bool restart);
void CoopGame_ShotInitialized(int index);
void CoopGame_PublishShots(void);
int CoopGame_LastReceivedShotSlot(void);
bool CoopGame_ShotHasResult(int index);
bool CoopGame_ReadShotResult(const uint8_t* bytes, size_t size, int slot);
void CoopNetwork_ShotInitialized(int index);
void CoopNetwork_PublishShot(int index);
void CoopNetwork_AfterPlayers(void);
void CoopNetwork_SceneReset(void);
bool CoopNetwork_OwnsPlayer(int role);
uint32_t CoopNetwork_LastRemoteShot(int human);
int CoopNetwork_UnconfirmedBombs(uint32_t acknowledged);
void Play_SetGoldRingCount(int role, int count);
// Render-only Meteo snake part pose; shared history and combat fields stay authoritative.
bool CoopGame_MoraDrawPose(int actorIndex, int part, float* position, float* rotation);
int CoopNetwork_SceneInitialization(void);
int CoopGame_ReadSceneInitialization(const uint8_t* bytes, size_t size);

#ifdef __cplusplus
}
#endif
