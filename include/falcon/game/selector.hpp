#pragma once

// Target selectors (@e[type=pig,tag=!old,distance=..5,sort=nearest,limit=2]): what EntitySelectorParser reads and what
// EntitySelectorOptions tests. Plain data in and out, so the commands and the tests share it.

#include <functional>
#include <optional>
#include <set>
#include <string>
#include <utility>
#include <vector>

namespace falcon {

struct Selector {
    char kind = 'N';  // s p a r e n, or N for a name
    std::string name;
    std::vector<std::pair<std::string, std::string>> options;  // in the order typed; a key may be there twice (tag=a,tag=!b)
    std::string errorKey, errorArg;                             // a language key when the options do not read
    [[nodiscard]] const std::string* option(const std::string& key) const;
    [[nodiscard]] bool failed() const { return !errorKey.empty(); }
};

// One entity as the options see it.
struct SelectorSubject {
    bool player = false;
    std::string type;  // without "minecraft:"
    std::string name;  // what name= compares with
    double x = 0.0, y = 0.0, z = 0.0;
    double width = 0.6, height = 1.8;
    float yaw = 0.0f, pitch = 0.0f;
    const std::set<std::string>* tags = nullptr;
    std::string team;      // "" for none
    std::string gameMode;  // players only
    int level = 0;         // players only
    std::function<std::optional<int>(const std::string&)> score;
    int mobId = -1;  // the mob this is, for the options that read it (nbt=)
    std::function<bool(const std::string&)> done;  // players only: "story/mine_stone" or "story/mine_stone#criterion", for advancements=
};

struct SelectorPoint {
    double x = 0.0, y = 0.0, z = 0.0;
};

[[nodiscard]] Selector parseSelector(const std::string& text);
// Where distance= and dx=.. are measured from: x= y= z= replace the command's own place.
[[nodiscard]] SelectorPoint selectorOrigin(const Selector& selector, SelectorPoint from);
// `inTypeTag(tag, type)` answers type=#tag; it may be empty.
[[nodiscard]] bool selectorMatches(const Selector& selector, const SelectorSubject& subject, SelectorPoint origin,
                                   const std::function<bool(const std::string&, const std::string&)>& inTypeTag = {});

}  // namespace falcon
