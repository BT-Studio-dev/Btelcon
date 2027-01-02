#pragma once

// What each biome spawns: its environment attribute `minecraft:gameplay/natural_mob_spawns` in data/minecraft/worldgen/biome/*.json, the
// lists NaturalSpawner draws from, by MobCategory.

#include <array>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <memory>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace falcon {

enum class SpawnCategory : std::uint8_t { Monster, Creature, Ambient, Axolotls, UndergroundWater, Water, WaterAmbient, Count };

inline constexpr std::size_t kSpawnCategories = static_cast<std::size_t>(SpawnCategory::Count);

struct SpawnChoice {
    std::string id;  // without the namespace
    int weight = 1;
    int minGroup = 1, maxGroup = 1;
};

class SpawnTables {
public:
    using Lists = std::array<std::vector<SpawnChoice>, kSpawnCategories>;

    // Null when the folder has no biome that says what spawns in it.
    [[nodiscard]] static std::shared_ptr<const SpawnTables> load(const std::filesystem::path& biomeDir);
    // The list of a biome ("minecraft:plains"); null for a biome that is not there.
    [[nodiscard]] const std::vector<SpawnChoice>* list(const std::string& biome, SpawnCategory category) const;

private:
    std::unordered_map<std::string, Lists> biomes_;
};

// The MobCategory of a species, for its cap.
[[nodiscard]] SpawnCategory spawnCategoryOf(std::string_view species);

}  // namespace falcon
