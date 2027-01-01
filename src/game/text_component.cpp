#include "falcon/game/text_component.hpp"

#include "falcon/game/snbt.hpp"
#include "falcon/text/styled_text.hpp"

#include <cstddef>

namespace falcon {

namespace {

using json = nlohmann::json;

json fromNbt(const NbtTag& tag) {
    switch (tag.type) {
        case NbtTag::Type::End: return nullptr;
        case NbtTag::Type::Byte:
        case NbtTag::Type::Short:
        case NbtTag::Type::Int:
        case NbtTag::Type::Long: return tag.integer;
        case NbtTag::Type::Float:
        case NbtTag::Type::Double: return tag.real;
        case NbtTag::Type::String: return tag.text;
        case NbtTag::Type::List: {
            json out = json::array();
            for (const NbtTag& item : tag.items) out.push_back(fromNbt(item));
            return out;
        }
        case NbtTag::Type::ByteArray:
        case NbtTag::Type::IntArray:
        case NbtTag::Type::LongArray: return tag.numbers;
        case NbtTag::Type::Compound: {
            json out = json::object();
            for (const auto& [name, value] : tag.fields) {
                // SNBT writes a flag as 1b (or true, which is the same byte): the component readers want a boolean.
                const bool flag = name == "bold" || name == "italic" || name == "underlined" || name == "strikethrough" || name == "obfuscated";
                out[name] = flag && value.isInteger() ? json(value.integer != 0) : fromNbt(value);
            }
            return out;
        }
    }
    return nullptr;
}

std::string plain(const json& component, const ComponentContext& context) {
    std::string out;
    for (const TextSpan& span : parseChatComponent(resolveComponent(component, context))) out += span.text;
    return out;
}

// A translation with its arguments: %s in order, %1$s by number, %% for a percent.
std::string translated(const std::string& pattern, const std::vector<std::string>& args) {
    std::string out;
    std::size_t next = 0;
    for (std::size_t i = 0; i < pattern.size(); ++i) {
        if (pattern[i] == '%' && i + 1 < pattern.size() && pattern[i + 1] == '%') {
            out += '%';
            ++i;
        } else if (pattern[i] == '%' && i + 1 < pattern.size() && pattern[i + 1] == 's') {
            if (next < args.size()) out += args[next++];
            ++i;
        } else if (pattern[i] == '%' && i + 3 < pattern.size() && pattern[i + 1] >= '1' && pattern[i + 1] <= '9' && pattern[i + 2] == '$' && pattern[i + 3] == 's') {
            const auto n = static_cast<std::size_t>(pattern[i + 1] - '1');
            if (n < args.size()) out += args[n];
            i += 3;
        } else {
            out += pattern[i];
        }
    }
    return out;
}

// "minecraft:pig" as the language names it, under "entity", "item" or "block".
std::string named(const std::string& kind, std::string id, const ComponentContext& context) {
    if (id.find(':') == std::string::npos) id = "minecraft:" + id;
    id.replace(id.find(':'), 1, ".");
    const std::string key = kind + "." + id;
    return context.translate ? context.translate(key) : key;
}

std::string stringAt(const json& object, const char* name) {
    const auto found = object.find(name);
    return found != object.end() && found->is_string() ? found->get<std::string>() : std::string();
}

// HoverEvent.ShowItem and ShowEntity, as the tooltip's text: the chat only draws show_text.
json describedHover(const json& event, const ComponentContext& context) {
    const std::string action = stringAt(event, "action");
    std::string shown;
    if (action == "show_item") {
        const std::string id = stringAt(event, "id");
        if (const auto components = event.find("components"); components != event.end() && components->is_object()) {
            for (const char* name : {"minecraft:custom_name", "custom_name"}) {
                if (const auto custom = components->find(name); custom != components->end()) shown = plain(*custom, context);
            }
        }
        if (shown.empty() && !id.empty()) {
            shown = named("item", id, context);
            if (shown.rfind("item.", 0) == 0) shown = named("block", id, context);
        }
    } else if (action == "show_entity") {
        const std::string type = named("entity", stringAt(event, "id"), context);
        if (const auto name = event.find("name"); name != event.end()) shown = plain(*name, context) + "\n";
        shown += translated(context.translate ? context.translate("gui.entity_tooltip.type") : std::string("Type: %s"), {type});
    } else {
        // show_text: what it shows may name selectors and scores of its own.
        json out = event;
        for (const char* key : {"value", "contents"}) {
            if (const auto found = out.find(key); found != out.end()) *found = resolveComponent(*found, context);
        }
        return out;
    }
    return json{{"action", "show_text"}, {"value", shown}};
}

}  // namespace

std::optional<nlohmann::json> readComponent(const std::string& text) {
    json parsed = json::parse(text, nullptr, /*allow_exceptions=*/false);
    if (!parsed.is_discarded()) return parsed;
    const std::optional<NbtTag> tag = parseSnbt(text);
    if (!tag) return std::nullopt;
    return fromNbt(*tag);
}

nlohmann::json resolveComponent(const nlohmann::json& component, const ComponentContext& context) {
    if (component.is_array()) {
        json out = json::array();
        for (const json& child : component) out.push_back(resolveComponent(child, context));
        return out;
    }
    if (!component.is_object()) return component;
    json out = component;
    const auto text = [&](const std::string& value) { out["text"] = value; };
    if (const auto it = component.find("translate"); it != component.end() && it->is_string()) {
        const std::string key = it->get<std::string>();
        std::string pattern = context.translate ? context.translate(key) : key;
        if (pattern == key && component.contains("fallback") && component["fallback"].is_string()) pattern = component["fallback"].get<std::string>();
        std::vector<std::string> args;
        if (const auto with = component.find("with"); with != component.end() && with->is_array()) {
            for (const json& arg : *with) args.push_back(plain(arg, context));
        }
        out.erase("translate");
        out.erase("with");
        text(translated(pattern, args));
    } else if (const auto selector = component.find("selector"); selector != component.end() && selector->is_string()) {
        const std::string separator = component.contains("separator") ? plain(component["separator"], context) : std::string(", ");
        std::string joined;
        if (context.names) {
            for (const std::string& name : context.names(selector->get<std::string>())) joined += (joined.empty() ? "" : separator) + name;
        }
        out.erase("selector");
        out.erase("separator");
        text(joined);
    } else if (const auto score = component.find("score"); score != component.end() && score->is_object()) {
        const auto field = [&](const char* name) {
            const auto found = score->find(name);
            return found != score->end() && found->is_string() ? found->get<std::string>() : std::string();
        };
        const std::string holder = field("name");
        const std::string objective = field("objective");
        out.erase("score");
        text(context.score ? context.score(holder, objective) : std::string());
    }
    if (const auto hover = out.find("hover_event"); hover != out.end() && hover->is_object()) *hover = describedHover(*hover, context);
    if (const auto extra = out.find("extra"); extra != out.end() && extra->is_array()) *extra = resolveComponent(*extra, context);
    return out;
}

}  // namespace falcon
