#pragma once

// A text component as a command takes it (SNBT or JSON), with what only the server can work out put in: selectors, scores,
// translations (ComponentUtils.updateForEntity and the component contents' resolve).

#include <nlohmann/json.hpp>

#include <functional>
#include <optional>
#include <string>
#include <vector>

namespace falcon {

struct ComponentContext {
    std::function<std::string(const std::string&)> translate;           // the language's text for a key (the key when it has none)
    std::function<std::vector<std::string>(const std::string&)> names;  // who a selector picks, by name
    // The score of a holder ("" for none); `holder` may be a selector or "*".
    std::function<std::string(const std::string& holder, const std::string& objective)> score;
};

// Nullopt when the text is neither SNBT nor JSON.
[[nodiscard]] std::optional<nlohmann::json> readComponent(const std::string& text);
// The same component with every part that needs the world turned into plain text; the styles and events stay.
[[nodiscard]] nlohmann::json resolveComponent(const nlohmann::json& component, const ComponentContext& context);

}  // namespace falcon
