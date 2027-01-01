#pragma once

// Ids of the game's data ("terralith:overworld/caves") and the files behind them. Everything a data pack adds lives under its
// own namespace, data/<namespace>/..., so no loader may assume data/minecraft.

#include <algorithm>
#include <filesystem>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>
#include <vector>

namespace falcon::worldgen {

// "stone" -> "minecraft:stone"; an id with a namespace stays as it is.
[[nodiscard]] inline std::string fullId(std::string_view id) {
    return id.find(':') == std::string_view::npos ? "minecraft:" + std::string(id) : std::string(id);
}

// <data>/<namespace>/<folder>/<path><extension>. `dataDir` is the folder that holds the namespaces.
[[nodiscard]] inline std::filesystem::path dataFile(const std::filesystem::path& dataDir, std::string_view folder, std::string_view id,
                                                    std::string_view extension = ".json") {
    const std::size_t colon = id.find(':');
    const std::string_view space = colon == std::string_view::npos ? std::string_view("minecraft") : id.substr(0, colon);
    const std::string_view path = colon == std::string_view::npos ? id : id.substr(colon + 1);
    return dataDir / std::string(space) / std::string(folder) / (std::string(path) + std::string(extension));
}

// The same for a file of <data>/<namespace>/worldgen/<kind>/, given <data>/minecraft/worldgen (what the generator carries).
[[nodiscard]] inline std::filesystem::path worldgenFile(const std::filesystem::path& worldgenDir, std::string_view kind, std::string_view id) {
    return dataFile(worldgenDir.parent_path().parent_path(), "worldgen/" + std::string(kind), id);
}

// Every <data>/<namespace>/<folder>/**<extension> as (id, file), in the order of the ids (the game's registries are sorted).
[[nodiscard]] inline std::vector<std::pair<std::string, std::filesystem::path>> dataFiles(const std::filesystem::path& dataDir, std::string_view folder,
                                                                                       std::string_view extension = ".json") {
    namespace fs = std::filesystem;
    std::vector<std::pair<std::string, fs::path>> out;
    std::error_code ec;
    for (fs::directory_iterator space(dataDir, ec), none; !ec && space != none; space.increment(ec)) {
        const fs::path root = space->path() / std::string(folder);
        std::error_code inner;
        for (fs::recursive_directory_iterator it(root, inner), end; !inner && it != end; it.increment(inner)) {
            if (it->path().extension() != std::string(extension) || !it->is_regular_file(inner)) continue;
            std::string path = it->path().lexically_relative(root).generic_string();
            path.resize(path.size() - extension.size());
            out.emplace_back(space->path().filename().string() + ':' + path, it->path());
        }
    }
    std::sort(out.begin(), out.end(), [](const auto& a, const auto& b) { return a.first < b.first; });
    return out;
}

}  // namespace falcon::worldgen
