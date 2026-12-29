#include "CoopProgression.h"
#include "global.h"
#include "CoopNetwork.h"
#include "CoopCustomization.h"
#include "CoopRandomizer.h"
#include "assets/ast_sector_z.h"
#include <math.h>
#include <stdlib.h>
#include <string.h>

static bool sApplyingBootstrap;
static uint16_t sBootstrapBgm = SEQ_ID_NONE;
static int sVenomBgm = -1;
void CoopGame_SetBootstrap(bool applying) { sApplyingBootstrap = applying; }
void CoopGame_FinishBootstrap(void) {
    sApplyingBootstrap = false;
    if (sBootstrapBgm == SEQ_ID_NONE) { SEQCMD_STOP_SEQUENCE(SEQ_PLAYER_BGM, 1); }
    else { AUDIO_PLAY_BGM(sBootstrapBgm); }
    gShowHud = true;
    if (gPlayer) for (int role = 0; role < Play_GetPlayerCount(); role++) if (Play_IsPlayerFlying(role)) Audio_StartPlayerNoise(role);
}

typedef struct ReplicaBuffer {
    uint8_t* out;
    const uint8_t* in;
    size_t size, offset;
    bool valid;
} ReplicaBuffer;

static uint32_t Word(ReplicaBuffer* b, uint32_t value, int width) {
    if (b->offset + width > b->size) { b->valid = false; return 0; }
    uint32_t result = 0;
    for (int i = 0; i < width; i++) {
        if (b->out) b->out[b->offset + i] = (uint8_t) (value >> (8 * i));
        else result |= (uint32_t) b->in[b->offset + i] << (8 * i);
    }
    b->offset += width;
    return b->out ? value : result;
}
static float Float(ReplicaBuffer* b, float value) {
    uint32_t bits;
    memcpy(&bits, &value, 4);
    bits = Word(b, bits, 4);
    memcpy(&value, &bits, 4);
    if (!isfinite(value) || fabsf(value) > 1.0e9f) b->valid = false;
    return value;
}
#define I(value) ((value) = (int32_t) Word(b, (uint32_t) (value), 4))
#define S(value) ((value) = (int16_t) Word(b, (uint16_t) (value), 2))
#define U(value) ((value) = Word(b, (uint32_t) (value), 1))
#define F(value) ((value) = Float(b, (value)))

// Macbeth keeps train/boss animation outside Actor, so actor poses alone are incomplete.
extern float D_MA_801BE250[40], D_i5_801BE368[50];
extern s16 D_MA_801BE2F0[9], D_i5_801BE320[35];
extern Vec3f D_i5_801BE430[50];
extern s16 D_i5_801BE314, D_i5_801BE316, D_i5_801BE318;
extern char D_i5_801BE308[8];
typedef struct MacbethRecordData {
    float track[40], animation[50];
    s16 switches[9], parts[35];
    Vec3f joints[50];
} MacbethRecordData;
static void MacbethRecord(ReplicaBuffer* b, MacbethRecordData* a) {
    for (int j = 0; j < 40; j++) F(a->track[j]);
    for (int j = 0; j < 50; j++) F(a->animation[j]);
    for (int j = 0; j < 9; j++) S(a->switches[j]);
    for (int j = 0; j < 35; j++) S(a->parts[j]);
    for (int j = 0; j < 50; j++) { F(a->joints[j].x); F(a->joints[j].y); F(a->joints[j].z); }

}
#define V(value) do { F((value).x); F((value).y); F((value).z); } while (0)
#define FA(array) do { for (size_t j = 0; j < ARRAY_COUNT(array); j++) F((array)[j]); } while (0)
#define VA(array) do { for (size_t j = 0; j < ARRAY_COUNT(array); j++) V((array)[j]); } while (0)


typedef struct MeteoAudioEvent { int sequence, event, boss; } MeteoAudioEvent;
static MeteoAudioEvent sMeteoAudio[8];
static int sMeteoAudioSequence, sReceivedMeteoAudio;
static bool sMeteoBeamPlaying[4];
static void StopMeteoBeam(int boss) {
    if (!sMeteoBeamPlaying[boss]) return;
    Audio_KillSfxBySourceAndId(gBosses[boss].sfxSource, NA_SE_EN_S_BEAM_CHARGE);
    Audio_KillSfxBySourceAndId(gBosses[boss].sfxSource, NA_SE_EN_S_BEAM_SHOT);
    Audio_KillSfxBySourceAndId(gBosses[boss].sfxSource, NA_SE_EN_S_BEAM_END);
    sMeteoBeamPlaying[boss] = false;
}
static void ReconcileMeteoBeam(void) {
    for (int i = 0; i < ARRAY_COUNT(sMeteoBeamPlaying); i++) {
        Boss* boss = &gBosses[i];
        if (gCurrentLevel != LEVEL_METEO ||
            gPlayer[0].state == PLAYERSTATE_LEVEL_COMPLETE || gPlayer[0].state == PLAYERSTATE_NEXT ||
            (boss->obj.status && boss->state > 7) || (boss->state == 7 && boss->fwork[11] <= 0)) StopMeteoBeam(i);
    }
}
// Area 6's beam is a sustained native loop, owned by its effect source.
static bool sArea6BeamPlaying[100];
static bool Area6BeamAllowed(const Effect* effect) {
    return gCurrentLevel == LEVEL_AREA_6 && gBosses[0].obj.status != OBJ_FREE &&
        gBosses[0].obj.id == OBJ_BOSS_A6_GORGON && gBosses[0].state >= 5 && gBosses[0].state <= 7 &&
        gPlayer[0].state != PLAYERSTATE_LEVEL_COMPLETE && gPlayer[0].state != PLAYERSTATE_NEXT &&
        effect->obj.status != OBJ_FREE && effect->obj.id == OBJ_EFFECT_395 && effect->state == 10;
}
static void StopArea6Beam(int index) {
    if (!sArea6BeamPlaying[index]) return;
    Audio_KillSfxBySourceAndId(gEffects[index].sfxSource, NA_SE_EN_A6BOSS_BEAM);
    sArea6BeamPlaying[index] = false;
}
static void ReconcileArea6Beam(void) {
    for (int i = 0; i < ARRAY_COUNT(gEffects); i++)
        if (sArea6BeamPlaying[i] && !Area6BeamAllowed(&gEffects[i])) StopArea6Beam(i);
}
static MeteoAudioEvent sKatinaAudio[8];
static int sKatinaAudioSequence, sReceivedKatinaAudio;

#define SHARED_SOUNDS 32
typedef struct SharedSound {
    int sequence; uint32_t id; Vec3f pos;
    float frequency, volume; uint8_t positional, token; int8_t reverb;
} SharedSound;
typedef struct SharedSoundPlayback { SharedSound event; float source[3]; int remaining; } SharedSoundPlayback;
static SharedSound sSharedSounds[SHARED_SOUNDS];
static SharedSoundPlayback sSoundPlayback[SHARED_SOUNDS];
static int sSoundSequence, sReceivedSound, sSoundLevel = -1, sSoundPhase, sSoundMode, sSoundFrame;
static bool sApplyingSharedSound;
bool CoopGame_PlayerSfxAllowed(int role, uint32_t id) {
    if (!CoopNetwork_IsPlaying()) return true;
    switch (id) {
        case NA_SE_DAMAGE_S: case NA_SE_DAMAGE_L: case NA_SE_ARWING_WING_BROKEN:
        case NA_SE_SHIELD_WARNING0: case NA_SE_SHIELD_WARNING1: case NA_SE_SHIELD_BUZZER: case NA_SE_CHECKPOINT:
            return role >= 0 && role < 4 && CoopNetwork_OwnsPlayer(role);
        default: return true;
    }
}
static bool SharedSoundId(uint32_t id) {
    static const uint32_t ids[] = {
#include "CoopSharedSounds.h"
    };
    for (int i = 0; i < ARRAY_COUNT(ids); i++) if (id == ids[i]) return true;
    return false;
}
static void StopSharedPlayback(void) {
    for (int i = 0; i < SHARED_SOUNDS; i++) {
        if (sSoundPlayback[i].event.sequence) Audio_KillSfxBySource(sSoundPlayback[i].source);
    }
    memset(sSoundPlayback, 0, sizeof(sSoundPlayback));
}
void CoopGame_ResetSharedAudioScene(void) {
    PlayerShot_ResetSecondarySounds();
    StopSharedPlayback();
    for (int i = 0; i < ARRAY_COUNT(gEffects); i++) StopArea6Beam(i);
    for (int i = 0; i < ARRAY_COUNT(sMeteoBeamPlaying); i++) StopMeteoBeam(i);
    memset(sMeteoAudio, 0, sizeof(sMeteoAudio));
    memset(sSharedSounds, 0, sizeof(sSharedSounds));
    sSoundLevel = -1;
    memset(sKatinaAudio, 0, sizeof(sKatinaAudio));
}
static void SoundScene(void) {
    if (sSoundLevel != gCurrentLevel || sSoundPhase != gLevelPhase || sSoundMode != gLevelMode ||
        gGameFrameCount < sSoundFrame) memset(sSharedSounds, 0, sizeof(sSharedSounds));
    sSoundLevel = gCurrentLevel; sSoundPhase = gLevelPhase; sSoundMode = gLevelMode; sSoundFrame = gGameFrameCount;
}
static void SoundPosition(SharedSoundPlayback* sound) {
    if (!sound->event.positional) { memset(sound->source, 0, sizeof(sound->source)); return; }
    Vec3f pos = sound->event.pos;
    pos.z -= gPathProgress; // Stored world Z; native helper adds the current rail offset.
    Object_SetSfxSourceToPos(sound->source, &pos);
}
bool CoopGame_SharedSfx(uint32_t id, const float* source, uint8_t token,
                        float frequency, float volume, int8_t reverb) {
    if (!CoopNetwork_IsPlaying() || gGameState != GSTATE_PLAY || !SharedSoundId(id)) return true;
    // Native client cutscenes and predicted hits must not duplicate the host's event.
    if (CoopNetwork_IsClient()) return sApplyingSharedSound;
    if (sSoundSequence == INT32_MAX) return true;
    SoundScene();
    SharedSound event = { 0 }; event.sequence = ++sSoundSequence; event.id = id;
    event.frequency = frequency; event.volume = volume; event.token = token; event.reverb = reverb;
    const Vec3f* position = NULL;
    for (int i = 0; i < ARRAY_COUNT(gBosses); i++) if (source == gBosses[i].sfxSource) position = &gBosses[i].obj.pos;
    for (int i = 0; i < ARRAY_COUNT(gActors); i++) if (source == gActors[i].sfxSource) position = &gActors[i].obj.pos;
    for (int i = 0; i < ARRAY_COUNT(gEffects); i++) if (source == gEffects[i].sfxSource) position = &gEffects[i].obj.pos;
    for (int i = 0; i < ARRAY_COUNT(gPlayerShots); i++) if (source == gPlayerShots[i].sfxSource) position = &gPlayerShots[i].obj.pos;
    if (gPlayer) for (int i = 0; i < 2; i++)
        if (source == gPlayer[i].sfxSource || source == gPlayer[i].sfx.srcPos) position = &gPlayer[i].pos;
    if (position) { event.pos = *position; event.pos.z += gPathProgress; event.positional = 1; }
    memmove(sSharedSounds, sSharedSounds + 1, sizeof(sSharedSounds) - sizeof(sSharedSounds[0]));
    sSharedSounds[SHARED_SOUNDS - 1] = event;
    return true;
}
static void SharedSoundRecord(ReplicaBuffer* b, SharedSound* sounds) {
    int previous = 0;
    for (int j = 0; j < SHARED_SOUNDS; j++) {
        SharedSound* sound = &sounds[j];
        I(sound->sequence); I(sound->id); V(sound->pos); F(sound->frequency); F(sound->volume);
        U(sound->positional); U(sound->token); U(sound->reverb);
        if (sound->sequence < 0 || sound->positional > 1 ||
            (sound->sequence && (!SharedSoundId(sound->id) || sound->frequency < 0 || sound->frequency > 10 ||
                                sound->volume < 0 || sound->volume > 10)) ||
            (sound->sequence && sound->sequence <= previous)) b->valid = false;
        if (sound->sequence) previous = sound->sequence;
    }
}

// Solar's draw gate, limb tint/rotation and death eruption are stage-owned,
// rather than members of Boss. The client never executes authoritative boss AI.
extern s32 D_i3_801C2740[10];
extern f32 D_i3_801C2768[14];
typedef struct SolarRecordData {
    int active, frame, fogRed, fogGreen, fogBlue;
    s32 presentation[10];
    f32 animation[14];
} SolarRecordData;
static bool sSolarBossMusicStarted;
void CoopGame_KatinaAudioStarted(int event) {
    if (!CoopNetwork_IsPlaying() || CoopNetwork_IsClient() || gCurrentLevel != LEVEL_KATINA ||
        event < 0 || event > 2 || sKatinaAudioSequence == INT32_MAX) return;
    memmove(sKatinaAudio, sKatinaAudio + 1, sizeof(sKatinaAudio) - sizeof(sKatinaAudio[0]));
    sKatinaAudio[7] = (MeteoAudioEvent) { ++sKatinaAudioSequence, event, 0 };
}
void CoopGame_MeteoAudioStarted(int event, int boss) {
    if (!CoopNetwork_IsPlaying() || CoopNetwork_IsClient() || gCurrentLevel != LEVEL_METEO ||
        event < 0 || event > 5 || boss < 0 || boss >= ARRAY_COUNT(gBosses)) return;
    if (sMeteoAudioSequence == INT32_MAX) return;
    memmove(sMeteoAudio, sMeteoAudio + 1, sizeof(sMeteoAudio) - sizeof(sMeteoAudio[0]));
    sMeteoAudio[7] = (MeteoAudioEvent) { ++sMeteoAudioSequence, event, boss };
}
static void MeteoAudioRecord(ReplicaBuffer* b, MeteoAudioEvent* events) {
    for (int j = 0; j < 8; j++) {
        I(events[j].sequence); U(events[j].event); U(events[j].boss);
        if (events[j].sequence < 0 || events[j].event > 5 || events[j].boss >= ARRAY_COUNT(gBosses) ||
            (j && events[j].sequence && events[j].sequence <= events[j - 1].sequence)) b->valid = false;
    }
}
static void SolarRecord(ReplicaBuffer* b, SolarRecordData* a) {
    I(a->active); I(a->frame); I(a->fogRed); I(a->fogGreen); I(a->fogBlue);
    for (int j = 0; j < 10; j++) I(a->presentation[j]);
    FA(a->animation);
    if (a->active < 0 || a->active > 1 || a->frame < 0 ||
        a->fogRed < 0 || a->fogRed > 255 || a->fogGreen < 0 || a->fogGreen > 255 ||
        a->fogBlue < 0 || a->fogBlue > 255) b->valid = false;
}


void CoopGame_StageFloats(CoopStagePresentation* data, float* values, int count) {
    int start = data->floatCount;
    if (count < 0 || start + count > COOP_STAGE_FLOATS) { data->valid = false; return; }
    data->floatCount += count;
    if (data->mode == 2) return;
    if (data->mode == 1) { if (values) memcpy(values, data->floats + start, count * sizeof(float)); }
    else if (values) memcpy(data->floats + start, values, count * sizeof(float));
    else memset(data->floats + start, 0, count * sizeof(float));
}
void CoopGame_StageAngles(CoopStagePresentation* data, float* values, int count) {
    int start = data->floatCount;
    CoopGame_StageFloats(data, values, count);
    if (data->valid) memset(data->angles + start, 1, count);
}
void CoopGame_StageInts(CoopStagePresentation* data, int* values, int count) {
    int start = data->intCount;
    if (count < 0 || start + count > COOP_STAGE_INTS) { data->valid = false; return; }
    data->intCount += count;
    if (data->mode == 2) return;
    if (data->mode == 1) { if (values) memcpy(values, data->integers + start, count * sizeof(int)); }
    else if (values) memcpy(data->integers + start, values, count * sizeof(int));
    else memset(data->integers + start, 0, count * sizeof(int));
}
void CoopGame_StageShorts(CoopStagePresentation* data, int16_t* values, int count) {
    for (int i = 0; i < count; i++) {
        int value = values[i]; CoopGame_StageInts(data, &value, 1);
        if (data->mode == 1) values[i] = (int16_t) value;
    }
}
void CoopGame_StageVectors(CoopStagePresentation* data, void* values, int count) {
    Vec3f* vectors = values;
    for (int i = 0; i < count; i++) {
        CoopGame_StageFloats(data, &vectors[i].x, 1);
        CoopGame_StageFloats(data, &vectors[i].y, 1);
        CoopGame_StageFloats(data, &vectors[i].z, 1);
    }
}
static void StageFields(CoopStagePresentation* data, int level) {
    CoopGame_StageInts(data, &gBossActive, 1);
    CoopGame_StageInts(data, &gBossFrameCount, 1);
    CoopGame_StageInts(data, &gFogRed, 1);
    CoopGame_StageInts(data, &gFogGreen, 1);
    CoopGame_StageInts(data, &gFogBlue, 1);
    CoopGame_StageInts(data, &gFogAlpha, 1);
    CoopGame_StageInts(data, &gFogNear, 1);
    CoopGame_StageInts(data, &gFogFar, 1);
    CoopGame_StageInts(data, &gLight1R, 1);
    CoopGame_StageInts(data, &gLight1G, 1);
    CoopGame_StageInts(data, &gLight1B, 1);
    CoopGame_StageInts(data, &gAmbientR, 1);
    CoopGame_StageInts(data, &gAmbientG, 1);
    CoopGame_StageInts(data, &gAmbientB, 1);
    CoopGame_StageInts(data, &gLight1x, 1);
    CoopGame_StageInts(data, &gLight1y, 1);
    CoopGame_StageInts(data, &gLight1z, 1);
    switch (level) {
        case LEVEL_METEO: Meteo_CoopPresentation(data); break;
        case LEVEL_SOLAR: Solar_CoopPresentation(data); break;
        case LEVEL_CORNERIA: Corneria_CoopPresentation(data); break;
        case LEVEL_SECTOR_X: SectorX_CoopPresentation(data); break;
        case LEVEL_AREA_6: Area6_CoopPresentation(data); break;
        case LEVEL_AQUAS: Aquas_CoopPresentation(data); break;
        case LEVEL_ZONESS: Zoness_CoopPresentation(data); break;
        case LEVEL_BOLSE: Bolse_CoopPresentation(data); break;
        case LEVEL_TITANIA: Titania_CoopPresentation(data); break;
        case LEVEL_VENOM_ANDROSS: Andross_CoopPresentation(data); break;
        case LEVEL_VENOM_1: Venom1_CoopPresentation(data); break;
    }
}
static CoopStagePresentation sSentStage, sPendingStage;
static int sStageSequence, sPendingStageSequence, sAppliedStageSequence;
static unsigned sStageMask;
typedef struct ReplicaStagePose {
    bool valid, drawing;
    int level, step, count, owner;
    float from[COOP_STAGE_FLOATS], target[COOP_STAGE_FLOATS], pose[COOP_STAGE_FLOATS];
    uint8_t angles[COOP_STAGE_FLOATS];
    CoopStagePresentation saved;
} ReplicaStagePose;
static ReplicaStagePose sStagePose;
static void ResetStage(void) {
    Zoness_CoopResetPresentation();
    memset(&sStagePose, 0, sizeof(sStagePose));
    sStageSequence = sPendingStageSequence = sAppliedStageSequence = 0; sStageMask = 0;
}
static void StageRecord(ReplicaBuffer* b, CoopStagePresentation* data, int* sequence, int page, int level) {
    I(*sequence); I(data->floatCount); I(data->intCount);
    CoopStagePresentation layout = { 0 }; layout.valid = true; layout.mode = 2; StageFields(&layout, level);
    int total = data->floatCount + data->intCount;
    if (!layout.valid || *sequence <= 0 || data->floatCount != layout.floatCount ||
        data->intCount != layout.intCount || total <= 0 || page < 0 ||
        page >= (total + COOP_STAGE_PAGE_WORDS - 1) / COOP_STAGE_PAGE_WORDS) { b->valid = false; return; }
    int end = MIN(total, (page + 1) * COOP_STAGE_PAGE_WORDS);
    for (int j = page * COOP_STAGE_PAGE_WORDS; j < end; j++) {
        if (j < data->floatCount) F(data->floats[j]);
        else {
            int field = j - data->floatCount;
            I(data->integers[field]);
            if ((field == 0 && (data->integers[field] < 0 || data->integers[field] > 2)) ||
                (field == 1 && data->integers[field] < 0)) b->valid = false;
        }
    }
}

static bool Ready(void) {
    return CoopNetwork_IsPlaying() && gGameState == GSTATE_PLAY &&
           gPlayer && Play_GetPlayerCount() >= 2 && gPlayState != PLAY_INIT && gPlayState != PLAY_STANDBY;
}
typedef struct ReplicaPose {
    bool valid, drawing;
    int id, step;
    Vec3f fromPos, fromRot, pos, rot, targetPos, targetRot, savedPos, savedRot;
    float spin;
} ReplicaPose;
static ReplicaPose sActorPoses[60], sBossPoses[4], sItemPoses[20], sSolarHead;
// Smooth rendered body parts, not physical history slots: the native head cursor
// wraps around the 100-entry history while each body part retains its identity.
extern s16 D_800CFF94[16];
typedef struct ReplicaMoraPose {
    bool valid;
    int actor, id, cursor, sequence, step;
    Vec3f fromPos[16], fromRot[16], targetPos[16], targetRot[16], pos[16], rot[16];
} ReplicaMoraPose;
static ReplicaMoraPose sMoraPoses[2];

// Solar uses a root translation followed by limb angles; Area 6 uses arm positions.
// Preserve those meanings while smoothing only the data consumed by drawing.
typedef struct ReplicaBossDrawPose {
    bool valid, drawing;
    int id, step;
    float fromScale, targetScale, poseScale, savedScale;
    Vec3f from[ARRAY_COUNT(gBosses[0].vwork)], target[ARRAY_COUNT(gBosses[0].vwork)];
    Vec3f pose[ARRAY_COUNT(gBosses[0].vwork)], saved[ARRAY_COUNT(gBosses[0].vwork)];
    float fromFloat[ARRAY_COUNT(gBosses[0].fwork)], targetFloat[ARRAY_COUNT(gBosses[0].fwork)];
    float poseFloat[ARRAY_COUNT(gBosses[0].fwork)], savedFloat[ARRAY_COUNT(gBosses[0].fwork)];
} ReplicaBossDrawPose;
static ReplicaBossDrawPose sBossDrawPoses[4];
// A confirmed pickup has one local visual lifetime, unaffected by later host timers.
static uint8_t sPickupPresentation[ARRAY_COUNT(gItems)]; // 0: waiting, 1: animating, 2: finished
static bool SupplyRing(const Item* item) {
    return item->obj.id == OBJ_ITEM_SILVER_RING || item->obj.id == OBJ_ITEM_GOLD_RING ||
           item->obj.id == OBJ_ITEM_SILVER_STAR;
}
static bool PickupVisual(const Item* item) {
    return SupplyRing(item) || item->obj.id == OBJ_ITEM_CHECKPOINT;
}
static bool ConfirmedPickupVisual(const Item* item) {
    return item->collected && (SupplyRing(item) ? item->state == 1 :
           item->obj.id == OBJ_ITEM_CHECKPOINT && item->state > 0);
}
static bool CosmeticRing(const Item* item) {
    return !item->collected && item->state == 0 &&
           (item->obj.id == OBJ_ITEM_SILVER_RING || item->obj.id == OBJ_ITEM_GOLD_RING);
}
static void ResetPoses(void) {
    // Retire client-owned pickup visuals before discarding their lifetime tracker.
    // Arena handoffs can keep the native item pool alive; Item_Update deliberately
    // skips shared items on clients and cannot finish an orphaned collection.
    if (CoopNetwork_IsClient()) for (int i = 0; i < ARRAY_COUNT(gItems); i++) {
        if (gItems[i].obj.status && ConfirmedPickupVisual(&gItems[i]))
            Object_Kill(&gItems[i].obj, gItems[i].sfxSource);
    }
    memset(sPickupPresentation, 0, sizeof(sPickupPresentation));
    memset(sMoraPoses, 0, sizeof(sMoraPoses));
    memset(sBossDrawPoses, 0, sizeof(sBossDrawPoses));
    memset(&sSolarHead, 0, sizeof(sSolarHead));
    memset(sActorPoses, 0, sizeof(sActorPoses));
    memset(sBossPoses, 0, sizeof(sBossPoses));
    memset(sItemPoses, 0, sizeof(sItemPoses));
}
static CoopTitaniaGround sSentTerrain, sPendingTerrain;
static int sTerrainSequence, sPendingTerrainSequence, sAppliedTerrainSequence;
static uint8_t sTerrainMask;
static void ResetTerrain(void) {
    ResetStage();
    sTerrainSequence = sPendingTerrainSequence = sAppliedTerrainSequence = 0; sTerrainMask = 0;
}
static void TitaniaGroundRecord(ReplicaBuffer* b, CoopTitaniaGround* terrain, int* sequence, int chunk) {
    I(*sequence);
    I(terrain->segment); I(terrain->row); I(terrain->mode);
    F(terrain->width); F(terrain->depth); F(terrain->scroll); F(terrain->path);
    F(terrain->originX); F(terrain->originY); F(terrain->originZ);
    for (int row = chunk * 7; row < (chunk + 1) * 7; row++) {
        F(terrain->xScale[row]); F(terrain->zScale[row]);
        if (terrain->xScale[row] <= 0 || terrain->zScale[row] <= 0) b->valid = false;
        for (int col = 0; col < 16; col++) {
            I(terrain->heights[row][col]);
            if (terrain->heights[row][col] < INT16_MIN || terrain->heights[row][col] > INT16_MAX) b->valid = false;
        }
    }
    if (*sequence <= 0 || terrain->segment < 0 || terrain->segment >= 27 ||
        terrain->row < 0 || terrain->row >= 28 || terrain->mode < 0 || terrain->mode > 3) b->valid = false;
}
static float AngleDelta(float target, float source) {
    float delta = fmodf(target - source, 360.0f);
    if (delta > 180.0f) delta -= 360.0f;
    if (delta < -180.0f) delta += 360.0f;
    return delta;
}
static void ReceivePose(ReplicaPose* pose, const Object* old, const Object* object) {
    if (!object->status || object->id == OBJ_ACTOR_CUTSCENE) { pose->valid = false; return; }
    Vec3f delta = { object->pos.x - pose->pos.x, object->pos.y - pose->pos.y, object->pos.z - pose->pos.z };
    if (!pose->valid || old->status == OBJ_FREE || pose->id != object->id ||
        delta.x * delta.x + delta.y * delta.y + delta.z * delta.z > 2500.0f * 2500.0f) {
        pose->pos = object->pos; pose->rot = object->rot; pose->spin = object->rot.y;
    }
    pose->valid = true; pose->id = object->id; pose->step = 0;
    pose->fromPos = pose->pos; pose->fromRot = pose->rot;
    pose->targetPos = object->pos; pose->targetRot = object->rot;
}
static void AdvancePose(ReplicaPose* pose) {
    if (!pose->valid) return;
    if (pose->step < 4) pose->step++;
    float t = pose->step * 0.25f;
#define LERP_COMPONENT(axis) \
    pose->pos.axis = pose->fromPos.axis + (pose->targetPos.axis - pose->fromPos.axis) * t; \
    pose->rot.axis = pose->fromRot.axis + AngleDelta(pose->targetRot.axis, pose->fromRot.axis) * t
    LERP_COMPONENT(x); LERP_COMPONENT(y); LERP_COMPONENT(z);
#undef LERP_COMPONENT
}
static void AdvanceMoraPoses(void) {
    bool present[2] = { false, false };
    if (gCurrentLevel == LEVEL_METEO && sAppliedStageSequence > 0) {
        for (int i = 0; i < ARRAY_COUNT(gActors); i++) {
            Actor* actor = &gActors[i];
            if (!actor->obj.status || !(actor->obj.id == OBJ_ACTOR_ME_MORA ||
                (actor->obj.id == OBJ_ACTOR_EVENT && actor->eventType == EVID_200)) ||
                actor->work_046 < 0 || actor->work_046 >= 2 ||
                actor->counter_04E < 0 || actor->counter_04E >= 100) continue;
            int snake = actor->work_046; present[snake] = true;
            ReplicaMoraPose* pose = &sMoraPoses[snake];
            bool fresh = !pose->valid || pose->actor != i || pose->id != actor->obj.id;
            if (fresh || pose->cursor != actor->counter_04E || pose->sequence != sAppliedStageSequence) {
                for (int part = 0; part < 16; part++) {
                    int j = (D_800CFF94[part] + actor->counter_04E) % 100;
                    pose->targetPos[part] = (Vec3f) { gMeMoraXpos[snake][j], gMeMoraYpos[snake][j], gMeMoraZpos[snake][j] };
                    pose->targetRot[part] = (Vec3f) { gMeMoraXrot[snake][j], gMeMoraYrot[snake][j], gMeMoraZrot[snake][j] };
                    if (fresh) { pose->pos[part] = pose->targetPos[part]; pose->rot[part] = pose->targetRot[part]; }
                    pose->fromPos[part] = pose->pos[part]; pose->fromRot[part] = pose->rot[part];
                }
                pose->actor = i; pose->id = actor->obj.id; pose->cursor = actor->counter_04E;
                pose->sequence = sAppliedStageSequence; pose->step = 0; pose->valid = true;
            }
            if (pose->step < 4) pose->step++;
            float t = pose->step * 0.25f;
            for (int part = 0; part < 16; part++) {
#define MORA_LERP(axis) pose->pos[part].axis = pose->fromPos[part].axis + t * (pose->targetPos[part].axis - pose->fromPos[part].axis); \
                       pose->rot[part].axis = pose->fromRot[part].axis + t * AngleDelta(pose->targetRot[part].axis, pose->fromRot[part].axis)
                MORA_LERP(x); MORA_LERP(y); MORA_LERP(z);
#undef MORA_LERP
            }
        }
    }
    for (int i = 0; i < 2; i++) if (!present[i]) sMoraPoses[i].valid = false;
}
bool CoopGame_MoraDrawPose(int actorIndex, int part, float* position, float* rotation) {
    if (!CoopNetwork_IsClient() || !Ready() || gCurrentLevel != LEVEL_METEO ||
        actorIndex < 0 || actorIndex >= ARRAY_COUNT(gActors) || part < 0 || part >= 16) return false;
    Actor* actor = &gActors[actorIndex];
    if (!actor->obj.status || actor->work_046 < 0 || actor->work_046 >= 2) return false;
    ReplicaMoraPose* pose = &sMoraPoses[actor->work_046];
    if (!pose->valid || pose->actor != actorIndex || pose->id != actor->obj.id) return false;
    memcpy(position, &pose->pos[part], sizeof(Vec3f)); memcpy(rotation, &pose->rot[part], sizeof(Vec3f));
    return true;
}
static bool BossDrawFloat(int id, int field) {
    if (id == OBJ_BOSS_VE1_GOLEMECH) return field == 6 || field == 16 || field == 17;
    return id == OBJ_BOSS_A6_GORGON && (field == 0 || (field >= 10 && field <= 12) ||
        (field >= 19 && field <= 21) || (field >= 25 && field <= 27) || (field >= 33 && field <= 35));
}
static bool BossDrawAngle(int id, int field) {
    if (id == OBJ_BOSS_VE1_GOLEMECH) return field == 6 || field == 17;
    return id == OBJ_BOSS_A6_GORGON && (field == 0 || (field >= 25 && field <= 27) || field == 33);
}
static void ReceiveBossDrawPose(int index, const Boss* boss) {
    ReplicaBossDrawPose* draw = &sBossDrawPoses[index];
    if (!boss->obj.status || (boss->obj.id != OBJ_BOSS_SO_VULKAIN && boss->obj.id != OBJ_BOSS_A6_GORGON &&
        boss->obj.id != OBJ_BOSS_VE1_GOLEMECH)) {
        draw->valid = false;
        return;
    }
    if (!draw->valid || !sBossPoses[index].valid || gBosses[index].obj.status == OBJ_FREE ||
        draw->id != boss->obj.id) {
        draw->poseScale = boss->scale;
        memcpy(draw->pose, boss->vwork, sizeof(draw->pose));
        memcpy(draw->poseFloat, boss->fwork, sizeof(draw->poseFloat));
    }
    draw->fromScale = draw->poseScale; draw->targetScale = boss->scale;
    memcpy(draw->from, draw->pose, sizeof(draw->from));
    memcpy(draw->target, boss->vwork, sizeof(draw->target));
    memcpy(draw->fromFloat, draw->poseFloat, sizeof(draw->fromFloat));
    memcpy(draw->targetFloat, boss->fwork, sizeof(draw->targetFloat));
    draw->id = boss->obj.id;
    draw->step = 0;
    draw->valid = true;
}
static void AdvanceBossDrawPose(ReplicaBossDrawPose* draw) {
    if (!draw->valid) return;
    if (draw->step < 4) draw->step++;
    float t = draw->step * 0.25f;
    draw->poseScale = draw->fromScale + t * (draw->targetScale - draw->fromScale);
    for (int i = 0; i < ARRAY_COUNT(draw->pose); i++) {
#define BOSS_VECTOR_LERP(axis) draw->pose[i].axis = draw->from[i].axis + t * \
        (i == 0 || draw->id == OBJ_BOSS_A6_GORGON ? draw->target[i].axis - draw->from[i].axis : \
                  AngleDelta(draw->target[i].axis, draw->from[i].axis))
        BOSS_VECTOR_LERP(x); BOSS_VECTOR_LERP(y); BOSS_VECTOR_LERP(z);
#undef BOSS_VECTOR_LERP
    }
    for (int i = 0; i < ARRAY_COUNT(draw->poseFloat); i++) {
        if (!BossDrawFloat(draw->id, i)) continue;
        float delta = draw->targetFloat[i] - draw->fromFloat[i];
        if (BossDrawAngle(draw->id, i)) delta = AngleDelta(draw->targetFloat[i], draw->fromFloat[i]);
        draw->poseFloat[i] = draw->fromFloat[i] + delta * t;
    }
}
static void ReceiveStagePose(const CoopStagePresentation* data) {
    if (gCurrentLevel != LEVEL_AREA_6 && gCurrentLevel != LEVEL_VENOM_1 && gCurrentLevel != LEVEL_ZONESS) return;
    int owner = gCurrentLevel == LEVEL_ZONESS && data->intCount ? data->integers[data->intCount - 1] : -1;
    if (!sStagePose.valid || sStagePose.level != gCurrentLevel || sStagePose.count != data->floatCount ||
        sStagePose.owner != owner) {
        memcpy(sStagePose.pose, data->floats, data->floatCount * sizeof(float));
    }
    memcpy(sStagePose.from, sStagePose.pose, data->floatCount * sizeof(float));
    memcpy(sStagePose.target, data->floats, data->floatCount * sizeof(float));
    CoopStagePresentation layout = { 0 }; layout.mode = 2; layout.valid = true;
    StageFields(&layout, gCurrentLevel);
    memcpy(sStagePose.angles, layout.angles, sizeof(sStagePose.angles));
    sStagePose.owner = owner;
    sStagePose.count = data->floatCount; sStagePose.level = gCurrentLevel;
    sStagePose.valid = true; sStagePose.step = 0;
}
static void AdvanceStagePose(void) {
    if (!sStagePose.valid) return;
    if (sStagePose.step < 4) sStagePose.step++;
    float t = sStagePose.step * 0.25f;
    for (int i = 0; i < sStagePose.count; i++) {
        if (sStagePose.level == LEVEL_ZONESS && i < sStagePose.count - 120) {
            sStagePose.pose[i] = sStagePose.target[i]; // Only Dodora body samples interpolate.
            continue;
        }
        float delta = sStagePose.target[i] - sStagePose.from[i];
        if (sStagePose.angles[i]) delta = AngleDelta(sStagePose.target[i], sStagePose.from[i]);
        sStagePose.pose[i] = sStagePose.from[i] + delta * t;
    }
}
static void BeginStageDraw(void) {
    if (!sStagePose.valid || sStagePose.drawing || sStagePose.level != gCurrentLevel) return;
    memset(&sStagePose.saved, 0, sizeof(sStagePose.saved)); sStagePose.saved.valid = true;
    StageFields(&sStagePose.saved, gCurrentLevel);
    CoopStagePresentation draw = sStagePose.saved;
    memcpy(draw.floats, sStagePose.pose, sStagePose.count * sizeof(float));
    draw.mode = 1; draw.floatCount = draw.intCount = 0;
    StageFields(&draw, gCurrentLevel);
    sStagePose.drawing = true;
}
static void EndStageDraw(void) {
    if (!sStagePose.drawing) return;
    sStagePose.saved.mode = 1; sStagePose.saved.floatCount = sStagePose.saved.intCount = 0;
    StageFields(&sStagePose.saved, sStagePose.level);
    sStagePose.drawing = false;
}
void CoopGame_AdvancePresentation(void) {
    // Presentation owns initialized scene state, including player-backed audio sources.
    if (!CoopNetwork_IsClient() || !Ready()) return;
    ReconcileMeteoBeam();
    ReconcileArea6Beam();
    if (gPlayState == PLAY_PAUSE) return;
    for (int i = 0; i < SHARED_SOUNDS; i++) {
        SharedSoundPlayback* sound = &sSoundPlayback[i];
        if (!sound->event.sequence) continue;
        SoundPosition(sound);
        // Same lifetime as native Effect_SetupTimedSfxAtPos. Audio holds pointers
        // into this slot until explicitly stopped; replicated effect cleanup owns a different source.
        if (sound->remaining > 0 && --sound->remaining == 0) {
            Audio_KillSfxBySource(sound->source);
            sound->event.sequence = 0;
        }
    }
    if (gCurrentLevel == LEVEL_TITANIA) Ground_UpdateCoopTerrainOffset();
    if (gCurrentLevel == LEVEL_BOLSE) Bolse_CoopUpdatePresentation();
    if (gCurrentLevel == LEVEL_ZONESS)
        for (int i = 0; i < ARRAY_COUNT(gActors); i++) Zoness_CoopAdvanceAnimation(&gActors[i]);
    for (int i = 0; i < ARRAY_COUNT(sActorPoses); i++) AdvancePose(&sActorPoses[i]);
    for (int i = 0; i < ARRAY_COUNT(sBossPoses); i++) AdvancePose(&sBossPoses[i]);
    for (int i = 0; i < ARRAY_COUNT(sBossDrawPoses); i++) AdvanceBossDrawPose(&sBossDrawPoses[i]);
    AdvanceStagePose();
    AdvanceMoraPoses();
    AdvancePose(&sSolarHead);
    for (int i = 0; i < ARRAY_COUNT(sItemPoses); i++) {
        if (sPickupPresentation[i] == 1) {
            // State 1 contains only native pickup visuals; rewards remain host-owned.
            if (gItems[i].timer_48 > 0) gItems[i].timer_48--;
            if (gItems[i].obj.id == OBJ_ITEM_CHECKPOINT) ItemCheckpoint_Update(&gItems[i]);
            else ItemSupplyRing_Update(&gItems[i]);
            if (gItems[i].obj.status == OBJ_FREE) sPickupPresentation[i] = 2;
        }
        AdvancePose(&sItemPoses[i]);
        if (sItemPoses[i].valid && CosmeticRing(&gItems[i]))
            sItemPoses[i].spin = fmodf(sItemPoses[i].spin + gItems[i].unk_50, 360.0f);
    }
}
static void BeginPoseDraw(ReplicaPose* pose, Object* object) {
    if (!pose->valid || pose->drawing || object->status == OBJ_FREE || pose->id != object->id) return;
    pose->savedPos = object->pos; pose->savedRot = object->rot; pose->drawing = true;
    object->pos = pose->pos; object->rot = pose->rot;
}
static void EndPoseDraw(ReplicaPose* pose, Object* object) {
    if (!pose->drawing) return;
    object->pos = pose->savedPos; object->rot = pose->savedRot; pose->drawing = false;
}
void CoopGame_BeginObjectDraw(void) {
    if (!CoopNetwork_IsClient() || !Ready()) return;
    BeginStageDraw();
    if (Play_IsPlayerFlying(0))
        for (int i = 0; i < ARRAY_COUNT(sActorPoses); i++) BeginPoseDraw(&sActorPoses[i], &gActors[i].obj);
    for (int i = 0; i < ARRAY_COUNT(sBossPoses); i++) BeginPoseDraw(&sBossPoses[i], &gBosses[i].obj);
    for (int i = 0; i < ARRAY_COUNT(sBossDrawPoses); i++) {
        ReplicaBossDrawPose* draw = &sBossDrawPoses[i];
        if (!draw->valid || draw->drawing || !sBossPoses[i].drawing || draw->id != gBosses[i].obj.id) continue;
        draw->savedScale = gBosses[i].scale; gBosses[i].scale = draw->poseScale;
        memcpy(draw->saved, gBosses[i].vwork, sizeof(draw->saved));
        memcpy(gBosses[i].vwork, draw->pose, sizeof(draw->pose));
        memcpy(draw->savedFloat, gBosses[i].fwork, sizeof(draw->savedFloat));
        for (int j = 0; j < ARRAY_COUNT(draw->poseFloat); j++)
            if (BossDrawFloat(draw->id, j)) gBosses[i].fwork[j] = draw->poseFloat[j];
        draw->drawing = true;
    }
    if (sSolarHead.valid && !sSolarHead.drawing && sBossPoses[0].drawing &&
        gBosses[0].obj.id == OBJ_BOSS_SO_VULKAIN) {
        sSolarHead.savedRot = (Vec3f) { D_i3_801C2768[0], D_i3_801C2768[1], 0 };
        D_i3_801C2768[0] = sSolarHead.rot.x;
        D_i3_801C2768[1] = sSolarHead.rot.y;
        sSolarHead.drawing = true;
    }
    for (int i = 0; i < ARRAY_COUNT(sItemPoses); i++) {
        if (!Play_IsPlayerFlying(0)) break;
        BeginPoseDraw(&sItemPoses[i], &gItems[i].obj);
        if (sItemPoses[i].drawing && CosmeticRing(&gItems[i])) gItems[i].obj.rot.y = sItemPoses[i].spin;
    }
}
void CoopGame_EndObjectDraw(void) {
    if (sSolarHead.drawing) {
        D_i3_801C2768[0] = sSolarHead.savedRot.x;
        D_i3_801C2768[1] = sSolarHead.savedRot.y;
        sSolarHead.drawing = false;
    }
    for (int i = 0; i < ARRAY_COUNT(sBossDrawPoses); i++) {
        ReplicaBossDrawPose* draw = &sBossDrawPoses[i];
        if (!draw->drawing) continue;
        gBosses[i].scale = draw->savedScale;
        memcpy(gBosses[i].vwork, draw->saved, sizeof(draw->saved));
        for (int j = 0; j < ARRAY_COUNT(draw->savedFloat); j++)
            if (BossDrawFloat(draw->id, j)) gBosses[i].fwork[j] = draw->savedFloat[j];
        draw->drawing = false;
    }
    EndStageDraw();
    for (int i = 0; i < ARRAY_COUNT(sActorPoses); i++) EndPoseDraw(&sActorPoses[i], &gActors[i].obj);
    for (int i = 0; i < ARRAY_COUNT(sBossPoses); i++) EndPoseDraw(&sBossPoses[i], &gBosses[i].obj);
    for (int i = 0; i < ARRAY_COUNT(sItemPoses); i++) EndPoseDraw(&sItemPoses[i], &gItems[i].obj);
}
static int Role(int human) {
    for (int role = 0; role < Play_GetPlayerCount(); role++) if (Play_GetHumanPlayerNumber(role) == human + 1) return role;
    return -1;
}
static void ObjectRecord(ReplicaBuffer* b, Object* object, int firstId, int lastId) {
    U(object->status); S(object->id); V(object->pos); V(object->rot);
    if (object->status > OBJ_DYING || (object->status && (object->id < firstId || object->id >= lastId)))
        b->valid = false;
}
static void InfoRecord(ReplicaBuffer* b, ObjectInfo* info) {
    F(info->cullDistance); F(info->targetOffset); S(info->unk_14); S(info->unk_16);
    U(info->damage); U(info->unk_19); U(info->bonus);
}
static void ResolveInfo(ObjectInfo* info, int id) {
    ObjectInfo data = *info;
    Object_SetInfo(info, id);
    info->cullDistance = data.cullDistance; info->targetOffset = data.targetOffset;
    info->unk_14 = data.unk_14; info->unk_16 = data.unk_16;
    info->damage = data.damage; info->unk_19 = data.unk_19; info->bonus = data.bonus;
}
static void ActorRecord(ReplicaBuffer* b, Actor* a) {
    ObjectRecord(b, &a->obj, OBJ_ACTOR_START, OBJ_ACTOR_MAX);
    if (!a->obj.status) return;
    InfoRecord(b, &a->info);
    U(a->itemDrop); S(a->work_046); S(a->work_048); S(a->work_04A); S(a->work_04C); S(a->counter_04E);
    // Titania stores Actor* links here. Resolve them by pool index; never send an address.
    // Other address-bearing work values stay local until a semantic owner is added for them.
    for (int j = 0; j < 25; j++) {
        uintptr_t value = a->iwork[j];
        uintptr_t base = (uintptr_t) gActors;
        uint8_t tag = 0;
        uint32_t payload = 0;
        if (value >= base && value < base + sizeof(gActors) && (value - base) % sizeof(Actor) == 0) {
            tag = 2; payload = (uint32_t) ((value - base) / sizeof(Actor));
        } else if (value >= (uintptr_t) gEffects && value < (uintptr_t) gEffects + sizeof(gEffects) &&
                   (value - (uintptr_t) gEffects) % sizeof(Effect) == 0) {
            tag = 4; payload = (uint32_t) ((value - (uintptr_t) gEffects) / sizeof(Effect));
        } else if (value == (uintptr_t) (intptr_t) (int32_t) value) {
            tag = 1; payload = (uint32_t) value;
        } else if (value <= UINT32_MAX) {
            tag = 3; payload = (uint32_t) value;
        }
        U(tag); payload = Word(b, payload, 4);
        if (tag == 1) a->iwork[j] = (uintptr_t) (intptr_t) (int32_t) payload;
        else if (tag == 2 && payload < ARRAY_COUNT(gActors)) a->iwork[j] = (uintptr_t) &gActors[payload];
        else if (tag == 3) a->iwork[j] = payload;
        else if (tag == 4 && payload < ARRAY_COUNT(gEffects)) a->iwork[j] = (uintptr_t) &gEffects[payload];
        else if (tag > 4 || (tag == 2 && payload >= ARRAY_COUNT(gActors)) ||
                 (tag == 4 && payload >= ARRAY_COUNT(gEffects))) b->valid = false;
    }
    if (a->obj.id == OBJ_ACTOR_ZO_DODORA && (a->counter_04E < 0 || a->counter_04E >= 200)) b->valid = false;
    S(a->eventType);
    int animation = b->out ? Zoness_CoopAnimationStart(a) : a->animFrame;
    S(animation); if (!b->out) a->animFrame = animation;
    S(a->state);
    S(a->timer_0BC); S(a->timer_0BE); S(a->timer_0C0); S(a->timer_0C2); S(a->timer_0C4); S(a->timer_0C6);
    U(a->unk_0C8); U(a->drawShadow);
    // Lock search is local to the ship. Overwriting it would break immediate local charge/lock-on.
    S(a->health); S(a->dmgType); S(a->dmgPart); S(a->dmgSource); S(a->damage);
    V(a->hitPos); S(a->aiType); S(a->aiIndex); V(a->vel); V(a->rot_0F4);
    F(a->gravity); F(a->scale); FA(a->fwork); VA(a->vwork);
    if ((a->obj.id == OBJ_ACTOR_ME_MORA || (a->obj.id == OBJ_ACTOR_EVENT && a->eventType == EVID_200)) &&
        (a->work_046 < 0 || a->work_046 >= 2 || a->counter_04E < 0 || a->counter_04E >= 100 ||
         a->work_04A < 0 || a->work_04A > 16)) b->valid = false;
}
static void BossRecord(ReplicaBuffer* b, Boss* a) {
    ObjectRecord(b, &a->obj, OBJ_BOSS_START, OBJ_BOSS_MAX);
    if (!a->obj.status) return;
    InfoRecord(b, &a->info);
    S(a->work_044); S(a->work_046); S(a->work_048); S(a->work_04A); S(a->animFrame); S(a->state);
    S(a->timer_050); S(a->timer_052); S(a->timer_054); S(a->timer_056); S(a->timer_058);
    S(a->timer_05A); S(a->timer_05C); U(a->drawShadow); S(a->health); S(a->dmgType);
    S(a->damage); S(a->dmgPart); F(a->yOffset); V(a->vel); V(a->rot_078); F(a->gravity);
    for (int j = 0; j < 40; j++) S(a->swork[j]);
    FA(a->fwork); VA(a->vwork); F(a->scale);
}
static void ItemRecord(ReplicaBuffer* b, Item* a) {
    ObjectRecord(b, &a->obj, OBJ_ITEM_START, OBJ_ITEM_MAX);
    if (!a->obj.status) return;
    InfoRecord(b, &a->info);
    S(a->unk_44); U(a->state); S(a->timer_48); S(a->timer_4A);
    S(a->collected); S(a->playerNum); U(a->bombUpgrade);
    if (a->bombUpgrade > 1 || (a->bombUpgrade && a->obj.id != OBJ_ITEM_LASERS)) b->valid = false; F(a->unk_50); F(a->unk_54); F(a->unk_58); F(a->width);
    if (a->collected && (a->playerNum < 0 || a->playerNum >= 4)) b->valid = false;
}
static void EffectRecord(ReplicaBuffer* b, Effect* a) {
    ObjectRecord(b, &a->obj, OBJ_EFFECT_START, OBJ_EFFECT_MAX);
    if (!a->obj.status) return;
    InfoRecord(b, &a->info);
    S(a->unk_44); S(a->unk_46); S(a->unk_48); S(a->unk_4A); U(a->unk_4C); S(a->state); S(a->timer_50);
    V(a->vel); V(a->unk_60); F(a->scale1); F(a->scale2); S(a->unk_78); S(a->unk_7A);
}
static void SceneryRecord(ReplicaBuffer* b, Scenery* a) {
    ObjectRecord(b, &a->obj, OBJ_SCENERY_START, OBJ_SCENERY_MAX);
    if (!a->obj.status) return;
    InfoRecord(b, &a->info);
    I(a->unk_44); I(a->state); I(a->timer_4C); I(a->dmgType); I(a->dmgPart);
    V(a->effectVel); V(a->vel);
}
static void SpriteRecord(ReplicaBuffer* b, Sprite* a) {
    ObjectRecord(b, &a->obj, OBJ_SPRITE_START, OBJ_SPRITE_MAX);
    if (!a->obj.status) return;
    InfoRecord(b, &a->info);
    U(a->sceneryId); I(a->destroy); I(a->toLeft);
}
static void Scenery360Record(ReplicaBuffer* b, Scenery360* a) {
    ObjectRecord(b, &a->obj, OBJ_SCENERY_START, OBJ_SCENERY_MAX);
    if (!a->obj.status) return;
    InfoRecord(b, &a->info);
    U(a->pathIndex); F(a->unk_54);
}
static void LineRecord(ReplicaBuffer* b, TexturedLine* a) {
    U(a->mode); S(a->timer); V(a->posAA); V(a->posBB);
    F(a->xRot); F(a->yRot); F(a->zScale); F(a->xyScale);
    U(a->prim.r); U(a->prim.g); U(a->prim.b); U(a->prim.a);
}
typedef struct MarineTarget { int bossPart, locked; Vec3f point; } MarineTarget;
static void ShotRecord(ReplicaBuffer* b, PlayerShot* a, int* target, int* targetId, MarineTarget* marine) {
    ObjectRecord(b, &a->obj, PLAYERSHOT_SINGLE_LASER, PLAYERSHOT_GFOX_LASER + 1);
    if (a->obj.status != SHOT_ACTIVE && a->obj.status != SHOT_HITMARK) b->valid = false;
    V(a->vel); V(a->vec_2C); F(a->scale); F(a->unk_48); F(a->unk_4C); F(a->unk_50); F(a->unk_54);
    I(a->unk_58); I(a->unk_5C); I(a->unk_60); I(a->timer); U(a->bonus);
    U(a->laserTier); U(a->bombTier);
    I(*target); I(*targetId); I(marine->bossPart); U(marine->locked); V(marine->point);
    if (marine->bossPart < 0 || marine->bossPart >= 200 || marine->locked > 1) b->valid = false;
    if (a->timer < 0 || a->timer > 1000) b->valid = false;
    if (CoopSecondary_IsMarker(a->unk_60) && (a->obj.id != PLAYERSHOT_BOMB || a->unk_5C != 0)) b->valid = false;
    if (a->bombTier >= COOP_BOMB_LEVELS) b->valid = false;
    if (a->laserTier >= COOP_LASER_LEVELS) b->valid = false;
    if (*target < -1 || *target >= ARRAY_COUNT(gActors) || *targetId < 0 || *targetId >= OBJ_ID_MAX) b->valid = false;
}
typedef struct PlayerRecordData {
    Player player;
    int bombs, laser, lives, rings, rightWing, leftWing, bombTier;
    uint32_t shotAck;
    uint8_t rumble;
} PlayerRecordData;
static void PlayerRecord(ReplicaBuffer* b, PlayerRecordData* record) {
    Player* p = &record->player;
    I(p->state); I(p->form); I(p->draw); I(p->csState); I(p->csTimer); I(p->csEventTimer);
    V(p->pos); V(p->vel); V(p->rot); V(p->rot_104); V(p->basePos);
    F(p->baseSpeed); F(p->boostSpeed); F(p->boostMeter); F(p->bankAngle); F(p->rockAngle);
    F(p->zRotBank); F(p->zRotBarrelRoll); F(p->aerobaticPitch); F(p->xRot_120); F(p->yRot_114);
    F(p->yRotVel_11C); F(p->trueZpos); F(p->zPath); F(p->zPathVel);
    F(p->xPath); F(p->yPath); F(p->xPathTarget); F(p->yPathTarget); F(p->pathWidth); F(p->pathHeight);
    F(p->pathFloor); F(p->pathChangeYaw); F(p->pathChangePitch); F(p->camDist);
    F(p->contrailScale); F(p->xShake); F(p->yBob); F(p->xRock);
    I(p->rollState); I(p->rollTimer); I(p->rollRate); I(p->shotTimer); I(p->hitTimer); I(p->mercyTimer);
    I(p->shields); I(p->damage); I(p->heal); I(p->hitDirection); I(p->dmgEffect); I(p->dmgEffectTimer);
    I(p->boostActive); I(p->boostCooldown); I(p->somersault); I(p->wingPosition);
    U(p->arwing.rightWingState); U(p->arwing.leftWingState);
    F(p->arwing.laserGunsYpos); F(p->arwing.laserGunsXpos);
    F(p->arwing.upperRightFlapYrot); F(p->arwing.bottomRightFlapYrot);
    F(p->arwing.upperLeftFlapYrot); F(p->arwing.bottomLeftFlapYrot);
    V(p->cam.eye); V(p->cam.at); F(p->camRoll); F(p->camYaw); F(p->camPitch);
    I(record->bombs); I(record->laser); I(record->lives); I(record->rings);
    I(record->rightWing); I(record->leftWing);
    I(record->bombTier);
    if (record->bombTier < 0 || record->bombTier >= COOP_BOMB_LEVELS) b->valid = false;
    I(record->shotAck);
    U(record->rumble);
    if (record->rumble > 1) b->valid = false;
    if (p->state < 0 || p->state >= PLAYERSTATE_MAX || p->form < 0 || p->form > FORM_UNK_4 ||
        p->shields < 0 || p->shields > 1000 || record->laser < 0 || record->laser >= LASERS_MAX ||
        record->bombs < 0 || record->bombs > 99 || record->rings < 0 || record->rings > 999 ||
        p->arwing.rightWingState > WINGSTATE_INTACT || p->arwing.leftWingState > WINGSTATE_INTACT)
        b->valid = false;
}
static int sHostCampaignState = PLAYERSTATE_INIT;
static int sHostEndingFrame = -1;
static int sReceivedHitTimer[4];
static int sReceivedLaser[4] = { -1, -1, -1, -1 };
static int sRadioSequence, sRadioMessage, sRadioCharacter, sReceivedRadioSequence;
static bool sApplyingHostRadio;
extern s32 gRadioMsgPri;
void CoopGame_ResetPresentation(void) {
    PlayerShot_ResetSecondarySounds();
    Radio_ResetPlayerScenes();
    StopSharedPlayback();
    sApplyingBootstrap = false; sBootstrapBgm = SEQ_ID_NONE; sVenomBgm = -1;
    for (int i = 0; i < ARRAY_COUNT(sMeteoBeamPlaying); i++) StopMeteoBeam(i);
    ResetTerrain();
    ResetPoses();
    memset(sSharedSounds, 0, sizeof(sSharedSounds));
    memset(sSoundPlayback, 0, sizeof(sSoundPlayback));
    sSoundSequence = sReceivedSound = 0; sSoundLevel = -1; sApplyingSharedSound = false;
    memset(sReceivedHitTimer, 0, sizeof(sReceivedHitTimer));
    for(int human=0;human<4;human++)sReceivedLaser[human]=-1;
    memset(sMeteoAudio, 0, sizeof(sMeteoAudio));
    sMeteoAudioSequence = sReceivedMeteoAudio = 0;
    memset(sKatinaAudio, 0, sizeof(sKatinaAudio)); sKatinaAudioSequence = sReceivedKatinaAudio = 0;
    sSolarBossMusicStarted = false;
    sHostCampaignState = PLAYERSTATE_INIT;
    sHostEndingFrame = -1;
    sRadioSequence = sReceivedRadioSequence = sRadioMessage = sRadioCharacter = 0;
    sApplyingHostRadio = false;
}
bool CoopGame_CanPlayRadio(void) {
    return !CoopNetwork_IsClient() || sApplyingHostRadio;
}
void CoopGame_RadioStarted(int message, int character) {
    if (!CoopNetwork_IsPlaying() || CoopNetwork_IsClient()) return;
    if (message < 0 || message >= UINT16_MAX) return; // Unknown native lookup is not a network comm.
    sRadioSequence = sRadioSequence == INT32_MAX ? 1 : sRadioSequence + 1;
    sRadioMessage = message; sRadioCharacter = character;
}
int CoopGame_EndingTicks(void) {
    if (!CoopNetwork_IsClient() || (gCurrentLevel != LEVEL_SOLAR && gCurrentLevel != LEVEL_AREA_6 && gCurrentLevel != LEVEL_MACBETH) || !gPlayer ||
        gPlayer[0].state != PLAYERSTATE_LEVEL_COMPLETE || sHostEndingFrame < 0) return 1;
    // Run each native frame/event in order; never splice a host timer into a
    // local ending or jump over exact-frame scene setup/music callbacks.
    return sHostEndingFrame > gCsFrameCount + 3 ? 2 : 1;
}
bool CoopGame_CanStartMission(void) {
    return !CoopNetwork_IsClient() || sHostCampaignState==PLAYERSTATE_ACTIVE || sHostCampaignState==PLAYERSTATE_U_TURN;
}
bool CoopGame_CanLeaveMission(void) {
    return !CoopNetwork_IsClient() || sHostCampaignState == PLAYERSTATE_NEXT;
}
typedef struct WorldRecordData {
    int playState, gameFrame, csFrame, hits, totalHits, eventTimer;
    int teamShields[TEAM_ID_MAX];
    int checkpoint, savedLoadIndex, savedHits, savedSurface;
    int savedTeamShields[TEAM_ID_MAX];
    uint8_t savedSearchlights;
    float path, pathVel;
    float savedPath;
    int surface, groundType;
    uint8_t drawGround;
    float groundHeight;
    uint8_t leader, loadObjects;
    int fadeAlpha, fadeTarget, fadeStep, fadeRed, fadeGreen, fadeBlue, startTimer;
    int missionStatus, campaignState, fadeoutType;
    int radioSequence, radioMessage, radioCharacter;
    int showBossHealth, bossHealth;
    uint8_t greatFoxIntact;
    int loadIndex, bossActive, bossFrame, missionNumber;
    int fogNear, fogFar, fogRed, fogGreen, fogBlue;
    int lightR, lightG, lightB, ambientR, ambientG, ambientB;
    uint8_t backdrop;
    uint16_t bgColor, bgm;
    int sceneInitialization;
    uint8_t presence, sceneCommHold;
    CoopProgressAward progress[COOP_PROGRESS_HISTORY];
    s16 locomotive, trainBoss, railwaySignal;
    uint8_t macbethRoute, macbethSwitches;
} WorldRecordData;
static void WorldRecord(ReplicaBuffer* b, WorldRecordData* w) {
    I(w->playState); I(w->gameFrame); I(w->csFrame); I(w->hits); I(w->totalHits); I(w->eventTimer);
    for (int j = 0; j < TEAM_ID_MAX; j++) I(w->teamShields[j]);
    F(w->path); F(w->pathVel);
    I(w->checkpoint); I(w->savedLoadIndex); I(w->savedHits); I(w->savedSurface); F(w->savedPath);
    for (int j = 0; j < TEAM_ID_MAX; j++) I(w->savedTeamShields[j]);
    U(w->savedSearchlights);
    I(w->surface); I(w->groundType); U(w->drawGround); F(w->groundHeight);
    U(w->leader); U(w->loadObjects);
    I(w->fadeAlpha); I(w->fadeTarget); I(w->fadeStep);
    I(w->fadeRed); I(w->fadeGreen); I(w->fadeBlue); I(w->startTimer);
    I(w->missionStatus); I(w->campaignState); I(w->fadeoutType);
    I(w->radioSequence); I(w->radioMessage); I(w->radioCharacter);
    I(w->showBossHealth); I(w->bossHealth); U(w->greatFoxIntact);
    I(w->loadIndex); I(w->bossActive); I(w->bossFrame); I(w->missionNumber);
    I(w->fogNear); I(w->fogFar); I(w->fogRed); I(w->fogGreen); I(w->fogBlue);
    I(w->lightR); I(w->lightG); I(w->lightB); I(w->ambientR); I(w->ambientG); I(w->ambientB);
    U(w->backdrop); w->bgColor = Word(b, w->bgColor, 2); w->bgm = Word(b, w->bgm, 2);
    I(w->sceneInitialization); U(w->presence); U(w->sceneCommHold);
    S(w->locomotive); S(w->trainBoss); S(w->railwaySignal); U(w->macbethRoute); U(w->macbethSwitches);
    if(w->macbethRoute>1)b->valid=false;
    if (w->locomotive < 0 || w->locomotive >= ARRAY_COUNT(gActors) ||
        w->trainBoss < 0 || w->trainBoss >= ARRAY_COUNT(gActors) ||
        w->railwaySignal < 0 || w->railwaySignal >= ARRAY_COUNT(gActors)) b->valid=false;
    if(w->sceneCommHold>1)b->valid=false;
    if(w->presence<1 || w->presence>15)b->valid=false;
    uint32_t previousAward = 0;
    for (int j = 0; j < COOP_PROGRESS_HISTORY; j++) {
        CoopProgressAward* award = &w->progress[j];
        award->streamLo = Word(b, award->streamLo, 4); award->streamHi = Word(b, award->streamHi, 4);
        award->sequence = Word(b, award->sequence, 4); I(award->score);
        if (award->score < 0 || (award->sequence && (!(award->streamLo || award->streamHi) ||
            award->sequence <= previousAward)) || (!award->sequence && (award->score || award->streamLo || award->streamHi))) b->valid = false;
        if (award->sequence) previousAward = award->sequence;
    }
    if (w->sceneInitialization < 0) b->valid = false;
    if (w->loadIndex < 0 || w->bossFrame < 0 || w->missionNumber < 0 ||
        (w->bgm != SEQ_ID_NONE && (w->bgm & 0xFF) >= SEQ_ID_MAX)) b->valid = false;
    if (w->greatFoxIntact > 1) b->valid = false;
    if (w->showBossHealth < 0 || w->showBossHealth > 1) b->valid = false;
    if (w->radioSequence < 0 || w->radioMessage < 0 || w->radioMessage > UINT16_MAX ||
        w->radioCharacter < RCID_FOX || w->radioCharacter > RCID_1000) b->valid = false;
    if (w->fadeoutType < 0 || w->fadeoutType > 7) b->valid = false;
    if (w->missionStatus < MISSION_COMPLETE || w->missionStatus > MISSION_WARP ||
        w->campaignState < PLAYERSTATE_STANDBY || w->campaignState >= PLAYERSTATE_MAX) b->valid = false;
    if (w->playState != PLAY_UPDATE && w->playState != PLAY_PAUSE) b->valid = false;
    if (w->surface < SURFACE_GRASS || w->surface > SURFACE_WATER || w->drawGround > 1 ||
        w->groundType < GROUND_0 || w->groundType > GROUND_13 ||
        (w->groundType > GROUND_7 && w->groundType < GROUND_10)) b->valid = false;
    if (w->leader < 1 || w->leader > 4 || w->loadObjects > 1 ||
        w->fadeAlpha < 0 || w->fadeAlpha > 255 || w->fadeTarget < 0 || w->fadeTarget > 255 ||
        w->fadeStep < 0 || w->fadeStep > 255 || w->fadeRed < 0 || w->fadeRed > 255 ||
        w->fadeGreen < 0 || w->fadeGreen > 255 || w->fadeBlue < 0 || w->fadeBlue > 255 ||
        w->startTimer < 0 || w->startTimer > 10000) b->valid = false;
}

static void ApplyCheckpoint(const WorldRecordData* w) {
    gAllRangeCheckpoint = w->checkpoint; gSavedObjectLoadIndex = w->savedLoadIndex;
    gSavedHitCount = w->savedHits; gSavedGroundSurface = w->savedSurface; gSavedPathProgress = w->savedPath;
    gSavedZoSearchlightStatus = w->savedSearchlights;
    memcpy(gSavedTeamShields, w->savedTeamShields, sizeof(w->savedTeamShields));
}

int CoopGame_ReadSceneInitialization(const uint8_t* bytes, size_t size) {
    if (!CoopGame_ValidateReplica(bytes, size) || bytes[0] != COOP_WORLD) return -1;
    ReplicaBuffer storage = { NULL, bytes, size, 5, true }, *b = &storage;
    WorldRecordData w = { 0 }; WorldRecord(b, &w); return w.sceneInitialization;
}

void CoopGame_ReadSceneMetadata(const uint8_t* bytes, size_t size) {
    if (!CoopNetwork_IsClient() || !CoopGame_ValidateReplica(bytes, size) || bytes[0] != COOP_WORLD) return;
    ReplicaBuffer storage = { NULL, bytes, size, 5, true }, *b = &storage;
    WorldRecordData w = { 0 }; WorldRecord(b, &w); ApplyCheckpoint(&w);
            CoopNetwork_SetPresenceMask(w.presence);
            Radio_SetPlayerSceneHold(w.sceneCommHold!=0);
            CoopProgress_ReceiveAwards(w.progress, sApplyingBootstrap);
}

bool CoopGame_ValidateReplica(const uint8_t* bytes, size_t size) {
    if (size < 5 || size > 1155 || bytes[2] >= LEVEL_VERSUS || bytes[3] > 10 || bytes[4] >= LEVELMODE_MAX) return false;
    ReplicaBuffer storage = { NULL, bytes, size, 5, true }, *b = &storage;
    int index = bytes[1];
    switch (bytes[0]) {
        case COOP_WORLD: { if (index) return false; WorldRecordData a = { 0 }; WorldRecord(b, &a); break; }
        case COOP_TITANIA_GROUND: {
            if (index >= 4 || bytes[2] != LEVEL_TITANIA) return false;
            CoopTitaniaGround a = { 0 }; int sequence = 0; TitaniaGroundRecord(b, &a, &sequence, index); break;
        }
        case COOP_STAGE_PRESENTATION: {
            if (index < 0 || index >= COOP_STAGE_PAGES) return false;
            CoopStagePresentation data = { 0 }; int sequence = 0;
            StageRecord(b, &data, &sequence, index, bytes[2]); break;
        }
        case COOP_SHARED_AUDIO: {
            if (index) return false;
            SharedSound a[SHARED_SOUNDS] = { 0 }; SharedSoundRecord(b, a); break;
        }
        case COOP_KATINA_AUDIO: {
            if (index || bytes[2] != LEVEL_KATINA) return false;
            MeteoAudioEvent a[8] = { 0 }; MeteoAudioRecord(b, a);
            for (int j = 0; j < 8; j++) if (a[j].event > 2 || a[j].boss) b->valid = false;
            break;
        }
        case COOP_METEO_AUDIO: {
            if (index || bytes[2] != LEVEL_METEO) return false;
            MeteoAudioEvent a[8] = { 0 }; MeteoAudioRecord(b, a); break;
        }
        case COOP_SOLAR: {
            if (index || bytes[2] != LEVEL_SOLAR) return false;
            SolarRecordData a = { 0 }; SolarRecord(b, &a); break;
        }
        case COOP_PLAYER: { if (index > 3) return false; PlayerRecordData a = { 0 }; PlayerRecord(b, &a); break; }
        case COOP_ACTOR: { if (index >= ARRAY_COUNT(gActors)) return false; Actor a = { 0 }; ActorRecord(b, &a); break; }
        case COOP_BOSS: { if (index >= ARRAY_COUNT(gBosses)) return false; Boss a = { 0 }; BossRecord(b, &a); break; }
        case COOP_ITEM: { if (index >= ARRAY_COUNT(gItems)) return false; Item a = { 0 }; ItemRecord(b, &a); break; }
        case COOP_EFFECT: { if (index >= ARRAY_COUNT(gEffects)) return false; Effect a = { 0 }; EffectRecord(b, &a); break; }
        case COOP_SHOT: {
            if (index > 3) return false;
            PlayerShot a = { 0 }; int target = -1, targetId = 0; MarineTarget marine = { 0 };
            ShotRecord(b, &a, &target, &targetId, &marine); break;
        }
        case COOP_SCENERY: { if (index >= ARRAY_COUNT(gScenery)) return false; Scenery a = { 0 }; SceneryRecord(b, &a); break; }
        case COOP_SPRITE: { if (index >= ARRAY_COUNT(gSprites)) return false; Sprite a = { 0 }; SpriteRecord(b, &a); break; }
        case COOP_SCENERY360: { if (index >= 200) return false; Scenery360 a = { 0 }; Scenery360Record(b, &a); break; }
        case COOP_LINE: { if (index >= ARRAY_COUNT(gTexturedLines)) return false; TexturedLine a = { 0 }; LineRecord(b, &a); break; }
        case COOP_MACBETH: {
            if (index || bytes[2] != LEVEL_MACBETH) return false;
            MacbethRecordData a = { 0 }; MacbethRecord(b, &a); break;
        }
        default: return false;
    }
    return b->valid && b->offset == b->size;
}

size_t CoopGame_WriteReplica(int kind, int index, uint8_t* bytes, size_t capacity) {
    if (!Ready()) return 0;
    ReplicaBuffer storage = { bytes, NULL, capacity, 0, true }, *b = &storage;
    U(kind); U(index);
    int level = gCurrentLevel, phase = gLevelPhase, mode = gLevelMode;
    U(level); U(phase); U(mode);
    switch (kind) {
        case COOP_TITANIA_GROUND: {
            if (index >= 4 || gCurrentLevel != LEVEL_TITANIA) return 0;
            if (!index) {
                if (sTerrainSequence == INT32_MAX) return 0;
                Ground_CaptureCoopTerrain(&sSentTerrain); sTerrainSequence++;
            }
            CoopTitaniaGround a = sSentTerrain; int sequence = sTerrainSequence;
            TitaniaGroundRecord(b, &a, &sequence, index); break;
        }
        case COOP_STAGE_PRESENTATION: {
            if (index < 0 || index >= COOP_STAGE_PAGES) return 0;
            if (index == 0) {
                if (sStageSequence == INT32_MAX) return 0;
                memset(&sSentStage, 0, sizeof(sSentStage)); sSentStage.valid = true;
                StageFields(&sSentStage, gCurrentLevel); ++sStageSequence;
            }
            int total = sSentStage.floatCount + sSentStage.intCount;
            if (!sSentStage.valid || !total || index * COOP_STAGE_PAGE_WORDS >= total) return 0;
            StageRecord(b, &sSentStage, &sStageSequence, index, gCurrentLevel); break;
        }
        case COOP_SHARED_AUDIO: {
            if (index) return 0;
            SoundScene(); SharedSound a[SHARED_SOUNDS]; memcpy(a, sSharedSounds, sizeof(a));
            SharedSoundRecord(b, a); break;
        }
        case COOP_KATINA_AUDIO: {
            if (index || gCurrentLevel != LEVEL_KATINA) return 0;
            MeteoAudioEvent a[8]; memcpy(a, sKatinaAudio, sizeof(a)); MeteoAudioRecord(b, a); break;
        }
        case COOP_METEO_AUDIO: {
            if (index || gCurrentLevel != LEVEL_METEO) return 0;
            MeteoAudioEvent a[8]; memcpy(a, sMeteoAudio, sizeof(a)); MeteoAudioRecord(b, a); break;
        }
        case COOP_SOLAR: {
            if (index || gCurrentLevel != LEVEL_SOLAR) return 0;
            SolarRecordData a = { gBossActive, gBossFrameCount, gFogRed, gFogGreen, gFogBlue };
            memcpy(a.presentation, D_i3_801C2740, sizeof(a.presentation));
            memcpy(a.animation, D_i3_801C2768, sizeof(a.animation));
            SolarRecord(b, &a); break;
        }
        case COOP_WORLD: {
            WorldRecordData w = { gPlayState, gGameFrameCount, gCsFrameCount, gHitCount, gTotalHits,
                                 gAllRangeEventTimer };
            memcpy(w.teamShields, gTeamShields, sizeof(w.teamShields));
            w.sceneInitialization = CoopNetwork_SceneInitialization();
            w.presence=CoopNetwork_PresenceMask();
            w.sceneCommHold=Radio_HoldPlayerScene();
            if(gCurrentLevel==LEVEL_MACBETH){w.locomotive=D_i5_801BE314;w.trainBoss=D_i5_801BE316;w.railwaySignal=D_i5_801BE318;w.macbethRoute=D_MA_801BE2F0[5]!=0;for(int i=0;i<8;i++)if(D_i5_801BE308[i])w.macbethSwitches|=1u<<i;}
            CoopProgress_GetAwards(w.progress);
            w.path = gPathProgress; w.pathVel = gPathVelZ;
            w.checkpoint = gAllRangeCheckpoint; w.savedLoadIndex = gSavedObjectLoadIndex;
            w.savedHits = gSavedHitCount; w.savedSurface = gSavedGroundSurface; w.savedPath = gSavedPathProgress;
            w.savedSearchlights = gSavedZoSearchlightStatus;
            w.surface = gGroundSurface; w.groundType = gGroundType;
            w.drawGround = gDrawGround; w.groundHeight = gGroundHeight;
            w.leader = Play_GetHumanPlayerNumber(0); w.loadObjects = gLoadLevelObjects;
            w.fadeAlpha = gFillScreenAlpha; w.fadeTarget = gFillScreenAlphaTarget; w.fadeStep = gFillScreenAlphaStep;
            w.fadeRed = gFillScreenRed; w.fadeGreen = gFillScreenGreen; w.fadeBlue = gFillScreenBlue;
            w.startTimer = gLevelStartStatusScreenTimer;
            w.missionStatus = gMissionStatus; w.campaignState = gPlayer[0].state; w.fadeoutType = gFadeoutType;
            w.radioSequence = sRadioSequence; w.radioMessage = sRadioMessage; w.radioCharacter = sRadioCharacter;
            w.showBossHealth = gShowBossHealth; w.bossHealth = gBossHealthBar;
            w.greatFoxIntact = gGreatFoxIntact != 0;
            w.loadIndex = gObjectLoadIndex; w.bossActive = gBossActive; w.bossFrame = gBossFrameCount;
            w.missionNumber = gMissionNumber; w.backdrop = gDrawBackdrop; w.bgColor = gBgColor;
            w.bgm = Audio_GetActiveSeqId(SEQ_PLAYER_BGM);
            w.fogNear = gFogNear; w.fogFar = gFogFar; w.fogRed = gFogRed; w.fogGreen = gFogGreen; w.fogBlue = gFogBlue;
            w.lightR = gLight1R; w.lightG = gLight1G; w.lightB = gLight1B;
            w.ambientR = gAmbientR; w.ambientG = gAmbientG; w.ambientB = gAmbientB;
            memcpy(w.savedTeamShields, gSavedTeamShields, sizeof(w.savedTeamShields));
            WorldRecord(b, &w); break;
        }
        case COOP_PLAYER: {
            int role = Role(index); if (role < 0) return 0;
            PlayerRecordData p = { gPlayer[role], gBombCount[role], gLaserStrength[role], gLifeCount[role],
                                  Play_GetGoldRingCount(role), gRightWingHealth[role], gLeftWingHealth[role] };
            p.bombTier = gCoopBombTier[role];
            p.shotAck = CoopNetwork_LastRemoteShot(index);
            p.rumble = gControllerRumbleFlags[index] != 0;
            PlayerRecord(b, &p); break;
        }
        case COOP_ACTOR: { if (index >= ARRAY_COUNT(gActors)) return 0; Actor a = gActors[index]; ActorRecord(b, &a); break; }
        case COOP_BOSS: { if (index >= ARRAY_COUNT(gBosses)) return 0; Boss a = gBosses[index]; BossRecord(b, &a); break; }
        case COOP_ITEM: {
            if (index >= ARRAY_COUNT(gItems)) return 0; Item a = gItems[index];
            if (CosmeticRing(&a)) a.obj.rot.y = 0.0f;
            ItemRecord(b, &a); break;
        }
        case COOP_EFFECT: {
            if (index >= ARRAY_COUNT(gEffects) || (gEffects[index].obj.status && gEffects[index].unk_74)) return 0;
            Effect a = gEffects[index]; EffectRecord(b, &a); break;
        }
        case COOP_SHOT: {
            if (index >= ARRAY_COUNT(gPlayerShots)) return 0;
            PlayerShot a = gPlayerShots[index];
            if (a.sourceId < 0 || a.sourceId >= 4) return 0;
            // The wire index identifies the human, not the local projectile pool slot.
            bytes[1] = Play_GetHumanPlayerNumber(a.sourceId) - 1;
            int target = -1, targetId = 0;
            if (a.obj.id == PLAYERSHOT_LOCK_ON) for (int j = 0; j < ARRAY_COUNT(gActors); j++)
                if (gActors[j].obj.status == OBJ_ACTIVE && gActors[j].lockOnTimers[a.sourceId]) {
                    target = j; targetId = gActors[j].obj.id;
                }
            MarineTarget marine = { 0 };
            if (b->out && gCurrentLevel == LEVEL_AQUAS && a.sourceId >= 0 && a.sourceId < 4)
                Aquas_CoopAimTarget(a.sourceId, &target, &targetId, &marine.bossPart, &marine.locked, &marine.point.x);
            ShotRecord(b, &a, &target, &targetId, &marine); break;
        }
        case COOP_SCENERY: { if (index >= ARRAY_COUNT(gScenery)) return 0; Scenery a = gScenery[index]; SceneryRecord(b, &a); break; }
        case COOP_SPRITE: { if (index >= ARRAY_COUNT(gSprites)) return 0; Sprite a = gSprites[index]; SpriteRecord(b, &a); break; }
        case COOP_SCENERY360: {
            if (gLevelMode != LEVELMODE_ALL_RANGE || !gScenery360 || index >= 200) return 0;
            Scenery360 a = gScenery360[index]; Scenery360Record(b, &a); break;
        }
        case COOP_LINE: { if (index >= ARRAY_COUNT(gTexturedLines)) return 0; TexturedLine a = gTexturedLines[index]; LineRecord(b, &a); break; }
        case COOP_MACBETH: {
            if (index || gCurrentLevel != LEVEL_MACBETH) return 0;
            MacbethRecordData a;
            memcpy(a.track, D_MA_801BE250, sizeof(a.track));
            memcpy(a.animation, D_i5_801BE368, sizeof(a.animation));
            memcpy(a.switches, D_MA_801BE2F0, sizeof(a.switches));
            memcpy(a.parts, D_i5_801BE320, sizeof(a.parts));
            memcpy(a.joints, D_i5_801BE430, sizeof(a.joints));
            MacbethRecord(b, &a); break;
        }
        default: return 0;
    }
    return b->valid ? b->offset : 0;
}

void CoopGame_EnterScene(int level, int phase, int mode, bool restart) {
    if (!CoopNetwork_IsClient() || level < 0 || level >= LEVEL_VERSUS || phase < 0 || phase > 10 ||
        mode < 0 || mode >= LEVELMODE_MAX) return;
    StopSharedPlayback();
    for (int i = 0; i < ARRAY_COUNT(gEffects); i++) StopArea6Beam(i);
    sVenomBgm = -1;
    ResetPoses();
    ResetTerrain();
    sHostCampaignState = PLAYERSTATE_INIT;
    sHostEndingFrame = -1;
    sReceivedLaser[0] = sReceivedLaser[1] = -1;
    sSolarBossMusicStarted = false;
    if (gCurrentLevel != level || gLevelPhase != phase) {
        gNextLevel = level; gNextLevelPhase = phase; gNextGameState = GSTATE_PLAY; gGameStandby = false;
        if (gCurrentLevel == level) { gLevelPhase = phase; gPlayState = PLAY_INIT; }
    } else if (restart && gGameState == GSTATE_PLAY) {
        gPlayState = PLAY_INIT;
    } else if (Ready() && mode == LEVELMODE_ALL_RANGE && gLevelMode == LEVELMODE_ON_RAILS) {
        // Only an initialized rail scene can convert its existing players to an arena.
        // Initial mission setup selects its native mode and allocates players first.
        gChangeTo360 = true;
    } else if (Ready() && mode == LEVELMODE_ON_RAILS && gLevelMode == LEVELMODE_ALL_RANGE &&
               gCurrentLevel == LEVEL_VENOM_ANDROSS) {
        // Native boss-entry setup resets the rail loader, camera and arena contents.
        Andross_80189214();
    }
}

static int sLastReceivedShotSlot = -1;
int CoopGame_LastReceivedShotSlot(void) { return sLastReceivedShotSlot; }

bool CoopGame_ReadReplica(const uint8_t* bytes, size_t size) {
    if (!Ready() || size < 5) return false;
    ReplicaBuffer storage = { NULL, bytes, size, 0, true }, *b = &storage;
    int kind = 0, index = 0, level = 0, phase = 0, mode = 0;
    U(kind); U(index); U(level); U(phase); U(mode);
    if (level != gCurrentLevel || phase != gLevelPhase || mode != gLevelMode) return false;
#define COMPLETE() (b->valid && b->offset == b->size)
    if (CoopNetwork_IsClient() && gCurrentLevel == LEVEL_SOLAR &&
        gPlayer[0].state == PLAYERSTATE_LEVEL_COMPLETE && gPlayer[0].csState >= 2 &&
        (kind == COOP_BOSS || kind == COOP_SOLAR)) {
        // The native fade at frame 400 clears the boss and starts departure.
        // Old boss presentation must not overwrite its camera/animation values.
        return CoopGame_ValidateReplica(bytes, size);
    }
    if (CoopNetwork_IsClient() && gCurrentLevel == LEVEL_AREA_6 &&
        gPlayer[0].state == PLAYERSTATE_LEVEL_COMPLETE && gPlayer[0].csState >= 2 &&
        (kind == COOP_BOSS || kind == COOP_EFFECT || kind == COOP_LINE || kind == COOP_STAGE_PRESENTATION)) {
        // The white fade clears the battlefield before native departure reuses its slots.
        return CoopGame_ValidateReplica(bytes, size);
    }
    if (CoopNetwork_IsClient() && gCurrentLevel == LEVEL_FORTUNA &&
        gPlayer[0].state == PLAYERSTATE_LEVEL_COMPLETE && gPlayer[0].csState >= 10 &&
        (kind == COOP_BOSS || kind == COOP_EFFECT || kind == COOP_LINE)) {
        // Fortuna clears its battlefield at state 2 -> 10/20, then runs a native
        // space departure. Both parts share the same network scene generation.
        // Delayed battlefield records must not resurrect cleared objects or
        // overwrite slots reused by departure effects. Boss explosions before
        // this handoff continue to use the normal host-owned replication path.
        return CoopGame_ValidateReplica(bytes, size);
    }
    // Escape scene 100 is playable mission setup. Its James actor and tunnel are host-owned,
    // unlike the local actors used by an ordinary mission outro.
    if (CoopNetwork_IsClient() && !(gCurrentLevel == LEVEL_VENOM_ANDROSS &&
        gPlayer[0].state == PLAYERSTATE_LEVEL_COMPLETE && gPlayer[0].csState == 100) && kind != COOP_WORLD && kind != COOP_PLAYER && kind != COOP_SHOT && kind != COOP_SHARED_AUDIO && kind != COOP_ITEM &&
        !(gPlayer[0].state == PLAYERSTATE_LEVEL_COMPLETE &&
          (kind == COOP_BOSS || kind == COOP_EFFECT || kind == COOP_LINE || kind == COOP_SOLAR ||
           kind == COOP_KATINA_AUDIO || kind == COOP_METEO_AUDIO || kind == COOP_SHARED_AUDIO || kind == COOP_TITANIA_GROUND || kind == COOP_STAGE_PRESENTATION)) &&
        (gPlayer[0].state == PLAYERSTATE_LEVEL_COMPLETE || gPlayer[0].state == PLAYERSTATE_NEXT)) {
        // Native ending actors and stage animation keep their local presentation clock.
        // Boss destruction continues after the ending handoff, so its pose, smoke,
        // explosion effects and beams must still come from the authoritative host.
        return CoopGame_ValidateReplica(bytes, size);
    }
    switch (kind) {
        case COOP_TITANIA_GROUND: {
            if (!CoopNetwork_IsClient() || index >= 4 || gCurrentLevel != LEVEL_TITANIA) return false;
            CoopTitaniaGround a = { 0 }; int sequence = 0;
            TitaniaGroundRecord(b, &a, &sequence, index); if (!COMPLETE()) return false;
            if (sequence <= sAppliedTerrainSequence || sequence < sPendingTerrainSequence) return true;
            if (sequence > sPendingTerrainSequence) { sPendingTerrainSequence = sequence; sTerrainMask = 0; }
            if (sTerrainMask && (sPendingTerrain.segment != a.segment || sPendingTerrain.row != a.row ||
                sPendingTerrain.mode != a.mode || sPendingTerrain.width != a.width || sPendingTerrain.depth != a.depth ||
                sPendingTerrain.scroll != a.scroll || sPendingTerrain.path != a.path ||
                sPendingTerrain.originX != a.originX || sPendingTerrain.originY != a.originY ||
                sPendingTerrain.originZ != a.originZ)) return false;
            memcpy(&sPendingTerrain.heights[index * 7], &a.heights[index * 7], sizeof(a.heights[0]) * 7);
            memcpy(&sPendingTerrain.xScale[index * 7], &a.xScale[index * 7], sizeof(float) * 7);
            memcpy(&sPendingTerrain.zScale[index * 7], &a.zScale[index * 7], sizeof(float) * 7);
            sPendingTerrain.width = a.width; sPendingTerrain.depth = a.depth;
            sPendingTerrain.scroll = a.scroll; sPendingTerrain.path = a.path;
            sPendingTerrain.originX = a.originX; sPendingTerrain.originY = a.originY; sPendingTerrain.originZ = a.originZ;
            sPendingTerrain.segment = a.segment; sPendingTerrain.row = a.row; sPendingTerrain.mode = a.mode;
            sTerrainMask |= 1 << index;
            if (sTerrainMask == 15) {
                Ground_ApplyCoopTerrain(&sPendingTerrain); sAppliedTerrainSequence = sequence;
            }
            return true;
        }
        case COOP_STAGE_PRESENTATION: {
            if (!CoopNetwork_IsClient() || index < 0 || index >= COOP_STAGE_PAGES) return false;
            CoopStagePresentation data = { 0 }; int sequence = 0;
            StageRecord(b, &data, &sequence, index, gCurrentLevel); if (!COMPLETE()) return false;
            if (sequence <= sAppliedStageSequence || sequence < sPendingStageSequence) return true;
            if (sequence > sPendingStageSequence) {
                sPendingStageSequence = sequence; sStageMask = 0;
                memset(&sPendingStage, 0, sizeof(sPendingStage));
                sPendingStage.floatCount = data.floatCount; sPendingStage.intCount = data.intCount;
            }
            int total = data.floatCount + data.intCount;
            int end = MIN(total, (index + 1) * COOP_STAGE_PAGE_WORDS);
            for (int j = index * COOP_STAGE_PAGE_WORDS; j < end; j++) {
                if (j < data.floatCount) sPendingStage.floats[j] = data.floats[j];
                else sPendingStage.integers[j - data.floatCount] = data.integers[j - data.floatCount];
            }
            sStageMask |= 1u << index;
            unsigned expected = (1u << ((total + COOP_STAGE_PAGE_WORDS - 1) / COOP_STAGE_PAGE_WORDS)) - 1;
            if (sStageMask == expected) {
                ReceiveStagePose(&sPendingStage);
                sPendingStage.mode = 1; sPendingStage.valid = true;
                sPendingStage.floatCount = sPendingStage.intCount = 0;
                StageFields(&sPendingStage, gCurrentLevel); sAppliedStageSequence = sequence;
            }
            return true;
        }
        case COOP_SHARED_AUDIO: {
            if (!CoopNetwork_IsClient() || index) return false;
            SharedSound a[SHARED_SOUNDS] = { 0 }; SharedSoundRecord(b, a); if (!COMPLETE()) return false;
            for (int j = 0; j < SHARED_SOUNDS; j++) if (a[j].sequence > sReceivedSound) {
                sReceivedSound = a[j].sequence;
                if (sApplyingBootstrap) continue;
                SharedSoundPlayback* sound = &sSoundPlayback[a[j].sequence % SHARED_SOUNDS];
                // Audio keeps pointers to these slots. Stop the old source before reuse.
                if (sound->event.sequence) Audio_KillSfxBySource(sound->source);
                sound->event = a[j]; sound->remaining = 50; SoundPosition(sound);
                sApplyingSharedSound = true;
                Audio_PlaySfx(sound->event.id, sound->source, sound->event.token,
                              &sound->event.frequency, &sound->event.volume, &sound->event.reverb);
                sApplyingSharedSound = false;
            }
            return true;
        }
        case COOP_KATINA_AUDIO: {
            if (!CoopNetwork_IsClient() || index || gCurrentLevel != LEVEL_KATINA) return false;
            MeteoAudioEvent a[8] = { 0 }; MeteoAudioRecord(b, a);
            for (int j = 0; j < 8; j++) if (a[j].event > 2 || a[j].boss) b->valid = false;
            if (!COMPLETE()) return false;
            for (int j = 0; j < 8; j++) if (a[j].sequence > sReceivedKatinaAudio) {
                sReceivedKatinaAudio = a[j].sequence;
                if (sApplyingBootstrap) continue;
                if (gPlayer[0].state == PLAYERSTATE_LEVEL_COMPLETE || gPlayer[0].state == PLAYERSTATE_NEXT) continue;
                if (a[j].event == 2) AUDIO_PLAY_BGM(NA_BGM_BOSS_KA);
                else {
                    int fade = a[j].event == 0 ? 10 : 50;
                    SEQCMD_STOP_SEQUENCE(SEQ_PLAYER_BGM, fade);
                    SEQCMD_STOP_SEQUENCE(SEQ_PLAYER_FANFARE, fade);
                }
            }
            return true;
        }
        case COOP_METEO_AUDIO: {
            if (!CoopNetwork_IsClient() || index || gCurrentLevel != LEVEL_METEO) return false;
            MeteoAudioEvent a[8] = { 0 }; MeteoAudioRecord(b, a); if (!COMPLETE()) return false;
            for (int j = 0; j < 8; j++) if (a[j].sequence > sReceivedMeteoAudio) {
                sReceivedMeteoAudio = a[j].sequence;
                if (sApplyingBootstrap) continue;
                if (a[j].event == 5) { StopMeteoBeam(a[j].boss); continue; }
                if (gPlayer[0].state == PLAYERSTATE_LEVEL_COMPLETE || gPlayer[0].state == PLAYERSTATE_NEXT) continue;
                switch (a[j].event) {
                    case 0: AUDIO_PLAY_BGM(gBossBgms[LEVEL_METEO]); break;
                    case 1: AUDIO_PLAY_BGM(NA_BGM_REAL_BOSS); break;
                    case 2: sMeteoBeamPlaying[a[j].boss] = true; AUDIO_PLAY_SFX(NA_SE_EN_S_BEAM_CHARGE, gBosses[a[j].boss].sfxSource, 4); break;
                    case 3: sMeteoBeamPlaying[a[j].boss] = true; AUDIO_PLAY_SFX(NA_SE_EN_S_BEAM_END, gBosses[a[j].boss].sfxSource, 4); break;
                    case 4: sMeteoBeamPlaying[a[j].boss] = true; AUDIO_PLAY_SFX(NA_SE_EN_S_BEAM_SHOT, gBosses[a[j].boss].sfxSource, 4); break;

                }
            }
            return true;
        }
        case COOP_SOLAR: {
            if (!CoopNetwork_IsClient() || index || gCurrentLevel != LEVEL_SOLAR) return false;
            SolarRecordData a = { 0 }; SolarRecord(b, &a); if (!COMPLETE()) return false;
            Object old = { 0 }, head = { 0 };
            old.status = gBossActive ? OBJ_ACTIVE : OBJ_FREE;
            head.status = a.active ? OBJ_ACTIVE : OBJ_FREE;
            old.id = head.id = OBJ_BOSS_SO_VULKAIN;
            head.rot = (Vec3f) { a.animation[0], a.animation[1], 0 };
            ReceivePose(&sSolarHead, &old, &head);
            gBossActive = a.active; gBossFrameCount = a.frame;
            memcpy(D_i3_801C2740, a.presentation, sizeof(a.presentation));
            memcpy(D_i3_801C2768, a.animation, sizeof(a.animation));
            if (Play_IsPlayerFlying(0)) {
                gFogRed = a.fogRed; gFogGreen = a.fogGreen; gFogBlue = a.fogBlue;
                if (a.active && a.frame >= 30 && !sSolarBossMusicStarted) {
                    if (!sApplyingBootstrap) AUDIO_PLAY_BGM(NA_BGM_BOSS_SO);
                    sSolarBossMusicStarted = true;
                }
            }
            if (!a.active) sSolarBossMusicStarted = false;
            return true;
        }
        case COOP_MACBETH: {
            if (!CoopNetwork_IsClient() || index || gCurrentLevel != LEVEL_MACBETH) return false;
            MacbethRecordData a = { 0 }; MacbethRecord(b, &a); if (!COMPLETE()) return false;
            // Cutscene presentation uses its own native animation; combat uses host pose.
            if (gPlayer[0].state == PLAYERSTATE_ACTIVE || gPlayer[0].state == PLAYERSTATE_U_TURN) {
                memcpy(D_MA_801BE250, a.track, sizeof(a.track));
                memcpy(D_i5_801BE368, a.animation, sizeof(a.animation));
                memcpy(D_MA_801BE2F0, a.switches, sizeof(a.switches));
                memcpy(D_i5_801BE320, a.parts, sizeof(a.parts));
                memcpy(D_i5_801BE430, a.joints, sizeof(a.joints));
            }
            return true;
        }
        case COOP_WORLD: {
            if (!CoopNetwork_IsClient() || index) return false;
            WorldRecordData w = { 0 }; WorldRecord(b, &w); if (!COMPLETE()) return false;
            CoopNetwork_SetPresenceMask(w.presence);
            Radio_SetPlayerSceneHold(w.sceneCommHold!=0);
            CoopProgress_ReceiveAwards(w.progress, sApplyingBootstrap);
            // State and audio must cross the pause boundary together, including cutscenes.
            if ((gPlayState == PLAY_UPDATE || gPlayState == PLAY_PAUSE) && gPlayState != w.playState) {
                Audio_PlayPauseSfx(w.playState == PLAY_PAUSE);
                gPlayState = w.playState;
            }
            ApplyCheckpoint(&w);
            Play_SetCoopLeaderHuman(w.leader);
            sHostCampaignState = w.campaignState; gMissionStatus = w.missionStatus;
            if(gCurrentLevel==LEVEL_MACBETH){
                D_i5_801BE314=w.locomotive;D_i5_801BE316=w.trainBoss;D_i5_801BE318=w.railwaySignal;
                D_MA_801BE2F0[5]=w.macbethRoute;
                for(int i=0;i<8;i++)D_i5_801BE308[i]=(w.macbethSwitches>>i)&1;
                Actor* signal=&gActors[w.railwaySignal];
                if(w.macbethRoute && signal->obj.status==OBJ_ACTIVE && signal->obj.id==OBJ_ACTOR_MA_RAILWAY_SIGNAL && signal->state<6){
                    signal->state=6;signal->timer_0BC=5; // Start the native lever-pull presentation once.
                }
            }
            // The host owns retry versus map exit, including an all-player wipe.
            // Apply before NEXT/ending early returns so native handoff cannot use stale state.
            gFadeoutType = w.fadeoutType;
            if (gCurrentLevel == LEVEL_VENOM_ANDROSS && (w.backdrop == 5 || w.backdrop == 6)) {
                gDrawBackdrop = w.backdrop;
                gProjectFar = w.backdrop == 5 ? 30000.0f : 12800.0f;
            }
            if (gCurrentLevel == LEVEL_SOLAR || gCurrentLevel == LEVEL_AREA_6 || gCurrentLevel == LEVEL_MACBETH) {
                sHostEndingFrame = (w.campaignState == PLAYERSTATE_LEVEL_COMPLETE ||
                    w.campaignState == PLAYERSTATE_NEXT) && w.csFrame >= 0 && (gCurrentLevel==LEVEL_MACBETH || w.csFrame <= 2000) ? w.csFrame : -1;
            }
            // Sector Z endings branch on Great Fox survival with a local cutscene clock.
            gGreatFoxIntact = w.greatFoxIntact;
            gShowBossHealth = w.showBossHealth; gBossHealthBar = w.bossHealth;
            memcpy(gTeamShields, w.teamShields, sizeof(w.teamShields));
            if (w.radioSequence && w.radioSequence != sReceivedRadioSequence) {
                sReceivedRadioSequence = w.radioSequence;
                u16* message = Message_PtrFromId(w.radioMessage);
                if (message && !sApplyingBootstrap) {
                    // Every accepted comm is host-owned, including boss intro/outro
                    // callbacks which do not execute on the client. Local cutscene
                    // callbacks are gated at Radio_PlayMessage to prevent duplicates.
                    gRadioMsgPri = 0;
                    sApplyingHostRadio = true;
                    // The host already accepted the line, including any player voice replacement.
                    // Do not filter it against the client's local AI teammate shields.
                    Radio_PlayPlayerMessage(message, w.radioCharacter);
                    sApplyingHostRadio = false;
                }
            }
            if ((gPlayer[0].state == PLAYERSTATE_LEVEL_COMPLETE || gPlayer[0].state == PLAYERSTATE_NEXT) &&
                !(gCurrentLevel == LEVEL_VENOM_ANDROSS && gPlayer[0].csState == 100)) return true;
            gLoadLevelObjects = w.loadObjects;
            gObjectLoadIndex = w.loadIndex; gBossActive = w.bossActive; gBossFrameCount = w.bossFrame;
            gMissionNumber = w.missionNumber; gDrawBackdrop = w.backdrop; gBgColor = w.bgColor;
            gFogNear = w.fogNear; gFogFar = w.fogFar; gFogRed = w.fogRed; gFogGreen = w.fogGreen; gFogBlue = w.fogBlue;
            gLight1R = w.lightR; gLight1G = w.lightG; gLight1B = w.lightB;
            gAmbientR = w.ambientR; gAmbientG = w.ambientG; gAmbientB = w.ambientB;
            sBootstrapBgm = w.bgm;
            // Boss init is host-owned; the replica never runs Golemech_Init to start music.
            if (gCurrentLevel == LEVEL_VENOM_1 && Play_IsPlayerFlying(0) && sVenomBgm != w.bgm) {
                sVenomBgm = w.bgm;
                if (!sApplyingBootstrap) {
                    if (w.bgm == SEQ_ID_NONE) SEQCMD_STOP_SEQUENCE(SEQ_PLAYER_BGM, 1);
                    else AUDIO_PLAY_BGM(w.bgm);
                }
            }
            // Intro presentation runs locally, but the host's handoff must release its fade.
            if ((gPlayer[0].state != PLAYERSTATE_LEVEL_INTRO || w.loadObjects ||
                 w.campaignState==PLAYERSTATE_ACTIVE || w.campaignState==PLAYERSTATE_U_TURN) &&
                gPlayer[0].state != PLAYERSTATE_LEVEL_COMPLETE && gPlayer[0].state != PLAYERSTATE_NEXT) {
                gFillScreenAlpha = w.fadeAlpha; gFillScreenAlphaTarget = w.fadeTarget;
                gFillScreenAlphaStep = w.fadeStep;
                gFillScreenRed = w.fadeRed; gFillScreenGreen = w.fadeGreen; gFillScreenBlue = w.fadeBlue;
            }
            gLevelStartStatusScreenTimer = w.startTimer;
            gGroundSurface = w.surface; gGroundType = w.groundType;
            gDrawGround = w.drawGround; gGroundHeight = w.groundHeight;
            gHitCount = w.hits; gTotalHits = w.totalHits;
            gPathProgress = w.path; gPathVelZ = w.pathVel;
            if (gLevelMode == LEVELMODE_ON_RAILS) for (int role = 0; role < Play_GetPlayerCount(); role++) gPlayer[role].zPath = w.path;
            if (gPlayer[0].state != PLAYERSTATE_LEVEL_INTRO &&
                gPlayer[0].state != PLAYERSTATE_LEVEL_COMPLETE && gPlayer[0].state != PLAYERSTATE_NEXT) {
                if (abs(gGameFrameCount - w.gameFrame) > 3) gGameFrameCount = w.gameFrame;
                if (abs(gCsFrameCount - w.csFrame) > 3) gCsFrameCount = w.csFrame;
            }
            gAllRangeEventTimer = w.eventTimer;
            if (gPlayState == PLAY_UPDATE || gPlayState == PLAY_PAUSE) gPlayState = w.playState;
            return true;
        }
        case COOP_PLAYER: {
            if (index > 3) return false;
            int role = Role(index); if (role < 0) return false;
            PlayerRecordData p = { 0 }; p.player = gPlayer[role]; PlayerRecord(b, &p);
            if (!COMPLETE()) return false;
            // Native setup initializes flight/camera coefficients and stage-owned fields
            // which are deliberately absent from the wire pose. Never skip that setup.
            if (p.player.state == PLAYERSTATE_INIT) return true;
            if (gPlayer[role].state == PLAYERSTATE_INIT) return false;
            bool own = CoopNetwork_OwnsPlayer(role);
            if (CoopNetwork_IsClient()) {
                if (!sApplyingBootstrap && role == 0 && p.player.state == PLAYERSTATE_LEVEL_INTRO &&
                    !(gCurrentLevel == LEVEL_VENOM_2 && gLevelPhase == 0)) return true;
                // Native endings own their presentation timers and audio events locally.
                // Splicing host timers into that sequence skips one-shot cutscene events.
                if (role == 0 && (gPlayer[role].state == PLAYERSTATE_LEVEL_COMPLETE ||
                                  gPlayer[role].state == PLAYERSTATE_NEXT) &&
                    (p.player.state == PLAYERSTATE_LEVEL_COMPLETE || p.player.state == PLAYERSTATE_NEXT)) return true;
                bool introHandoff = gPlayer[role].state == PLAYERSTATE_LEVEL_INTRO &&
                                    p.player.state == PLAYERSTATE_ACTIVE;
                int predictedBombs = own && !CoopNetwork_ExtraWeaponsAllowed(role) ? CoopNetwork_UnconfirmedBombs(p.shotAck) : 0;
                int bombs = CoopNetwork_ExtraWeaponsAllowed(role) ? 9 : MAX(0, p.bombs - predictedBombs);
                // Local wing/weapon prediction is not a pickup event. Compare host snapshots.
                if (!sApplyingBootstrap && sReceivedLaser[index] >= 0 && p.laser > sReceivedLaser[index])
                    Object_PlayerSfx(gPlayer[role].sfxSource, NA_SE_TWIN_LASER_GET, role);
                sReceivedLaser[index] = p.laser;
                if (!sApplyingBootstrap && bombs > gBombCount[role]) Object_PlayerSfx(gPlayer[role].sfxSource, NA_SE_BOMB_GET, role);
                if (!sApplyingBootstrap && p.rings > Play_GetGoldRingCount(role)) Object_PlayerSfx(gPlayer[role].sfxSource,
                    p.rings == 3 ? NA_SE_SHIELD_UPGRADE : p.rings == 6 ? NA_SE_ONE_UP : NA_SE_GOLD_RING, role);
                if (!sApplyingBootstrap && own && Play_IsPlayerFlying(role) &&
                    (p.player.state == PLAYERSTATE_ACTIVE || p.player.state == PLAYERSTATE_U_TURN)) {
                    if (p.rumble) gControllerRumbleFlags[index] = 1;
                    if (p.player.hitTimer > 0 &&
                        (p.player.hitTimer > sReceivedHitTimer[index] || p.player.shields < gPlayer[role].shields)) {
                        Object_PlayerSfx(gPlayer[role].sfxSource,
                            gPlayer[role].shields - p.player.shields >= 25 ? NA_SE_DAMAGE_L : NA_SE_DAMAGE_S, role);
                    }
                    if ((gPlayer[role].arwing.rightWingState == WINGSTATE_INTACT &&
                         p.player.arwing.rightWingState <= WINGSTATE_BROKEN) ||
                        (gPlayer[role].arwing.leftWingState == WINGSTATE_INTACT &&
                         p.player.arwing.leftWingState <= WINGSTATE_BROKEN))
                        Object_PlayerSfx(gPlayer[role].sfxSource, NA_SE_ARWING_WING_BROKEN, role);
                    // The host owns the shared rail even when its leader is a guest.
                    // Keep lateral steering, boost distance and camera prediction local.
                    if (role == 0 && gLevelMode == LEVELMODE_ON_RAILS) {
                        gPlayer[role].pos.z = p.player.pos.z;
                        gPlayer[role].trueZpos = p.player.pos.z + gPlayer[role].camDist;
                        gPlayer[role].zPath = gPathProgress;
                        gPlayer[role].zPathVel = gPathVelZ;
                    }
                    // The host owns health/equipment.
                    gPlayer[role].shields = p.player.shields; gPlayer[role].damage = p.player.damage;
                    gPlayer[role].heal = p.player.heal; gPlayer[role].mercyTimer = p.player.mercyTimer;
                    gPlayer[role].hitTimer = p.player.hitTimer; gPlayer[role].dmgEffect = p.player.dmgEffect;
                    gPlayer[role].arwing.rightWingState = p.player.arwing.rightWingState;
                    gPlayer[role].arwing.leftWingState = p.player.arwing.leftWingState;
                } else {
                    bool endingHandoff = role == 0 && p.player.state == PLAYERSTATE_LEVEL_COMPLETE &&
                                         gPlayer[role].state != PLAYERSTATE_LEVEL_COMPLETE;
                    gPlayer[role] = p.player;
                    // Escape is a mid-mission handoff into native csState 100, not an outro.
                    if (endingHandoff && !(gCurrentLevel == LEVEL_VENOM_ANDROSS && p.player.csState == 100)) {
                        gPlayer[role].csState = 0; gPlayer[role].csTimer = 0;
                        gPlayer[role].csEventTimer = 0;
                    }
                }
                if (introHandoff) AUDIO_PLAY_BGM(gBgmSeqId);
                if (!sApplyingBootstrap && own && p.bombTier > gCoopBombTier[role])
                    Object_PlayerSfx(gPlayer[role].sfxSource, NA_SE_BOMB_GAUGE_UP, role);
                gCoopBombTier[role] = p.bombTier;
                gBombCount[role] = bombs;
                gLaserStrength[role] = p.laser; gLifeCount[role] = p.lives;
                gRightWingHealth[role] = p.rightWing; gLeftWingHealth[role] = p.leftWing;
                Play_SetGoldRingCount(role, p.rings);
                sReceivedHitTimer[index] = p.player.hitTimer;
            } else {
                if (own) return false;
                // Client movement cannot resurrect a ship or change host-owned damage/equipment.
                if (!Play_IsPlayerFlying(role) || (p.player.state != PLAYERSTATE_ACTIVE && p.player.state != PLAYERSTATE_U_TURN))
                    return true;
                p.player.shields = gPlayer[role].shields; p.player.damage = gPlayer[role].damage;
                p.player.heal = gPlayer[role].heal; p.player.mercyTimer = gPlayer[role].mercyTimer;
                p.player.hitTimer = gPlayer[role].hitTimer;
                p.player.arwing.rightWingState = gPlayer[role].arwing.rightWingState;
                p.player.arwing.leftWingState = gPlayer[role].arwing.leftWingState;
                // A guest leader sends steering, not another advance of the shared rail.
                if (role == 0 && gLevelMode == LEVELMODE_ON_RAILS) {
                    p.player.pos.z = gPlayer[role].pos.z;
                    p.player.trueZpos = p.player.pos.z + p.player.camDist;
                    p.player.zPath = gPathProgress;
                    p.player.zPathVel = gPathVelZ;
                }
                gPlayer[role] = p.player;
            }
            return true;
        }
        case COOP_ACTOR: {
            if (!CoopNetwork_IsClient() || index >= ARRAY_COUNT(gActors)) return false;
            Actor a = gActors[index]; ActorRecord(b, &a); if (!COMPLETE()) return false;
            if ((gPlayer[0].state == PLAYERSTATE_LEVEL_INTRO ||
                 gPlayer[0].state == PLAYERSTATE_LEVEL_COMPLETE || gPlayer[0].state == PLAYERSTATE_NEXT) &&
                !(gCurrentLevel == LEVEL_VENOM_ANDROSS && gPlayer[0].csState == 100) &&
                (a.obj.id == OBJ_ACTOR_CUTSCENE || gActors[index].obj.id == OBJ_ACTOR_CUTSCENE)) return true;
            if (a.obj.status && (gActors[index].obj.status == OBJ_FREE || a.obj.id != gActors[index].obj.id ||
                (gActors[index].aiType == COOP_ENCOUNTER_AI && a.aiType != COOP_ENCOUNTER_AI))) {
                // Rebuild local function/asset links instead of accepting remote ObjectInfo addresses.
                ResolveInfo(&a.info, a.obj.id);
            }
            if (a.obj.status && a.obj.id == OBJ_ACTOR_EVENT && a.aiType == COOP_ENCOUNTER_AI) ActorEvent_CoopEncounterInfo(&a);
            if (gCurrentLevel == LEVEL_SOLAR && a.obj.status && a.obj.id == OBJ_ACTOR_EVENT &&
                a.eventType == EVID_FIREBIRD && gActors[index].obj.status &&
                gActors[index].obj.id == a.obj.id && gActors[index].eventType == a.eventType)
                a.animFrame = gActors[index].animFrame; // Wing beats use the client's animation clock.
            if (gCurrentLevel == LEVEL_ZONESS && gActors[index].obj.id == OBJ_ACTOR_ZO_DODORA &&
                (!a.obj.status || a.obj.id != OBJ_ACTOR_ZO_DODORA)) {
                Zoness_CoopResetPresentation(); sStagePose.owner = -1;
            }
            if (!sApplyingBootstrap) Zoness_CoopPreserveAnimation(&a, &gActors[index]);
            if (gCurrentLevel == LEVEL_SECTOR_Z && a.obj.id == OBJ_ACTOR_ALLRANGE &&
                a.aiType == AI360_MISSILE) {
                // Missile skeletons consume gCalcMatrix, unlike ordinary ships.
                a.info.drawType = 2;
                a.info.hitbox = SEGMENTED_TO_VIRTUAL(aSZMissileHitbox);
            }
            ReceivePose(&sActorPoses[index], &gActors[index].obj, &a.obj);
            a.index = index; gActors[index] = a; return true;
        }
        case COOP_BOSS: {
            if (!CoopNetwork_IsClient() || index >= ARRAY_COUNT(gBosses)) return false;
            Boss a = gBosses[index]; BossRecord(b, &a); if (!COMPLETE()) return false;
            ReceiveBossDrawPose(index, &a);
            if (a.obj.status && (gBosses[index].obj.status == OBJ_FREE || a.obj.id != gBosses[index].obj.id)) ResolveInfo(&a.info, a.obj.id);
            ReceivePose(&sBossPoses[index], &gBosses[index].obj, &a.obj);
            a.index = index; gBosses[index] = a;
            if (!a.obj.status) StopMeteoBeam(index);
            return true;
        }
        case COOP_ITEM: {
            if (!CoopNetwork_IsClient() || index >= ARRAY_COUNT(gItems)) return false;
            Item a = gItems[index]; ItemRecord(b, &a); if (!COMPLETE()) return false;
            // Native endings own active item presentation. Still consume host
            // removals so an uncollected shared ring cannot linger in the outro.
            if ((gPlayer[0].state == PLAYERSTATE_LEVEL_COMPLETE || gPlayer[0].state == PLAYERSTATE_NEXT) &&
                a.obj.status) return true;
            if (sApplyingBootstrap && a.obj.status && ConfirmedPickupVisual(&a)) {
                // Earlier collections belong to the baseline, not a new pickup event.
                a.obj.status = OBJ_FREE; a.index = index; gItems[index] = a;
                sPickupPresentation[index] = 2; sItemPoses[index].valid = false;
                return true;
            }
            if (a.obj.status && (!PickupVisual(&a) || (!a.collected && a.state == 0))) {
                sPickupPresentation[index] = 0; // A new authoritative pickup in this slot.
            } else if (sPickupPresentation[index] && (a.obj.status == OBJ_FREE ||
                       (ConfirmedPickupVisual(&a) &&
                        a.obj.id == gItems[index].obj.id))) {
                return true; // Finish once locally, even if the host has already removed it.
            }
            if (a.obj.status && ConfirmedPickupVisual(&a)) {
                sPickupPresentation[index] = 1;
                sItemPoses[index].valid = false;
                if (a.obj.id == OBJ_ITEM_CHECKPOINT) {
                    if (CoopNetwork_OwnsPlayer(a.playerNum)) {
                        a.timer_48 = 15; a.width = 100.0f;
                        a.unk_44 = 2; a.unk_50 = a.unk_54 = 1.0f;
                        Object_PlayerSfx(gPlayer[a.playerNum].sfxSource, NA_SE_CHECKPOINT, a.playerNum);
                    } else {
                        a.obj.status = OBJ_FREE;
                        sPickupPresentation[index] = 2;
                    }
                } else {
                    a.timer_48 = 50;
                    a.width = 0.4f;
                }
            }
            if (a.obj.status && (gItems[index].obj.status == OBJ_FREE || a.obj.id != gItems[index].obj.id)) ResolveInfo(&a.info, a.obj.id);
            if (!sPickupPresentation[index]) ReceivePose(&sItemPoses[index], &gItems[index].obj, &a.obj);
            a.index = index; gItems[index] = a; return true;
        }
        case COOP_EFFECT: {
            if (!CoopNetwork_IsClient() || index >= ARRAY_COUNT(gEffects)) return false;
            Effect a = gEffects[index]; EffectRecord(b, &a); if (!COMPLETE()) return false;
            if (a.obj.status && (gEffects[index].obj.status == OBJ_FREE || a.obj.id != gEffects[index].obj.id)) {
                a.unk_74 = NULL; ResolveInfo(&a.info, a.obj.id);
            }
            Effect* old = &gEffects[index];
            bool wasBeam = sArea6BeamPlaying[index];
            bool isBeam = a.obj.status && a.obj.id == OBJ_EFFECT_395 && a.state == 10;
            if (old->obj.status && (!a.obj.status || old->obj.id != a.obj.id || old->state != a.state))
                Audio_KillSfxBySource(old->sfxSource);
            if (wasBeam && !isBeam) StopArea6Beam(index);
            a.index = index; gEffects[index] = a;
            if (isBeam && !wasBeam && Area6BeamAllowed(&gEffects[index]) && !sApplyingBootstrap) {
                AUDIO_PLAY_SFX(NA_SE_EN_A6BOSS_BEAM, gEffects[index].sfxSource, 4);
                sArea6BeamPlaying[index] = true;
            }
            return true;
        }
        case COOP_SHOT: {
            if (index > 3 || index == CoopNetwork_LocalHuman()) return false;
            PlayerShot shot = { 0 }; int target = -1, targetId = 0;
            MarineTarget marine = { 0 }; ShotRecord(b, &shot, &target, &targetId, &marine); if (!COMPLETE()) return false;
            if (shot.obj.status != SHOT_ACTIVE) return false;
            shot.sourceId = Role(index); if (shot.sourceId < 0) return false;
            if (CoopSecondary_IsMarker(shot.unk_60) && !CoopNetwork_ExtraWeaponsAllowed(shot.sourceId)) return false;
            bool usesBomb = shot.obj.id == PLAYERSHOT_BOMB ||
                (shot.obj.id == PLAYERSHOT_LOCK_ON && shot.unk_48 == 30.0f);
            if (!CoopNetwork_IsClient() && usesBomb && !CoopNetwork_ExtraWeaponsAllowed(shot.sourceId) &&
                gBombCount[shot.sourceId] <= 0) return false;
            if (!CoopNetwork_IsClient() && shot.obj.id == PLAYERSHOT_BOMB && !CoopSecondary_IsMarker(shot.unk_60)) {
                shot.bombTier = gCoopBombTier[shot.sourceId];
                shot.unk_48 = 30.0f * CoopBomb_RadiusScale(shot.bombTier);
            }
            // Remote ships do not synthesize shots from delayed controls. This is their sole spawn path.
            int slot = -1;
            if (shot.obj.id == PLAYERSHOT_BOMB) {
                slot = ARRAY_COUNT(gPlayerShots) - 1 - shot.sourceId;
                if (gPlayerShots[slot].obj.status != SHOT_FREE) slot = -1;
            } else if (shot.obj.id == PLAYERSHOT_LOCK_ON || shot.obj.id == PLAYERSHOT_LOCK_SEARCH) {
                slot = (gCurrentLevel == LEVEL_AQUAS ? 15 : 14) - shot.sourceId;
                if (gPlayerShots[slot].obj.status != SHOT_FREE) slot = -1;
            }
            if (slot < 0) for (int j = 0; j < ARRAY_COUNT(gPlayerShots) - 1; j++)
                if (gPlayerShots[j].obj.status == SHOT_FREE) { slot = j; break; }
            if (slot < 0) return false;
            PlayerShot_ResetSecondaryHits(slot);
            shot.index = slot; gPlayerShots[slot] = shot;
            sLastReceivedShotSlot = slot;
            if (gCurrentLevel == LEVEL_AQUAS && shot.obj.id == PLAYERSHOT_LOCK_ON)
                Aquas_CoopTorpedoSpawned(shot.sourceId, slot, target, targetId, marine.bossPart, marine.locked, &marine.point.x);
            if (shot.obj.id == PLAYERSHOT_LOCK_ON) {
                for (int j = 0; j < ARRAY_COUNT(gActors); j++) gActors[j].lockOnTimers[shot.sourceId] = 0;
                if (target >= 0 && gActors[target].obj.status == OBJ_ACTIVE && gActors[target].obj.id == targetId)
                    gActors[target].lockOnTimers[shot.sourceId] = 20;
            }
            if (shot.obj.id == PLAYERSHOT_BOMB || (shot.obj.id == PLAYERSHOT_LOCK_ON && shot.unk_48 == 30.0f)) {
                if (!CoopNetwork_IsClient() && !CoopNetwork_ExtraWeaponsAllowed(shot.sourceId) &&
                    gBombCount[shot.sourceId] > 0) gBombCount[shot.sourceId]--;
                if(CoopSecondary_IsMarker(shot.unk_60))
                    PlayerShot_StartSecondarySound(slot);
                else {
                    Audio_InitBombSfx(shot.sourceId, 1);
                    Audio_PlayBombFlightSfx(shot.sourceId, gPlayerShots[slot].sfxSource);
                }
            } else if (shot.obj.id != PLAYERSHOT_LOCK_SEARCH) {
                uint32_t firingSound = shot.obj.id == PLAYERSHOT_LOCK_ON ? NA_SE_LOCK_ON_LASER :
                    gPlayer[shot.sourceId].form == FORM_LANDMASTER ? NA_SE_TANK_SHOT :
                    shot.laserTier >= 2 ? NA_SE_ARWING_TWIN_LASER2 :
                    shot.obj.id == PLAYERSHOT_TWIN_LASER ? NA_SE_ARWING_TWIN_LASER : NA_SE_ARWING_SHOT;
                Player_PlaySfx(gPlayer[shot.sourceId].sfxSource, firingSound, shot.sourceId);
            }
            return true;
        }
        case COOP_SCENERY: {
            if (!CoopNetwork_IsClient() || index >= ARRAY_COUNT(gScenery)) return false;
            Scenery a = gScenery[index]; SceneryRecord(b, &a); if (!COMPLETE()) return false;
            if (a.obj.status && (gScenery[index].obj.status == OBJ_FREE || a.obj.id != gScenery[index].obj.id)) ResolveInfo(&a.info, a.obj.id);
            a.index = index; gScenery[index] = a; return true;
        }
        case COOP_SPRITE: {
            if (!CoopNetwork_IsClient() || index >= ARRAY_COUNT(gSprites)) return false;
            Sprite a = gSprites[index]; SpriteRecord(b, &a); if (!COMPLETE()) return false;
            if (a.obj.status && (gSprites[index].obj.status == OBJ_FREE || a.obj.id != gSprites[index].obj.id)) ResolveInfo(&a.info, a.obj.id);
            a.index = index; gSprites[index] = a; return true;
        }
        case COOP_SCENERY360: {
            if (!CoopNetwork_IsClient() || !gScenery360 || gLevelMode != LEVELMODE_ALL_RANGE || index >= 200) return false;
            Scenery360 a = gScenery360[index]; Scenery360Record(b, &a); if (!COMPLETE()) return false;
            if (a.obj.status && (gScenery360[index].obj.status == OBJ_FREE || a.obj.id != gScenery360[index].obj.id)) ResolveInfo(&a.info, a.obj.id);
            gScenery360[index] = a; return true;
        }
        case COOP_LINE: {
            if (!CoopNetwork_IsClient() || index >= ARRAY_COUNT(gTexturedLines)) return false;
            TexturedLine a = gTexturedLines[index]; LineRecord(b, &a); if (!COMPLETE()) return false;
            gTexturedLines[index] = a; return true;
        }
        default: return false;
    }
#undef COMPLETE
}

bool CoopGame_ShotHasResult(int index) {
    if (!Ready() || index < 0 || index >= ARRAY_COUNT(gPlayerShots)) return false;
    PlayerShot* shot = &gPlayerShots[index];
    return shot->obj.status == SHOT_HITMARK ||
           (shot->obj.status == SHOT_ACTIVE && ((shot->obj.id == PLAYERSHOT_BOMB && (shot->unk_5C != 0 || (shot->unk_60==COOP_LAVA_SHOT_MARKER && shot->unk_58==1))) ||
            (shot->obj.id == PLAYERSHOT_LOCK_ON && shot->scale > 1.5f)));
}

bool CoopGame_ReadShotResult(const uint8_t* bytes, size_t size, int slot) {
    if (!Ready() || slot < 0 || slot >= ARRAY_COUNT(gPlayerShots) ||
        !CoopGame_ValidateReplica(bytes, size) || bytes[0] != COOP_SHOT ||
        bytes[2] != gCurrentLevel || bytes[3] != gLevelPhase || bytes[4] != gLevelMode) return false;
    bool expired = gPlayerShots[slot].obj.status == SHOT_FREE;
    ReplicaBuffer storage = { NULL, bytes, size, 5, true }, *b = &storage;
    PlayerShot shot = { 0 }; int target = -1, targetId = 0;
    MarineTarget marine = { 0 }; ShotRecord(b, &shot, &target, &targetId, &marine);
    shot.sourceId = Role(bytes[1]); shot.index = slot;
    if (shot.sourceId != gPlayerShots[slot].sourceId) return false;
    bool lavaBurst=shot.obj.id==PLAYERSHOT_BOMB && shot.unk_60==COOP_LAVA_SHOT_MARKER && shot.unk_58==1;
    bool explosion = shot.obj.id == PLAYERSHOT_BOMB && shot.unk_5C != 0;
    if (shot.obj.status != SHOT_HITMARK && !explosion && !lavaBurst &&
        !(shot.obj.id == PLAYERSHOT_LOCK_ON && shot.scale > 1.5f)) return false;
    if (!CoopNetwork_IsClient() && !explosion) return false; // Clients can request detonation, never claim hits.
    if (!CoopNetwork_IsClient() && gPlayerShots[slot].obj.id != PLAYERSHOT_BOMB &&
        gPlayerShots[slot].obj.id != PLAYERSHOT_LOCK_ON) return false;
    if (!expired && explosion && gPlayerShots[slot].unk_5C == 0) {
        gPlayerShots[slot].obj.pos = shot.obj.pos;
        gPlayerShots[slot].obj.id = PLAYERSHOT_BOMB;
        PlayerShot_ExplodeBomb(&gPlayerShots[slot]);
    }
    if (!CoopNetwork_IsClient()) return !expired; // Detonation keeps the host-owned tier/radius and clock.
    if (CoopNetwork_IsClient() && shot.obj.status == SHOT_HITMARK &&
        gPlayerShots[slot].obj.status != SHOT_HITMARK &&
        (shot.obj.id == PLAYERSHOT_SINGLE_LASER || shot.obj.id == PLAYERSHOT_TWIN_LASER)) {
        Display_LaserImpactLight(&shot);
        // Native impact/reflection cues arrive through the shared audio event history.
        if (CoopNetwork_OwnsPlayer(shot.sourceId)) {
            gControllerRumbleFlags[bytes[1]] = 1;
        }
    }
    if (!expired || lavaBurst) gPlayerShots[slot] = shot;
    return true;
}

static bool sNewShots[16];
void CoopGame_ShotInitialized(int index) {
    if (index >= 0 && index < ARRAY_COUNT(sNewShots)) {
        sNewShots[index] = CoopNetwork_IsPlaying();
        CoopNetwork_ShotInitialized(index);
    }
}
void CoopGame_PublishShots(void) {
    for (int j = 0; j < ARRAY_COUNT(sNewShots); j++) if (sNewShots[j]) {
        sNewShots[j] = false;
        PlayerShot* shot = &gPlayerShots[j];
        if (shot->obj.status == SHOT_ACTIVE && shot->sourceId >= 0 && shot->sourceId < 4 &&
            CoopNetwork_OwnsPlayer(shot->sourceId)) CoopNetwork_PublishShot(j);
    }
}
