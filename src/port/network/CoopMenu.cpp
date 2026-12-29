#include "CoopNetwork.h"
#include "CoopCharacters.h"
#include "CoopProgression.h"
#include "port/ui/ImguiUI.h"
#include "port/ui/UIWidgets.h"
#include <imgui.h>
#include <charconv>
#include <cstring>
#include <algorithm>

extern "C" {
#include "sf64context.h"
}

namespace CoopNetwork {
static void DrawPlayers(const Status& status, const std::vector<PlayerInfo>& players) {
    if (players.empty()) { ImGui::TextUnformatted("Waiting for player list..."); return; }
    ImGui::Text("Players in game: %d / 4", int(players.size()));
    if (!ImGui::BeginTable("Session players", 5, ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg)) return;
    ImGui::TableSetupColumn("Player", ImGuiTableColumnFlags_WidthFixed, 45);
    ImGui::TableSetupColumn("Pilot");
    ImGui::TableSetupColumn("Status", ImGuiTableColumnFlags_WidthFixed, 135);
    ImGui::TableSetupColumn("Ping", ImGuiTableColumnFlags_WidthFixed, 65);
    ImGui::TableSetupColumn("Manage", ImGuiTableColumnFlags_WidthFixed, 65);
    ImGui::TableHeadersRow();
    for (const auto& player : players) {
        ImGui::PushID(std::to_string(player.id).c_str());
        ImGui::TableNextRow(); ImGui::TableSetColumnIndex(0); ImGui::Text("P%d", player.number);
        ImGui::TableSetColumnIndex(1); ImGui::TextUnformatted(player.name.c_str());
        if (player.isLocal) { ImGui::SameLine(); ImGui::TextDisabled("(you)"); }
        ImGui::TableSetColumnIndex(2);
        ImGui::TextUnformatted(player.isHost ? "Host" : !player.ready ? "Connecting..." :
            player.active ? "Playing" : status.state == State::Playing ? "Waiting / loading" : "Ready");
        ImGui::TableSetColumnIndex(3);
        if (player.isHost) ImGui::TextUnformatted("--");
        else if (player.pingMs) ImGui::Text("%u ms", player.pingMs);
        else ImGui::TextUnformatted("...");
        if (ImGui::IsItemHovered()) ImGui::SetTooltip("Round-trip time between this pilot and the host.");
        ImGui::TableSetColumnIndex(4);
        if (status.host && !player.isHost) {
            if (ImGui::Button("Kick")) ImGui::OpenPopup("Remove player?");
            if (ImGui::BeginPopup("Remove player?")) {
                ImGui::Text("Remove %s (P%d)?", player.name.c_str(), player.number);
                if (ImGui::Button("Remove")) { KickPlayer(player.id); ImGui::CloseCurrentPopup(); }
                ImGui::SameLine(); if (ImGui::Button("Cancel")) ImGui::CloseCurrentPopup();
                ImGui::EndPopup();
            }
        }
        ImGui::PopID();
    }
    ImGui::EndTable();
}
static void DrawPlayerCustomization() {
    CoopProgress::DrawProfile();
    if (CoopNetwork_IsPlaying() || GetStatus().lobby) {
        CoopProgress::AvatarCombo("Your character", "gCoopCharacter");
    } else {
        CoopProgress::AvatarCombo("Your online character", "gCoopCharacter");
        CoopProgress::AvatarCombo("Local P1 character", "gCoopCharacterP1");
        CoopProgress::AvatarCombo("Local P2 character", "gCoopCharacterP2");
    }
    ImGui::TextWrapped("Player 1: replace Fox comms throughout the game with random lines and the portrait of your character. Default keeps Fox's original lines. Players 2-4: one extra comm each at each mission opening and ending/results sequence, after the final scripted comm. The original scene stays on screen for at least 2.5 seconds per speaking guest; longer lines finish before it continues. Default and absent guests add no time. No added scenes.");
    if (CoopNetwork_IsPlaying() || GetStatus().lobby) {
        CoopProgress::ModelCombo("Your ship", "gCoopShip");
    } else {
        CoopProgress::ModelCombo("Your online ship", "gCoopShip");
        CoopProgress::ModelCombo("Local player 1", "gCoopShipP1");
        CoopProgress::ModelCombo("Local player 2", "gCoopShipP2");
    }
    ImGui::TextWrapped("164 cosmetic models plus Mission default, including bosses and character bodies. Large models are scaled down; character bodies float. Mission controls and weapons stay the same.");
    if (ImGui::CollapsingHeader("Laser upgrades (co-op pickups)")) {
        static const char* colors[] = { "Green", "Blue", "Yellow", "Purple", "Red" };
        for (int tier = 0; tier < COOP_LASER_LEVELS; tier += 2) {
            uint8_t red, green, blue; CoopLaser_Color(tier, &red, &green, &blue);
            ImGui::TextColored(ImVec4(red / 255.f, green / 255.f, blue / 255.f, 1),
                               "%d: %s single  /  %d: %s double", tier + 1, colors[tier / 2], tier + 2, colors[tier / 2]);
        }
    }
}
static void DrawPing(const Status& status) {
    if (status.roundTripMs) {
        ImVec4 color = status.roundTripMs < 100 ? ImVec4(.4f, 1, .5f, 1) :
                       status.roundTripMs < 250 ? ImVec4(1, .85f, .3f, 1) : ImVec4(1, .55f, .4f, 1);
        ImGui::TextColored(color, "Ping: %u ms", status.roundTripMs);
    } else ImGui::TextUnformatted(status.peerReady ? "Ping: measuring..." : "Ping: available once the other player connects");
    if (ImGui::IsItemHovered()) ImGui::SetTooltip("Round-trip time between you and the other player. Lower is better.");
}
static void DrawSessionOptions(const Status& status) {
    if (!ImGui::CollapsingHeader("Game options")) return;
    bool locked = status.state == State::Playing || status.state == State::Starting || (status.lobby && !status.host);
    if (status.lobby && !status.host && status.state != State::Playing) {
        ImGui::TextWrapped("The host chooses these options. You receive them when the mission starts.");
        return;
    }
    if (locked) {
        bool comms = CoopNetwork_GameSetting("gCoopRandomComms", 0) != 0;
        bool encounters = CoopNetwork_GameSetting("gCoopRandomEncounters", 0) != 0;
        bool rewards = CoopNetwork_GameSetting("gCoopRandomRewards", 0) != 0;
        ImGui::BeginDisabled();
        ImGui::Checkbox("Random character dialogue", &comms);
        ImGui::Checkbox("Random enemy encounters", &encounters);
        ImGui::SameLine();
        ImGui::Checkbox("Random rewards", &rewards);
        ImGui::EndDisabled();
    } else {
        UIWidgets::CVarCheckbox("Random character dialogue", "gCoopRandomComms", {
            .tooltip = "Replace scripted dialogue with random lines from the same character."
        });
        UIWidgets::CVarCheckbox("Random enemy encounters", "gCoopRandomEncounters", {
            .tooltip = "Add occasional fighter waves with laser or bomb rewards. Pauses for bosses and cutscenes; excludes underwater missions."
        });
        ImGui::SameLine();
        UIWidgets::CVarCheckbox("Random rewards", "gCoopRandomRewards", {
            .tooltip = "Every four team enemy kills adds a random bonus pickup: health ring, gold ring, silver star (health), bomb ammo, laser or bomb upgrade. Works independently of Random enemy encounters. Whoever collects it receives it."
        });
    }
    ImGui::TextWrapped("These options apply to all players and are set before the mission starts.");
}
void DrawMenu() {
    static char playerName[32] = "Pilot", hostPassword[64] = "", joinPassword[64] = "", code[24] = "";
    static bool windowOpen = false, searchOnOpen = false, onlyAvailable = false;
    static int mission = 0;
    static bool expert = false;
    static ImGuiTextFilter filter;
    auto status = GetStatus();
    auto players = GetPlayers();
    static uint64_t previousLobby = 0;
    static State previousState = State::Offline;
    static std::vector<uint64_t> previousPlayers;
    std::vector<uint64_t> currentPlayers;
    for (const auto& player : players) currentPlayers.push_back(player.id);
    if (status.lobby && status.lobby == previousLobby) {
        for (auto id : currentPlayers) if (std::find(previousPlayers.begin(), previousPlayers.end(), id) == previousPlayers.end()) {
            windowOpen = true; break;
        }
    }
    previousLobby = status.lobby; previousPlayers = std::move(currentPlayers);
    if (status.state == State::Failed && previousState != State::Failed) windowOpen = true;
    previousState = status.state;
    if (ImGui::BeginMenu("Multiplayer")) {
        if (ImGui::MenuItem("Online co-op")) { windowOpen = true; searchOnOpen = true; }
        ImGui::BeginDisabled(CoopNetwork_IsPlaying());
        UIWidgets::CVarCheckbox("Local split screen", "gCoopSpawnPrototype", {
            .tooltip = "Enable before starting a mission. Uses the existing second controller mapping."
        });
        ImGui::EndDisabled();
        if (ImGui::BeginMenu("Player customization")) { DrawPlayerCustomization(); ImGui::EndMenu(); }
        ImGui::EndMenu();
    }
    if (!windowOpen) return;
    ImGui::SetNextWindowSize(ImVec2(700, 560), ImGuiCond_FirstUseEver);
    ImGui::SetNextWindowSizeConstraints(ImVec2(560, 360), ImVec2(1400, 1000));
    if (!ImGui::Begin("Online co-op", &windowOpen)) { ImGui::End(); return; }
    bool busy = status.state == State::Connecting || status.state == State::Joining || status.findingGames;
    ImGui::TextWrapped("%s", status.message.c_str());
    ImGui::Separator();
    if (status.state == State::Failed) {
        if (ImGui::Button("Return to game list")) { Leave(); searchOnOpen = true; }
        ImGui::End(); return;
    }
    if (status.lobby || status.state == State::Playing) {
        if (status.playerNumber) ImGui::Text("You are player %d", status.playerNumber);
        else ImGui::TextUnformatted("Waiting for player assignment...");
        DrawPing(status);
        DrawPlayers(status, players);
        if (status.lobby) {
            auto lobbyCode = std::to_string(status.lobby);
            ImGui::Text("Game code: %s", lobbyCode.c_str()); ImGui::SameLine();
            if (ImGui::Button("Copy game code")) ImGui::SetClipboardText(lobbyCode.c_str());
        }
        if (status.state == State::Playing) {
            ImGui::TextWrapped("Use Settings > Controller Mapping to change your controls. Your controls, graphics and audio settings affect your game only.");
            if (ImGui::CollapsingHeader("Your character and ship")) DrawPlayerCustomization();
            DrawSessionOptions(status);
            if (ImGui::CollapsingHeader("Connection details")) {
                ImGui::Text("Game update rate: %.1f Hz", status.simulationHz);
                ImGui::Text("Version: %s", GetBuildVersion());
            }
            ImGui::Separator();
            if (ImGui::Button("Leave game")) Leave();
        } else {
            if (status.host) {
                ImGui::TextWrapped(status.peerReady ? "Players are ready. Choose a mission and start when you're ready." :
                    "Start now, or wait for friends. Share your game code so they can join during the mission.");
                static const char* missions[] = { "Corneria", "Meteo", "Sector X", "Area 6", "Sector Y", "Venom 1",
                    "Solar", "Zoness", "Venom 2", "Training", "Macbeth", "Titania", "Aquas", "Fortuna", "Katina",
                    "Bolse", "Sector Z", "Venom / Andross" };
                static const int levels[] = { LEVEL_CORNERIA, LEVEL_METEO, LEVEL_SECTOR_X, LEVEL_AREA_6, LEVEL_SECTOR_Y,
                    LEVEL_VENOM_1, LEVEL_SOLAR, LEVEL_ZONESS, LEVEL_VENOM_2, LEVEL_TRAINING, LEVEL_MACBETH, LEVEL_TITANIA,
                    LEVEL_AQUAS, LEVEL_FORTUNA, LEVEL_KATINA, LEVEL_BOLSE, LEVEL_SECTOR_Z, LEVEL_VENOM_ANDROSS };
                ImGui::Combo("Mission", &mission, missions, IM_ARRAYSIZE(missions));
                ImGui::Checkbox("Expert difficulty", &expert);
                DrawSessionOptions(status);
                bool starting = status.state == State::Starting;
                ImGui::BeginDisabled(starting || gGameState < GSTATE_TITLE);
                if (ImGui::Button(starting ? "Starting mission..." : "Start mission")) Start(levels[mission], expert);
                ImGui::EndDisabled();
                if (!status.peerReady) ImGui::TextDisabled("Up to three friends can join after you start.");
                else if (gGameState < GSTATE_TITLE) ImGui::TextDisabled("Wait for the game's title screen before starting.");
            } else {
                ImGui::TextWrapped(status.state == State::WaitingScene ? "Waiting for stable scene... You will join automatically after the cutscene or transition." :
                    status.state == State::Loading ? "Loading the host's current mission. Your ship will appear when loading finishes." :
                    "The host chooses the mission and starts the game. You don't need to start a mission yourself.");
            }
            if (ImGui::CollapsingHeader("Your character and ship")) DrawPlayerCustomization();
            ImGui::Separator();
            if (ImGui::Button("Leave lobby")) Leave();
        }
        ImGui::End(); return;
    }
    ImGui::BeginDisabled(busy);
    ImGui::InputText("Your pilot name", playerName, sizeof(playerName));
    ImGui::EndDisabled();
    bool noName = playerName[0] == '\0';
    uint64_t selectedLobby = 0;
    if (ImGui::BeginTabBar("Online actions")) {
        if (ImGui::BeginTabItem("Find Game")) {
            ImGui::TextWrapped("Choose an available game below, then click Join.");
            if (searchOnOpen && !busy && !noName) { Browse(playerName, joinPassword); busy = true; searchOnOpen = false; }
            ImGui::BeginDisabled(busy || noName);
            if (ImGui::Button("Refresh games")) { Browse(playerName, joinPassword); busy = true; }
            ImGui::EndDisabled();
            ImGui::SameLine(); ImGui::Checkbox("Available games only", &onlyAvailable);
            filter.Draw("Search host", -1);
            ImGui::BeginDisabled(busy);
            ImGui::InputText("Private game password (optional)", joinPassword, sizeof(joinPassword), ImGuiInputTextFlags_Password);
            ImGui::EndDisabled();
            ImGui::TextDisabled("For a private game, enter its password and refresh.");
            ImGui::TextDisabled("Ping is measured after joining a game.");
            auto& games = GetLobbies();
            if (games.empty()) ImGui::TextWrapped(busy ? "Searching for games..." : "No games found. Refresh, host a game, or use a friend's game code.");
            int shown = 0;
            if (ImGui::BeginTable("Games", 5, ImGuiTableFlags_RowBg | ImGuiTableFlags_BordersInnerH | ImGuiTableFlags_ScrollY,
                                  ImVec2(0, 190))) {
                ImGui::TableSetupColumn("Host", ImGuiTableColumnFlags_WidthStretch);
                ImGui::TableSetupColumn("Players", ImGuiTableColumnFlags_WidthFixed, 55);
                ImGui::TableSetupColumn("Status", ImGuiTableColumnFlags_WidthFixed, 100);
                ImGui::TableSetupColumn("Ping", ImGuiTableColumnFlags_WidthFixed, 90);
                ImGui::TableSetupColumn("", ImGuiTableColumnFlags_WidthFixed, 55);
                ImGui::TableSetupScrollFreeze(0, 1); ImGui::TableHeadersRow();
                for (const auto& lobby : games) {
                    bool full = lobby.players >= lobby.capacity, incompatible = lobby.version != GetBuildVersion();
                    if (!filter.PassFilter(lobby.host.c_str()) || (onlyAvailable && (full || incompatible))) continue;
                    ++shown;
                    auto id = std::to_string(lobby.id); ImGui::PushID(id.c_str());
                    ImGui::TableNextRow(); ImGui::TableSetColumnIndex(0);
                    ImGui::TextUnformatted(lobby.host.empty() ? "Unnamed host" : lobby.host.c_str());
                    if (ImGui::IsItemHovered()) ImGui::SetTooltip("Game code: %s\n%s", id.c_str(), lobby.description.c_str());
                    ImGui::TableSetColumnIndex(1); ImGui::Text("%u / %u", lobby.players, lobby.capacity);
                    ImGui::TableSetColumnIndex(2);
                    ImGui::TextUnformatted(incompatible ? "Update needed" : full ? "Full" : "Available");
                    if (ImGui::IsItemHovered()) {
                        if (incompatible) ImGui::SetTooltip("Host version: %s\nYour version: %s\nBoth players must extract the same ZIP.", lobby.version.c_str(), GetBuildVersion());
                        else if (full) ImGui::SetTooltip("All player slots are occupied. Refresh after someone leaves.");
                        else ImGui::SetTooltip("A player slot is open and the multiplayer version matches.");
                    }
                    ImGui::TableSetColumnIndex(3); ImGui::TextDisabled("After joining");
                    if (ImGui::IsItemHovered()) ImGui::SetTooltip("CoopNet measures your ping to the host once you connect.");
                    ImGui::TableSetColumnIndex(4); ImGui::BeginDisabled(busy || noName || full || incompatible);
                    if (ImGui::Button("Join")) selectedLobby = lobby.id;
                    ImGui::EndDisabled(); ImGui::PopID();
                }
                ImGui::EndTable();
            }
            if (!games.empty() && !shown) ImGui::TextUnformatted("No games match your filters.");
            ImGui::EndTabItem();
        }
        if (ImGui::BeginTabItem("Host Game")) {
            searchOnOpen = false;
            ImGui::TextWrapped("Create a four-player online game. Your pilot name appears in the game list. Once your friend joins, choose a mission and start.");
            ImGui::BeginDisabled(busy || noName);
            ImGui::InputText("Game password (optional)", hostPassword, sizeof(hostPassword), ImGuiInputTextFlags_Password);
            if (ImGui::Button("Create game")) Host(playerName, hostPassword);
            ImGui::EndDisabled();
            ImGui::TextWrapped("Leave the password empty for a public game. For a private game, share the game code and password with your friend.");
            ImGui::EndTabItem();
        }
        if (ImGui::BeginTabItem("Join by Code")) {
            searchOnOpen = false;
            ImGui::TextWrapped("Ask your friend to copy their game code from the lobby.");
            ImGui::BeginDisabled(busy || noName);
            ImGui::InputText("Game code", code, sizeof(code), ImGuiInputTextFlags_CharsDecimal);
            ImGui::InputText("Password (if required)", joinPassword, sizeof(joinPassword), ImGuiInputTextFlags_Password);
            uint64_t id = 0;
            auto parsed = std::from_chars(code, code + strlen(code), id);
            bool valid = id && parsed.ec == std::errc() && parsed.ptr == code + strlen(code);
            ImGui::BeginDisabled(!valid);
            if (ImGui::Button("Join game")) selectedLobby = id;
            ImGui::EndDisabled(); ImGui::EndDisabled();
            if (code[0] && !valid) ImGui::TextWrapped("Enter the complete numeric game code your friend shared.");
            ImGui::EndTabItem();
        }
        ImGui::EndTabBar();
    }
    if (selectedLobby) Join(playerName, selectedLobby, joinPassword);
    if (noName) ImGui::TextWrapped("Enter your pilot name to host or join a game.");
    if (busy) { ImGui::TextWrapped("Connection in progress. You can cancel and try again."); if (ImGui::Button("Cancel connection")) Leave(); }
    if (ImGui::CollapsingHeader("Your character and ship")) DrawPlayerCustomization();
    ImGui::TextDisabled("Multiplayer version: %s", GetBuildVersion());
    ImGui::End();
}
}
