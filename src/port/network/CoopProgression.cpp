#include "CoopProgression.h"
#include "CoopProfile.h"
#include "CoopCustomization.h"
#include "CoopCharacters.h"
#include <algorithm>
#include "CoopNetwork.h"
#include "port/notification/notification.h"
#include "port/ui/UIWidgets.h"
#include <libultraship.h>
#include <imgui.h>
#include <chrono>
#include <cstdlib>
#include <deque>
#include <limits>
#include <sstream>
#include <string_view>
extern "C" {
#include "sf64context.h"
#include "sfx.h"
s32 Play_GetPlayerCount(void);
}
namespace {
using Clock = std::chrono::steady_clock;
std::filesystem::path ProfilePath() {
    if (const char* local = std::getenv("LOCALAPPDATA")) return std::filesystem::path(local) / "Starship" / "Coop" / "profile.json";
    if (const char* config = std::getenv("XDG_DATA_HOME")) return std::filesystem::path(config) / "Starship" / "Coop" / "profile.json";
    if (const char* user = std::getenv("HOME")) return std::filesystem::path(user) / ".local" / "share" / "Starship" / "Coop" / "profile.json";
    return std::filesystem::current_path() / "coop-profile.json";
}
CoopProgress::Profile& LocalProfile() { static CoopProgress::Profile profile(ProfilePath()); return profile; }
std::deque<CoopProgress::Choice> notifications;
CoopProgressAward recent[COOP_PROGRESS_HISTORY] = {};
CoopProgressAward retryAwards[COOP_PROGRESS_HISTORY] = {};
bool retryBaseline = false;
bool missionAwarded = false;
uint32_t streamLo = 0, streamHi = 0, sequence = 0;
Clock::time_point nextNotification;
std::string StreamKey(const CoopProgressAward& award) {
    return std::to_string(award.streamHi) + "-" + std::to_string(award.streamLo);
}
bool ApplyAward(const CoopProgressAward& award, bool baseline) {
    if (!award.sequence || !(award.streamLo || award.streamHi)) return true;
    std::vector<CoopProgress::Choice> rewards;
    if (!LocalProfile().Apply(StreamKey(award), award.sequence, award.score, baseline, rewards)) return false;
    for (auto& choice : rewards) notifications.push_back(std::move(choice));
    return true;
}
bool testingAuthorized = false;
bool testingEnabled = false;
bool Testing() { return testingAuthorized && testingEnabled; }
void DrawTestingAccess() {
    static char password[128] = {};
    static bool rejected = false;
    if (!testingAuthorized) {
        ImGui::InputText("Password", password, sizeof(password), ImGuiInputTextFlags_Password);
        if (ImGui::Button("Unlock testing controls")) {
            testingAuthorized = std::string_view(password) == "StarshipDev51";
            rejected = !testingAuthorized;
            std::fill(std::begin(password),std::end(password),0);
        }
        if (rejected) ImGui::TextUnformatted("Incorrect password.");
    } else {
        ImGui::Checkbox("Unlock all for testing", &testingEnabled);
        if (ImGui::IsItemHovered()) ImGui::SetTooltip("Temporary access for this run. Does not grant permanent unlocks.");
        if (ImGui::Button("Lock testing controls")) { testingEnabled = false; testingAuthorized = false; rejected = false; }
    }
}
void Combo(const char* label, const char* cvar, CoopProgress::Kind kind) {
    int current = CVarGetInteger(cvar, 0);
    const CoopProgress::Choice* selected = nullptr;
    for (const auto& choice : CoopProgress::Choices()) if (choice.kind == kind && choice.id == current) selected = &choice;
    if (!selected || (!Testing() && !LocalProfile().Allowed(kind,current))) {
        current = 0; CVarSetInteger(cvar, 0);
        for (const auto& choice : CoopProgress::Choices()) if (choice.kind == kind && choice.id == 0) selected = &choice;
    }
    if (ImGui::BeginCombo(label, selected->name.c_str(), ImGuiComboFlags_HeightLarge)) {
        for (const auto& choice : CoopProgress::Choices()) {
            if (choice.kind != kind) continue;
            bool allowed = Testing() || LocalProfile().Allowed(kind,choice.id);
            ImGui::BeginDisabled(!allowed);
            std::string text = choice.name + (allowed ? "" : "  [Locked]");
            if (ImGui::Selectable(text.c_str(),current == choice.id)) {
                CVarSetInteger(cvar,choice.id);
                Ship::Context::GetInstance()->GetWindow()->GetGui()->SaveConsoleVariablesNextFrame();
            }
            ImGui::EndDisabled();
            if (!allowed && ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
                ImGui::SetTooltip("Every 100 lifetime mission-score points unlocks a random remaining model or comm avatar.");
        }
        ImGui::EndCombo();
    }
}
}
extern "C" bool CoopProgress_ModelAllowed(int id) {
    return (id >= 0 && id < COOP_SHIP_COUNT) && (Testing() || LocalProfile().Allowed(CoopProgress::Kind::Model,id));
}
extern "C" bool CoopProgress_AvatarAllowed(int id) {
    return (id >= 0 && id < COOP_CHARACTER_COUNT) && (Testing() || LocalProfile().Allowed(CoopProgress::Kind::Avatar,id));
}
extern "C" void CoopProgress_MissionStarted(void) {
    missionAwarded = false;
    if (!(streamLo || streamHi)) { std::random_device random; streamLo = random(); streamHi = random(); if (!(streamLo || streamHi)) streamLo = 1; }
    for (const char* key : {"gCoopShip", "gCoopShipP1", "gCoopShipP2"})
        if (!CoopProgress_ModelAllowed(CVarGetInteger(key,0))) CVarSetInteger(key,0);
    for (const char* key : {"gCoopCharacter", "gCoopCharacterP1", "gCoopCharacterP2"})
        if (!CoopProgress_AvatarAllowed(CVarGetInteger(key,0))) CVarSetInteger(key,0);
}
extern "C" void CoopProgress_MissionComplete(int score) {
    if (missionAwarded || score < 0 || gVersusMode || Play_GetPlayerCount() < 1 || CoopNetwork_IsClient()) return;
    missionAwarded = true;
    if (!streamLo && !streamHi) { streamLo = std::random_device{}(); streamHi = std::random_device{}(); if (!streamLo && !streamHi) streamLo = 1; }
    if (sequence == UINT32_MAX) return;
    std::move(std::begin(recent)+1, std::end(recent), std::begin(recent));
    recent[COOP_PROGRESS_HISTORY-1] = { streamLo,streamHi,++sequence,score };
    CoopProgress_ReceiveAwards(recent,false);
}
extern "C" void CoopProgress_GetAwards(CoopProgressAward* awards) { std::copy(std::begin(recent),std::end(recent),awards); }
extern "C" void CoopProgress_ReceiveAwards(const CoopProgressAward* awards,bool baseline) {
    if (awards != retryAwards) std::copy(awards,awards+COOP_PROGRESS_HISTORY,retryAwards);
    retryBaseline = baseline;
    for (int i=0;i<COOP_PROGRESS_HISTORY;i++) if (!ApplyAward(awards[i],baseline)) break;
}
extern "C" void CoopProgress_UpdateNotifications(void) {
    static Clock::time_point nextRetry;
    if (!LocalProfile().Error().empty() && Clock::now() >= nextRetry) {
        CoopProgress_ReceiveAwards(retryAwards,retryBaseline); nextRetry = Clock::now()+std::chrono::seconds(2);
    }
    if (notifications.empty() || Clock::now() < nextNotification) return;
    auto choice = std::move(notifications.front()); notifications.pop_front();
    Notification::Emit({ .prefix = choice.kind == CoopProgress::Kind::Model ? "MODEL UNLOCKED" : "COMM AVATAR UNLOCKED",
                         .prefixColor = ImVec4(1,.78f,.25f,1), .message = choice.name,
                         .messageColor = ImVec4(1,1,1,1), .suffix = "Equip it in the Multiplayer menu.",
                         .suffixColor = ImVec4(.7f,.76f,.84f,1), .achievement = true,
                         .fontScale = 1.0f, .remainingTime = 7.0f });
    AUDIO_PLAY_SFX(NA_SE_GET_EMBLEM,gDefaultSfxSource,4);
    nextNotification = Clock::now()+std::chrono::seconds(3);
}
namespace CoopProgress {
bool DrawDeveloperAccess() { DrawTestingAccess(); return testingAuthorized; }
void ModelCombo(const char* label,const char* cvar) { Combo(label,cvar,Kind::Model); }
void AvatarCombo(const char* label,const char* cvar) { Combo(label,cvar,Kind::Avatar); }
void DrawProfile() {
    auto& profile=LocalProfile(); const auto& data=profile.Get();
    ImGui::Text("Lifetime mission score: %llu",static_cast<unsigned long long>(data.score));
    int models=0,avatars=0;
    for(const auto& choice:Choices()) if(choice.id && profile.Allowed(choice.kind,choice.id))
        (choice.kind==Kind::Model?models:avatars)++;
    ImGui::Text("Models: %d / %d   Comm avatars: %d / %d",models,COOP_SHIP_COUNT-1,avatars,COOP_CHARACTER_COUNT-1);
    char progress[80];snprintf(progress,sizeof(progress),"%llu / 100 toward next random unlock",static_cast<unsigned long long>(data.score%100));
    ImGui::ProgressBar(float(data.score%100)/100.0f,ImVec2(-1,0),progress);
    ImGui::TextWrapped("Both players earn the shared final mission score. Every 100 lifetime points unlocks a random remaining model or comm avatar. Replaying missions earns more progress.");
    if(!profile.Error().empty()) ImGui::TextColored(ImVec4(1,.5f,.4f,1),"Profile: %s",profile.Error().c_str());
    if(ImGui::IsItemHovered()) ImGui::SetTooltip("%s",profile.Path().string().c_str());

}
}
