#pragma once
#include <stdint.h>
#include <stdbool.h>
enum { COOP_PROGRESS_HISTORY = 8 };
typedef struct CoopProgressAward { uint32_t streamLo, streamHi, sequence; int32_t score; } CoopProgressAward;
#ifdef __cplusplus
extern "C" {
#endif
void CoopProgress_MissionStarted(void);
void CoopProgress_MissionComplete(int score);
void CoopProgress_GetAwards(CoopProgressAward* awards);
void CoopProgress_ReceiveAwards(const CoopProgressAward* awards, bool baseline);
bool CoopProgress_ModelAllowed(int id);
bool CoopProgress_AvatarAllowed(int id);
void CoopProgress_UpdateNotifications(void);
#ifdef __cplusplus
}
namespace CoopProgress {
void DrawProfile();
bool DrawDeveloperAccess();
void ModelCombo(const char* label, const char* cvar);
void AvatarCombo(const char* label, const char* cvar);
}
#endif
