#pragma once
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif
#define COOP_ENCOUNTER_AI (-30000)
void CoopRandomizer_Reset(uint32_t seed);
int CoopRandomizer_Message(int original, int speaker);
int CoopRandomizer_CharacterLine(int speaker);
void CoopRandomizer_Update(void);
void CoopRandomizer_ResetRewards(void);
void CoopRandomizer_ActorInitialized(int slot);
void CoopRandomizer_EnemyDefeated(int slot, float x, float y, float z);
#ifdef __cplusplus
}
#endif
