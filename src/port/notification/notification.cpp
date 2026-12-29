
#include "notification.h"
#include "port/network/CoopProgression.h"
#include "macros.h"
#include <algorithm>
#include <cmath>
#include <libultraship/libultraship.h>

namespace Notification {

static uint32_t nextId = 0;
static std::vector<Options> notifications = {};

void Window::Draw() {
    auto vp = ImGui::GetMainViewport();

    const float margin = 30.0f;
    const float padding = 10.0f;

    const int position = std::clamp(CVarGetInteger("gNotifications.Position", 0), 0, 4);
    if (position == 4) return;

    ImGui::PushStyleColor(ImGuiCol_WindowBg, ImVec4(0, 0, 0, CVarGetFloat("gNotifications.BgOpacity", 0.5f)));
    ImGui::PushStyleColor(ImGuiCol_Border, ImVec4(0, 0, 0, 0));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 4.0f);

    float stackHeight[4] = {};
    for (int index = static_cast<int>(notifications.size()) - 1; index >= 0; --index) {
        auto& notification = notifications[index];
        int layoutPosition = notification.achievement ? 3 : position;
        if (notification.achievement) {
            ImGui::PushStyleColor(ImGuiCol_WindowBg, ImVec4(.04f, .07f, .12f, .95f));
            ImGui::PushStyleColor(ImGuiCol_Border, ImVec4(.9f, .65f, .2f, .9f));
            ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 10.0f);
            ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(16, 14));
            ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 1.0f);
        }

        ImGui::SetNextWindowViewport(vp->ID);
        ImGui::PushStyleVar(ImGuiStyleVar_Alpha, std::clamp(notification.remainingTime / 2.0f, 0.0f, 1.0f));

        ImGui::Begin(("notification#" + std::to_string(notification.id)).c_str(), nullptr,
            ImGuiWindowFlags_AlwaysAutoResize |
            ImGuiWindowFlags_NoNav |
            ImGuiWindowFlags_NoFocusOnAppearing |
            ImGuiWindowFlags_NoResize |
            ImGuiWindowFlags_NoDocking |
            ImGuiWindowFlags_NoTitleBar |
            ImGuiWindowFlags_NoScrollWithMouse |
            ImGuiWindowFlags_NoInputs |
            ImGuiWindowFlags_NoMove |
            ImGuiWindowFlags_NoScrollbar
        );

        ImGui::SetWindowFontScale(notification.fontScale > 0 ? notification.fontScale : CVarGetFloat("gNotifications.Size", 1.8f)); // Make this adjustable

        ImVec2 notificationPos;
        const float offset = stackHeight[layoutPosition];
        switch (layoutPosition) {
            case 0: // Top Left
                notificationPos = ImVec2(vp->Pos.x + margin, vp->Pos.y + margin + offset);
                break;
            case 1: // Top Right
                notificationPos = ImVec2(vp->Pos.x + vp->Size.x - margin - ImGui::GetWindowSize().x, vp->Pos.y + margin + offset);
                break;
            case 2: // Bottom Left
                notificationPos = ImVec2(vp->Pos.x + margin, vp->Pos.y + vp->Size.y - margin - offset - ImGui::GetWindowSize().y);
                break;
            case 3: // Bottom Right
                notificationPos = ImVec2(vp->Pos.x + vp->Size.x - margin - ImGui::GetWindowSize().x, vp->Pos.y + vp->Size.y - margin - offset - ImGui::GetWindowSize().y);
                break;
        }

        ImGui::SetWindowPos(notificationPos);
        stackHeight[layoutPosition] += ImGui::GetWindowSize().y + padding;

        if (notification.achievement) {
            ImVec2 origin = ImGui::GetCursorScreenPos();
            ImVec2 center(origin.x + 18, origin.y + 18);
            ImVec2 points[10];
            for (int point = 0; point < 10; ++point) {
                float angle = -1.5707963f + point * .6283185f;
                float radius = point % 2 ? 8.0f : 18.0f;
                points[point] = ImVec2(center.x + std::cos(angle) * radius, center.y + std::sin(angle) * radius);
            }
            auto draw = ImGui::GetWindowDrawList();
            ImU32 gold = ImGui::GetColorU32(ImVec4(1, .78f, .25f, 1));
            draw->AddConcavePolyFilled(points, 10, gold);
            ImGui::Dummy(ImVec2(42, 36));
            ImGui::SameLine();
            ImGui::BeginGroup();
            ImGui::TextColored(notification.prefixColor, "%s", notification.prefix.c_str());
            ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + 300.0f);
            ImGui::TextColored(notification.messageColor, "%s", notification.message.c_str());
            ImGui::TextColored(notification.suffixColor, "%s", notification.suffix.c_str());
            ImGui::PopTextWrapPos();
            ImGui::EndGroup();
        } else {
        if (notification.itemIcon != nullptr) {
            ImGui::Image(Ship::Context::GetInstance()->GetWindow()->GetGui()->GetTextureByName(notification.itemIcon), ImVec2(24, 24));
            ImGui::SameLine();
        }
        if (!notification.prefix.empty()) {
            ImGui::TextColored(notification.prefixColor, "%s", notification.prefix.c_str());
            ImGui::SameLine();
        }
        ImGui::TextColored(notification.messageColor, "%s", notification.message.c_str());
        if (!notification.suffix.empty()) {
            ImGui::SameLine();
            ImGui::TextColored(notification.suffixColor, "%s", notification.suffix.c_str());
        }
        }

        ImGui::End();
        ImGui::PopStyleVar();
        if (notification.achievement) {
            ImGui::PopStyleVar(3);
            ImGui::PopStyleColor(2);
        }
    }

    ImGui::PopStyleVar();
    ImGui::PopStyleColor(2);
}


void Window::UpdateElement() {
    CoopProgress_UpdateNotifications();
    for (int index = 0; index < notifications.size(); ++index) {
        auto& notification = notifications[index];

        // decrement remainingTime
        notification.remainingTime -= ImGui::GetIO().DeltaTime;

        // remove notification if it has expired
        if (notification.remainingTime <= 0) {
            notifications.erase(notifications.begin() + index);
            --index;
        }
    }
}

void Emit(Options notification) {
    notification.id = nextId++;
    if (notification.remainingTime == 0.0f) {
        notification.remainingTime = CVarGetFloat("gNotifications.Duration", 10.0f);
    }
    notifications.push_back(notification);
    // Audio_PlaySoundGeneral(NA_SE_SY_METRONOME, &D_801333D4, 4, &D_801333E0, &D_801333E0, &D_801333E8);
}

} // namespace Notification
