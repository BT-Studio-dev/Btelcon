// The plants that spread and fruit on random ticks (and take bone meal): pumpkin and melon stems, vines, bamboo, kelp and the other hanging and
// climbing vines, mushrooms. Each rule is the game's own method (26.3), named where it stands.
#include "falcon/world/block_physics.hpp"

#include <algorithm>
#include <cstdlib>
#include <string>

namespace falcon {
namespace {

struct Way {
    const char* name;
    int dx, dz;
};
// (In clockwise order, so that the next one is a quarter turn clockwise and the one before it a quarter turn the other way.)
constexpr Way kWays[4] = {{"north", 0, -1}, {"east", 1, 0}, {"south", 0, 1}, {"west", -1, 0}};

int ageOf(const BlockRegistry& registry, Block b) {
    const std::string_view v = registry.get(b, "age");
    return v.empty() ? 0 : std::atoi(std::string(v).c_str());
}

// A vine-like plant with one growing tip (GrowingPlantHeadBlock): which way it grows, what the tip leaves behind it, and how often.
struct Climber {
    const char* head;
    const char* body;
    int dy;
    bool underWater;
    int chance;  // of 100 a random tick
};
constexpr Climber kClimbers[] = {{"kelp", "kelp_plant", 1, true, 14},
                                 {"weeping_vines", "weeping_vines_plant", -1, false, 10},
                                 {"twisting_vines", "twisting_vines_plant", 1, false, 10},
                                 {"cave_vines", "cave_vines_plant", -1, false, 10}};

const Climber* climberOf(const std::string& name) {
    for (const Climber& c : kClimbers) {
        if (name == c.head) return &c;
    }
    return nullptr;
}

// What a melon or a pumpkin can rest on (#supports_melon_fruit / #supports_pumpkin_fruit: the dirts and farmland).
bool holdsFruit(const std::string& name) {
    return name == "farmland" || name == "dirt" || name == "grass_block" || name == "coarse_dirt" || name == "podzol" || name == "rooted_dirt" || name == "mycelium" ||
           name == "moss_block" || name == "mud";
}

}  // namespace

// CropBlock.getGrowthSpeed: more with wet farmland under and around, halved when the same plant crowds it.
float BlockPhysics::cropGrowthSpeed(int x, int y, int z, int blockIndex) const {
    float speed = 1.0f;
    for (int dx = -1; dx <= 1; ++dx) {
        for (int dz = -1; dz <= 1; ++dz) {
            const Block soil = block(x + dx, y - 1, z + dz);
            float g = 0.0f;
            if (registry_.type(static_cast<int>(registry_.state(soil).block)).name == "farmland") {
                const std::string_view moisture = registry_.get(soil, "moisture");
                g = !moisture.empty() && moisture != "0" ? 3.0f : 1.0f;
            }
            if (dx != 0 || dz != 0) g /= 4.0f;
            speed += g;
        }
    }
    const auto same = [&](int dx, int dz) { return registry_.state(block(x + dx, y, z + dz)).block == blockIndex; };
    const bool rows = same(-1, 0) || same(1, 0), columns = same(0, -1) || same(0, 1), diagonals = same(-1, -1) || same(1, -1) || same(-1, 1) || same(1, 1);
    if ((rows && columns) || diagonals) speed /= 2.0f;
    return speed;
}

bool BlockPhysics::plantRandomTick(int x, int y, int z, Block b) {
    const int index = registry_.state(b).block;
    const std::string& name = registry_.type(index).name;
    const auto nameAt = [&](int px, int py, int pz) -> const std::string& { return registry_.type(static_cast<int>(registry_.state(block(px, py, pz)).block)).name; };
    const auto empty = [&](int px, int py, int pz) { return registry_.isAir(block(px, py, pz)); };
    const auto light = [&](int px, int py, int pz) {
        int sky = 0, lamp = 0;
        if (host_.light) host_.light(px, py, pz, sky, lamp);
        else sky = 15;
        return std::max(sky, lamp);
    };
    const auto put = [&](int px, int py, int pz, Block value) {
        if (host_.setBlock) host_.setBlock(px, py, pz, value);
    };

    if (name == "melon_stem" || name == "pumpkin_stem") {  // StemBlock.randomTick
        if (light(x, y, z) < 9) return true;
        if (nextInt(static_cast<int>(25.0f / cropGrowthSpeed(x, y, z, index)) + 1) != 0) return true;
        const int age = ageOf(registry_, b);
        if (age < 7) {
            put(x, y, z, registry_.with(b, "age", std::to_string(age + 1)));
            return true;
        }
        const Way& way = kWays[nextInt(4)];
        const int fx = x + way.dx, fz = z + way.dz;
        if (!empty(fx, y, fz) || !holdsFruit(nameAt(fx, y - 1, fz))) return true;
        const std::string fruitName = name.substr(0, name.size() - 5);  // ("melon_stem" -> "melon")
        const auto fruit = registry_.find(fruitName), attached = registry_.find("attached_" + name);
        if (!fruit || !attached) return true;
        put(fx, y, fz, *fruit);
        put(x, y, z, registry_.with(*attached, "facing", way.name));
        return true;
    }
    if (name == "vine") {
        vineRandomTick(x, y, z, b);
        return true;
    }
    if (name == "bamboo_sapling") {  // BambooSaplingBlock.randomTick
        if (nextInt(3) == 0 && empty(x, y + 1, z) && light(x, y + 1, z) >= 9) growBambooShoot(x, y, z);
        return true;
    }
    if (name == "bamboo") {  // BambooStalkBlock.randomTick: a stalk of stage 1 has stopped
        if (registry_.get(b, "stage") != "0" || nextInt(3) != 0 || !empty(x, y + 1, z) || light(x, y + 1, z) < 9) return true;
        int below = 0;
        while (below < 16 && nameAt(x, y - below - 1, z) == "bamboo") ++below;
        if (below + 1 < 16) growBamboo(x, y, z, b, below + 1);
        return true;
    }
    if (const Climber* climber = climberOf(name)) {  // GrowingPlantHeadBlock.randomTick
        if (ageOf(registry_, b) < 25 && nextInt(100) < climber->chance) growClimber(x, y, z, b);
        return true;
    }
    if (name == "brown_mushroom" || name == "red_mushroom") {  // MushroomBlock.randomTick: it spreads, up to five about
        if (nextInt(25) != 0) return true;
        int room = 5;
        for (int dx = -4; dx <= 4; ++dx) {
            for (int dy = -1; dy <= 1; ++dy) {
                for (int dz = -4; dz <= 4; ++dz) {
                    if (registry_.state(block(x + dx, y + dy, z + dz)).block == index && --room <= 0) return true;
                }
            }
        }
        const auto survives = [&](int px, int py, int pz) {  // MushroomBlock.canSurvive
            const std::string& floor = nameAt(px, py - 1, pz);
            if (floor == "mycelium" || floor == "podzol" || floor == "crimson_nylium" || floor == "warped_nylium") return true;
            return light(px, py, pz) < 13 && registry_.state(block(px, py - 1, pz)).has(kStateOpaqueCube);
        };
        int ox = x, oy = y, oz = z, tx = 0, ty = 0, tz = 0;
        const auto step = [&] {
            tx = ox + nextInt(3) - 1;
            const int up = nextInt(2);
            ty = oy + up - nextInt(2);
            tz = oz + nextInt(3) - 1;
        };
        step();
        for (int i = 0; i < 4; ++i) {
            if (empty(tx, ty, tz) && survives(tx, ty, tz)) {
                ox = tx;
                oy = ty;
                oz = tz;
            }
            step();
        }
        if (empty(tx, ty, tz) && survives(tx, ty, tz)) put(tx, ty, tz, registry_.defaultState(index));
        return true;
    }
    return otherRandomTick(x, y, z, b);
}

// VineBlock.randomTick: one tick in four it picks a direction, and grows onto a wall, round a corner, up, or hangs down.
void BlockPhysics::vineRandomTick(int x, int y, int z, Block b) {
    if (!spreadVines_ || nextInt(4) != 0) return;
    const int index = registry_.state(b).block;
    const Block bare = registry_.defaultState(index);
    const auto has = [&](Block at, const char* face) { return registry_.get(at, face) == "true"; };
    const auto holds = [&](int px, int py, int pz) {  // isAcceptableNeighbour: a full face to cling to
        const StateInfo& s = registry_.state(block(px, py, pz));
        return s.has(kStateOpaqueCube) || s.has(kStateFullCollision);
    };
    const auto empty = [&](int px, int py, int pz) { return registry_.isAir(block(px, py, pz)); };
    const auto put = [&](int px, int py, int pz, Block value) {
        if (host_.setBlock) host_.setBlock(px, py, pz, value);
    };
    const auto room = [&] {  // canSpread: no more than four vines in the nine by three by nine about it
        int count = 0;
        for (int dx = -4; dx <= 4; ++dx) {
            for (int dy = -1; dy <= 1; ++dy) {
                for (int dz = -4; dz <= 4; ++dz) {
                    if (registry_.state(block(x + dx, y + dy, z + dz)).block == index && ++count > 4) return false;
                }
            }
        }
        return true;
    };

    const int direction = nextInt(6);  // 0..3 a wall (kWays), 4 up, 5 down
    if (direction < 4 && !has(b, kWays[direction].name)) {
        if (!room()) return;
        const Way& way = kWays[direction];
        const int sx = x + way.dx, sz = z + way.dz;
        if (!empty(sx, y, sz)) {
            if (holds(sx, y, sz)) put(x, y, z, registry_.with(b, way.name, "true"));
            return;
        }
        const Way& cw = kWays[(direction + 1) % 4];
        const Way& ccw = kWays[(direction + 3) % 4];
        const Way& back = kWays[(direction + 2) % 4];
        const bool onCw = has(b, cw.name), onCcw = has(b, ccw.name);
        if (onCw && holds(sx + cw.dx, y, sz + cw.dz)) put(sx, y, sz, registry_.with(bare, cw.name, "true"));
        else if (onCcw && holds(sx + ccw.dx, y, sz + ccw.dz)) put(sx, y, sz, registry_.with(bare, ccw.name, "true"));
        else if (onCw && empty(sx + cw.dx, y, sz + cw.dz) && holds(x + cw.dx, y, z + cw.dz)) put(sx + cw.dx, y, sz + cw.dz, registry_.with(bare, back.name, "true"));
        else if (onCcw && empty(sx + ccw.dx, y, sz + ccw.dz) && holds(x + ccw.dx, y, z + ccw.dz)) put(sx + ccw.dx, y, sz + ccw.dz, registry_.with(bare, back.name, "true"));
        else if (nextInt(20) == 0 && holds(sx, y + 1, sz)) put(sx, y, sz, registry_.with(bare, "up", "true"));
        return;
    }
    if (direction == 4) {
        if (holds(x, y + 1, z)) {
            put(x, y, z, registry_.with(b, "up", "true"));
            return;
        }
        if (empty(x, y + 1, z)) {
            if (!room()) return;
            Block above = b;
            for (const Way& way : kWays) {
                if (nextInt(2) == 0 || !holds(x + way.dx, y + 1, z + way.dz)) above = registry_.with(above, way.name, "false");
            }
            if (std::any_of(std::begin(kWays), std::end(kWays), [&](const Way& way) { return has(above, way.name); })) put(x, y + 1, z, above);
            return;
        }
    }
    const Block under = block(x, y - 1, z);
    if (!registry_.isAir(under) && registry_.state(under).block != index) return;
    const Block from = registry_.isAir(under) ? bare : under;
    Block next = from;
    for (const Way& way : kWays) {  // copyRandomFaces
        if (nextInt(2) == 0 && has(b, way.name)) next = registry_.with(next, way.name, "true");
    }
    if (next != from && std::any_of(std::begin(kWays), std::end(kWays), [&](const Way& way) { return has(next, way.name); })) put(x, y - 1, z, next);
}

// BambooSaplingBlock.growBamboo: the shoot becomes the foot of a stalk with a leafy joint on it.
void BlockPhysics::growBambooShoot(int x, int y, int z) {
    const auto bamboo = registry_.find("bamboo");
    if (!bamboo || !host_.setBlock) return;
    host_.setBlock(x, y + 1, z, registry_.with(*bamboo, "leaves", "small"));
    host_.setBlock(x, y, z, *bamboo);
}

// BambooStalkBlock.growBamboo: one more joint on a stalk `height` joints tall, moving the leaves up with the tip.
void BlockPhysics::growBamboo(int x, int y, int z, Block b, int height) {
    if (!host_.setBlock) return;
    const int index = registry_.state(b).block;
    const Block below = block(x, y - 1, z), lower = block(x, y - 2, z);
    const bool belowIs = registry_.state(below).block == index, lowerIs = registry_.state(lower).block == index;
    const char* leaves = "none";
    if (height >= 1) {
        if (!belowIs || registry_.get(below, "leaves") == "none") {
            leaves = "small";
        } else {
            leaves = "large";
            if (lowerIs) {
                host_.setBlock(x, y - 1, z, registry_.with(below, "leaves", "small"));
                host_.setBlock(x, y - 2, z, registry_.with(lower, "leaves", "none"));
            }
        }
    }
    const bool thick = registry_.get(b, "age") == "1" || lowerIs;
    const bool last = (height >= 11 && nextInt(4) == 0) || height == 15;
    Block next = registry_.with(registry_.defaultState(index), "leaves", leaves);
    next = registry_.with(next, "age", thick ? "1" : "0");
    next = registry_.with(next, "stage", last ? "1" : "0");
    host_.setBlock(x, y + 1, z, next);
}

// GrowingPlantHeadBlock: the tip moves a block on, a year older, and leaves a length of stem where it was. False when there is no room.
bool BlockPhysics::growClimber(int x, int y, int z, Block b) {
    const int index = registry_.state(b).block;
    const Climber* climber = climberOf(registry_.type(index).name);
    if (climber == nullptr || !host_.setBlock) return false;
    const Block target = block(x, y + climber->dy, z);
    const bool open = climber->underWater ? registry_.type(static_cast<int>(registry_.state(target).block)).name == "water" && registry_.state(target).fluidLevel == 0
                                          : registry_.isAir(target);
    const auto body = registry_.find(climber->body);
    if (!open || !body) return false;
    Block head = registry_.with(b, "age", std::to_string(std::min(25, ageOf(registry_, b) + 1)));
    Block left = *body;
    if (const std::string_view berries = registry_.get(b, "berries"); !berries.empty()) {  // CaveVinesBlock: a new tip has berries one time in nine
        left = registry_.with(left, "berries", berries);
        head = registry_.with(head, "berries", nextInt(100) < 11 ? "true" : "false");
    }
    host_.setBlock(x, y + climber->dy, z, head);
    host_.setBlock(x, y, z, left);
    return true;
}

}  // namespace falcon
