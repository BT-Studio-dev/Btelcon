// What a data pack makes of the terrain, without a window: lays the packs over the game's data, makes chunks as the game does
// (terrain, caves, decoration), and draws them beside what the LODs predict for the same columns.
//   falcon_pack_probe <game data> <cache> <out.png> <seed> <size in chunks> <centre chunk x> <centre chunk z> [pack folder or .zip ...]

#include "falcon/world/block_registry.hpp"
#include "falcon/world/chunk.hpp"
#include "falcon/world/data_packs.hpp"
#include "falcon/world/decoration.hpp"
#include "falcon/assets/image.hpp"
#include "falcon/worldgen/lod_surface.hpp"
#include "falcon/worldgen/overworld_generator.hpp"
#include "falcon/worldgen/underground.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <map>
#include <memory>
#include <string>
#include <vector>

namespace {

struct Rgb {
    int r, g, b;
};

// A rough colour of a block, for a map.
Rgb colourOf(const std::string& name) {
    const auto has = [&name](const char* part) { return name.find(part) != std::string::npos; };
    if (has("water")) return {50, 90, 200};
    if (has("lava")) return {230, 110, 30};
    if (has("leaves")) return has("cherry") ? Rgb{220, 150, 180} : Rgb{40, 110, 40};
    if (has("log") || has("wood")) return {100, 75, 45};
    if (has("snow") || has("powder")) return {240, 245, 250};
    if (has("ice")) return {160, 190, 240};
    if (has("grass_block") || has("moss")) return {100, 160, 60};
    if (has("sand")) return has("red") ? Rgb{190, 100, 40} : Rgb{220, 205, 150};
    if (has("terracotta")) return {160, 90, 65};
    if (has("podzol") || has("dirt") || has("mud")) return {120, 90, 60};
    if (has("gravel")) return {140, 135, 130};
    if (has("deepslate") || has("basalt") || has("blackstone")) return {70, 70, 75};
    if (has("calcite") || has("diorite") || has("quartz")) return {215, 215, 210};
    return {125, 125, 125};
}

}  // namespace

int main(int argc, char** argv) {
    using namespace falcon;
    if (argc < 8) {
        std::fputs("usage: falcon_pack_probe <game data> <cache> <out.png> <seed> <size> <cx> <cz> [packs...]\n", stderr);
        return 2;
    }
    const std::filesystem::path vanilla = argv[1], cache = argv[2], out = argv[3];
    const std::int64_t seed = std::strtoll(argv[4], nullptr, 10);
    const int size = std::atoi(argv[5]), cx0 = std::atoi(argv[6]) - size / 2, cz0 = std::atoi(argv[7]) - size / 2;
    std::vector<DataPack> packs;
    for (int i = 8; i < argc; ++i) {
        DataPack pack;
        pack.path = argv[i];
        pack.id = "file/" + pack.path.filename().string();
        pack.name = pack.path.filename().string();
        packs.push_back(pack);
    }
    const std::filesystem::path root = dataRootWithPacks(vanilla, packs, cache);
    std::string error;
    const auto registry = BlockRegistry::loadFromGameData(vanilla, cache, error);
    if (!registry) {
        std::fprintf(stderr, "block registry: %s\n", error.c_str());
        return 1;
    }
    worldgen::GeneratorOptions options;
    if (!worldgen::loadWorldPreset(root, "minecraft:normal", options, error)) {
        std::fprintf(stderr, "world preset: %s\n", error.c_str());
        return 1;
    }
    options.dataPacks = root != vanilla;
    std::unique_ptr<worldgen::OverworldGenerator> made = worldgen::OverworldGenerator::create(root, *registry, seed, error, options);
    if (!made) {
        std::fprintf(stderr, "generator: %s\n", error.c_str());
        return 1;
    }
    const worldgen::Underground underground(*registry, seed);
    const worldgen::OverworldGenerator* self = made.get();
    made->setChunkStage([&underground, self](std::vector<Block>& blocks, int cx, int cz, worldgen::Aquifer& aquifer) { underground.apply(blocks, cx, cz, *self, aquifer); });
    const std::shared_ptr<const worldgen::OverworldGenerator> generator(std::move(made));
    const Decorator decorator(*generator, *registry, seed, root);
    const worldgen::LodSurface lod(generator, {}, {}, seed);

    const int side = size * 16;
    std::vector<unsigned char> image(static_cast<std::size_t>(side * 2 + 8) * static_cast<std::size_t>(side) * 4, 255);
    const auto put = [&](int x, int z, Rgb c, int height, int west) {
        const float shade = std::clamp(0.85f + static_cast<float>(height - 64) / 500.0f + static_cast<float>(height - west) * 0.06f, 0.45f, 1.3f);
        unsigned char* p = &image[(static_cast<std::size_t>(z) * static_cast<std::size_t>(side * 2 + 8) + static_cast<std::size_t>(x)) * 4];
        p[0] = static_cast<unsigned char>(std::min(255.0f, static_cast<float>(c.r) * shade));
        p[1] = static_cast<unsigned char>(std::min(255.0f, static_cast<float>(c.g) * shade));
        p[2] = static_cast<unsigned char>(std::min(255.0f, static_cast<float>(c.b) * shade));
    };
    std::map<std::string, int> biomes;
    long columns = 0, near = 0;
    double errorSum = 0;
    int top = -64;
    const auto start = std::chrono::steady_clock::now();
    for (int cz = 0; cz < size; ++cz) {
        for (int cx = 0; cx < size; ++cx) {
            worldgen::ChunkExtras extras;
            auto chunk = generator->generate(cx0 + cx, cz0 + cz, extras);
            decorator.build(*chunk, cx0 + cx, cz0 + cz);
            decorator.decorate(*chunk, cx0 + cx, cz0 + cz, extras);
            for (int z = 0; z < 16; ++z) {
                int west = 64, lodWest = 64;
                for (int x = 0; x < 16; ++x) {
                    int y = kMaxY - 1;
                    while (y > kMinY && registry->isAir(chunk->at(x, y, z))) --y;
                    const std::string& name = registry->type(chunk->at(x, y, z)).name;
                    put(cx * 16 + x, cz * 16 + z, colourOf(name), y, x == 0 ? y : west);
                    west = y;
                    top = std::max(top, y);
                    const int wx = (cx0 + cx) * 16 + x, wz = (cz0 + cz) * 16 + z;
                    const worldgen::LodColumn c = lod.column(wx, wz, worldgen::LodPredictor::Density);
                    const Rgb lodColour = c.water ? (c.ice ? Rgb{160, 190, 240} : Rgb{50, 90, 200}) : c.tree != 0 ? Rgb{40, 110, 40} : c.topBlock != 0 ? colourOf(registry->type(static_cast<Block>(c.topBlock)).name) : Rgb{c.r, c.g, c.b};
                    put(side + 8 + cx * 16 + x, cz * 16 + z, lodColour, c.height, x == 0 ? c.height : lodWest);
                    lodWest = c.height;
                    // The ground against the ground: trees and plants stand on it on both sides.
                    if (name.find("leaves") == std::string::npos && name.find("log") == std::string::npos) {
                        ++columns;
                        errorSum += std::abs(c.height - y);
                        near += std::abs(c.height - y) <= 2 ? 1 : 0;
                    }
                }
                biomes[std::string(generator->biomeNameAt((cx0 + cx) * 16 + 8, 80, (cz0 + cz) * 16 + z))]++;
            }
        }
    }
    const double seconds = std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
    std::printf("%d chunks in %.1f s, highest block %d\n", size * size, seconds, top);
    std::printf("LOD height against the chunks: mean off by %.2f blocks, %.1f %% within 2 blocks\n", errorSum / std::max(1L, columns), 100.0 * near / std::max(1L, columns));
    std::printf("biomes:");
    for (const auto& [name, count] : biomes) std::printf(" %s(%d)", name.c_str(), count);
    std::printf("\n");
    return writePng(out, side * 2 + 8, side, image.data()) ? 0 : 1;
}
