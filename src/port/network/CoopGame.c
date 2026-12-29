#include "global.h"
#include "CoopNetwork.h"
#include "CoopRandomizer.h"
#include "CoopCustomization.h"
#include <string.h>

extern s32 sRandSeed1, sRandSeed2, sRandSeed3;
void Map_LevelStart_AudioSpecSetup(LevelId level);
static s32 sLocalController;
static bool sLocalExpert;
static u8 sLocalPlanets[16];
static bool sSessionStarted;
static bool sSessionClient;
// Human identities remain stable when the surviving rail leader changes roles.
static uint8_t sSecondaryWeapons[4];
int CoopGame_SecondaryWeapon(int role) {
    if (!CoopNetwork_ExtraWeaponsAllowed(role)) return 0;
    int human=Play_GetHumanPlayerNumber(role)-1;
    return human>=0 && human<4 ? sSecondaryWeapons[human] : 0;
}
const char* CoopGame_SecondaryWeaponName(int role) {
    static const char* names[]={"BOMBS","FLAME","RINGS","ZAP","LAVA","MISSILE","CANNON","PLASMA","BEAM"};
    return names[CoopGame_SecondaryWeapon(role)];
}
int CoopGame_SecondaryWeaponDuration(int weapon) {
    static const int durations[]={60,60,63,24,75,90,90,75,30};
    return weapon>=0 && weapon<9 ? durations[weapon] : 60;
}
uint32_t CoopGame_SecondaryWeaponSound(int marker) {
    if(marker==COOP_RING_SHOT_MARKER)return NA_SE_EN_RNG_BEAM_SHOT;
    if(marker==COOP_ELECTRIC_SHOT_MARKER || marker==COOP_BEAM_SHOT_MARKER)return NA_SE_EN_S_BEAM_SHOT;
    if(marker==COOP_PLASMA_SHOT_MARKER)return NA_SE_EN_ENERGY_BALL;
    if(marker==COOP_CANNON_SHOT_MARKER)return NA_SE_EN_S_BALL_SHOT;
    return NA_SE_EN_BARREL_SHOT;
}
void CoopGame_CycleSecondaryWeapon(int role) {
    if (!CoopNetwork_ExtraWeaponsAllowed(role)) return;
    int human=Play_GetHumanPlayerNumber(role)-1;
    if(human>=0 && human<4)sSecondaryWeapons[human]=(sSecondaryWeapons[human]+1)%9;
}

void CoopGame_Start(int level, bool expert, const uint8_t* planets, uint32_t seed) {
    CoopGame_ResetPresentation();
    memset(sSecondaryWeapons,0,sizeof(sSecondaryWeapons));
    CoopRandomizer_Reset(seed);
    sLocalController = gMainController;
    sLocalExpert = gExpertMode;
    memcpy(sLocalPlanets, gSaveFile.save.data.planet, sizeof(sLocalPlanets));
    memcpy(gSaveFile.save.data.planet, planets, sizeof(sLocalPlanets));
    sSessionStarted = true;
    sSessionClient = CoopNetwork_IsClient();
    gMainController = 0; // Virtual human ports; physical bindings remain on the local machine.
    gSysFrameCount = 0;
    gExpertMode = expert;
    gVersusMode = false;
    gCamCount = 1;
    // Reuse the normal mission audio heap selection, which the ImGui start bypasses.
    Map_LevelStart_AudioSpecSetup((LevelId) level);
    gNextLevel = level;
    gNextLevelPhase = 0;
    gNextGameState = GSTATE_PLAY;
    gGameStandby = false;
    gClearPlayerInfo = true;
    gMissionNumber = gHitCount = gTotalHits = 0;
    memset(gMissionHitCount, 0, sizeof(gMissionHitCount));
    gSavedObjectLoadIndex = gSavedPathProgress = gAllRangeCheckpoint = 0;
    gSavedGroundSurface = SURFACE_GRASS;
    for (s32 i = 0; i < 4; i++) {
        gBombCount[i] = 3; gLifeCount[i] = 2;
        gLaserStrength[i] = LASERS_SINGLE;
        gCoopBombTier[i] = 0;
        gBoostButton[i] = L_CBUTTONS; gBrakeButton[i] = D_CBUTTONS;
        gShootButton[i] = A_BUTTON; gBombButton[i] = B_BUTTON;
    }
    for (s32 i = TEAM_ID_FALCO; i <= TEAM_ID_PEPPY; i++) {
        gTeamShields[i] = gSavedTeamShields[i] = gPrevPlanetSavedTeamShields[i] = 255;
        gTeamDamage[i] = 0;
    }
    gControllerLock = 0;
    Rand_SetSeed((seed % 30000) + 1, ((seed >> 7) % 30000) + 1, ((seed >> 15) % 30000) + 1);
}

void CoopGame_Stop(void) {
    CoopGame_ResetPresentation();
    memset(sSecondaryWeapons,0,sizeof(sSecondaryWeapons));
    if (!sSessionStarted) return;
    sSessionStarted = false;
    gMainController = sLocalController;
    gExpertMode = sLocalExpert;
    if (sSessionClient) memcpy(gSaveFile.save.data.planet, sLocalPlanets, sizeof(sLocalPlanets));
    gNextGameState = GSTATE_INIT;
    gGameStandby = false;
    memset(gControllerHold, 0, sizeof(gControllerHold));
    memset(gControllerPress, 0, sizeof(gControllerPress));
}

void CoopGame_Capture(uint16_t* held, uint16_t* pressed, int8_t* rawX, int8_t* rawY, int8_t* x, int8_t* y) {
    s32 port = sLocalController >= 0 && sLocalController < 4 ? sLocalController : 0;
    *held = gControllerHold[port].button;
    *pressed = gControllerPress[port].button;
    *rawX = gControllerHold[port].stick_x; *rawY = gControllerHold[port].stick_y;
    *x = gControllerPress[port].stick_x; *y = gControllerPress[port].stick_y;
}
void CoopGame_MapRumble(void) {
    s32 human = CoopNetwork_LocalHuman();
    if (human < 0 || sLocalController < 0 || sLocalController >= 4) return;
    s32 rumble = gControllerRumbleFlags[human];
    memset(gControllerRumbleFlags, 0, sizeof(gControllerRumbleFlags));
    gControllerRumbleFlags[sLocalController] = rumble;
}

void CoopGame_Apply(const uint16_t* held, const uint16_t* pressed, const int8_t* rawX,
                    const int8_t* rawY, const int8_t* x, const int8_t* y, uint32_t seed) {
    memset(gControllerHold, 0, sizeof(gControllerHold));
    memset(gControllerPress, 0, sizeof(gControllerPress));
    bool locked = gControllerLock != 0;
    if (locked) gControllerLock--;
    for (s32 i = 0; i < 4; i++) {
        gControllerPlugged[i] = 1;
        if (!locked) {
            gControllerHold[i].button = held[i]; gControllerPress[i].button = pressed[i];
            gControllerHold[i].stick_x = rawX[i]; gControllerHold[i].stick_y = rawY[i];
            gControllerPress[i].stick_x = x[i]; gControllerPress[i].stick_y = y[i];
        }
    }
    sRandSeed1 = (seed % 30000) + 1;
    sRandSeed2 = ((seed >> 7) % 30000) + 1;
    sRandSeed3 = ((seed >> 15) % 30000) + 1;
    Rand_SetSeed(sRandSeed1, sRandSeed2, sRandSeed3);
}


// Late join uses native scene allocation/setup, then installs one complete host baseline.
bool CoopGame_StableScene(void) {
    return CoopNetwork_IsPlaying() && gGameState == GSTATE_PLAY && gPlayer &&
           Play_GetPlayerCount() >= 2 && gPlayState == PLAY_UPDATE &&
           gPlayer[0].state == PLAYERSTATE_ACTIVE && gPlayer[0].draw &&
           !gPlayer[0].somersault && !gChangeTo360 && !gControllerLock && gFillScreenAlpha == 0 &&
           !gGameStandby && gNextGameState == GSTATE_NONE && !Radio_HoldPlayerScene();
}
void CoopGame_SpawnPeer(void) {
    if(!gPlayer || Play_GetPlayerCount()<2)return;
    int role=CoopNetwork_RemoteRole();if(role<1 || role>=Play_GetPlayerCount())return;
    Player_Setup(&gPlayer[role]);gPlayer[role].camDist=0;gPlayer[role].trueZpos=gPlayer[role].pos.z;gPlayer[role].mercyTimer=120;
}
void CoopGame_HidePeer(void) {
    if(!gPlayer || gGameState!=GSTATE_PLAY || Play_GetPlayerCount()<2)return;
    int role=CoopNetwork_RemoteRole();if(role<0 || role>=Play_GetPlayerCount())return;
    // A disconnected survivor may own the campaign role after the host dies.
    gPlayer[role].state=role==0 ? PLAYERSTATE_DOWN : PLAYERSTATE_STANDBY;gPlayer[role].draw=false;
    Audio_StopPlayerNoise(role);Audio_KillSfxBySource(gPlayer[role].sfxSource);
}
bool CoopGame_PrepareLateJoinScene(int level, int phase, int mode) {
    if (gNextGameState != GSTATE_NONE || gGameStandby || gGameState != GSTATE_PLAY || !gPlayer || Play_GetPlayerCount() < 2 ||
        gCurrentLevel != level || gLevelPhase != phase ||
        gPlayState == PLAY_INIT || gPlayState == PLAY_STANDBY || gPlayer[0].state == PLAYERSTATE_INIT) return false;
    if (gLevelMode != mode) {
        if (mode == LEVELMODE_ALL_RANGE && gLevelMode == LEVELMODE_ON_RAILS) {
            gPlayer[0].state = PLAYERSTATE_ACTIVE;
            gChangeTo360 = true; // Native arena allocation and level-specific setup.
        }
        return false;
    }
    for(int role=1;role<Play_GetPlayerCount();role++)if(gPlayer[role].state==PLAYERSTATE_INIT)Player_Setup(&gPlayer[role]);
    gPlayer[0].state=PLAYERSTATE_ACTIVE;gPlayer[0].draw=true;
    gControllerLock = 0;
    return true;
}
