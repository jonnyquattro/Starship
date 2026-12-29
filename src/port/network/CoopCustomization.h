#pragma once
#include <stdint.h>

// Shared menu/wire identities; cosmetic ships retain the mission's native vehicle physics.
#include "CoopShipCatalog.h"
enum CoopShip {
#define COOP_SHIP_ID(id, label, model, skeleton, animation, scale, yaw, profile) COOP_SHIP_##id,
    COOP_SHIP_LIST(COOP_SHIP_ID)
#undef COOP_SHIP_ID
    COOP_SHIP_COUNT
};
enum { COOP_LASER_LEVELS = 10 };
static inline int CoopLaser_Damage(int tier) { return 10 + (tier / 2) * 5 + (tier % 2) * 2; }
static inline int CoopLaser_IsTwin(int tier) { return tier & 1; }
static inline void CoopLaser_Color(int tier, uint8_t* red, uint8_t* green, uint8_t* blue) {
    static const uint8_t colors[5][3] = { {64,255,64}, {64,160,255}, {255,224,32}, {192,64,255}, {255,48,48} };
    int color = tier / 2;
    if (color < 0 || color > 4) color = 0;
    *red = colors[color][0]; *green = colors[color][1]; *blue = colors[color][2];
}

#include <stdbool.h>
enum { COOP_BOMB_LEVELS = 5 };
#ifdef __cplusplus
extern "C" {
#endif
extern uint8_t gCoopBombTier[4];
bool CoopBomb_Enabled(void);
#ifdef __cplusplus
}
#endif
static inline float CoopBomb_RadiusScale(int tier) {
    static const float scales[5] = {1.0f, 1.25f, 1.5f, 2.0f, 3.0f};
    return scales[tier >= 0 && tier < 5 ? tier : 0];
}
static inline void CoopBomb_Color(int tier, uint8_t* red, uint8_t* green, uint8_t* blue) {
    static const uint8_t colors[5][3] = {{0,128,255},{255,224,32},{64,255,64},{255,160,64},{255,160,64}};
    int color = tier >= 0 && tier < 5 ? tier : 0;
    *red=colors[color][0]; *green=colors[color][1]; *blue=colors[color][2];
}
