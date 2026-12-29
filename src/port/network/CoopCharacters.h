#pragma once

// Stable per-human cosmetic voice identities; speakers reuse the native radio assets.
#define COOP_CHARACTER_LIST(X) \
    X(DEFAULT, "Default (regular lines)", -1) \
    X(FOX, "Fox", 0) \
    X(FALCO, "Falco", 10) \
    X(SLIPPY, "Slippy", 20) \
    X(PEPPY, "Peppy", 30) \
    X(KATT, "Katt", 40) \
    X(ANDROSS, "Andross", 50) \
    X(JAMES, "James", 60) \
    X(PEPPER, "General Pepper", 70) \
    X(ROB, "ROB 64", 90) \
    X(BILL, "Bill", 170) \
    X(WOLF, "Wolf", 200) \
    X(PIGMA, "Pigma", 210) \
    X(LEON, "Leon", 220) \
    X(ANDREW, "Andrew", 230) \
    X(GRANGA, "Granga", 80) \
    X(CARRIER, "Attack Carrier", 110) \
    X(METEO, "Meteo Crusher", 100) \
    X(ZONESS, "Captain (Zoness)", 130) \
    X(SECTORX, "Spyborg", 150) \
    X(SECTORY, "Shogun", 160) \
    X(CAIMAN, "Caiman", 180) \
    X(MACBETH, "Macbeth boss", 190) \
    X(FOX_RED, "Fox (damage portrait)", 5) \
    X(FALCO_RED, "Falco (damage portrait)", 15) \
    X(SLIPPY_RED, "Slippy (damage portrait)", 25) \
    X(PEPPY_RED, "Peppy (damage portrait)", 35) \
    X(ANDROSS_RED, "Andross (red portrait)", 55) \
    X(ROB_RED, "ROB 64 (alert portrait)", 95) \
    X(ROB_ALT, "ROB 64 (alternate)", 140) \
    X(WOLF_ALT, "Wolf (Venom portrait)", 240) \
    X(PIGMA_ALT, "Pigma (Venom portrait)", 250) \
    X(LEON_ALT, "Leon (Venom portrait)", 260) \
    X(ANDREW_ALT, "Andrew (Venom portrait)", 270) \
    X(ROB_TITLE, "ROB 64 (briefing portrait)", 300) \
    X(PEPPER_TITLE, "General Pepper (briefing portrait)", 310) \
    X(FOX_EXPERT, "Fox (expert portrait)", 400) \
    X(GORGON, "Gorgon (Caiman voice)", 120) \
    X(REPORTER, "TV reporter (Fox voice)", 350)

enum CoopCharacter {
#define COOP_CHARACTER_ENUM(id, name, speaker) COOP_CHARACTER_##id,
    COOP_CHARACTER_LIST(COOP_CHARACTER_ENUM)
#undef COOP_CHARACTER_ENUM
    COOP_CHARACTER_COUNT
};
static inline int CoopCharacter_Speaker(int character) {
    static const int speakers[] = {
#define COOP_CHARACTER_SPEAKER(id, name, speaker) speaker,
        COOP_CHARACTER_LIST(COOP_CHARACTER_SPEAKER)
#undef COOP_CHARACTER_SPEAKER
    };
    return character >= 0 && character < COOP_CHARACTER_COUNT ? speakers[character] : -1;
}
