#pragma once
#include <cstdint>
#include <filesystem>
#include <map>
#include <random>
#include <set>
#include <string>
#include <vector>
namespace CoopProgress {
enum class Kind { Model, Avatar };
struct Choice { Kind kind; int id; std::string key, name; };
struct Data {
    uint64_t score = 0;
    std::set<std::string> unlocked;
    std::map<std::string, uint32_t> streams;
};
const std::vector<Choice>& Choices();
class Profile {
public:
    explicit Profile(std::filesystem::path path);
    bool Allowed(Kind kind, int id) const;
    bool Apply(const std::string& stream, uint32_t sequence, int32_t score, bool baseline,
               std::vector<Choice>& rewards);
    const Data& Get() const { return data; }
    const std::string& Error() const { return error; }
    const std::filesystem::path& Path() const { return path; }
private:
    bool Load();
    bool Save(const Data& next);
    std::filesystem::path path;
    Data data;
    std::string error;
    std::mt19937 random;
};
}
