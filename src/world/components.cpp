#include "falcon/world/components.hpp"

#include <cctype>
#include <vector>

namespace falcon {
namespace {

// One "key:value" of a compound: the whole entry and its two halves.
struct Entry {
    std::string_view whole, key, value;
};

std::string_view trimmed(std::string_view s) {
    while (!s.empty() && std::isspace(static_cast<unsigned char>(s.front())) != 0) s.remove_prefix(1);
    while (!s.empty() && std::isspace(static_cast<unsigned char>(s.back())) != 0) s.remove_suffix(1);
    return s;
}

std::string_view unquoted(std::string_view s) {
    if (s.size() >= 2 && (s.front() == '"' || s.front() == '\'') && s.back() == s.front()) s = s.substr(1, s.size() - 2);
    return s;
}

// The entries between a compound's braces, split at the commas that are not inside a nested compound, list or string.
std::vector<Entry> entriesOf(std::string_view compound) {
    std::vector<Entry> out;
    compound = trimmed(compound);
    if (compound.size() < 2 || compound.front() != '{' || compound.back() != '}') return out;
    const std::string_view body = compound.substr(1, compound.size() - 2);
    int depth = 0;
    char quote = 0;
    std::size_t start = 0, split = std::string_view::npos;
    for (std::size_t i = 0; i <= body.size(); ++i) {
        const char c = i < body.size() ? body[i] : ',';
        if (quote != 0 && i < body.size()) {
            if (c == '\\') ++i;
            else if (c == quote) quote = 0;
            continue;
        }
        if (c == '"' || c == '\'') {
            quote = c;
        } else if (c == '{' || c == '[') {
            ++depth;
        } else if (c == '}' || c == ']') {
            --depth;
        } else if ((c == '=' || c == ':') && depth == 0 && split == std::string_view::npos) {
            // (a key with a namespace has a colon of its own: "minecraft:dyed_color:255")
            const std::string_view head = trimmed(body.substr(start, i - start));
            if (c == ':' && head == "minecraft") continue;
            split = i;
        } else if (c == ',' && (depth == 0 || i == body.size())) {
            if (split != std::string_view::npos) {
                std::string_view key = unquoted(trimmed(body.substr(start, split - start)));
                if (key.starts_with("minecraft:")) key.remove_prefix(10);
                out.push_back({trimmed(body.substr(start, i - start)), key, trimmed(body.substr(split + 1, i - split - 1))});
            }
            start = i + 1;
            split = std::string_view::npos;
        }
    }
    return out;
}

std::string rebuilt(std::string_view components, std::string_view key, const std::string_view* value) {
    std::string out;
    for (const Entry& e : entriesOf(components)) {
        if (e.key == key) continue;
        out += out.empty() ? "{" : ",";
        out += e.whole;
    }
    if (value != nullptr) {
        out += out.empty() ? "{" : ",";
        out += "minecraft:";
        out += key;
        out += ':';
        out += *value;
    }
    if (!out.empty()) out += '}';
    return out;
}

}  // namespace

std::vector<std::string_view> compoundsOf(std::string_view list) {
    std::vector<std::string_view> out;
    int depth = 0;
    std::size_t start = 0;
    for (std::size_t i = 0; i < list.size(); ++i) {
        if (list[i] == '{') {
            if (depth++ == 0) start = i;
        } else if (list[i] == '}' && --depth == 0) {
            out.push_back(list.substr(start, i - start + 1));
        }
    }
    return out;
}

std::string_view compoundField(std::string_view compound, std::string_view key) {
    for (const Entry& e : entriesOf(compound)) {
        if (e.key == key) return e.value;
    }
    return {};
}

std::string_view componentValue(std::string_view components, std::string_view key) { return compoundField(components, key); }

std::string withComponent(std::string_view components, std::string_view key, std::string_view value) { return rebuilt(components, key, &value); }

std::string withoutComponent(std::string_view components, std::string_view key) { return rebuilt(components, key, nullptr); }

}  // namespace falcon
