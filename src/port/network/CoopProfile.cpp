#include "CoopProfile.h"
#include "CoopCustomization.h"
#include "CoopCharacters.h"
#include <nlohmann/json.hpp>
#include <fstream>
#include <limits>
#include <stdexcept>
#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif
namespace CoopProgress {
const std::vector<Choice>& Choices() {
    static const std::vector<Choice> choices = {
#define MODEL(id, label, model, skel, anim, scale, yaw, profile) { Kind::Model, COOP_SHIP_##id, "model." #id, label },
        COOP_SHIP_LIST(MODEL)
#undef MODEL
#define AVATAR(id, label, speaker) { Kind::Avatar, COOP_CHARACTER_##id, "avatar." #id, label },
        COOP_CHARACTER_LIST(AVATAR)
#undef AVATAR
    };
    return choices;
}
static bool Base(Kind kind, int id) {
    return id == 0 || (kind == Kind::Model && (id == COOP_SHIP_ARWING || id == COOP_SHIP_BILL)) ||
           (kind == Kind::Avatar && id == COOP_CHARACTER_FOX);
}
Profile::Profile(std::filesystem::path selectedPath) : path(std::move(selectedPath)), random(std::random_device{}()) {
    Load();
}
bool Profile::Allowed(Kind kind, int id) const {
    for (const auto& choice : Choices()) if (choice.kind == kind && choice.id == id)
        return Base(kind, id) || data.unlocked.contains(choice.key);
    return false;
}
bool Profile::Load() {
    try {
        if (!std::filesystem::exists(path)) { data = {}; error.clear(); return true; }
        std::ifstream in(path);
        if (!in) throw std::runtime_error("Cannot open the local unlock profile");
        auto j = nlohmann::json::parse(in);
        if (!j.is_object() || j.at("schema") != 1 || !j.at("score").is_number_unsigned() ||
            !j.at("unlocked").is_array() || !j.at("streams").is_object())
            throw std::runtime_error("Unrecognized local unlock profile");
        Data parsed; parsed.score = j.at("score").get<uint64_t>();
        for (const auto& value : j.at("unlocked")) {
            if (!value.is_string()) throw std::runtime_error("Invalid unlock entry");
            parsed.unlocked.insert(value.get<std::string>());
        }
        for (auto it = j.at("streams").begin(); it != j.at("streams").end(); ++it) {
            if (!it.value().is_number_unsigned() || it.value().get<uint64_t>() > UINT32_MAX)
                throw std::runtime_error("Invalid mission award history");
            parsed.streams.emplace(it.key(), it.value().get<uint32_t>());
        }
        data = std::move(parsed); error.clear(); return true;
    } catch (const std::exception& e) { error = e.what(); return false; }
}
bool Profile::Save(const Data& next) {
    try {
        std::filesystem::create_directories(path.parent_path());
        auto temp = path; temp += ".tmp";
        auto backup = path; backup += ".bak";
        nlohmann::json j = { {"schema",1}, {"score",next.score}, {"unlocked",next.unlocked}, {"streams",next.streams} };
        std::ofstream out(temp, std::ios::binary | std::ios::trunc);
        if (!out) throw std::runtime_error("Cannot write the local unlock profile");
        out << j.dump(2) << '\n'; out.flush();
        if (!out) throw std::runtime_error("Cannot finish writing the local unlock profile");
        out.close(); if (!out) throw std::runtime_error("Cannot close the local unlock profile");
        if (std::filesystem::exists(path))
            std::filesystem::copy_file(path, backup, std::filesystem::copy_options::overwrite_existing);
#ifdef _WIN32
        if (!MoveFileExW(temp.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH))
            throw std::runtime_error("Cannot replace the local unlock profile");
#else
        std::filesystem::rename(temp, path);
#endif
        error.clear(); return true;
    } catch (const std::exception& e) { error = e.what(); return false; }
}
#ifdef _WIN32
struct ProfileLock {
    HANDLE mutex = NULL; bool acquired = false;
    explicit ProfileLock(const std::filesystem::path& path) {
        auto name = L"Local\\StarshipCoopProfile-" + std::to_wstring(std::hash<std::wstring>{}(path.wstring()));
        mutex = CreateMutexW(NULL, FALSE, name.c_str());
        if (mutex) { auto result = WaitForSingleObject(mutex, 5000); acquired = result == WAIT_OBJECT_0 || result == WAIT_ABANDONED; }
    }
    ~ProfileLock() { if (acquired) ReleaseMutex(mutex); if (mutex) CloseHandle(mutex); }
};
#endif
bool Profile::Apply(const std::string& stream, uint32_t sequence, int32_t score, bool baseline,
                    std::vector<Choice>& rewards) {
    rewards.clear();
    if (stream.empty() || sequence == 0 || score < 0) return false;
    auto cached = data.streams.find(stream);
    if (error.empty() && cached != data.streams.end() && sequence <= cached->second) return true;
#ifdef _WIN32
    ProfileLock lock(path);
    if (!lock.acquired) { error = "Local unlock profile is busy; award will be retried"; return false; }
#endif
    if (!Load()) return false;
    auto seen = data.streams.find(stream);
    if (seen != data.streams.end() && sequence <= seen->second) return true;
    Data next = data; next.streams[stream] = sequence;
    if (!baseline) {
        if (uint64_t(score) > std::numeric_limits<uint64_t>::max() - next.score) {
            error = "Lifetime score is too large"; return false;
        }
        const uint64_t before = next.score / 100; next.score += score;
        uint64_t count = next.score / 100 - before;
        std::vector<Choice> pool;
        for (const auto& choice : Choices()) if (!Base(choice.kind,choice.id) && !next.unlocked.contains(choice.key)) pool.push_back(choice);
        while (count > 0 && !pool.empty()) {
            --count;
            auto index = std::uniform_int_distribution<size_t>(0, pool.size()-1)(random);
            rewards.push_back(pool[index]); next.unlocked.insert(pool[index].key);
            pool[index] = std::move(pool.back()); pool.pop_back();
        }
    }
    if (!Save(next)) { rewards.clear(); return false; }
    data = std::move(next); return true;
}
}
