#include "global.h"
#include "CoopNetwork.h"
#include "CoopRandomizer.h"
#include <math.h>
#include <string.h>

static uint32_t sRadioRandom, sEncounterRandom, sRewardRandom;
static int sLastLine[401];
static int sWaveDelay, sLevel, sMode, sPhase, sLastFrame;
static uint32_t NextRandom(uint32_t* state);
static bool sRewardedActors[ARRAY_COUNT(gActors)];
static int sRewardKills, sPendingRewards;
static Vec3f sRewardPosition;
void CoopRandomizer_ResetRewards(void) {
    memset(sRewardedActors, 0, sizeof(sRewardedActors));
    sRewardKills = sPendingRewards = 0;
}
void CoopRandomizer_ActorInitialized(int slot) {
    if (slot >= 0 && slot < ARRAY_COUNT(sRewardedActors)) sRewardedActors[slot] = false;
}
void CoopRandomizer_EnemyDefeated(int slot, float x, float y, float z) {
    if (!CoopNetwork_IsPlaying() || CoopNetwork_IsClient() || gVersusMode ||
        !CoopNetwork_GameSetting("gCoopRandomRewards", 0) ||
        gGameState != GSTATE_PLAY || gPlayState != PLAY_UPDATE ||
        (gPlayer[0].state != PLAYERSTATE_ACTIVE && gPlayer[0].state != PLAYERSTATE_U_TURN) ||
        slot < 0 || slot >= ARRAY_COUNT(sRewardedActors) || sRewardedActors[slot]) return;
    sRewardedActors[slot] = true;
    if (++sRewardKills < 4) return;
    sRewardKills = 0;
    ++sPendingRewards;
    sRewardPosition = (Vec3f) { x, y, z };
}
static void UpdateRewards(void) {
    if (!CoopNetwork_GameSetting("gCoopRandomRewards", 0) || !sPendingRewards ||
        gGameState != GSTATE_PLAY || gPlayState != PLAY_UPDATE ||
        (gPlayer[0].state != PLAYERSTATE_ACTIVE && gPlayer[0].state != PLAYERSTATE_U_TURN)) return;
    for (int slot = 0; slot < ARRAY_COUNT(gItems); slot++) {
        Item* item = &gItems[slot];
        if (item->obj.status != OBJ_FREE) continue;
        uint32_t roll = NextRandom(&sRewardRandom) % 100;
        int id = roll < 35 ? OBJ_ITEM_SILVER_RING : roll < 50 ? OBJ_ITEM_GOLD_RING :
                 roll < 70 ? OBJ_ITEM_BOMB : roll < 85 ? OBJ_ITEM_LASERS :
                 roll < 95 ? OBJ_ITEM_SILVER_STAR : OBJ_ITEM_LASERS;
        Item_Initialize(item);
        // Lock the host's choice; INIT would reroll a laser into a bomb upgrade.
        item->obj.status = OBJ_ACTIVE; item->obj.id = id; item->index = slot;
        item->bombUpgrade = roll >= 95;
        item->obj.pos = sRewardPosition;
        item->obj.pos.y = fmaxf(item->obj.pos.y, gGroundHeight + 80.0f);
        // Keep a queued rail drop in front of the formation if item slots were full.
        if (gLevelMode == LEVELMODE_ON_RAILS)
            item->obj.pos.z = fminf(item->obj.pos.z, gPlayer[0].trueZpos - 600.0f);
        item->timer_4A = 8; item->timer_48 = 1000; item->unk_50 = 90.0f;
        Object_SetInfo(&item->info, item->obj.id);
        AUDIO_PLAY_SFX(NA_SE_ITEM_APPEAR, gDefaultSfxSource, 4);
        --sPendingRewards;
        break;
    }
}

static uint32_t NextRandom(uint32_t* state) {
    *state ^= *state << 13; *state ^= *state >> 17; *state ^= *state << 5;
    return *state;
}
static int Speaker(int speaker) {
    switch (speaker) {
        case RCID_FOX_EXPERT: return RCID_FOX;
        case RCID_TR: return RCID_FOX;
        case RCID_BOSS_AREA6: return RCID_CAIMAN_AREA6;
        case RCID_FOX_RED: return RCID_FOX;
        case RCID_FALCO_RED: return RCID_FALCO;
        case RCID_SLIPPY_RED: return RCID_SLIPPY;
        case RCID_PEPPY_RED: return RCID_PEPPY;
        case RCID_ANDROSS_RED: return RCID_ANDROSS;
        case RCID_ROB64_RED: return RCID_ROB64;
        case RCID_ROB64_2: return RCID_ROB64;
        case RCID_ROB64_TITLE: return RCID_ROB64;
        case RCID_GEN_PEPPER_TITLE: return RCID_GEN_PEPPER;
        case RCID_WOLF_2: return RCID_WOLF;
        case RCID_PIGMA_2: return RCID_PIGMA;
        case RCID_LEON_2: return RCID_LEON;
        case RCID_ANDREW_2: return RCID_ANDREW;
        default: return speaker;
    }
}
void CoopRandomizer_Reset(uint32_t seed) {
    CoopRandomizer_ResetRewards();
    sRadioRandom = (seed ^ 0xA1379F25u) | 1u;
    sEncounterRandom = (seed ^ 0x7C23A891u) | 1u;
    sRewardRandom = (seed ^ 0x9B415D73u) | 1u;
    memset(sLastLine, 0xFF, sizeof(sLastLine));
    sWaveDelay = 240; sLevel = sMode = sPhase = sLastFrame = -1;
}
static int PickMessage(int original, int speaker) {
    static const struct { uint16_t message; int speaker; } lines[] = {
#include "CoopRadioLines.h"
    };
    speaker = Speaker(speaker);
    if (speaker < 0 || speaker >= ARRAY_COUNT(sLastLine)) return original;
    int candidates[ARRAY_COUNT(lines)], count = 0;
    for (int i = 0; i < ARRAY_COUNT(lines); i++) {
        if (lines[i].speaker == speaker && lines[i].message != original &&
            lines[i].message != sLastLine[speaker]) candidates[count++] = lines[i].message;
    }
    if (!count) return original;
    int chosen = candidates[NextRandom(&sRadioRandom) % count];
    sLastLine[speaker] = chosen;
    return chosen;
}

int CoopRandomizer_Message(int original, int speaker) {
    if (!CoopNetwork_IsPlaying() || CoopNetwork_IsClient() ||
        !CoopNetwork_GameSetting("gCoopRandomComms", 0)) return original;
    return PickMessage(original, speaker);
}
int CoopRandomizer_CharacterLine(int speaker) {
    if (CoopNetwork_IsClient()) return -1;
    if (!sRadioRandom) sRadioRandom = ((uint32_t)gSysFrameCount ^ 0xA1379F25u) | 1u;
    return PickMessage(-1, speaker);
}

// Native fighter metadata and damage stay owned by the event actor implementation.
static bool Combat(void) {
    if (!CoopNetwork_IsPlaying() || CoopNetwork_IsClient() ||
        !CoopNetwork_GameSetting("gCoopRandomEncounters", 0) ||
        gGameState != GSTATE_PLAY || gPlayState != PLAY_UPDATE || gBossActive ||
        (gLevelMode != LEVELMODE_ON_RAILS && gLevelMode != LEVELMODE_ALL_RANGE) ||
        gCurrentLevel == LEVEL_AQUAS || gCurrentLevel == LEVEL_VENOM_ANDROSS) return false;
    if (gPlayer[0].state != PLAYERSTATE_ACTIVE && gPlayer[0].state != PLAYERSTATE_U_TURN) return false;
    for (int i = 0; i < ARRAY_COUNT(gBosses); i++) if (gBosses[i].obj.status != OBJ_FREE) return false;
    return true;
}
static Player* Target(int human) {
    for (int i = 0; i < 2; i++) {
        if (Play_GetHumanPlayerNumber(i) == human + 1 &&
            (gPlayer[i].state == PLAYERSTATE_ACTIVE || gPlayer[i].state == PLAYERSTATE_U_TURN)) return &gPlayer[i];
    }
    return &gPlayer[0];
}
static void EncounterUpdate(Actor* actor) {
    if (CoopNetwork_IsClient()) return;
    if (!Combat() || actor->timer_0BC == 0) { Object_Kill(&actor->obj, actor->sfxSource); return; }
    ActorEvent_800701E0(actor);
    if (actor->obj.status != OBJ_ACTIVE) {
        // Native death/despawn creates the pickup; expiry and transition cleanup do not.
        if (actor->obj.status == OBJ_DYING && actor->health <= 0)
            actor->itemDrop = (NextRandom(&sRewardRandom) & 1) ? DROP_LASERS : DROP_BOMB;
        return;
    }
    Player* target = Target(actor->iwork[0] == 1 ? 1 : 0);
    actor->vel.x = sinf((300 - actor->timer_0BC) * 0.035f + actor->index) * 3.0f;
    actor->vel.y = cosf((300 - actor->timer_0BC) * 0.025f + actor->index) * 1.5f;
    if (!actor->timer_0BE) {
        float dx = target->pos.x - actor->obj.pos.x;
        float dy = target->pos.y + 10 - actor->obj.pos.y;
        float dz = target->trueZpos - actor->obj.pos.z;
        float distance = sqrtf(dx * dx + dy * dy + dz * dz);
        if (distance > 1) {
            float speed = 70.0f / distance;
            float yaw = RAD_TO_DEG(atan2f(dx, dz));
            float pitch = -RAD_TO_DEG(atan2f(dy, sqrtf(dx * dx + dz * dz)));
            func_effect_8007F04C(OBJ_EFFECT_ENEMY_LASER_1, actor->obj.pos.x, actor->obj.pos.y, actor->obj.pos.z,
                pitch, yaw, 0, 0, 0, 0, dx * speed, dy * speed, dz * speed, 1.0f);
        }
        actor->timer_0BE = 65;
    }
}
void CoopRandomizer_Update(void) {
    if (!CoopNetwork_IsPlaying() || CoopNetwork_IsClient()) return;
    if (gGameState == GSTATE_PLAY && gPlayState == PLAY_PAUSE) return;
    UpdateRewards();
    bool changed = sLevel != gCurrentLevel || sMode != gLevelMode || sPhase != gLevelPhase || gGameFrameCount < sLastFrame;
    sLevel = gCurrentLevel; sMode = gLevelMode; sPhase = gLevelPhase; sLastFrame = gGameFrameCount;
    int freeSlots = 0, live = 0;
    bool combat = Combat();
    for (int i = 10; i < ARRAY_COUNT(gActors); i++) {
        Actor* actor = &gActors[i];
        if (actor->obj.id == OBJ_ACTOR_EVENT && actor->aiType == COOP_ENCOUNTER_AI && actor->obj.status != OBJ_FREE) {
            if (changed || !combat) Object_Kill(&actor->obj, actor->sfxSource);
            else live++;
        }
        if (actor->obj.status == OBJ_FREE) freeSlots++;
    }
    if (changed || !combat) { sWaveDelay = 240; return; }
    if (sWaveDelay > 0) { sWaveDelay--; return; }
    if (live || freeSlots < 16) return;
    static const int types[] = { EVID_VENOM_FIGHTER_1, EVID_VENOM_FIGHTER_2,
        EVID_GRANGA_FIGHTER_1, EVID_GRANGA_FIGHTER_2, EVID_VENOM_FIGHTER_3, EVID_SX_BORZOI_FIGHTER };
    int type = types[NextRandom(&sEncounterRandom) % ARRAY_COUNT(types)];
    int human = NextRandom(&sEncounterRandom) & 1;
    Player* target = Target(human);
    int spawned = 0;
    for (int i = ARRAY_COUNT(gActors) - 1; i >= 10 && spawned < 3; i--) {
        Actor* actor = &gActors[i];
        if (actor->obj.status != OBJ_FREE) continue;
        Actor_Initialize(actor);
        actor->obj.status = OBJ_ACTIVE; actor->obj.id = OBJ_ACTOR_EVENT; actor->index = i;
        actor->eventType = type; actor->aiType = COOP_ENCOUNTER_AI; actor->iwork[0] = human;
        actor->health = 30; actor->timer_0BC = 300; actor->timer_0BE = 45 + spawned * 15;
        actor->obj.pos.x = target->pos.x + (spawned - 1) * 240;
        actor->obj.pos.y = fmaxf(target->pos.y + 120, gGroundHeight + 200);
        actor->obj.pos.z = target->trueZpos - 3200 - spawned * 150;
        actor->obj.rot.y = 180;
        actor->vel.z = gLevelMode == LEVELMODE_ON_RAILS ? target->vel.z + 20 : 25;
        Object_SetInfo(&actor->info, actor->obj.id);
        ActorEvent_CoopEncounterInfo(actor);
        actor->info.action = (ObjectFunc) EncounterUpdate;
        spawned++;
    }
    sWaveDelay = 540 + NextRandom(&sEncounterRandom) % 510;
}
