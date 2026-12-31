// Made by AI
#include "accursed/building/building.hpp"
#include "caves.hpp"
#include "climate.hpp"
#include "ground.hpp"
#include "land.hpp"
#include "makers.hpp"
#include "rares.hpp"
#include "volcano.hpp"

#include <algorithm>
#include <array>
#include <charconv>
#include <cmath>
#include <cstdint>
#include <limits>
#include <mutex>
#include <optional>
#include <set>
#include <sstream>
#include <utility>
#include <vector>

#include "accursed/commands/commands.hpp"
#include "accursed/kernel/kernel.hpp"
#include "accursed/project/project.hpp"
#include "accursed/world/world_module.hpp"

namespace accursed {

namespace {

constexpr int waterLooks = 6;   // meters between the places where a building looks for water
constexpr int bedThick = 6, bankThick = 10; // blocks under a sea or river, and beside it, that no cave opens
constexpr int freeStart = 3; // blocks around 0, 0 where nothing grows, because players usually start there

// As it is in the files.
struct BiomeData {
    std::string name, scene, surface, under, climate, pond;
    std::vector<std::string> groups;
    LandShape land;
    double pondShare = 0.2;
    int pondDepth = 1;
    std::string file;
    int line = 0;
};
struct WaterData {
    WaterKind kind;
    std::string scene;
    std::vector<std::string> biomes, beaches;
    std::string file;
    int line = 0;
};
// What all oceans and rivers of a scene have in common.
struct WatersData {
    WaterRules rules;
    std::string fluid, ice, file;
    int line = 0;
};
struct VolcanoData {
    VolcanoKind kind;
    std::string biome, lava, wall;
    std::string file;
    int line = 0;
};
// A [rare], see rares.hpp. The biome still has to be found.
struct RareData {
    RareKind kind;
    std::string biome;
    std::string file;
    int line = 0;
};
// How plants stand together, and where they like to be.
struct Habits {
    double clumps = 0, clearings = 0.35; // meters from one group to the next, or 0 for evenly, and how much of the land stays free
    bool inClearings = false;            // the other way around, so only where others with the same clumps are not
    int apart = 0;                       // meters that are always free between two of them, along the grid
    double together = 0;                 // meters that one kind out of a pool goes on, before it is another one's turn
    bool turns = false;                  // each stands there another way around
    int steepest = 0;                    // meters that the ground can go up or down next to it, or 0 for any
    int nearPond = 0;                    // meters to a pond at most, or 0 for anywhere
    double coldest = -1000, hottest = 100000; // degrees
    int waterFrom = 0, waterTo = 0;      // meters of water above it, or 0 for on land and anywhere in the water
    int since = 0, until = 1000000;      // versions of the landscape that have it
};
struct GrowthData {
    std::string name, scene, block, structure, on;
    std::vector<std::string> pool;
    std::vector<std::string> forms; // of everything in the pool: what comes after its name, or 'usual' // names of structures, for [structures]. Those of a [plant] can also be blocks
    bool plant = false;
    std::vector<std::string> biomes;
    int every = 8;
    double chance = 1;
    int sink = 0;
    std::optional<int> height; // [structures]: of its lowest layer, wherever the ground is
    Habits habits;
    std::optional<Vec3> at; // one, at this place
    bool ground = true;     // whether the height of at is measured from the ground
    std::string file;
    int line = 0;
};

// An [ore]: lumps of a block inside another one.
struct OreData {
    std::string name, scene, block, heart, sign;
    std::vector<std::string> in;
    int every = 12;     // blocks from one place where there can be some to the next
    double chance = 0.5, size = 2, thick = 2, signDepth = 20;
    double from = 0, to = 10000; // meters below the surface
    std::string file;
    int line = 0;
};
// A [rocks] and a [deposit], see ground.hpp. The blocks and biomes still have to be found.
struct RocksData {
    std::string scene;
    Rocks rocks;
    std::vector<std::string> pool, biomes;
    std::string file;
    int line = 0;
};
struct DepositData {
    std::string scene;
    Deposit deposit;
    std::string block;
    std::vector<std::string> in, over, biomes;
    std::string file;
    int line = 0;
};

// A [hollow] and a [cave], see caves.hpp.
struct HollowData {
    std::string scene;
    Hollow hollow;
};
struct CaveData {
    std::string scene;
    Cave cave; // without its blocks and biomes
    std::string floor, walls, ceiling, pond;
    std::vector<std::string> biomes, grows, hangs, big;
    std::string file;
    int line = 0;
};

// A [building] or [dungeon].
struct MakerData {
    std::string scene;
    Maker maker; // without its blocks
    std::vector<std::string> walls, treasure, furniture, themes, houses, middle, beside, laterMiddle;
    std::string floor, roof, lamp, window, stairs, roofStairs, ridge, corner, foundation, door, secretDoor, torch, sign, pillar, road, inside, beams, bed;
    std::vector<std::string> called, after; // together the name of each one
    std::string file;
    int line = 0;
};

// A [room], see rooms.hpp. Each piece is text such as 'desk < chair'.
struct RoomData {
    std::string scene;
    RoomTheme theme; // without its blocks
    std::vector<std::string> furniture, middle, around, onWalls, ceiling, scattered, treasure;
    std::string floor, pillar, bars;
    std::string file;
    int line = 0;
};

// The same, for one landscape, with the numbers of its blocks.
// Quarter turns of a place around the middle.
std::pair<int, int> turnedPlace(int x, int z, int quarters) {
    for (int i = 0; i < quarters; ++i) x = std::exchange(z, -x);
    return {x, z};
}
struct Growth {
    struct Piece {
        int y = 0;
        BlockId block = air;
        BlockTurn turn;
        Panels panels{};
    };
    using Columns = std::map<std::pair<int, int>, std::vector<Piece>>;
    // One out of a pool. Many plants can use the same.
    struct Choice {
        struct Form {
            std::shared_ptr<const Columns> columns;
            bool turns = false; // it can stand there turned around
        };
        std::vector<Form> forms; // any of them, such as a young and an old one
    };
    bool plant = false;
    std::uint32_t number = 0; // decides where it grows, together with the seed
    Habits habits;
    Columns columns; // by x and z from its middle
    int reach = 0;
    std::vector<std::size_t> biomes; // empty for all of them
    BlockId on = air;                // or air for any
    int every = 8, sink = 0;
    double chance = 1;
    std::optional<Vec3> at;
    bool ground = true;
    std::vector<Choice> choices; // a plant from a pool has these instead
    std::optional<Maker> maker;      // then it is another one everywhere, instead of the columns
    std::vector<std::string> called, after;
    std::string name;
};

// Structures in a randomized rotation, each on a crossing of a grid over the whole world.
struct Pool {
    std::vector<Growth> choices; // only how they look
    int reach = 0;               // of the widest one
    std::vector<std::size_t> biomes;
    BlockId on = air;
    int every = 200, sink = 0;
    double chance = 0.5;
    std::optional<int> height; // of the lowest layer, instead of the ground
    int since = 0;             // the version of the landscape that has them
};

// Another landscape, with more on it.
class Grown final : public Landscape {
public:
    // Where it gets cold enough for snow on the ground.
    struct Snow {
        BlockId block = air;
        double below = -2; // degrees
    };
    Grown(std::shared_ptr<const Landscape> base, const LandscapeSettings& settings, std::shared_ptr<const Land> land, std::shared_ptr<const Climate> climate, std::vector<Growth> growths, std::vector<Pool> pools, Ground ground, std::unique_ptr<const Caves> caves, std::shared_ptr<const Volcanoes> volcanoes, std::shared_ptr<const Rares> rares, Snow snow, int above, Substances substances)
        : base_(std::move(base)), s_(settings), land_(std::move(land)), biomes_(land_->biomes()), climate_(std::move(climate)), growths_(std::move(growths)), pools_(std::move(pools)), ground_(std::move(ground)), caves_(std::move(caves)), volcanoes_(std::move(volcanoes)), rares_(std::move(rares)), snow_(snow), above_(above), substances_(std::move(substances)) {
        turned_ = hasTurned(); // asked for every column, and there can be thousands of pieces
        const auto isThin = [&](const Growth& one) {
            const auto now = [&](const Maker& maker) { return maker.thinSince > 0 && maker.thinSince <= s_.version; };
            return one.maker && (now(*one.maker) || std::any_of(one.maker->houses.begin(), one.maker->houses.end(), now));
        };
        thin_ = std::any_of(growths_.begin(), growths_.end(), isThin) || std::any_of(pools_.begin(), pools_.end(), [&](const Pool& pool) { return std::any_of(pool.choices.begin(), pool.choices.end(), isThin); });
        ponds_ = std::any_of(biomes_.begin(), biomes_.end(), [](const Biome& biome) { return biome.pond != air; });
    }

    int surface(int x, int z) const override { return land_->surface(x, z); }
    int lowest() const override { return base_->lowest(); }
    int top(int x, int z) const override { return surface(x, z) + std::max(land_->water(x, z), 0); }
    int highest() const override { return land_->highest() + above_; }

    bool anyTurned() const override { return turned_; }
    [[nodiscard]] bool hasTurned() const {
        const auto anyIn = [](const auto& columns) {
            return std::any_of(columns.begin(), columns.end(), [](const auto& column) {
                return std::any_of(column.second.begin(), column.second.end(), [](const Growth::Piece& piece) { return piece.turn != BlockTurn{}; });
            });
        };
        const auto turned = [&](const Growth& one) { return one.maker || anyIn(one.columns) || std::any_of(one.choices.begin(), one.choices.end(), [&](const Growth::Choice& choice) { return std::any_of(choice.forms.begin(), choice.forms.end(), [&](const auto& form) { return anyIn(*form.columns); }); }); };
        return base_->anyTurned() || std::any_of(growths_.begin(), growths_.end(), turned) ||
               std::any_of(pools_.begin(), pools_.end(), [&](const Pool& pool) { return std::any_of(pool.choices.begin(), pool.choices.end(), turned); });
    }
    bool anyPanels() const override { return thin_; }
    void panels(int x, int z, int lowY, std::span<Panels, chunkSize> panels) const override {
        if (!thin_) return;
        grow(x, z, [&](const Growth::Piece& piece, int y) {
            if (y >= lowY && y < lowY + chunkSize) panels[static_cast<std::size_t>(y - lowY)] = piece.panels;
        });
    }
    void turns(int x, int z, int lowY, std::span<BlockTurn, chunkSize> turns) const override {
        base_->turns(x, z, lowY, turns);
        grow(x, z, [&](const Growth::Piece& piece, int y) {
            if (y >= lowY && y < lowY + chunkSize) turns[static_cast<std::size_t>(y - lowY)] = piece.turn;
        });
    }

    [[nodiscard]] std::string biomeName(int x, int z) const { return biomes_.empty() ? "" : biomes_[biomeAt(x, z)].name; }
    [[nodiscard]] const Ground& ground() const { return ground_; }
    // The [cave] that a place belongs to, or null above the ground and where there is none.
    [[nodiscard]] const Cave* caveAt(const BlockPlace& at) const {
        if (at.y >= surface(at.x, at.z) - 1) return nullptr;
        const std::size_t number = caves_->caveAt(at.x, at.y, at.z);
        return number == Caves::none ? nullptr : &caves_->cave(number);
    }
    // Whether a place has this name: of its biome, its climate, or a group of either.
    [[nodiscard]] bool isIn(const BlockPlace& at, const std::string& name) const {
        const auto named = [&](const auto& one) { return one.name == name || std::find(one.groups.begin(), one.groups.end(), name) != one.groups.end(); };
        if (!biomes_.empty()) {
            const Biome& biome = biomes_[biomeAt(at.x, at.z)];
            if (named(biome) || (biome.climate && climateNames[*biome.climate] == name)) return true;
        }
        const Cave* cave = caveAt(at);
        return cave && named(*cave);
    }
    // The building or dungeon that has something of its own at this place, or empty.
    [[nodiscard]] std::string insideOf(const BlockPlace& at) const {
        std::string name;
        for (std::size_t i = 0; i < pools_.size() && name.empty(); ++i) {
            const auto found = crossing(pools_[i], 900001 + 2 * static_cast<std::uint32_t>(i), at.x, at.z);
            if (!found.one || !found.one->maker) continue;
            const auto made = madeAt(*found.one, 900001 + 2 * static_cast<std::uint32_t>(i), found.x, found.z);
            const auto column = made->find({at.x, at.z});
            if (column != made->end() && column->second.contains(at.y)) name = found.one->name;
        }
        return name;
    }
    // The name of the building, dungeon or village around this place, which can be in the ground below or above, or empty.
    [[nodiscard]] std::string placeName(int x, int z) const {
        for (std::size_t i = 0; i < pools_.size(); ++i) {
            const std::uint32_t what = 900001 + 2 * static_cast<std::uint32_t>(i);
            const auto found = crossing(pools_[i], what, x, z);
            if (found.one && !found.one->called.empty() && madeAt(*found.one, what, found.x, found.z)->contains({x, z})) return nameOf(*found.one, what, found.x, found.z);
        }
        return "";
    }
    [[nodiscard]] std::vector<Settlement> settlements(const BlockPlace& at, int within, const std::vector<std::string>& kinds) const {
        std::vector<Settlement> all;
        const auto far = [&](const Settlement& one) { return std::max(std::abs(one.middle.x - at.x), std::abs(one.middle.z - at.z)); };
        for (std::size_t i = 0; i < pools_.size(); ++i) {
            const Pool& pool = pools_[i];
            const std::uint32_t what = 900001 + 2 * static_cast<std::uint32_t>(i);
            for (int cx = cellOf(at.x - within, pool.every); cx <= cellOf(at.x + within, pool.every); ++cx) {
                for (int cz = s_.flat ? 0 : cellOf(at.z - within, pool.every); cz <= (s_.flat ? 0 : cellOf(at.z + within, pool.every)); ++cz) {
                    const auto found = crossing(pool, what, cx * pool.every, cz * pool.every);
                    if (!found.one || (!kinds.empty() && std::find(kinds.begin(), kinds.end(), found.one->name) == kinds.end())) continue;
                    Settlement one{.kind = found.one->name, .name = found.one->called.empty() ? "" : nameOf(*found.one, what, found.x, found.z), .middle = {found.x, surface(found.x, found.z), found.z},
                                   .seed = static_cast<std::uint32_t>(chance(s_.seed, found.x, found.z, what + 610000) * 4e9), .version = s_.versionAt(found.x, found.z)};
                    one.low = pool.height.value_or(one.middle.y - pool.sink);
                    if (far(one) <= within) all.push_back(std::move(one));
                }
            }
        }
        std::stable_sort(all.begin(), all.end(), [&](const Settlement& a, const Settlement& b) { return far(a) < far(b); });
        return all;
    }
    [[nodiscard]] std::vector<std::pair<BlockId, BlockPlace>> furniture(const Settlement& of, const std::vector<BlockId>& blocks) const {
        std::vector<std::pair<BlockId, BlockPlace>> all;
        for (std::size_t i = 0; i < pools_.size(); ++i) {
            const std::uint32_t what = 900001 + 2 * static_cast<std::uint32_t>(i);
            const auto found = crossing(pools_[i], what, of.middle.x, of.middle.z);
            if (!found.one || !found.one->maker || found.one->name != of.kind || found.x != of.middle.x || found.z != of.middle.z) continue;
            for (const auto& [column, pieces] : *madeAt(*found.one, what, found.x, found.z)) {
                for (const auto& [y, one] : pieces) {
                    if (std::find(blocks.begin(), blocks.end(), one.block) != blocks.end()) all.push_back({one.block, {column.first, y, column.second}});
                }
            }
        }
        return all;
    }
    [[nodiscard]] const Volcanoes& volcanoes() const { return *volcanoes_; }
    // The same building with the rock below this place, and the wood of the trees around it.
    [[nodiscard]] Maker local(const Maker& maker, int x, int z) const {
        std::set<std::string> groups(maker.local.begin(), maker.local.end());
        for (const auto& house : maker.houses) groups.insert(house.local.begin(), house.local.end());
        if (groups.empty()) return maker;
        std::map<std::string, std::string> here;
        const std::size_t biome = biomes_.empty() ? 0 : land_->biome(x, z);
        Ground::Regions known;
        for (const auto& layer : ground_.layers(x, z, surface(x, z), biome, known)) {
            const auto found = substances_.blocks.find(layer.block);
            if (found != substances_.blocks.end() && groups.contains(found->second.group)) here.emplace(found->second.group, found->second.material);
        }
        std::uint32_t number = 0;
        for (const auto& group : groups) {
            ++number;
            if (here.contains(group) || biome >= substances_.plants.size()) continue;
            const auto found = substances_.plants[biome].find(group);
            if (found == substances_.plants[biome].end()) continue;
            double all = 0;
            for (const auto& [material, share] : found->second) all += share;
            double rolled = chance(s_.seed, x, z, 990000 + number) * all;
            for (const auto& [material, share] : found->second) {
                here[group] = material;
                if ((rolled -= share) < 0) break;
            }
        }
        return inLocal(maker, substances_, here);
    }
    // Whether a structure has anything in this column.
    [[nodiscard]] bool built(int x, int z) const {
        bool found = false;
        const auto see = [&](const Growth::Piece&, int) { found = true; };
        for (std::size_t i = 0; i < growths_.size() && !found; ++i) {
            if (!growths_[i].plant) grow(growths_[i], growths_[i].number, x, z, see);
        }
        for (std::size_t i = 0; i < pools_.size() && !found; ++i) fromPool(pools_[i], 900001 + 2 * static_cast<std::uint32_t>(i), x, z, see);
        return found;
    }

    void column(int x, int z, int lowY, std::span<BlockId, chunkSize> blocks) const override {
        const auto tile = tileAt(x, z);
        const std::size_t slot = Tile::slot(x, z);
        const int top = tile->tops[slot];
        if (land_->shaped() || !caves_->empty()) {
            // The ground is somewhere else, or has other caves, than the landscape itself would make.
            for (int i = 0; i < chunkSize; ++i) {
                const int y = lowY + i;
                if (y < lowest() || y >= top) continue;
                const bool core = y > lowest() && y <= lowest() + s_.coreDepth;
                if (!core && caves_->empty() && base_->hollow({x, y, z}, top)) continue;
                blocks[static_cast<std::size_t>(i)] = core ? s_.core : y == top - 1 ? s_.surface : y >= top - 1 - s_.topsoil ? s_.under : s_.deep;
            }
        } else base_->column(x, z, lowY, blocks);
        if (!biomes_.empty()) {
            const Biome& biome = biomes_[tile->biomes[slot]];
            for (int i = 0; i < chunkSize; ++i) {
                BlockId& block = blocks[static_cast<std::size_t>(i)];
                if (block == air) continue;
                const int y = lowY + i;
                if (y == top - 1 && biome.surface != air) block = biome.surface;
                else if (y < top - 1 && y >= top - 1 - s_.topsoil && biome.under != air) block = biome.under;
            }
        }
        const int water = tile->water[slot];
        if (snow_.block != air && water <= 0 && isSnowy(x, z, top, tile->biomes[slot]) && top - 1 >= lowY && top - 1 < lowY + chunkSize && blocks[static_cast<std::size_t>(top - 1 - lowY)] != air) blocks[static_cast<std::size_t>(top - 1 - lowY)] = snow_.block;
        if (const auto& layers = tile->layers[slot]; !layers.empty()) {
            for (int i = 0; i < chunkSize; ++i) {
                BlockId& block = blocks[static_cast<std::size_t>(i)];
                if (block == s_.deep && lowY + i < top) block = Ground::rockAt(layers, lowY + i, block);
            }
        }
        std::array<BlockId, chunkSize> rock{};
        std::copy(blocks.begin(), blocks.end(), rock.begin());
        for (const auto& patch : tile->patches[slot]) ground_.put(patch, lowY, blocks);
        for (const auto& lump : tile->lumps[slot]) ground_.put(lump, x, z, top, lowY, blocks);
        if (ponds_ && lowY < top && lowY + chunkSize > top - 8 && isPond(x, z)) {
            const Biome& biome = biomes_[tile->biomes[slot]];
            for (int y = std::max(top - biome.pondDepth, lowY); y < std::min(top, lowY + chunkSize); ++y) blocks[static_cast<std::size_t>(y - lowY)] = biome.pond;
        }
        if (!caves_->empty() && lowY < top) {
            std::array<BlockId, chunkSize> whole{};
            if (water != 0) std::copy(blocks.begin(), blocks.end(), whole.begin());
            caves_->dig(x, z, lowY, blocks);
            caves_->dress(x, z, top, lowY, rock, blocks);
            // No cave opens into a sea or a river, because that would run empty.
            const int closed = water > 0 ? top - bedThick : water < 0 ? land_->waters().rules().level - bankThick : top;
            for (int y = std::max(closed, lowY); y < std::min(top, lowY + chunkSize); ++y) blocks[static_cast<std::size_t>(y - lowY)] = whole[static_cast<std::size_t>(y - lowY)];
        }
        if (water > 0 && lowY < top + water && lowY + chunkSize > top) {
            const WaterRules& rules = land_->waters().rules();
            const bool frozen = rules.ice != air && climate_->temperature({x, rules.level, z}) + 5 * (softly(s_.seed, 4202, x / 9.0, z / 9.0) - 0.5) < rules.freezes;
            for (int y = std::max(top, lowY); y < std::min(rules.level, lowY + chunkSize); ++y) blocks[static_cast<std::size_t>(y - lowY)] = frozen && y == rules.level - 1 ? rules.ice : rules.fluid;
        }
        if (!volcanoes_->empty() && lowY < top) fillCrater(x, z, top, lowY, blocks);
        grow(x, z, [&](const Growth::Piece& piece, int y) {
            if (y >= lowY && y < lowY + chunkSize) blocks[static_cast<std::size_t>(y - lowY)] = piece.block;
        });
    }

private:
    [[nodiscard]] std::size_t biomeAt(int x, int z) const { return land_->biome(x, z); }

    // The lake in a crater, with rock around it that no cave cuts into, and the way down from there to the core.
    void fillCrater(int x, int z, int top, int lowY, std::span<BlockId, chunkSize> blocks) const {
        const auto here = volcanoes_->at(x, z);
        if (!here || !here->inCrater()) return;
        const VolcanoKind& kind = *here->one.kind;
        const int bottom = here->one.floor - kind.lavaDepth, low = lowest() + s_.coreDepth;
        for (int y = std::max(lowY, low + 1); y < std::min(top, lowY + chunkSize); ++y) {
            BlockId& block = blocks[static_cast<std::size_t>(y - lowY)];
            if ((here->lake() && y >= bottom && y < here->one.floor) || (here->away <= kind.pipe && y < bottom)) block = kind.lava;
            else if (y >= bottom - 2 || here->away <= kind.pipe + 2) block = kind.wall;
        }
    }

    // Only where it is not cold everywhere: cold biomes have the ground that they ask for.
    [[nodiscard]] bool isSnowy(int x, int z, int top, std::size_t biome) const {
        if (!biomes_.empty() && biomes_[biome].climate == std::size_t{0}) return false;
        return climate_->temperature({x, top, z}) + 5 * (softly(s_.seed, 4201, x / 7.0, z / 7.0) - 0.5) < snow_.below;
    }

    // A fluid lies in the ground where that is level, with ground on all sides, so that it has nowhere to go.
    [[nodiscard]] bool isPond(int x, int z) const {
        const auto could = [&](int ax, int az, int top) {
            const Biome& biome = biomes_[biomeAt(ax, az)];
            if (biome.pond == air || land_->water(ax, az) != 0 || surface(ax, az) != top || (std::abs(ax) <= freeStart + 2 && std::abs(az) <= freeStart + 2)) return false;
            return softly(s_.seed, 4101, ax / 11.0, az / 11.0) >= softlyAbove(biome.pondShare);
        };
        const int top = surface(x, z);
        if (!ponds_ || !could(x, z, top)) return false;
        const int deep = biomes_[biomeAt(x, z)].pondDepth;
        for (const auto& [dx, dz] : {std::pair{1, 0}, {-1, 0}, {0, 1}, {0, -1}}) {
            if (s_.flat && dz != 0) continue;
            if (surface(x + dx, z + dz) < top) return false;
            for (int y = top - deep; caves_->anyOpen() && y < top; ++y) {
                if (caves_->hollow(x + dx, y, z + dz)) return false;
            }
        }
        for (int y = top - deep - 1; caves_->anyOpen() && y < top; ++y) {
            if (caves_->hollow(x, y, z)) return false;
        }
        return true;
    }

    [[nodiscard]] bool fits(const std::vector<std::size_t>& biomes, BlockId on, int x, int z) const {
        if (biomes.empty() && on == air) return true;
        const std::size_t biome = biomes_.empty() ? 0 : biomeAt(x, z);
        if (!biomes.empty() && !std::binary_search(biomes.begin(), biomes.end(), biome)) return false;
        return on == air || on == (!biomes_.empty() && biomes_[biome].surface != air ? biomes_[biome].surface : s_.surface);
    }

    // Calls set for everything that grows in one column.
    template <typename Set> void grow(int x, int z, const Set& set) const {
        const auto tile = tileAt(x, z);
        for (const auto& [y, piece] : tile->columns[Tile::slot(x, z)]) set(piece, y);
        for (std::size_t i = 0; i < pools_.size(); ++i) fromPool(pools_[i], 900001 + 2 * static_cast<std::uint32_t>(i), x, z, set);
    }
    // What is asked again and again about a square of the world: a column is made once for every chunk above
    // another, and there can be a lot of plants. The last ones are kept.
    struct Tile {
        static constexpr int wide = chunkSize;
        [[nodiscard]] static std::size_t slot(int x, int z) { return static_cast<std::size_t>((x - cellOf(x, wide) * wide) * wide + (z - cellOf(z, wide) * wide)); }
        std::array<int, wide * wide> tops{};
        std::array<std::size_t, wide * wide> biomes{};
        std::array<int, wide * wide> water{}; // as the land has it
        std::array<std::vector<std::pair<int, Growth::Piece>>, wide * wide> columns; // what grows, in the order it is put there
        std::array<std::vector<Ground::Layer>, wide * wide> layers;
        std::array<std::vector<Ground::Patch>, wide * wide> patches;
        std::array<std::vector<Ground::Lump>, wide * wide> lumps; // the ones that reach into a column
    };
    [[nodiscard]] std::shared_ptr<const Tile> tileAt(int x, int z) const {
        const std::pair<int, int> at{cellOf(x, Tile::wide), cellOf(z, Tile::wide)};
        {
            const std::scoped_lock lock(tileLock_);
            if (const auto found = tiles_.find(at); found != tiles_.end()) return found->second;
        }
        auto made = std::make_shared<Tile>();
        const int fromX = at.first * Tile::wide, fromZ = at.second * Tile::wide, deep = s_.flat ? 1 : Tile::wide;
        for (int dx = 0; dx < Tile::wide; ++dx) {
            for (int dz = 0; dz < deep; ++dz) {
                const std::size_t slot = Tile::slot(fromX + dx, fromZ + dz);
                made->tops[slot] = surface(fromX + dx, fromZ + dz);
                made->biomes[slot] = biomeAt(fromX + dx, fromZ + dz);
                made->water[slot] = land_->water(fromX + dx, fromZ + dz);
            }
        }
        if (!ground_.empty()) fillGround(*made, fromX, fromZ, fromX + Tile::wide - 1, fromZ + deep - 1);
        // There can be hundreds of things that each grow in one biome, and only a few biomes are near.
        std::map<int, std::vector<std::size_t>> near;
        for (std::size_t i = 0; i < growths_.size(); ++i) {
            if (const Growth& one = growths_[i]; !one.at && !one.biomes.empty()) {
                const int tiles = (one.reach + Tile::wide - 1) / Tile::wide;
                if (!near.contains(tiles)) near[tiles] = land_->biomesAround(fromX, fromZ, tiles);
                const auto& there = near[tiles];
                if (std::none_of(there.begin(), there.end(), [&](std::size_t biome) { return std::binary_search(one.biomes.begin(), one.biomes.end(), biome); })) continue;
            }
            growAll(growths_[i], growths_[i].number, fromX, fromZ, fromX + Tile::wide - 1, fromZ + deep - 1, [&](const auto& columns, int ox, int oy, int oz, int quarters) {
                for (const auto& [place, pieces] : columns) {
                    const auto [dx, dz] = turnedPlace(place.first, place.second, quarters);
                    const int px = ox + dx, pz = oz + dz;
                    if (px < fromX || px >= fromX + Tile::wide || pz < fromZ || pz >= fromZ + deep) continue;
                    auto& column = made->columns[Tile::slot(px, pz)];
                    for (const auto& piece : pieces) column.emplace_back(oy + piece.y, piece);
                }
            });
        }
        const std::scoped_lock lock(tileLock_);
        if (tiles_.size() >= mostTiles) tiles_.clear(); // those in use stay until nobody needs them
        return tiles_[at] = std::move(made);
    }
    void fillGround(Tile& tile, int fromX, int fromZ, int toX, int toZ) const {
        Ground::Regions known;
        const auto inside = [&](int x, int z) { return x >= fromX && x <= toX && z >= fromZ && z <= toZ; };
        const auto biomeOf = [&](int x, int z) { return biomes_.empty() ? 0 : inside(x, z) ? tile.biomes[Tile::slot(x, z)] : biomeAt(x, z); };
        const auto topOf = [&](int x, int z) { return inside(x, z) ? tile.tops[Tile::slot(x, z)] : surface(x, z); };
        const auto layersOf = [&](int x, int z) { return inside(x, z) ? tile.layers[Tile::slot(x, z)] : ground_.layers(x, z, topOf(x, z), biomeOf(x, z), known); };
        int lowTop = std::numeric_limits<int>::max(), highTop = std::numeric_limits<int>::min();
        for (int x = fromX; x <= toX; ++x) {
            for (int z = fromZ; z <= toZ; ++z) {
                const std::size_t slot = Tile::slot(x, z);
                lowTop = std::min(lowTop, tile.tops[slot]);
                highTop = std::max(highTop, tile.tops[slot]);
                tile.layers[slot] = ground_.layers(x, z, tile.tops[slot], biomeOf(x, z), known);
            }
        }
        ground_.patches(fromX, fromZ, toX, toZ, [&](int x, int z) {
            const auto layers = layersOf(x, z);
            return std::pair{biomeOf(x, z), layers.empty() ? s_.deep : layers.front().block};
        }, topOf, [&](int x, int z, const Ground::Patch& patch) { tile.patches[Tile::slot(x, z)].push_back(patch); });
        ground_.lumps(fromX, fromZ, toX, toZ, lowTop, highTop, [&](const Ground::Lump& lump) {
            const Ore& ore = ground_.ores()[lump.ore];
            const int reach = static_cast<int>(std::ceil(ore.size));
            for (int x = std::max(fromX, lump.x - reach); x <= std::min(toX, lump.x + reach); ++x) {
                for (int z = std::max(fromZ, lump.z - reach); z <= std::min(toZ, lump.z + reach); ++z) {
                    if (ground_.reaches(lump, x, z)) tile.lumps[Tile::slot(x, z)].push_back(lump);
                }
            }
            if (ore.sign == air) return;
            const auto [x, z] = ground_.signOf(lump);
            if (!inside(x, z)) return;
            // Only when there really is ore below.
            const int depth = topOf(lump.x, lump.z) - lump.y;
            if (depth < ore.from || depth > std::min(ore.to, ore.signDepth) || !ore.isIn(Ground::rockAt(layersOf(lump.x, lump.z), lump.y, s_.deep))) return;
            const int top = tile.tops[Tile::slot(x, z)];
            tile.columns[Tile::slot(x, z)].emplace_back(top, Growth::Piece{.y = top, .block = ore.sign});
        });
    }
    // One crossing at most can reach a column, because the structures are smaller than the grid.
    struct Crossing {
        const Growth* one = nullptr;
        int x = 0, z = 0;
    };
    [[nodiscard]] Crossing crossing(const Pool& pool, std::uint32_t what, int x, int z) const {
        const int cx = cellOf(x + pool.reach, pool.every), cz = s_.flat ? 0 : cellOf(z + pool.reach, pool.every);
        const int ox = cx * pool.every, oz = cz * pool.every;
        if (x - ox > pool.reach || z - oz > pool.reach) return {};
        const auto there = [&](int ax, int az) { return chance(s_.seed, ax, az, what) < pool.chance; };
        if (!there(cx, cz) || !fits(pool.biomes, pool.on, ox, oz)) return {};
        if (const auto fire = volcanoes_->at(ox, oz); fire && fire->away < fire->one.kind->radius + pool.reach) return {}; // no village on its side
        // Only what belongs into a rare part of the land is there.
        if (!rares_->empty() && pool.biomes.empty() && !pool.height && rares_->at(ox, oz)) return {};
        if (!isSince(pool.since, ox, oz, pool.reach) || (!pool.height && inWater(ox, oz, pool.reach))) return {};
        return {&pool.choices[Rotation(s_.seed, what + 1, pool.choices.size(), s_.flat).at(cx, cz, there)], ox, oz};
    }
    // Where players were before, it stays as they know it.
    [[nodiscard]] bool isSince(int since, int x, int z, int reach) const {
        if (since <= 0 || !s_.older) return since <= s_.version;
        const int step = LandscapeSettings::partSize;
        for (int dx = -reach; dx < reach + step; dx += step) {
            for (int dz = -reach; dz < reach + step; dz += step) {
                if (s_.versionAt(x + std::min(dx, reach), z + std::min(dz, reach)) < since) return false;
            }
        }
        return true;
    }
    // Whether there is a sea or river where something this wide would stand.
    [[nodiscard]] bool inWater(int x, int z, int reach) const {
        if (land_->waters().empty()) return false;
        // Every column around asks for the same places, so the answers are kept.
        const std::tuple<int, int, int> which{x, z, reach};
        {
            const std::scoped_lock lock(wetLock_);
            if (const auto found = wet_.find(which); found != wet_.end()) return found->second;
        }
        const bool wet = findWater(x, z, reach);
        const std::scoped_lock lock(wetLock_);
        if (wet_.size() > mostWet) wet_.clear();
        return wet_[which] = wet;
    }
    [[nodiscard]] bool findWater(int x, int z, int reach) const {
        for (int dx = -reach; dx < reach + waterLooks; dx += waterLooks) {
            for (int dz = -reach; dz < reach + waterLooks; dz += waterLooks) {
                if (land_->water(x + std::min(dx, reach), z + std::min(dz, reach)) != 0) return true;
            }
        }
        return false;
    }
    [[nodiscard]] std::string nameOf(const Growth& one, std::uint32_t what, int x, int z) const {
        Dice dice(s_.seed, what + 600000, x, z);
        std::string name = dice.oneOf(one.called);
        if (one.after.empty()) return name;
        const std::string after = dice.oneOf(one.after);
        return after.starts_with('-') ? name + after.substr(1) : name + " " + after;
    }
    template <typename Set> void fromPool(const Pool& pool, std::uint32_t what, int x, int z, const Set& set) const {
        const auto found = crossing(pool, what, x, z);
        if (!found.one) return;
        if (!found.one->maker) {
            put(*found.one, found.x, pool.height ? *pool.height : surface(found.x, found.z) - pool.sink, found.z, x, z, set);
            return;
        }
        const auto made = madeAt(*found.one, what, found.x, found.z);
        if (const auto column = made->find({x, z}); column != made->end()) {
            for (const auto& [y, one] : column->second) set(Growth::Piece{.y = y, .block = one.block, .turn = one.turn, .panels = one.panels}, y);
        }
    }
    // Making one is a lot more work than looking something up in it, so the last ones are kept.
    // Landscapes can be asked by several threads at once.
    [[nodiscard]] std::shared_ptr<const Made> madeAt(const Growth& one, std::uint32_t what, int x, int z) const {
        const std::scoped_lock lock(madeLock_);
        auto& made = made_[{what, x, z}];
        if (made) return made;
        const auto height = [this](int ax, int az) { return surface(ax, az); };
        const Dice dice(s_.seed, what + 500000, x, z);
        const int low = lowest() + s_.coreDepth + 1;
        const auto has = [&](int since) { return since > 0 && isSince(since, x, z, one.maker->reach); };
        Maker maker = has(one.maker->localSince) ? local(*one.maker, x, z) : *one.maker;
        if (!maker.laterMiddle.empty() && has(maker.laterSince)) maker.middle = maker.laterMiddle;
        maker.thin = has(maker.thinSince);
        maker.planned = has(maker.plannedSince);
        for (auto& house : maker.houses) house.thin = has(house.thinSince), house.planned = has(house.plannedSince);
        auto now = std::make_shared<const Made>(maker.kind == Maker::Kind::dungeon ? makeDungeon(maker, dice, x, z, low, height) : maker.kind == Maker::Kind::village ? makeVillage(maker, dice, x, z, low, height) : makeBuilding(maker, dice, x, z, low, height));
        if (made_.size() > mostMade) made_.clear(); // those in use stay until nobody needs them
        made_[{what, x, z}] = now;
        return now;
    }
    template <typename Set> void grow(const Growth& one, std::uint32_t number, int x, int z, const Set& set) const {
        growAll(one, number, x, z, x, z, [&](const auto& columns, int ox, int oy, int oz, int quarters) {
            const auto [dx, dz] = turnedPlace(x - ox, z - oz, (4 - quarters) % 4);
            putColumns(columns, oy, 0, 0, dx, dz, set);
        });
    }
    // Calls each for everything of one kind that can reach into this part of the world, with its columns and place.
    template <typename Each> void growAll(const Growth& one, std::uint32_t number, int fromX, int fromZ, int toX, int toZ, const Each& each) const {
        if (one.at) {
            const BlockPlace at = blockAt(*one.at);
            each(one.columns, at.x, at.y + (one.ground ? surface(at.x, at.z) : 0) - one.sink, at.z, 0);
            return;
        }
        for (int cx = cellOf(fromX - one.reach, one.every); cx <= cellOf(toX + one.reach, one.every); ++cx) {
            for (int cz = s_.flat ? 0 : cellOf(fromZ - one.reach, one.every); cz <= (s_.flat ? 0 : cellOf(toZ + one.reach, one.every)); ++cz) {
                const double rolled = chance(s_.seed, cx, cz, number * 3 + 1);
                if (rolled >= one.chance) continue;
                const int ox = cx * one.every + static_cast<int>(chance(s_.seed, cx, cz, number * 3 + 2) * (one.every - one.habits.apart));
                const int oz = s_.flat ? 0 : cz * one.every + static_cast<int>(chance(s_.seed, cx, cz, number * 3 + 3) * (one.every - one.habits.apart));
                if (ox < fromX - one.reach || ox > toX + one.reach || oz < fromZ - one.reach || oz > toZ + one.reach) continue;
                if (std::abs(ox) <= freeStart + one.reach && std::abs(oz) <= freeStart + one.reach) continue;
                if (!fits(one.biomes, one.on, ox, oz)) continue;
                if (const auto fire = volcanoes_->at(ox, oz); fire && fire->inCrater()) continue;
                if (caves_->anyOpen() && caves_->hollow(ox, surface(ox, oz) - 1, oz)) continue;
                // Only what belongs to the biomes of the water grows in it.
                if (one.biomes.empty() && land_->water(ox, oz) > 0) continue;
                if (one.plant && (isPond(ox, oz) || !likes(one, ox, oz, rolled))) continue;
                if (one.choices.empty()) {
                    each(one.columns, ox, surface(ox, oz) - one.sink, oz, 0);
                    continue;
                }
                const Growth::Choice& choice = one.choices[choiceAt(one, number, cx, cz, ox, oz)];
                const Growth::Choice::Form& form = choice.forms[std::min(static_cast<std::size_t>(chance(s_.seed, cx, cz, 800001 + number) * static_cast<double>(choice.forms.size())), choice.forms.size() - 1)];
                const int quarters = form.turns && !s_.flat ? static_cast<int>(chance(s_.seed, cx, cz, 700001 + number) * 4) % 4 : 0;
                each(*form.columns, ox, surface(ox, oz) - one.sink, oz, quarters);
            }
        }
    }

    // Whether a plant grows at a place. rolled is the number that was less than its chance.
    [[nodiscard]] bool likes(const Growth& one, int x, int z, double rolled) const {
        const Habits& habits = one.habits;
        if (habits.since > 0 || habits.until < 1000000) {
            const int version = s_.versionAt(x, z);
            if (version < habits.since || version > habits.until) return false;
        }
        if (habits.clumps > 0) {
            // Thick in the middle of a group, and thinner towards its edge.
            const double deep = (softly(s_.seed, 4301, x / habits.clumps, z / habits.clumps) - softlyAbove(1 - habits.clearings)) * 7;
            if (rolled >= one.chance * std::clamp(habits.inClearings ? 0.5 - deep : 0.5 + deep, 0.0, 1.0)) return false;
        }
        const int top = surface(x, z);
        if (habits.waterTo > 0) {
            const int water = std::max(land_->water(x, z), 0);
            if (water < std::max(habits.waterFrom, 1) || water > habits.waterTo) return false;
        }
        if (habits.steepest > 0) {
            for (const auto& [dx, dz] : {std::pair{2, 0}, {-2, 0}, {0, 2}, {0, -2}}) {
                if (!(s_.flat && dz != 0) && std::abs(surface(x + dx, z + dz) - top) > habits.steepest) return false;
            }
        }
        if (habits.coldest > -1000 || habits.hottest < 100000) {
            const double degrees = climate_->temperature({x, top, z}) + 3 * (softly(s_.seed, 4302, x / 9.0, z / 9.0) - 0.5);
            if (degrees < habits.coldest || degrees > habits.hottest) return false;
        }
        if (habits.nearPond > 0) {
            bool found = false;
            for (int away = 1; away <= habits.nearPond && !found; ++away) {
                for (const auto& [dx, dz] : {std::pair{1, 0}, {-1, 0}, {0, 1}, {0, -1}, {1, 1}, {-1, 1}, {1, -1}, {-1, -1}}) {
                    if (!(s_.flat && dz != 0) && isPond(x + dx * away, z + dz * away)) {
                        found = true;
                        break;
                    }
                }
            }
            if (!found) return false;
        }
        return true;
    }
    [[nodiscard]] std::size_t choiceAt(const Growth& one, std::uint32_t number, int cx, int cz, int x, int z) const {
        const std::size_t count = one.choices.size();
        if (one.habits.together <= 0) return std::min(static_cast<std::size_t>(chance(s_.seed, cx, cz, 500001 + number) * static_cast<double>(count)), count - 1);
        // Each kind has its own hills and valleys, and the highest one wins, with some of the others between them.
        std::size_t best = 0;
        double most = -1;
        for (std::size_t i = 0; i < count; ++i) {
            const auto what = static_cast<std::uint32_t>(i);
            const double here = softly(s_.seed, 4400 + what, x / one.habits.together, z / one.habits.together) + 0.35 * chance(s_.seed + 31 * what, cx, cz, 500001 + number);
            if (here > most) {
                most = here;
                best = i;
            }
        }
        return best;
    }

    template <typename Set> static void put(const Growth& one, int ox, int oy, int oz, int x, int z, const Set& set) {
        putColumns(one.columns, oy - one.sink, ox, oz, x, z, set);
    }
    template <typename Set> static void putColumns(const std::map<std::pair<int, int>, std::vector<Growth::Piece>>& columns, int oy, int ox, int oz, int x, int z, const Set& set) {
        const auto found = columns.find({x - ox, z - oz});
        if (found == columns.end()) return;
        for (const auto& piece : found->second) set(piece, oy + piece.y);
    }

    std::shared_ptr<const Landscape> base_;
    LandscapeSettings s_;
    std::shared_ptr<const Land> land_;
    const std::vector<Biome>& biomes_; // of the land
    std::shared_ptr<const Climate> climate_;
    std::vector<Growth> growths_;
    std::vector<Pool> pools_;
    Ground ground_;
    std::unique_ptr<const Caves> caves_;
    std::shared_ptr<const Volcanoes> volcanoes_;
    std::shared_ptr<const Rares> rares_;
    Snow snow_;
    int above_;
    Substances substances_;
    bool turned_ = false, ponds_ = false, thin_ = false;
    static constexpr std::size_t mostTiles = 1500;
    mutable std::mutex tileLock_;
    mutable std::map<std::pair<int, int>, std::shared_ptr<const Tile>> tiles_;
    static constexpr std::size_t mostWet = 20000;
    mutable std::mutex wetLock_;
    mutable std::map<std::tuple<int, int, int>, bool> wet_; // whether there is water where a structure would be
    static constexpr std::size_t mostMade = 64;
    mutable std::mutex madeLock_;
    mutable std::map<std::tuple<std::uint32_t, int, int>, std::shared_ptr<const Made>> made_;
};

// A roof of rock over the ground, islands in the air, or a sea.
class Shaped final : public Landscape {
public:
    Shaped(std::shared_ptr<const Landscape> base, const LandscapeSettings& settings) : base_(std::move(base)), s_(settings), middle_(settings.region * LandscapeSettings::regionWidth) {}

    [[nodiscard]] const Landscape& base() const { return *base_; }
    int surface(int x, int z) const override { return thick(x, z) == 0 ? lowest() : base_->surface(x, z); }
    int lowest() const override { return base_->lowest(); }
    int top(int x, int z) const override { return thick(x, z) == 0 ? lowest() : std::max(base_->top(x, z), s_.sea != air ? s_.seaLevel : lowest()); }
    int highest() const override { return std::max({base_->highest(), s_.roof > 0 ? s_.ground + s_.roof + roofBumps + roofThick : base_->highest(), s_.sea != air ? s_.seaLevel : base_->lowest()}); }
    bool anyPanels() const override { return base_->anyPanels(); }
    void panels(int x, int z, int lowY, std::span<Panels, chunkSize> panels) const override { base_->panels(x, z, lowY, panels); }
    bool anyTurned() const override { return base_->anyTurned(); }
    void turns(int x, int z, int lowY, std::span<BlockTurn, chunkSize> turns) const override { base_->turns(x, z, lowY, turns); }
    void column(int x, int z, int lowY, std::span<BlockId, chunkSize> blocks) const override {
        const int thickness = thick(x, z);
        if (thickness == 0) return;
        base_->column(x, z, lowY, blocks);
        const int top = base_->surface(x, z), under = s_.roof > 0 ? roofAt(x, z) : 0, end = highest();
        const bool lit = s_.roof > 0 && s_.roofLight != air && softly(s_.seed, 3907, x / 5.0, z / 5.0) > 0.86;
        for (int i = 0; i < chunkSize; ++i) {
            const int y = lowY + i;
            BlockId& block = blocks[static_cast<std::size_t>(i)];
            if (y < top - thickness) block = air;
            else if (s_.roof > 0 && y >= under && y < end) block = lit && y < under + 2 ? s_.roofLight : s_.deep;
            else if (s_.sea != air && block == air && y >= top && y < s_.seaLevel) block = s_.sea;
        }
    }

private:
    // How many blocks of an island there are below the ground here, or 0 beside it. The first one is always in the middle.
    [[nodiscard]] int thick(int x, int z) const {
        if (s_.islands == 0) return std::numeric_limits<int>::max() / 2;
        const double wide = s_.islands, far_ = std::hypot(x - middle_, z) / wide;
        const double here = softly(s_.seed, 3901, x / wide, z / wide) * 0.8 + softly(s_.seed, 3902, x / wide * 4, z / wide * 4) * 0.2;
        const double land = std::max(here - 0.55, 0.35 - far_ * 0.7);
        return land <= 0 ? 0 : 1 + static_cast<int>(land * wide * 0.7 + softly(s_.seed, 3903, x / 5.0, z / 5.0) * std::min(land * 30, 5.0));
    }
    [[nodiscard]] int roofAt(int x, int z) const {
        const double hangs = std::max(softly(s_.seed, 3906, x / 4.0, z / 4.0) - 0.7, 0.0) * 30; // rocks that point down
        return s_.ground + s_.roof + static_cast<int>(softly(s_.seed, 3905, x / 40.0, z / 40.0) * roofBumps - hangs);
    }

    static constexpr int roofBumps = 14, roofThick = 6; // blocks
    std::shared_ptr<const Landscape> base_;
    LandscapeSettings s_;
    int middle_;
};

// On top of everything else, what was built by hand. It can change while the world is there.
class Built final : public Landscape {
public:
    struct Piece {
        BlockId block = air;
        BlockTurn turn;
    };
    Built(std::shared_ptr<const Landscape> base, std::string scene, bool flat) : base_(std::move(base)), scene_(std::move(scene)), flat_(flat) {
        const auto* shaped = dynamic_cast<const Shaped*>(base_.get());
        grown_ = dynamic_cast<const Grown*>(shaped ? &shaped->base() : base_.get());
    }

    [[nodiscard]] const std::string& scene() const { return scene_; }
    [[nodiscard]] const BuiltBlocks& blocks() const { return blocks_; }
    [[nodiscard]] std::string insideOf(const BlockPlace& at) const {
        const Grown* grown = grown_;
        return grown ? grown->insideOf(at) : "";
    }
    [[nodiscard]] const Grown* grown() const { return grown_; }
    [[nodiscard]] std::string biomeName(int x, int z) const {
        const Grown* grown = grown_;
        return grown ? grown->biomeName(x, z) : "";
    }
    [[nodiscard]] const Ground* ground() const {
        const Grown* grown = grown_;
        return grown ? &grown->ground() : nullptr;
    }
    [[nodiscard]] bool built(int x, int z) const {
        if (columns_.contains({x, z})) return true;
        const Grown* grown = grown_;
        return grown && grown->built(x, z);
    }
    void use(const BuiltBlocks& blocks, const BlockKinds& kinds) {
        blocks_ = blocks;
        columns_.clear();
        lowest_ = base_->lowest();
        highest_ = base_->highest();
        for (const auto& [at, one] : blocks) {
            const auto id = one.block.empty() ? std::optional(air) : kinds.find(one.block);
            if (!id || (flat_ && at.z != 0)) continue;
            columns_[{at.x, at.z}][at.y] = {*id, one.turn};
            lowest_ = std::min(lowest_, at.y);
            highest_ = std::max(highest_, at.y + 1);
        }
    }
    [[nodiscard]] Piece natural(const BlockPlace& at) const {
        std::array<BlockId, chunkSize> blocks{};
        std::array<BlockTurn, chunkSize> turns{};
        base_->column(at.x, at.z, at.y, blocks);
        if (base_->anyTurned()) base_->turns(at.x, at.z, at.y, turns);
        return {blocks[0], turns[0]};
    }

    // Things stand on what was built on the ground, and in what was dug out of it.
    int surface(int x, int z) const override {
        int top = base_->surface(x, z);
        const auto column = columns_.find({x, z});
        if (column == columns_.end()) return top;
        const auto at = [&](int y) {
            const auto piece = column->second.find(y);
            return piece == column->second.end() ? natural({x, y, z}).block : piece->second.block;
        };
        while (column->second.contains(top) && at(top) != air) ++top;
        while (top > lowest_ && at(top - 1) == air) --top;
        return top;
    }
    int top(int x, int z) const override { return std::max(surface(x, z), base_->top(x, z)); }
    int lowest() const override { return lowest_; }
    int highest() const override { return highest_; }
    void column(int x, int z, int lowY, std::span<BlockId, chunkSize> blocks) const override {
        base_->column(x, z, lowY, blocks);
        own(x, z, lowY, [&](std::size_t i, const Piece& piece) { blocks[i] = piece.block; });
    }
    bool anyPanels() const override { return base_->anyPanels(); }
    void panels(int x, int z, int lowY, std::span<Panels, chunkSize> panels) const override {
        base_->panels(x, z, lowY, panels);
        own(x, z, lowY, [&](std::size_t i, const Piece&) { panels[i] = {}; });
    }
    bool anyTurned() const override { return true; } // it can come later
    void turns(int x, int z, int lowY, std::span<BlockTurn, chunkSize> turns) const override {
        if (base_->anyTurned()) base_->turns(x, z, lowY, turns);
        own(x, z, lowY, [&](std::size_t i, const Piece& piece) { turns[i] = piece.turn; });
    }

private:
    template <typename Set> void own(int x, int z, int lowY, const Set& set) const {
        const auto column = columns_.find({x, z});
        if (column == columns_.end()) return;
        for (auto piece = column->second.lower_bound(lowY); piece != column->second.end() && piece->first < lowY + chunkSize; ++piece) set(static_cast<std::size_t>(piece->first - lowY), piece->second);
    }

    std::shared_ptr<const Landscape> base_;
    const Grown* grown_ = nullptr; // or null when nothing grows
    std::string scene_;
    bool flat_;
    BuiltBlocks blocks_;
    std::map<std::pair<int, int>, std::map<int, Piece>> columns_;
    int lowest_ = 0, highest_ = 0;
};

// Whole numbers with something between them.
std::optional<std::vector<int>> wholeNumbers(const std::string& text) {
    std::vector<int> all;
    std::istringstream words(text);
    for (std::string word; words >> word;) {
        int value = 0;
        if (word.back() == ',') word.pop_back();
        const auto read = std::from_chars(word.data(), word.data() + word.size(), value);
        if (read.ec != std::errc{} || read.ptr != word.data() + word.size() || std::abs(value) > 2000000000) return std::nullopt;
        all.push_back(value);
    }
    return all;
}

BuiltBlock readBlock(const std::string& words, const Setting& from) {
    const auto turned = words.rfind(" turned ");
    BuiltBlock made{turned == std::string::npos ? words : trimmed(words.substr(0, turned)), {}};
    if (made.block == "nothing") made.block.clear();
    if (turned == std::string::npos) return made;
    const auto degrees = wholeNumbers(words.substr(turned + 8));
    if (!degrees || degrees->size() != 3 || std::any_of(degrees->begin(), degrees->end(), [](int each) { return each % 90 != 0; })) {
        throw ProjectError(from.file, from.line, "After 'turned' come three steps of 90 degrees, such as: stairs turned 0, 90, 0");
    }
    made.turn = blockTurn(Turn{static_cast<double>((*degrees)[0]), static_cast<double>((*degrees)[1]), static_cast<double>((*degrees)[2])});
    return made;
}

// "[blocks]" says which letter is which block. "[layer]" is a piece seen from above, from the lowest
// one up, and "[wall]" a piece seen from the front, from the nearest one back.
Structure readStructure(const std::vector<Section>& sections, const std::string& name) {
    Structure made{.name = name};
    std::map<char, BuiltBlock> letters;
    std::vector<std::vector<std::string>> pieces;
    std::string kind;
    const auto wrong = [](const Section& section, int line, const std::string& what) { throw ProjectError(section.file, line, what); };
    for (const auto& section : sections) {
        if (section.kind.empty() && section.settings.empty()) continue;
        if (section.kind == "blocks") {
            for (const auto& setting : section.settings) {
                if (setting.key.size() != 1 || setting.key == "." || setting.key == "_") wrong(section, setting.line, "Use one letter for each block, such as: w = wood");
                letters[setting.key[0]] = readBlock(setting.value, setting);
            }
        } else if (section.kind == "layer" || section.kind == "wall") {
            if (!kind.empty() && kind != section.kind) wrong(section, section.line, "Use only [layer] or only [wall] in one structure");
            kind = section.kind;
            pieces.emplace_back();
            for (const auto& setting : section.settings) {
                for (const char letter : setting.value) {
                    if (letter != '.' && letter != '_' && !letters.contains(letter)) wrong(section, setting.line, std::string("There is no '") + letter + "' in [blocks]. Use . for nothing and _ for a hole");
                }
                pieces.back().push_back(setting.value);
            }
        } else wrong(section, section.line, "A structure has [blocks], and then [layer] or [wall]");
    }
    std::size_t wide = 0, rows = 0;
    for (const auto& piece : pieces) {
        rows = std::max(rows, piece.size());
        for (const auto& row : piece) wide = std::max(wide, row.size());
    }
    if (wide == 0) throw ProjectError("structures/" + name + ".txt", 1, "This structure has no blocks");
    if (wide > 64 || rows > 64 || pieces.size() > 64) throw ProjectError("structures/" + name + ".txt", 1, "A structure can be 64 blocks wide, high and deep at most");
    const int middleX = static_cast<int>(wide) / 2, middleZ = static_cast<int>(kind == "layer" ? rows : pieces.size()) / 2;
    for (std::size_t p = 0; p < pieces.size(); ++p) {
        for (std::size_t r = 0; r < pieces[p].size(); ++r) {
            for (std::size_t c = 0; c < pieces[p][r].size(); ++c) {
                const char letter = pieces[p][r][c];
                if (letter == '.') continue;
                const int row = static_cast<int>(r), piece = static_cast<int>(p), x = static_cast<int>(c) - middleX;
                // The top row of a layer is the furthest away, like on a map.
                const BlockPlace at = kind == "layer" ? BlockPlace{x, piece, static_cast<int>(rows) - 1 - row - middleZ} : BlockPlace{x, static_cast<int>(rows) - 1 - row, piece - middleZ};
                made.blocks[at] = letter == '_' ? BuiltBlock{} : letters.at(letter);
                made.reach = std::max({made.reach, std::abs(at.x), std::abs(at.z)});
                made.highest = std::max(made.highest, at.y);
            }
        }
    }
    return made;
}

struct Sizes {
    double biome = 96, climate = 768; // in meters
    std::optional<double> warmth;     // the same everywhere above the ground, instead of climates
    double core = 1200;               // degrees Celsius at the bottom of the world
    std::vector<std::size_t> start;   // climates that the middle of the world can have, or empty for any
    CaveSizes caves;
    std::string snow;                 // a block, or empty
    double snowBelow = -2;            // degrees
};

constexpr int startsWithin = 6400;      // blocks at which 'start near' stops looking
constexpr std::size_t mostSwapped = 12; // blocks that 'swap' changes at once, such as a gate

class WorldBuildingModule final : public Module, public WorldBuilding, public GamePart {
public:
    ModuleInfo info() const override {
        return {"AI_accursed-world-building", {0, 1}, {{"world building", {2, 14}}}, {{"world", {1, 0}}, {"blocks", {1, 7}}, {"assets", {1, 0}}, {"commands", {1, 0}}, {"game parts", {1, 2}}}};
    }

    void start(Kernel& kernel) override {
        world_ = &kernel.get<World>();
        blocks_ = &kernel.get<Blocks>();
        assets_ = &kernel.get<Assets>();
        parts_ = &kernel.get<GameParts>();
        parts_->add(*this);
        blocks_->addLayer("AI_accursed-world-building", [this](std::shared_ptr<const Landscape> base, const LandscapeSettings& settings, const BlockKinds& kinds) { return grown(std::move(base), settings, kinds); });
        auto& commands = kernel.get<Commands>();
        commands_ = &commands;
        commands.add({"build", "build <structure>: puts a structure where the command is done. Add 'at <x>, <y>, <z>' for another place", [this](const std::string& rest, const Doer& doer) {
            const auto [name, at] = nameAndPlace(rest);
            build(scene_, name, at ? blockAt(*at) : placeOf(doer));
        }, [this](const std::string& rest) {
            const std::string name = nameAndPlace(rest).first;
            if (!structures_.contains(name)) throw CommandError("There is no structure named '" + name + "'");
        }});
        commands.add({"start near", "start near <structures>: the player begins at the nearest of these, and comes back there. Add 'in <biome, climate or group>' for a certain one", [this](const std::string& rest, const Doer&) {
            startNear(startIn(rest));
        }, [](const std::string& rest) { (void)startIn(rest); }});
        commands.add({"set block", "set block <block> at <x>, <y>, <z>: changes one block. Use 'nothing' to take it away", [this](const std::string& rest, const Doer& doer) {
            const auto [name, at] = nameAndPlace(rest);
            const BlockGrid& grid = gridOf(scene_);
            const auto block = name == "nothing" ? std::optional(air) : grid.kinds().find(name);
            if (!block) throw CommandError("There is no block named '" + name + "' in this scene");
            blocks_->setBlock(scene_, at ? blockAt(*at) : placeOf(doer), *block);
        }, [](const std::string& rest) { (void)nameAndPlace(rest); }});
        commands.add({"set panel", "set panel <west, east, below, above, north or south> <block> at <x>, <y>, <z>: puts a thin wall of this block at one side of a place. Use 'nothing' to take it away", [this](const std::string& rest, const Doer& doer) {
            const auto [side, name, at] = panelIn(rest);
            const BlockGrid& grid = gridOf(scene_);
            const auto block = name == "nothing" ? std::optional(air) : grid.kinds().find(name);
            if (!block) throw CommandError("There is no block named '" + name + "' in this scene");
            blocks_->setPanel(scene_, at ? blockAt(*at) : placeOf(doer), side, *block);
        }, [](const std::string& rest) { (void)panelIn(rest); }});
        commands.add({"swap", "swap <block>: the block that is used becomes this one, turned the same way, with all of its kind that touch it. For doors", [this](const std::string& rest, const Doer& doer) {
            const BlockGrid& grid = gridOf(scene_);
            const auto block = grid.kinds().find(trimmed(rest));
            if (!block) throw CommandError("There is no block named '" + trimmed(rest) + "' in this scene");
            const BlockPlace first = placeOf(doer);
            const BlockId old = grid.at(first);
            if (old == air || old == *block) return;
            const BlockTurn turn = grid.turnAt(first);
            std::vector<BlockPlace> all{first};
            for (std::size_t i = 0; i < all.size() && all.size() < mostSwapped; ++i) {
                for (const auto& [dx, dy, dz] : {std::array{0, 1, 0}, {0, -1, 0}, {1, 0, 0}, {-1, 0, 0}, {0, 0, 1}, {0, 0, -1}}) {
                    const BlockPlace next{all[i].x + dx, all[i].y + dy, all[i].z + dz};
                    if (grid.at(next) == old && grid.turnAt(next) == turn && std::find(all.begin(), all.end(), next) == all.end()) all.push_back(next);
                }
            }
            for (const auto& place : all) blocks_->setBlock(scene_, place, *block, turn);
        }, {}});
        commands.addReader([this](const std::string& name, const Doer& doer) -> std::optional<std::string> {
            if ((name != "temperature" && name != "inside" && name != "place name" && name != "biome" && name != "cave") || !climates_.contains(scene_) || !blocks_->find(scene_)) return std::nullopt;
            const Scene* scene = world_->findScene(scene_);
            for (const ObjectId id : {ObjectId{0}, doer.object, doer.player}) {
                if (id == 0 ? !doer.at : !scene || !scene->has(id)) continue;
                const BlockPlace at = blockAt(id == 0 ? *doer.at : scene->placement(id).position);
                if (name == "temperature") return std::to_string(std::lround(temperature(scene_, at) + (at.y >= gridOf(scene_).landscape().surface(at.x, at.z) - 1 ? warmer_ : 0)));
                std::string there = biome(scene_, at.x, at.z);
                if (name == "inside") {
                    const Built* built = builtAt(scene_, at.x);
                    there = built ? built->insideOf(at) : "";
                } else if (name == "place name") {
                    const Built* built = builtAt(scene_, at.x);
                    there = built && built->grown() ? built->grown()->placeName(at.x, at.z) : "";
                } else if (name == "cave") there = cave(scene_, at);
                return there.empty() ? "none" : there;
            }
            return std::nullopt;
        });
        kernel.provide<WorldBuilding>(*this);
    }

    void stop() noexcept override {
        parts_->remove(*this);
        structures_.clear();
        biomes_.clear();
        growths_.clear();
        built_.clear();
        climates_.clear();
        worlds_.clear();
        scene_.clear();
    }

    const std::map<std::string, Structure>& structures() const override { return structures_; }
    bool isStructure(const std::string& name) const override { return structures_.contains(name) || makers_.contains(name); }

    void build(const std::string& scene, const std::string& name, const BlockPlace& at) override {
        const auto found = structures_.find(name);
        if (found == structures_.end()) throw BlocksError("There is no structure named '" + name + "'");
        const BlockGrid& grid = gridOf(scene);
        for (const auto& [place, block] : found->second.blocks) {
            const auto id = block.block.empty() ? std::optional(air) : grid.kinds().find(block.block);
            if (!id) throw BlocksError("The structure '" + name + "' needs a block named '" + block.block + "', which this scene does not have");
            blocks_->setBlock(scene, {at.x + place.x, at.y + place.y, at.z + place.z}, *id, block.turn);
        }
    }

    bool canPlan(const std::string& name) const override {
        const auto maker = makers_.find(name);
        return structures_.contains(name) || (maker != makers_.end() && maker->second.maker.kind == Maker::Kind::building);
    }
    std::vector<PlannedBlock> planned(const std::string& scene, const std::string& name, const BlockPlace& at, int way) const override {
        const BlockGrid& grid = gridOf(scene);
        std::vector<PlannedBlock> all;
        if (!canPlan(name) || grid.flat()) return all;
        const auto block = [&](const std::string& wanted, const std::string&, int) -> BlockId {
            if (wanted.empty()) return air;
            const auto id = grid.kinds().find(wanted);
            if (!id) throw BlocksError("'" + name + "' needs a block named '" + wanted + "', which this scene does not have");
            return *id;
        };
        const auto height = [&](int x, int z) { return grid.landscape().surface(x, z); };
        if (const auto drawn = structures_.find(name); drawn != structures_.end()) {
            const int ground = height(at.x, at.z);
            for (const auto& [place, one] : drawn->second.blocks) all.push_back({{at.x + place.x, ground + place.y, at.z + place.z}, block(one.block, "", 0), one.turn});
            return all;
        }
        Maker maker = makerOf(makers_.at(name), block);
        if (const Built* built = builtAt(scene, at.x); built && built->grown()) maker = built->grown()->local(maker, at.x, at.z);
        maker.thin = maker.thinSince > 0;
        maker.planned = maker.plannedSince > 0;
        const Made made = makeBuilding(maker, Dice(1, 700001, at.x, at.z), at.x, at.z, std::numeric_limits<int>::min() / 2, height, std::clamp(way, 0, 3));
        for (const auto& [column, pieces] : made) {
            for (const auto& [y, one] : pieces) all.push_back({{column.first, y, column.second}, one.block, one.turn, one.panels});
        }
        return all;
    }

    BlockId natural(const std::string& scene, const BlockPlace& at) const override {
        const BlockGrid& grid = gridOf(scene);
        if (const Built* built = builtAt(scene, at.x)) return built->natural(at).block;
        return grid.at(at);
    }

    std::string biome(const std::string& scene, int x, int z) const override {
        const Built* built = builtAt(scene, x);
        return built ? built->biomeName(x, z) : "";
    }

    std::vector<Settlement> settlements(const std::string& scene, const BlockPlace& at, int within, const std::vector<std::string>& kinds) const override {
        const Built* built = builtAt(scene, at.x);
        return built && built->grown() ? built->grown()->settlements(at, std::max(within, 0), kinds) : std::vector<Settlement>{};
    }
    std::vector<Volcano> volcanoes(const std::string& scene, const BlockPlace& at, int within) const override {
        const Built* built = builtAt(scene, at.x);
        std::vector<Volcano> all;
        if (!built || !built->grown()) return all;
        for (const auto& one : built->grown()->volcanoes().near(at.x, at.z, std::max(within, 0))) all.push_back({one.kind->name, {one.x, one.floor, one.z}, one.kind->crater, one.kind->radius, one.kind->warms});
        return all;
    }
    std::vector<std::pair<std::string, BlockPlace>> furniture(const std::string& scene, const Settlement& of, const std::vector<std::string>& blocks) const override {
        const BlockGrid& grid = gridOf(scene);
        const Built* built = builtAt(scene, of.middle.x);
        std::vector<BlockId> wanted;
        for (const auto& name : blocks) {
            if (const auto id = grid.kinds().find(name); id && *id != air) wanted.push_back(*id);
        }
        std::vector<std::pair<std::string, BlockPlace>> all;
        if (!built || !built->grown() || wanted.empty()) return all;
        for (const auto& [block, place] : built->grown()->furniture(of, wanted)) all.push_back({grid.kinds().kind(block).name, place});
        return all;
    }

    std::string cave(const std::string& scene, const BlockPlace& at) const override {
        const Built* built = builtAt(scene, at.x);
        const Cave* found = built && built->grown() ? built->grown()->caveAt(at) : nullptr;
        return found ? found->name : "";
    }

    bool isIn(const std::string& scene, const BlockPlace& at, const std::string& name) const override {
        const Built* built = builtAt(scene, at.x);
        return built && built->grown() && built->grown()->isIn(at, name);
    }

    bool isBuilt(const std::string& scene, const BlockPlace& at, int reach) const override {
        const BlockGrid& grid = gridOf(scene);
        // Changes are in the order of x, so only some of them have to be looked at.
        const auto& changes = grid.changes();
        for (auto one = changes.lower_bound({at.x - reach, std::numeric_limits<int>::min(), 0}); one != changes.end() && one->first.x <= at.x + reach; ++one) {
            if (std::abs(one->first.z - at.z) <= reach) return true;
        }
        const Built* built = builtAt(scene, at.x);
        for (int x = at.x - reach; built && x <= at.x + reach; ++x) {
            for (int z = grid.flat() ? 0 : at.z - reach; z <= (grid.flat() ? 0 : at.z + reach); ++z) {
                if (built->built(x, z)) return true;
            }
        }
        return false;
    }

    std::map<std::string, double> oreNear(const std::string& scene, const BlockPlace& at, int reach, bool down) const override {
        const BlockGrid& grid = gridOf(scene);
        const Built* built = builtAt(scene, at.x);
        const Ground* ground = built ? built->ground() : nullptr;
        std::map<std::string, double> found;
        if (!ground || ground->ores().empty()) return found;
        std::map<BlockId, std::string> names;
        for (const auto& ore : ground->ores()) {
            names.try_emplace(ore.block, ore.name);
            if (ore.heart != air) names.try_emplace(ore.heart, ore.name);
        }
        const int low = down ? grid.lowest() : at.y - reach, high = down ? at.y : at.y + reach;
        double all = 0;
        for (int x = at.x - reach; x <= at.x + reach; ++x) {
            for (int z = grid.flat() ? 0 : at.z - reach; z <= (grid.flat() ? 0 : at.z + reach); ++z) {
                for (int from = low; from <= high; from += chunkSize) {
                    std::array<BlockId, chunkSize> blocks{};
                    built->column(x, z, from, blocks);
                    for (int i = 0; i < std::min(chunkSize, high - from + 1); ++i) {
                        ++all;
                        const auto ore = names.find(blocks[static_cast<std::size_t>(i)]);
                        // What was dug up is gone.
                        if (ore != names.end() && !grid.changes().contains({x, from + i, z})) ++found[ore->second];
                    }
                }
            }
        }
        for (auto& [name, count] : found) count /= all;
        return found;
    }

    double temperature(const std::string& scene, const BlockPlace& at) const override {
        const Built* built = builtAt(scene, at.x);
        const auto found = climates_.find(built ? built->scene() : scene);
        if (found == climates_.end()) throw BlocksError("This scene has no climate");
        return found->second->temperature(at);
    }
    void setWarmer(double degrees) override { warmer_ = degrees; }

    // ---- As a part of the game ----

    std::vector<std::string> sections() const override { return {"variant", "building", "dungeon", "village", "room", "places", "rocks", "deposit", "ore", "hollow", "cave", "biome", "volcano", "rare", "waters", "ocean", "lake", "river", "island", "plant", "structure", "structures", "built"}; }
    std::vector<std::string> quickSections() const override { return {"built"}; }
    std::vector<std::string> sceneSettings() const override { return {"biome size", "climate size", "temperature", "core heat", "start climate", "cave size", "cave height", "cave share", "snow", "snow below"}; }

    void load(const GameData& game) override {
        std::map<std::string, Structure> structures;
        for (const auto& file : assets_->list("structures", {".txt"})) {
            const std::string name = toText(toPath(file).stem());
            structures[name] = readStructure(parseText(readTextFile(*assets_->find(file), file), file), name);
        }
        // The same shape from other blocks, such as another kind of tree.
        for (const auto& [scene, section] : game.others) {
            if (section.kind != "variant") continue;
            const auto wrong = [&section = section](const std::string& what) { throw ProjectError(section.file, section.line, what); };
            if (section.name.empty()) wrong("This needs a name that no other structure has, such as [variant birch]");
            Fields fields(section);
            const std::string of = fields.text("of", "");
            auto forms = namesIn(fields.text("forms", ""));
            if (forms.empty()) forms.push_back("");
            for (const auto& form : forms) {
                if (!structures.contains(of + form)) wrong(form.empty() ? "Say which structure it is like, such as: of = tree" : "There is no structures/" + of + form + ".txt");
                if (structures.contains(section.name + form)) wrong("There is already a structure named '" + section.name + form + "'");
            }
            std::map<std::string, std::string> changes;
            for (const auto& change : namesIn(fields.text("change", ""))) {
                const auto to = change.find('>');
                if (to == std::string::npos) wrong("'change' should say what becomes what, such as: change = leaves > birch leaves");
                changes[trimmed(change.substr(0, to))] = trimmed(change.substr(to + 1));
            }
            fields.finish();
            for (const auto& form : forms) {
                Structure made = structures.at(of + form);
                made.name = section.name + form;
                for (auto& [place, block] : made.blocks) {
                    if (const auto change = changes.find(block.block); change != changes.end()) block.block = change->second;
                }
                structures[made.name] = std::move(made);
            }
        }
        std::vector<BiomeData> biomes;
        std::vector<VolcanoData> volcanoes;
        std::vector<RareData> rares;
        std::vector<WaterData> waters;
        std::map<std::string, WatersData> waterRules;
        std::vector<GrowthData> growths;
        std::map<std::string, Sizes> sizes;
        std::map<std::string, BuiltBlocks> built;
        std::map<std::string, MakerData> makers;
        std::map<std::string, RoomData> rooms;
        std::string whenFound;
        Section foundIn;
        std::vector<OreData> ores;
        std::vector<RocksData> rocks;
        std::vector<DepositData> deposits;
        std::vector<HollowData> hollows;
        std::vector<CaveData> caves;
        for (const auto& [scene, section] : game.others) {
            if (section.kind == "ore") ores.push_back(readOre(section, scene));
            if (section.kind == "rocks") rocks.push_back(readRocks(section, scene));
            if (section.kind == "deposit") deposits.push_back(readDeposit(section, scene));
            if (section.kind == "hollow") hollows.push_back(readHollow(section, scene));
            if (section.kind == "cave") caves.push_back(readCave(section, scene));
            if (section.kind == "places") {
                Fields fields(section);
                whenFound = fields.text("when found", "");
                fields.finish();
                foundIn = section;
            }
            if (section.kind == "room") {
                if (section.name.empty() || !rooms.emplace(section.name, readRoom(section, scene)).second) throw ProjectError(section.file, section.line, "Every [room] needs a name of its own, such as [room library]");
            }
            if (section.kind != "building" && section.kind != "dungeon" && section.kind != "village") continue;
            if (structures.contains(section.name) || makers.contains(section.name)) throw ProjectError(section.file, section.line, "There is already a structure named '" + section.name + "'");
            makers[section.name] = readMaker(section, scene);
        }
        for (const auto& [name, maker] : makers) {
            const auto wrong = [&maker = maker](const std::string& what) { throw ProjectError(maker.file, maker.line, what); };
            for (const auto& theme : maker.themes) {
                if (!rooms.contains(theme)) wrong("There is no [room " + theme + "]");
            }
            for (const auto& house : maker.houses) {
                const auto found = makers.find(house);
                if (found == makers.end() || found->second.maker.kind != Maker::Kind::building) wrong("There is no [building " + house + "]");
            }
            for (const auto* drawings : {&maker.middle, &maker.beside, &maker.laterMiddle}) {
                for (const auto& drawing : *drawings) {
                    if (!structures.contains(drawing)) wrong("There is no structures/" + drawing + ".txt");
                }
            }
        }
        for (const auto& [name, scene] : game.scenes) {
            const Section section = othersOf(scene);
            Fields fields(section);
            Sizes& size = sizes[name];
            size.biome = fields.number("biome size", size.biome);
            if (size.biome < 8 || size.biome > 10000) throw ProjectError(scene.file, 1, "'biome size' should be from 8 to 10000");
            size.climate = fields.number("climate size", size.biome * 8);
            if (size.climate < 32 || size.climate > 100000) throw ProjectError(scene.file, 1, "'climate size' should be from 32 to 100000");
            std::istringstream starts(lowercase(fields.text("start climate", "")));
            for (std::string piece; std::getline(starts, piece, ',');) {
                const auto climate = std::find(climateNames.begin(), climateNames.end(), trimmed(piece));
                if (climate == climateNames.end()) throw ProjectError(scene.file, 1, "'start climate' should be some of cold, cool, warm and hot");
                size.start.push_back(static_cast<std::size_t>(climate - climateNames.begin()));
            }
            if (fields.find("temperature")) size.warmth = fields.number("temperature", 0);
            if (size.warmth && (*size.warmth < -273 || *size.warmth > 5000)) throw ProjectError(scene.file, 1, "'temperature' should be from -273 to 5000 degrees");
            size.core = fields.number("core heat", size.core);
            if (size.core < -273 || size.core > 10000) throw ProjectError(scene.file, 1, "'core heat' should be from -273 to 10000 degrees");
            size.caves.size = fields.number("cave size", size.caves.size);
            size.caves.tall = fields.number("cave height", size.caves.tall);
            size.caves.share = fields.number("cave share", size.caves.share);
            if (size.caves.size < 16 || size.caves.size > 10000 || size.caves.tall < 8 || size.caves.tall > 10000) throw ProjectError(scene.file, 1, "'cave size' should be from 16 and 'cave height' from 8, to 10000");
            if (size.caves.share < 0 || size.caves.share > 1) throw ProjectError(scene.file, 1, "'cave share' should be from 0 to 1");
            size.snow = fields.text("snow", "");
            size.snowBelow = fields.number("snow below", size.snowBelow);
        }
        for (const auto& [scene, section] : game.others) {
            if (section.kind == "biome") {
                biomes.push_back(readBiome(section, scene));
                if (section.name.empty()) throw ProjectError(section.file, section.line, "This needs a name, such as [biome desert]");
                const std::string& climate = biomes.back().climate;
                if (!climate.empty() && std::find(climateNames.begin(), climateNames.end(), climate) == climateNames.end()) throw ProjectError(section.file, section.line, "'climate' should be cold, cool, warm or hot");
            } else if (section.kind == "volcano") {
                volcanoes.push_back(readVolcano(section, scene));
            } else if (section.kind == "rare") {
                rares.push_back(readRare(section, scene));
            } else if (section.kind == "ocean" || section.kind == "lake" || section.kind == "river" || section.kind == "island") {
                waters.push_back(readWater(section, scene));
            } else if (section.kind == "waters") {
                if (scene.empty()) throw ProjectError(section.file, section.line, "[waters] belongs in a scene");
                if (!waterRules.emplace(scene, readWaters(section)).second) throw ProjectError(section.file, section.line, "A scene can only have one [waters]");
            } else if (section.kind == "built") {
                if (scene.empty()) throw ProjectError(section.file, section.line, "[built] belongs in a scene");
                if (!built.emplace(scene, readBuilt(section)).second) throw ProjectError(section.file, section.line, "A scene can only have one [built]");
            } else if (section.kind == "plant" || section.kind == "structure" || section.kind == "structures") growths.push_back(readGrowth(section, scene, structures, makers));
        }
        structures_ = std::move(structures);
        makers_ = std::move(makers);
        rooms_ = std::move(rooms);
        whenFound_ = std::move(whenFound);
        foundIn_ = std::move(foundIn);
        ores_ = std::move(ores);
        rocks_ = std::move(rocks);
        deposits_ = std::move(deposits);
        hollows_ = std::move(hollows);
        caves_ = std::move(caves);
        biomes_ = std::move(biomes);
        for (const auto& one : waters) {
            if (!waterRules.contains(one.scene)) throw ProjectError(one.file, one.line, "This needs a [waters] in the same scene, which says what 'fluid' is in it");
        }
        volcanoes_ = std::move(volcanoes);
        rares_ = std::move(rares);
        waters_ = std::move(waters);
        waterRules_ = std::move(waterRules);
        growths_ = std::move(growths);
        sizes_ = std::move(sizes);
        built_ = std::move(built);
        changeWorlds();
    }

    [[nodiscard]] bool shows() const override { return true; }
    void check(const GameData&) override {
        try {
            if (!whenFound_.empty()) commands_->check(whenFound_);
        } catch (const std::exception& problem) {
            throw ProjectError(foundIn_.file, foundIn_.line, problem.what());
        }
    }
    void enter(Project& project, const RunningScene& scene) override {
        scene_ = scene.name;
        project_ = &project;
        found_.clear();
        until_ = 1;
    }
    void save(SaveData& data) const override {
        for (const auto& place : found_) data["places found"][place] = "yes";
    }
    void restore(const SaveData& data) override {
        found_.clear();
        if (const auto places = data.find("places found"); places != data.end()) {
            for (const auto& [place, yes] : places->second) found_.insert(place);
        }
    }
    // Places with a name are found once. Every player finds them alone.
    void tick(double seconds) override {
        if (whenFound_.empty() || !project_ || project_->paused() || (until_ -= seconds) > 0) return;
        until_ = 1;
        const Doer doer{scene_, project_->player(), 0};
        const std::string name = commands_->read("place name", doer).value_or("none");
        if (name != "none" && found_.insert(name).second) (void)commands_->run(whenFound_, doer);
    }
    void leave() override {
        scene_.clear();
        project_ = nullptr;
    }

private:
    static std::tuple<int, std::string, std::optional<Vec3>> panelIn(const std::string& rest) {
        static const std::array<std::string, 6> sides{"west", "east", "below", "above", "north", "south"};
        const auto space = rest.find(' ');
        const auto side = std::find(sides.begin(), sides.end(), rest.substr(0, space));
        if (side == sides.end() || space == std::string::npos) throw CommandError("This should begin with west, east, below, above, north or south, and then the name of a block");
        const auto [name, at] = nameAndPlace(trimmed(rest.substr(space)));
        return {static_cast<int>(side - sides.begin()), name, at};
    }
    static std::pair<std::string, std::optional<Vec3>> nameAndPlace(const std::string& rest) {
        const auto at = rest.find(" at ");
        if (at == std::string::npos) {
            if (rest.empty()) throw CommandError("This needs a name");
            return {rest, std::nullopt};
        }
        const Section section{.settings = {{"at", trimmed(rest.substr(at + 4)), "", 0}}};
        try {
            return {trimmed(rest.substr(0, at)), Fields(section).vector("at", {})};
        } catch (const ProjectError&) {
            throw CommandError("'" + trimmed(rest.substr(at + 4)) + "' should be two or three numbers, such as 4, 0, 2");
        }
    }

    [[nodiscard]] const BlockGrid& gridOf(const std::string& scene) const {
        if (const BlockGrid* grid = blocks_->find(scene)) return *grid;
        throw BlocksError("This scene has no [landscape] to build in");
    }

    // What makes the world there, which can be another dimension.
    [[nodiscard]] const Built* builtAt(const std::string& scene, int x) const { return dynamic_cast<const Built*>(&gridOf(scene).landscape().part(x)); }
    [[nodiscard]] BlockPlace placeOf(const Doer& doer) const {
        if (doer.at) return blockAt(*doer.at);
        const Scene* scene = world_->findScene(scene_);
        for (const ObjectId id : {doer.object, doer.player}) {
            if (scene && id != 0 && scene->has(id)) return blockAt(scene->placement(id).position);
        }
        throw BlocksError("Say where, such as: at 4, 0, 2");
    }

    // "oaks, ford in cold"
    struct StartNear {
        std::vector<std::string> kinds;
        std::string in;
    };
    static StartNear startIn(const std::string& rest) {
        const auto in = rest.rfind(" in ");
        StartNear made{namesIn(rest.substr(0, in)), in == std::string::npos ? "" : trimmed(rest.substr(in + 4))};
        if (made.kinds.empty()) throw CommandError("Say near what, such as: start near village in cold");
        return made;
    }
    void startNear(const StartNear& wanted) {
        const BlockGrid* grid = project_ ? blocks_->find(scene_) : nullptr;
        if (!grid) return;
        const Scene* scene = world_->findScene(scene_);
        const ObjectId player = project_->player();
        const BlockPlace from = scene && player != 0 && scene->has(player) ? blockAt(scene->placement(player).position) : BlockPlace{};
        for (int within = 400; within <= startsWithin; within *= 2) {
            for (const auto& one : settlements(scene_, from, within, wanted.kinds)) {
                if (!wanted.in.empty() && !isIn(scene_, one.middle, wanted.in)) continue;
                // On the ground under the open sky, as close as there is room.
                for (int reach = 3; reach <= 60; ++reach) {
                    for (int side = 0; side < 8; ++side) {
                        const int dx = std::array{1, -1, 0, 0, 1, 1, -1, -1}[static_cast<std::size_t>(side)] * reach, dz = std::array{0, 0, 1, -1, 1, -1, 1, -1}[static_cast<std::size_t>(side)] * reach;
                        if (grid->flat() && dz != 0) continue;
                        BlockPlace at{one.middle.x + dx, 0, one.middle.z + dz};
                        at.y = grid->landscape().surface(at.x, at.z);
                        const BlockId below = grid->at({at.x, at.y - 1, at.z});
                        bool open = below != air && grid->kinds().kind(below).solid;
                        for (int up = 0; up < 14 && open; ++up) open = grid->at({at.x, at.y + up, at.z}) == air;
                        if (open) return project_->setStart({static_cast<double>(at.x), static_cast<double>(at.y), static_cast<double>(at.z)});
                    }
                }
            }
        }
        throw CommandError("There is none of these near enough to start at");
    }

    // Worlds that are already there follow what is built in the scene now.
    void changeWorlds() {
        std::erase_if(worlds_, [](const auto& world) { return world.expired(); });
        for (const auto& each : worlds_) {
            const auto world = each.lock();
            const BlockGrid* grid = blocks_->find(world->scene());
            if (!grid || &grid->landscape().part(0) != world.get()) continue;
            const BuiltBlocks before = world->blocks();
            const auto found = built_.find(world->scene());
            const BuiltBlocks now = found == built_.end() ? BuiltBlocks{} : found->second;
            world->use(now, grid->kinds());
            const auto change = [&](const BlockPlace& at, BlockId block, BlockTurn turn) {
                if (grid->at(at) != block || grid->turnAt(at) != turn) blocks_->setBlock(world->scene(), at, block, turn);
            };
            for (const auto& [at, one] : now) {
                const auto old = before.find(at);
                if (old != before.end() && old->second == one) continue;
                const auto id = one.block.empty() ? std::optional(air) : grid->kinds().find(one.block);
                if (id) change(at, *id, one.turn);
            }
            for (const auto& [at, one] : before) {
                if (now.contains(at)) continue;
                const auto natural = world->natural(at);
                change(at, natural.block, natural.turn);
            }
        }
    }

    static std::vector<std::string> namesIn(const std::string& text) {
        std::vector<std::string> all;
        std::istringstream words(text);
        for (std::string name; std::getline(words, name, ',');) all.push_back(trimmed(name));
        return all;
    }

    static RocksData readRocks(const Section& section, const std::string& scene) {
        const auto wrong = [&](const std::string& what) { throw ProjectError(section.file, section.line, what); };
        if (section.name.empty()) wrong("This needs a name, such as [rocks upper]");
        Fields fields(section);
        RocksData made{.scene = scene, .pool = namesIn(fields.text("pool", "")), .biomes = namesIn(fields.text("biomes", "")), .file = section.file, .line = section.line};
        made.rocks.name = section.name;
        if (made.pool.empty()) wrong("Say which rocks there are, such as: pool = limestone, sandstone");
        const std::string thick = fields.text("thick", "");
        if (!thick.empty()) {
            const auto range = wholeNumbers(thick);
            if (!range || range->empty() || range->size() > 2 || range->front() < 0 || range->back() < 1 || range->back() < range->front()) wrong("'thick' should be one or two whole numbers of meters, such as: thick = 0, 20");
            made.rocks.thinnest = range->front();
            made.rocks.thickest = range->back();
        }
        const double region = fields.number("region", made.rocks.region);
        if (region < 16 || region > 100000 || region != std::floor(region)) wrong("'region' should be a whole number from 16 to 100000");
        made.rocks.region = static_cast<int>(region);
        made.rocks.fromCore = fields.yes("from core", false);
        if (made.rocks.fromCore && thick.empty()) wrong("Say how much of it lies on the core, such as: thick = 10, 20");
        fields.finish();
        return made;
    }

    static DepositData readDeposit(const Section& section, const std::string& scene) {
        const auto wrong = [&](const std::string& what) { throw ProjectError(section.file, section.line, what); };
        if (section.name.empty()) wrong("This needs a name, such as [deposit clay]");
        Fields fields(section);
        DepositData made{.scene = scene, .block = fields.text("block", section.name), .in = namesIn(fields.text("in", "")), .over = namesIn(fields.text("over", "")), .biomes = namesIn(fields.text("biomes", "")), .file = section.file, .line = section.line};
        Deposit& one = made.deposit;
        const double every = fields.number("every", one.every), below = fields.number("below", 0);
        if (every < 4 || every > 10000 || every != std::floor(every)) wrong("'every' should be a whole number from 4 to 10000");
        one.every = static_cast<int>(every);
        one.chance = fields.number("chance", one.chance);
        if (one.chance < 0 || one.chance > 1) wrong("'chance' should be from 0 to 1");
        one.size = fields.number("size", one.size);
        if (one.size < 1 || one.size > 32) wrong("'size' should be from 1 to 32");
        one.thick = fields.number("thick", one.thick);
        if (one.thick < 1 || one.thick > 32) wrong("'thick' should be from 1 to 32");
        if (below < 0 || below > 100 || below != std::floor(below)) wrong("'below' is how many blocks of ground lie on top of it");
        one.below = static_cast<int>(below);
        fields.finish();
        return made;
    }

    static OreData readOre(const Section& section, const std::string& scene) {
        const auto wrong = [&](const std::string& what) { throw ProjectError(section.file, section.line, what); };
        if (section.name.empty()) wrong("This needs a name, such as [ore iron]");
        Fields fields(section);
        OreData made{.name = section.name, .scene = scene, .block = fields.text("block", section.name), .heart = fields.text("heart", ""), .sign = fields.text("sign", ""), .in = namesIn(fields.text("in", "")), .file = section.file, .line = section.line};
        if (made.in.empty()) wrong("Say which block it is in, such as: in = stone");
        const double every = fields.number("every", made.every);
        if (every < 4 || every > 1000 || every != std::floor(every)) wrong("'every' should be a whole number from 4 to 1000");
        made.every = static_cast<int>(every);
        made.chance = fields.number("chance", made.chance);
        if (made.chance < 0 || made.chance > 1) wrong("'chance' should be from 0 to 1");
        made.size = fields.number("size", made.size);
        if (made.size < 0.5 || made.size > 8) wrong("'size' should be from 0.5 to 8");
        made.thick = fields.number("thick", made.size);
        if (made.thick < 0.5 || made.thick > 8) wrong("'thick' should be from 0.5 to 8");
        made.signDepth = fields.number("sign depth", made.signDepth);
        if (made.signDepth < 0) wrong("'sign depth' is how many meters below its sign the ore can be");
        made.from = fields.number("from", made.from);
        made.to = fields.number("to", made.to);
        if (made.from < 0 || made.to < made.from) wrong("'from' and 'to' are meters below the surface, and 'to' is the deepest");
        fields.finish();
        return made;
    }

    static MakerData readMaker(const Section& section, const std::string& scene) {
        const auto wrong = [&](const std::string& what) { throw ProjectError(section.file, section.line, what); };
        if (section.name.empty()) wrong("This needs a name, such as [" + section.kind + " crypt]");
        Fields fields(section);
        MakerData made{.scene = scene, .file = section.file, .line = section.line};
        Maker& maker = made.maker;
        const bool dungeon = section.kind == "dungeon", village = section.kind == "village";
        maker.kind = dungeon ? Maker::Kind::dungeon : village ? Maker::Kind::village : Maker::Kind::building;
        made.called = namesIn(fields.text("called", ""));
        made.after = namesIn(fields.text("after", ""));
        maker.local = namesIn(fields.text("local", ""));
        if (const double since = fields.number("local since version", 1); since >= 1 && since <= 1e6 && since == std::floor(since)) maker.localSince = static_cast<int>(since);
        else wrong("'local since version' should be a whole number of 1 or more");
        if (made.called.empty() && !made.after.empty()) wrong("'after' needs 'called', which is the first part of the name");
        const auto whole = [&](const std::string& key, int usual, int low, int high) {
            const double number = fields.number(key, usual);
            if (number < low || number > high || number != std::floor(number)) wrong("'" + key + "' should be a whole number from " + std::to_string(low) + " to " + std::to_string(high));
            return static_cast<int>(number);
        };
        if (village) {
            made.houses = namesIn(fields.text("houses", ""));
            if (made.houses.empty()) wrong("Say which houses there are, such as: houses = cottage, inn");
            made.road = fields.text("road", "");
            if (made.road.empty()) wrong("Say what the road is made of, such as: road = gravel");
            made.middle = namesIn(fields.text("middle", ""));
            made.beside = namesIn(fields.text("beside", ""));
            made.laterMiddle = namesIn(fields.text("later middle", ""));
            maker.laterSince = whole("later since version", 1, 1, 1000000);
            maker.many = whole("many", 8, 1, 40);
            maker.streets = whole("streets", 1, 1, 2);
            maker.reach = whole("reach", 60, 20, 120);
            fields.finish();
            return made;
        }
        made.walls = namesIn(fields.text("walls", ""));
        if (made.walls.empty()) wrong("Say what it is made of, such as: walls = stone, brick");
        made.floor = fields.text("floor", made.walls.front());
        made.lamp = fields.text("lamp", "");
        made.stairs = fields.text("stairs", "");
        made.roofStairs = fields.text("roof stairs", "");
        made.ridge = fields.text("ridge", "");
        made.torch = fields.text("torch", "");
        made.themes = namesIn(fields.text("themes", ""));
        maker.fewest = whole("smallest", dungeon ? 5 : 7, dungeon ? 3 : 7, 31);
        maker.most = whole("biggest", dungeon ? 9 : 13, maker.fewest, 31);
        maker.tall = whole("height", dungeon ? 4 : 3, 3, dungeon ? 12 : 4);
        maker.floors = whole("floors", 1, 1, 8);
        if (!dungeon) maker.fewestFloors = whole("fewest floors", 1, 1, maker.floors);
        made.treasure = namesIn(fields.text("treasure", ""));
        if (dungeon) {
            made.roof = fields.text("roof", "");
            made.pillar = fields.text("pillar", "");
            made.sign = fields.text("sign", "");
            maker.entrance = fields.yes("entrance", false);
            maker.rooms = whole("rooms", 10, 1, 60);
            maker.depth = whole("depth", 16, maker.tall + 3, 200);
        } else {
            made.roof = fields.text("roof", made.floor);
            made.window = fields.text("window", "");
            made.inside = fields.text("inside", "");
            made.beams = fields.text("beams", "");
            maker.thinSince = whole("thin walls since version", 0, 0, 1000000);
            maker.plannedSince = whole("planned since version", 0, 0, 1000000);
            maker.basementFrom = whole("basement from", 0, 0, 31);
            made.bed = fields.text("bed", "");
            if (maker.plannedSince == 0 && (maker.basementFrom > 0 || !made.bed.empty())) wrong("'basement from' and 'bed' need 'planned since version', such as: planned since version = 1");
            if (maker.plannedSince > 0 && (maker.floors > 1 || maker.basementFrom > 0) && maker.most < 9) wrong("With stairs, 'biggest' should be 9 or more, so that there is room for them");
            made.furniture = namesIn(fields.text("furniture", ""));
            if (!made.furniture.empty() && !made.themes.empty()) wrong("With 'themes', the furniture belongs in each [room]");
            made.corner = fields.text("corners", "");
            made.foundation = fields.text("foundation", "");
            made.door = fields.text("door", "");
            made.secretDoor = fields.text("secret door", "");
            maker.hidden = fields.number("hidden rooms", made.secretDoor.empty() ? 0 : 0.3);
            if (maker.hidden < 0 || maker.hidden > 1) wrong("'hidden rooms' is a chance from 0 to 1");
            maker.pieces = whole("pieces", 0, 0, 100);
            maker.reach = maker.most / 2 + 8;
        }
        fields.finish();
        return made;
    }

    static RoomData readRoom(const Section& section, const std::string& scene) {
        const auto wrong = [&](const std::string& what) { throw ProjectError(section.file, section.line, what); };
        Fields fields(section);
        RoomData made{.scene = scene, .file = section.file, .line = section.line};
        RoomTheme& theme = made.theme;
        theme.name = section.name;
        const std::string level = lowercase(fields.text("level", "any"));
        if (level == "ground") theme.level = RoomTheme::Level::ground;
        else if (level == "upstairs") theme.level = RoomTheme::Level::upstairs;
        else if (level == "hidden") theme.level = RoomTheme::Level::hidden;
        else if (level == "basement") theme.level = RoomTheme::Level::basement;
        else if (level != "any") wrong("'level' should be any, ground, upstairs, basement or hidden");
        made.furniture = namesIn(fields.text("furniture", ""));
        made.middle = namesIn(fields.text("middle", ""));
        made.around = namesIn(fields.text("around", ""));
        made.onWalls = namesIn(fields.text("on walls", ""));
        made.ceiling = namesIn(fields.text("ceiling", ""));
        made.scattered = namesIn(fields.text("scattered", ""));
        made.treasure = namesIn(fields.text("treasure", ""));
        made.floor = fields.text("floor", "");
        made.pillar = fields.text("pillars", "");
        made.bars = fields.text("cells", "");
        const double pieces = fields.number("pieces", 0);
        if (pieces < 0 || pieces > 100 || pieces != std::floor(pieces)) wrong("'pieces' should be a whole number from 0 to 100");
        theme.pieces = static_cast<int>(pieces);
        theme.onWallsChance = fields.number("on walls chance", theme.onWallsChance);
        theme.ceilingChance = fields.number("ceiling chance", theme.ceilingChance);
        theme.scatteredChance = fields.number("scattered chance", theme.scatteredChance);
        for (const double one : {theme.onWallsChance, theme.ceilingChance, theme.scatteredChance}) {
            if (one < 0 || one > 1) wrong("A chance should be from 0 to 1");
        }
        fields.finish();
        return made;
    }

    static BiomeData readBiome(const Section& section, const std::string& scene) {
        const auto wrong = [&](const std::string& what) { throw ProjectError(section.file, section.line, what); };
        Fields fields(section);
        BiomeData made{.name = section.name, .scene = scene, .surface = fields.text("surface", ""), .under = fields.text("under", ""), .climate = lowercase(fields.text("climate", "")), .pond = fields.text("pond", ""), .groups = namesIn(fields.text("groups", "")), .file = section.file, .line = section.line};
        LandShape& land = made.land;
        land.height = fields.number("height", land.height);
        land.hills = fields.number("hills", land.hills);
        land.bumps = fields.number("bumps", land.bumps);
        land.bumpWidth = fields.number("bump width", land.bumpWidth);
        land.peaks = fields.number("peaks", land.peaks);
        land.peakWidth = fields.number("peak width", land.peakWidth);
        land.steps = fields.number("steps", land.steps);
        made.pondShare = fields.number("pond share", made.pondShare);
        const double deep = fields.number("pond depth", made.pondDepth);
        fields.finish();
        if (std::abs(land.height) > 1000 || std::abs(land.bumps) > 1000 || land.peaks < 0 || land.peaks > 1000) wrong("'height', 'bumps' and 'peaks' can be 1000 meters at most");
        if (land.hills < 0 || land.hills > 10) wrong("'hills' should be from 0 to 10, and 1 is as much as usual");
        if (land.bumpWidth < 4 || land.peakWidth < 4) wrong("'bump width' and 'peak width' should be at least 4 meters");
        if (land.steps < 0 || land.steps > 200) wrong("'steps' should be from 0 to 200 meters");
        if (made.pondShare < 0 || made.pondShare > 1) wrong("'pond share' should be from 0 to 1");
        if (deep < 1 || deep > 6 || deep != std::floor(deep)) wrong("'pond depth' should be a whole number from 1 to 6");
        made.pondDepth = static_cast<int>(deep);
        return made;
    }

    static WatersData readWaters(const Section& section) {
        const auto wrong = [&](const std::string& what) { throw ProjectError(section.file, section.line, what); };
        Fields fields(section);
        WatersData made{.fluid = fields.text("fluid", ""), .ice = fields.text("ice", ""), .file = section.file, .line = section.line};
        const double level = fields.number("level", 0), since = fields.number("since version", 0);
        made.rules.freezes = fields.number("ice below", made.rules.freezes);
        fields.finish();
        if (made.fluid.empty()) wrong("This needs a 'fluid', such as: fluid = water");
        if (level != std::floor(level) || std::abs(level) > 1000) wrong("'level' should be a whole number from -1000 to 1000");
        if (since != std::floor(since) || since < 0 || since > 1000000) wrong("'since version' should be a whole number from 0 to 1000000");
        made.rules.level = static_cast<int>(level);
        made.rules.since = static_cast<int>(since);
        return made;
    }
    static WaterData readWater(const Section& section, const std::string& scene) {
        const auto wrong = [&](const std::string& what) { throw ProjectError(section.file, section.line, what); };
        if (section.name.empty()) wrong("This needs a name, such as [" + section.kind + " blue]");
        if (scene.empty()) wrong("This belongs in a scene");
        Fields fields(section);
        WaterData made{.scene = scene, .biomes = namesIn(fields.text("biomes", "")), .beaches = namesIn(fields.text("beaches", "")), .file = section.file, .line = section.line};
        WaterKind& one = made.kind;
        one.name = section.name;
        if (section.kind == "ocean") one = {.name = section.name, .ocean = true, .depth = 24, .beach = 14};
        else if (section.kind == "lake") one = {.name = section.name, .ocean = true, .lake = true, .share = 0.06, .size = 260, .depth = 9, .slope = 30, .valley = 50, .beach = 4};
        else if (section.kind == "island") one = {.name = section.name, .island = true, .share = 0.15, .size = 420};
        else one = {.name = section.name, .size = 700, .depth = 4, .valley = 45, .beach = 3};
        const auto within = [&](const std::string& key, double usual, double low, double high) {
            const double number = fields.number(key, usual);
            if (!(number >= low && number <= high)) wrong("'" + key + "' should be from " + textOf(low) + " to " + textOf(high));
            return number;
        };
        one.size = within("size", one.size, 100, 100000);
        if (one.island) {
            one.share = within("share", one.share, 0, 1);
            one.away = within("away", one.away, 0, 2000);
            one.height = within("height", one.height, 0, 200);
            fields.finish();
            if (made.biomes.empty()) wrong("This needs 'biomes', the names of one or more [biome] that are only there");
            if (!made.beaches.empty()) wrong("The beaches of an island are those of the ocean around it");
            return made;
        }
        one.valley = within("valley", one.valley, 8, 400);
        one.beach = within("beach", made.beaches.empty() ? 0 : std::min(one.beach, one.valley / 2), 0, one.valley / 2);
        const double depth = within("depth", one.depth, 1, 200);
        if (depth != std::floor(depth)) wrong("'depth' should be a whole number of meters");
        one.depth = static_cast<int>(depth);
        if (one.ocean) {
            one.share = within("share", one.share, 0, 1);
            one.slope = within("slope", one.slope, 4, 2000);
        } else one.width = within("width", one.width, 3, 200);
        fields.finish();
        if (made.biomes.empty()) wrong("This needs 'biomes', the names of one or more [biome] that are only there");
        return made;
    }

    static VolcanoData readVolcano(const Section& section, const std::string& scene) {
        const auto wrong = [&](const std::string& what) { throw ProjectError(section.file, section.line, what); };
        if (section.name.empty()) wrong("This needs a name, such as [volcano fire mountain]");
        Fields fields(section);
        VolcanoData made{.biome = fields.text("biome", ""), .lava = fields.text("lava", ""), .wall = fields.text("wall", ""), .file = section.file, .line = section.line};
        VolcanoKind& one = made.kind;
        one.name = section.name;
        one.scene = scene;
        const auto within = [&](const std::string& key, double usual, double low, double high, bool whole) {
            const double number = fields.number(key, usual);
            if (!(number >= low && number <= high) || (whole && number != std::floor(number))) wrong("'" + key + "' should be a " + (whole ? "whole " : "") + "number from " + textOf(low) + " to " + textOf(high));
            return number;
        };
        one.every = within("every", one.every, 64, 100000, true);
        one.chance = within("chance", one.chance, 0, 1, false);
        one.radius = static_cast<int>(within("radius", one.radius, 16, 400, true));
        one.height = static_cast<int>(within("height", one.height, 8, 300, true));
        one.crater = static_cast<int>(within("crater", one.crater, 4, one.radius / 2, true));
        one.depth = static_cast<int>(within("crater depth", one.depth, 2, one.height, true));
        one.lavaDepth = static_cast<int>(within("lava depth", one.lavaDepth, 1, 30, true));
        one.pipe = within("pipe", one.pipe, 0, one.crater * craterFlat, false);
        one.heat = within("heat", one.heat, 0, 1000, false);
        one.warms = within("warms", one.warms, 1, 5000, false);
        one.since = static_cast<int>(within("since version", 0, 0, 1000000, true));
        fields.finish();
        if (made.lava.empty() || made.wall.empty()) wrong("This needs 'lava', the fluid in its crater, and 'wall', the block around that");
        if (one.every < 2 * std::max<double>(one.warms, one.radius)) wrong("'every' should be at least twice as much as 'warms' and 'radius', because each volcano needs that much of the world");
        return made;
    }

    static RareData readRare(const Section& section, const std::string& scene) {
        const auto wrong = [&](const std::string& what) { throw ProjectError(section.file, section.line, what); };
        if (section.name.empty()) wrong("This needs a name, such as [rare storm lands]");
        Fields fields(section);
        RareData made{.biome = fields.text("biome", section.name), .file = section.file, .line = section.line};
        RareKind& one = made.kind;
        one.name = section.name;
        one.scene = scene;
        const auto within = [&](const std::string& key, double usual, double low, double high, bool whole) {
            const double number = fields.number(key, usual);
            if (!(number >= low && number <= high) || (whole && number != std::floor(number))) wrong("'" + key + "' should be a " + (whole ? "whole " : "") + "number from " + textOf(low) + " to " + textOf(high));
            return number;
        };
        one.every = within("every", one.every, 64, 100000, true);
        one.chance = within("chance", one.chance, 0, 1, false);
        one.radius = static_cast<int>(within("radius", one.radius, 16, 1000, true));
        one.height = within("height", one.height, -100, 200, false);
        one.crags = within("crags", one.crags, 0, 200, false);
        one.since = static_cast<int>(within("since version", 0, 0, 1000000, true));
        fields.finish();
        if (one.every < 2 * one.radius) wrong("'every' should be at least twice as much as 'radius'");
        return made;
    }

    static HollowData readHollow(const Section& section, const std::string& scene) {
        const auto wrong = [&](const std::string& what) { throw ProjectError(section.file, section.line, what); };
        Fields fields(section);
        HollowData made{.scene = scene};
        Hollow& one = made.hollow;
        const std::string shape = lowercase(fields.text("shape", "tunnels"));
        if (shape == "tunnels") one.shape = Hollow::Shape::tunnels;
        else if (shape == "halls") one = {.shape = Hollow::Shape::halls, .size = 48, .wide = 20, .share = 0.08, .from = 20};
        else if (shape == "cracks") one = {.shape = Hollow::Shape::cracks, .size = 60, .wide = 8, .share = 0.15, .from = 0, .to = 40};
        else if (shape == "shafts") one = {.shape = Hollow::Shape::shafts, .size = 120, .wide = 7, .share = 0.4, .from = 0, .to = 50};
        else if (shape == "slopes") one = {.shape = Hollow::Shape::slopes, .size = 110, .wide = 5, .share = 0.6, .from = 0, .to = 45};
        else wrong("'shape' should be tunnels, halls, cracks, shafts or slopes");
        one.size = fields.number("size", one.size);
        one.wide = fields.number(one.shape == Hollow::Shape::halls ? "tall" : "wide", one.wide);
        one.share = fields.number("share", one.share);
        one.from = fields.number("from", one.from);
        one.to = fields.number("to", one.to);
        fields.finish();
        if (one.size < 8 || one.size > 10000) wrong("'size' should be from 8 to 10000 meters");
        if (one.wide < 1 || one.wide > one.size) wrong("How wide or tall it is should be from 1 meter to its 'size'");
        if (one.share < 0 || one.share > 1) wrong("'share' should be from 0 to 1");
        if (one.from < 0 || one.to < one.from) wrong("'from' and 'to' are meters below the surface, and 'to' is the deeper one");
        return made;
    }

    CaveData readCave(const Section& section, const std::string& scene) const {
        const auto wrong = [&](const std::string& what) { throw ProjectError(section.file, section.line, what); };
        if (section.name.empty()) wrong("This needs a name, such as [cave crystal cave]");
        Fields fields(section);
        CaveData made{.scene = scene, .floor = fields.text("floor", ""), .walls = fields.text("walls", ""), .ceiling = fields.text("ceiling", ""), .pond = fields.text("pond", ""), .biomes = namesIn(fields.text("biomes", "")), .grows = namesIn(fields.text("grows", "")), .hangs = namesIn(fields.text("hangs", "")), .big = namesIn(fields.text("big", "")), .file = section.file, .line = section.line};
        Cave& one = made.cave;
        one.name = section.name;
        one.groups = namesIn(fields.text("groups", ""));
        one.from = fields.number("from", one.from);
        one.to = fields.number("to", one.to);
        one.share = fields.number("share", one.share);
        one.growsChance = fields.number("grows chance", one.growsChance);
        one.hangsChance = fields.number("hangs chance", one.hangsChance);
        one.pondShare = fields.number("pond share", one.pondShare);
        one.bigChance = fields.number("big chance", one.bigChance);
        const double length = fields.number("hangs length", one.hangsLength), every = fields.number("big every", one.bigEvery), tall = fields.number("grows length", one.growsLength);
        fields.finish();
        for (const double share : {one.share, one.growsChance, one.hangsChance, one.pondShare, one.bigChance}) {
            if (share < 0 || share > 1) wrong("A chance or share should be from 0 to 1");
        }
        if (one.to < one.from) wrong("'from' and 'to' are meters below the ground, and 'to' is the deeper one");
        if (length < 1 || length > longestHang || length != std::floor(length)) wrong("'hangs length' should be a whole number from 1 to " + std::to_string(longestHang));
        if (every < 4 || every > 200 || every != std::floor(every)) wrong("'big every' should be a whole number from 4 to 200");
        one.hangsLength = static_cast<int>(length);
        if (tall < 1 || tall > longestGrow || tall != std::floor(tall)) wrong("'grows length' should be a whole number from 1 to " + std::to_string(longestGrow));
        one.growsLength = static_cast<int>(tall);
        one.bigEvery = static_cast<int>(every);
        return made;
    }

    static std::uint32_t numberOf(const std::string& name) {
        std::uint32_t number = 2166136261u;
        for (const char letter : name) number = (number ^ static_cast<unsigned char>(letter)) * 16777619u;
        return number % 1000000;
    }
    template <typename Wrong> static Habits readHabits(Fields& fields, const Wrong& wrong) {
        Habits made;
        const auto within = [&](const std::string& name, double usual, double low, double high, bool whole) {
            const double number = fields.number(name, usual);
            if (number < low || number > high || (whole && number != std::floor(number))) wrong("'" + name + "' should be " + (whole ? "a whole number " : "") + "from " + textOf(low) + " to " + textOf(high));
            return number;
        };
        made.clumps = within("clumps", 0, 0, 2000, false);
        made.clearings = within("clearings", made.clearings, 0, 1, false);
        made.inClearings = fields.yes("in clearings", false);
        made.together = within("together", 0, 0, 2000, false);
        made.turns = fields.yes("turns", false);
        made.apart = static_cast<int>(within("apart", 0, 0, 1000, true));
        made.steepest = static_cast<int>(within("steepest", 0, 0, 50, true));
        made.nearPond = static_cast<int>(within("near pond", 0, 0, 8, true));
        made.coldest = within("coldest", made.coldest, -1000, 100000, false);
        made.hottest = within("hottest", made.hottest, -1000, 100000, false);
        made.waterFrom = static_cast<int>(within("water from", 0, 0, 200, true));
        made.waterTo = static_cast<int>(within("water to", made.waterFrom > 0 ? 200 : 0, 0, 200, true));
        if (made.waterTo < made.waterFrom) wrong("'water from' and 'water to' are meters of water, and 'to' is the deeper one");
        made.since = static_cast<int>(within("since version", 0, 0, 1000000, true));
        made.until = static_cast<int>(within("until version", made.until, 0, 1000000, true));
        if (made.inClearings && made.clumps <= 0) wrong("'in clearings' needs 'clumps', with the same number as what grows around them");
        return made;
    }

    static GrowthData readGrowth(const Section& section, const std::string& scene, const std::map<std::string, Structure>& structures, const std::map<std::string, MakerData>& makers) {
        const auto wrong = [&](const std::string& what) { throw ProjectError(section.file, section.line, what); };
        if (section.name.empty()) wrong("This needs a name, such as [" + section.kind + " oak]");
        GrowthData made{.name = section.name, .scene = scene, .file = section.file, .line = section.line};
        Fields fields(section);
        made.plant = section.kind == "plant";
        if (made.plant) made.block = fields.text("block", "");
        const auto& names = namesIn;
        const bool grid = section.kind == "structures";
        if (grid) {
            made.pool = names(fields.text("pool", ""));
            if (made.pool.empty()) wrong("Say which structures there are, such as: pool = house, tower");
            for (const auto& name : made.pool) {
                if (const auto maker = makers.find(name); maker != makers.end()) {
                    if (!maker->second.scene.empty() && maker->second.scene != scene) wrong("'" + name + "' belongs to another scene");
                    const int least = maker->second.maker.dungeon() ? 4 * maker->second.maker.pitch() : 2 * maker->second.maker.reach + 1;
                    if (fields.number("every", 200) < least) wrong("'every' should be at least " + std::to_string(least) + " for '" + name + "'");
                    continue;
                }
                const auto found = structures.find(name);
                if (found == structures.end()) wrong("There is no structures/" + name + ".txt");
                if (found->second.reach * 2 + 1 > fields.number("every", 200)) wrong("The structure '" + name + "' is wider than the grid");
            }
        } else if (made.plant && fields.find("pool")) {
            made.pool = names(fields.text("pool", ""));
            if (made.pool.empty() || !made.block.empty()) wrong("'pool' should be a list of blocks and structures, without a 'block'");
            made.forms = names(fields.text("forms", ""));
            for (const auto& form : made.forms) {
                if (form != "usual" && std::none_of(made.pool.begin(), made.pool.end(), [&](const std::string& name) { return structures.contains(name + form); })) wrong("There is no structures/" + made.pool.front() + form + ".txt, or one for another name in the pool");
            }
            for (const auto& name : made.pool) {
                if (!made.forms.empty() && std::none_of(made.forms.begin(), made.forms.end(), [&](const std::string& form) { return form == "usual" || structures.contains(name + form); })) wrong("'" + name + "' has none of these forms");
            }
        } else if (made.block.empty()) made.structure = fields.text("structure", section.name);
        if (!made.structure.empty() && !structures.contains(made.structure)) wrong("There is no structures/" + made.structure + ".txt");
        if (grid && fields.find("height")) {
            const double height = fields.number("height", 0);
            if (height != std::floor(height) || std::abs(height) > 2000) wrong("'height' should be a whole number of meters");
            if (fields.find("sink")) wrong("Use 'height' or 'sink', and not both");
            if (std::any_of(made.pool.begin(), made.pool.end(), [&](const std::string& name) { return makers.contains(name); })) wrong("'height' is only for structures from a drawing");
            made.height = static_cast<int>(height);
        }
        if (grid) {
            const double since = fields.number("since version", 0);
            if (since != std::floor(since) || since < 0 || since > 1000000) wrong("'since version' should be a whole number from 0 to 1000000");
            made.habits.since = static_cast<int>(since);
        }
        const double every = fields.number("every", grid ? 200 : section.kind == "plant" ? 6 : 48), sink = fields.number("sink", 0);
        made.chance = fields.number("chance", grid ? 0.5 : 1);
        made.on = fields.text("on", "");
        made.biomes = names(fields.text("biomes", ""));
        if (!grid && fields.find("at")) made.at = fields.vector("at", {});
        if (!grid) made.ground = fields.yes("on ground", true);
        if (made.plant) made.habits = readHabits(fields, wrong);
        fields.finish();
        if (every < 1 || every > 10000 || every != std::floor(every)) wrong("'every' should be a whole number of meters, from 1");
        if (made.chance < 0 || made.chance > 1) wrong("'chance' should be from 0 to 1");
        if (std::abs(sink) > 64 || sink != std::floor(sink)) wrong("'sink' should be a whole number of meters");
        made.every = static_cast<int>(every);
        made.sink = static_cast<int>(sink);
        if (made.habits.apart >= made.every) wrong("'apart' should be less than 'every'");
        return made;
    }

    // A piece for a room, such as 'desk < chair' or 'table ^ candle'. See RoomPiece.
    template <typename From, typename Block> static RoomPiece pieceOf(const std::string& text, const From& from, const Block& block) {
        RoomPiece made;
        char how = 0;
        for (std::size_t at = 0; at <= text.size();) {
            const auto next = std::min(text.find_first_of("<>^", at), text.size());
            const std::string name = trimmed(text.substr(at, next - at));
            if (name.empty()) throw ProjectError(from.file, from.line, "'" + text + "' should be a block, or something such as: desk < chair");
            const BlockId one = block(name, from.file, from.line);
            if (how == 0) made.block = one;
            else made.with.emplace_back(how, one);
            if (next == text.size()) break;
            how = text[next];
            at = next + 1;
        }
        return made;
    }
    // With the numbers of its blocks.
    template <typename Block> Maker makerOf(const MakerData& from, const Block& block) const {
        Maker made = from.maker;
        const auto one = [&](const std::string& name) { return block(name, from.file, from.line); };
        const auto all = [](const std::vector<std::string>& names, const auto& each) {
            std::vector<BlockId> found;
            for (const auto& name : names) found.push_back(each(name));
            return found;
        };
        made.walls = all(from.walls, one);
        made.treasure = all(from.treasure, one);
        if (!from.bed.empty()) made.bed = pieceOf(from.bed, from, block);
        for (const auto& [to, name] : {std::pair{&made.floor, &from.floor}, {&made.roof, &from.roof}, {&made.lamp, &from.lamp}, {&made.window, &from.window}, {&made.stairs, &from.stairs}, {&made.roofStairs, &from.roofStairs},
                                       {&made.ridge, &from.ridge}, {&made.corner, &from.corner}, {&made.foundation, &from.foundation}, {&made.door, &from.door}, {&made.secretDoor, &from.secretDoor}, {&made.torch, &from.torch},
                                       {&made.sign, &from.sign}, {&made.inside, &from.inside}, {&made.beams, &from.beams}, {&made.pillar, &from.pillar}, {&made.road, &from.road}}) {
            *to = one(*name);
        }
        for (const auto& name : from.themes) {
            const RoomData& room = rooms_.at(name);
            const auto its = [&](const std::string& piece) { return block(piece, room.file, room.line); };
            RoomTheme& theme = made.themes.emplace_back(room.theme);
            for (const auto& piece : room.furniture) theme.furniture.push_back(pieceOf(piece, room, block));
            for (const auto& piece : room.middle) theme.middle.push_back(pieceOf(piece, room, block));
            theme.around = all(room.around, its);
            theme.onWalls = all(room.onWalls, its);
            theme.ceiling = all(room.ceiling, its);
            theme.scattered = all(room.scattered, its);
            theme.treasure = all(room.treasure, its);
            theme.floor = its(room.floor);
            theme.pillar = its(room.pillar);
            theme.bars = its(room.bars);
        }
        if (!from.furniture.empty()) {
            RoomTheme& theme = made.themes.emplace_back();
            theme.pieces = from.maker.pieces;
            for (const auto& piece : from.furniture) theme.furniture.push_back({one(piece), {}});
        }
        return made;
    }

    // Adds what belongs to one scene to its landscape.
    std::shared_ptr<const Landscape> grown(std::shared_ptr<const Landscape> base, const LandscapeSettings& settings, const BlockKinds& kinds) {
        const auto block = [&](const std::string& name, const std::string& file, int line) {
            if (name.empty()) return air;
            if (const auto id = kinds.find(name)) return *id;
            if (const auto id = kinds.find(name + " " + std::to_string(mostFluid))) return *id; // a full block of a fluid
            throw ProjectError(file, line, "There is no block or tile named '" + name + "'");
        };
        const auto here = [&](const std::string& scene) { return scene.empty() || scene == settings.scene; };
        std::vector<Biome> biomes;
        for (const auto& biome : biomes_) {
            if (!here(biome.scene)) continue;
            Biome made{.name = biome.name, .surface = block(biome.surface, biome.file, biome.line), .under = block(biome.under, biome.file, biome.line), .land = biome.land, .pond = block(biome.pond, biome.file, biome.line), .pondShare = biome.pondShare, .pondDepth = biome.pondDepth, .groups = biome.groups};
            if (!biome.climate.empty()) made.climate = static_cast<std::size_t>(std::find(climateNames.begin(), climateNames.end(), biome.climate) - climateNames.begin());
            made.ofWater = std::any_of(waters_.begin(), waters_.end(), [&](const WaterData& water) {
                const auto in = [&](const std::vector<std::string>& names) { return std::find(names.begin(), names.end(), biome.name) != names.end(); };
                return here(water.scene) && (in(water.biomes) || in(water.beaches));
            }) || std::any_of(rares_.begin(), rares_.end(), [&](const RareData& rare) { return here(rare.kind.scene) && rare.biome == biome.name; });
            if (!biomes.empty() && biomes.front().climate.has_value() != made.climate.has_value()) throw ProjectError(biome.file, biome.line, "Give every biome of this scene a climate, or none of them");
            biomes.push_back(std::move(made));
        }
        std::vector<VolcanoKind> mountains;
        for (const auto& data : volcanoes_) {
            if (!here(data.kind.scene)) continue;
            VolcanoKind& made = mountains.emplace_back(data.kind);
            made.lava = block(data.lava, data.file, data.line);
            made.wall = block(data.wall, data.file, data.line);
            const auto biome = std::find_if(biomes.begin(), biomes.end(), [&](const Biome& one) { return one.name == data.biome; });
            if (biome == biomes.end()) throw ProjectError(data.file, data.line, "'biome' should be the name of a [biome] of this scene, which the mountain is then");
            made.biome = static_cast<std::size_t>(biome - biomes.begin());
        }
        const auto volcanoes = std::make_shared<const Volcanoes>(settings, std::move(mountains), base);
        std::vector<RareKind> rareKinds;
        for (const auto& data : rares_) {
            if (!here(data.kind.scene)) continue;
            RareKind& made = rareKinds.emplace_back(data.kind);
            const auto biome = std::find_if(biomes.begin(), biomes.end(), [&](const Biome& one) { return one.name == data.biome; });
            if (biome == biomes.end()) throw ProjectError(data.file, data.line, "'biome' should be the name of a [biome] of this scene, which is only there then");
            made.biome = static_cast<std::size_t>(biome - biomes.begin());
        }
        const auto rares = std::make_shared<const Rares>(settings, std::move(rareKinds));
        for (std::size_t i = 0; i < climateNames.size() && !biomes.empty() && biomes.front().climate; ++i) {
            if (std::none_of(biomes.begin(), biomes.end(), [&](const Biome& biome) { return biome.climate == i && !biome.ofWater; })) {
                throw BlocksError("There is no biome with 'climate = " + climateNames[i] + "'. Hot and cold places need cool and warm ones between them, so each climate needs a biome");
            }
        }
        const auto blocksOf = [&](const std::vector<std::string>& names, const auto& data) {
            std::vector<BlockId> all;
            for (const auto& name : names) all.push_back(block(name, data.file, data.line));
            return all;
        };
        const auto biomesOf = [&](const std::vector<std::string>& names, const auto& data) {
            std::vector<std::size_t> all;
            // A name can be of one biome, or of a climate or a group with more of them.
            for (const auto& name : names) {
                const std::size_t before = all.size();
                for (std::size_t i = 0; i < biomes.size(); ++i) {
                    const Biome& one = biomes[i];
                    if (one.name == name || (one.climate && climateNames[*one.climate] == name) || std::find(one.groups.begin(), one.groups.end(), name) != one.groups.end()) all.push_back(i);
                }
                if (all.size() == before) throw ProjectError(data.file, data.line, "There is no [biome " + name + "], and no biome has it in its 'groups'");
            }
            std::sort(all.begin(), all.end());
            all.erase(std::unique(all.begin(), all.end()), all.end());
            return all;
        };
        std::vector<WaterKind> waterKinds;
        WaterRules waterRules;
        for (const auto& data : waters_) {
            if (!here(data.scene)) continue;
            if (settings.flat) throw ProjectError(data.file, data.line, "Oceans and rivers need a 3D world");
            const auto named = [&](const std::vector<std::string>& names) {
                std::vector<std::size_t> all;
                for (const auto& name : names) {
                    const auto found = std::find_if(biomes.begin(), biomes.end(), [&](const Biome& one) { return one.name == name; });
                    if (found == biomes.end()) throw ProjectError(data.file, data.line, "There is no [biome " + name + "]");
                    all.push_back(static_cast<std::size_t>(found - biomes.begin()));
                }
                return all;
            };
            if (waterKinds.size() >= mostWaters) throw ProjectError(data.file, data.line, "One scene can have " + std::to_string(mostWaters) + " oceans, lakes, rivers and islands at most");
            WaterKind& made = waterKinds.emplace_back(data.kind);
            made.biomes = named(data.biomes);
            made.beaches = named(data.beaches);
        }
        if (!waterKinds.empty()) {
            const WatersData& data = waterRules_.at(settings.scene);
            waterRules = data.rules;
            waterRules.fluid = block(data.fluid, data.file, data.line);
            waterRules.ice = block(data.ice, data.file, data.line);
            if (std::all_of(biomes.begin(), biomes.end(), [](const Biome& biome) { return biome.ofWater; })) throw ProjectError(data.file, data.line, "The land needs a [biome] too, which no ocean or river has");
        }
        const auto waters = std::make_shared<const Waters>(settings, waterRules, std::move(waterKinds), softly, softlyAbove);
        struct DrawnOne {
            std::shared_ptr<const Growth::Columns> columns;
            int reach = 0, tall = 1;
            bool plain = true;
        };
        std::map<std::string, DrawnOne> shapes;
        std::vector<Growth> growths;
        std::vector<Pool> pools;
        int above = 0;
        for (const auto& data : growths_) {
            if (!here(data.scene)) continue;
            Growth made{.every = data.every, .sink = data.sink, .chance = data.chance, .at = data.at, .ground = data.ground};
            made.on = block(data.on, data.file, data.line);
            made.plant = data.plant;
            // Where something stands follows from its name if it has a version, so that new ones can be added
            // before it later. Without one it follows from the order, as it always did.
            made.number = data.habits.since > 0 ? 1000000 + numberOf(data.name) : static_cast<std::uint32_t>(growths.size());
            made.habits = data.habits;
            made.biomes = biomesOf(data.biomes, data);
            int tall = 1;
            // Trees have round trunks, where there are any.
            const auto own = [&](BlockId id) { return data.plant && !settings.flat ? kinds.asGrown(id) : id; };
            const auto shape = [&](Growth& one, const std::string& name) {
                const Structure& structure = structures_.at(name);
                for (const auto& [place, piece] : structure.blocks) {
                    if (!settings.flat || place.z == 0) one.columns[{place.x, place.z}].push_back({place.y, own(block(piece.block, data.file, data.line)), piece.turn});
                }
                one.reach = structure.reach;
                tall = std::max(tall, structure.highest + 1);
            };
            if (data.plant && !data.pool.empty()) {
                int reach = 0, highest = 1;
                const auto shapeOf = [&](const std::string& name) {
                    auto known = shapes.find(name);
                    if (known == shapes.end()) {
                        Growth one;
                        tall = 1;
                        if (structures_.contains(name)) shape(one, name);
                        else one.columns[{0, 0}] = {{0, block(name, data.file, data.line)}};
                        // Something with a front or a direction stays as it was drawn.
                        const bool plain = std::none_of(one.columns.begin(), one.columns.end(), [](const auto& column) { return std::any_of(column.second.begin(), column.second.end(), [](const Growth::Piece& piece) { return piece.turn != BlockTurn{}; }); });
                        known = shapes.emplace(name, DrawnOne{std::make_shared<const Growth::Columns>(std::move(one.columns)), one.reach, tall, plain}).first;
                    }
                    reach = std::max(reach, known->second.reach);
                    highest = std::max(highest, known->second.tall);
                    return Growth::Choice::Form{known->second.columns, known->second.plain && data.habits.turns};
                };
                for (const auto& name : data.pool) {
                    Growth::Choice& choice = made.choices.emplace_back();
                    if (data.forms.empty()) choice.forms.push_back(shapeOf(name));
                    for (const auto& form : data.forms) {
                        if (form == "usual") choice.forms.push_back(shapeOf(name));
                        else if (structures_.contains(name + form)) choice.forms.push_back(shapeOf(name + form));
                    }
                }
                tall = highest;
                made.columns.clear();
                made.reach = reach;
                above = std::max(above, tall - std::min(data.sink, 0));
                growths.push_back(std::move(made));
                continue;
            }
            if (!data.pool.empty()) {
                Pool pool{.biomes = made.biomes, .on = made.on, .every = made.every, .sink = made.sink, .chance = made.chance, .height = data.height, .since = data.habits.since};
                for (const auto& name : data.pool) {
                    Growth& one = pool.choices.emplace_back();
                    one.name = name;
                    if (const auto maker = makers_.find(name); maker != makers_.end()) {
                        const MakerData& from = maker->second;
                        one.called = from.called;
                        one.after = from.after;
                        if (settings.flat) throw ProjectError(from.file, from.line, "Buildings and dungeons from rooms need a 3D world");
                        one.maker = makerOf(from, block);
                        const auto height = [](const Maker& house) { return house.floors * (house.tall + 1) + house.most / 2 + 4; };
                        if (one.maker->dungeon()) {
                            one.maker->reach = std::min((data.every - 1) / 2, 120);
                            if (one.maker->entrance) tall = std::max(tall, 7);
                        } else if (from.houses.empty()) tall = std::max(tall, height(*one.maker));
                        else {
                            for (const auto& house : from.houses) {
                                one.maker->houses.push_back(makerOf(makers_.at(house), block));
                                tall = std::max(tall, height(one.maker->houses.back()) + 8);
                            }
                            const auto draw = [&](const std::string& drawing) {
                                Growth drawn;
                                shape(drawn, drawing);
                                Drawn made;
                                for (const auto& [place, pieces] : drawn.columns) {
                                    for (const auto& piece : pieces) made.columns[place].push_back({piece.y, {piece.block, piece.turn}});
                                }
                                return made;
                            };
                            for (const auto& drawing : from.middle) one.maker->middle.push_back(draw(drawing));
                            for (const auto& drawing : from.laterMiddle) one.maker->laterMiddle.push_back(draw(drawing));
                            for (const auto& drawing : from.beside) one.maker->beside.push_back(draw(drawing));
                        }
                        one.reach = one.maker->reach;
                        pool.reach = std::max(pool.reach, one.reach);
                        continue;
                    }
                    shape(one, name);
                    pool.reach = std::max(pool.reach, one.reach);
                }
                above = std::max(above, tall - std::min(data.sink, 0));
                pools.push_back(std::move(pool));
                continue;
            }
            if (!data.block.empty()) made.columns[{0, 0}] = {{0, block(data.block, data.file, data.line)}};
            else shape(made, data.structure);
            // Something at a fixed place can be higher than the hills.
            if (data.at) tall += std::max(static_cast<int>(std::ceil(data.at->y)) + (data.ground ? 0 : -base->highest()), 0);
            above = std::max(above, tall - std::min(data.sink, 0));
            growths.push_back(std::move(made));
        }
        std::vector<Ore> ores;
        for (const auto& data : ores_) {
            if (!data.scene.empty() && data.scene != settings.scene) continue;
            // One of the whole game is only for the worlds that have its blocks.
            if (data.scene.empty() && (!kinds.find(data.block) || std::none_of(data.in.begin(), data.in.end(), [&](const std::string& in) { return kinds.find(in); })) && scene_ != settings.scene) continue;
            ores.push_back({data.name, block(data.block, data.file, data.line), blocksOf(data.in, data), data.every, data.chance, data.size, data.thick, data.from, data.to, block(data.heart, data.file, data.line), block(data.sign, data.file, data.line), data.signDepth});
        }
        std::vector<Rocks> rocks;
        for (const auto& data : rocks_) {
            if (!here(data.scene)) continue;
            Rocks& made = rocks.emplace_back(data.rocks);
            made.pool = blocksOf(data.pool, data);
            made.biomes = biomesOf(data.biomes, data);
        }
        std::vector<Deposit> deposits;
        for (const auto& data : deposits_) {
            if (!here(data.scene)) continue;
            Deposit& made = deposits.emplace_back(data.deposit);
            made.block = block(data.block, data.file, data.line);
            made.in = blocksOf(data.in, data);
            made.over = blocksOf(data.over, data);
            made.biomes = biomesOf(data.biomes, data);
        }
        Substances substances;
        for (std::size_t i = 1; i <= kinds.count(); ++i) {
            const BlockKind& kind = kinds.kind(static_cast<BlockId>(i));
            if (kind.material.empty()) continue;
            substances.blocks[static_cast<BlockId>(i)] = {kind.materialGroup, kind.material, kind.style};
            substances.styled.emplace(std::pair{kind.material, kind.style}, static_cast<BlockId>(i));
        }
        substances.plants.resize(std::max(biomes.size(), std::size_t{1}));
        for (const auto& growth : growths) {
            if (!growth.plant || growth.at || substances.blocks.empty()) continue;
            const auto look = [&](const Growth::Columns& columns, double share) {
                std::map<std::pair<std::string, std::string>, int> pieces;
                for (const auto& [place, all] : columns) {
                    for (const auto& piece : all) {
                        if (const auto found = substances.blocks.find(piece.block); found != substances.blocks.end()) ++pieces[{found->second.group, found->second.material}];
                    }
                }
                for (const auto& [what, many] : pieces) {
                    if (many < 3) continue; // no house comes out of a bush
                    if (growth.biomes.empty()) {
                        for (auto& one : substances.plants) one[what.first][what.second] += share;
                    } else for (const std::size_t biome : growth.biomes) substances.plants[biome][what.first][what.second] += share;
                }
            };
            const double share = growth.chance / (static_cast<double>(growth.every) * growth.every);
            look(growth.columns, share);
            for (const auto& choice : growth.choices) {
                if (!choice.forms.empty()) look(*choice.forms.front().columns, share / static_cast<double>(growth.choices.size()));
            }
        }
        Ground ground(settings, base->lowest(), std::move(rocks), std::move(deposits), std::move(ores));
        if (ground.anySign()) above = std::max(above, 1);
        const auto given = sizes_.find(settings.scene);
        const Sizes size = given == sizes_.end() ? Sizes{} : given->second;
        std::vector<Hollow> hollows;
        for (const auto& data : hollows_) {
            if (here(data.scene)) hollows.push_back(data.hollow);
        }
        std::vector<Cave> caves;
        for (const auto& data : caves_) {
            if (!here(data.scene)) continue;
            Cave& made = caves.emplace_back(data.cave);
            made.floor = block(data.floor, data.file, data.line);
            made.walls = block(data.walls, data.file, data.line);
            made.ceiling = block(data.ceiling, data.file, data.line);
            made.pond = block(data.pond, data.file, data.line);
            made.biomes = biomesOf(data.biomes, data);
            made.grows = blocksOf(data.grows, data);
            made.hangs = blocksOf(data.hangs, data);
            for (const auto& name : data.big) {
                const auto found = structures_.find(name);
                if (found == structures_.end()) throw ProjectError(data.file, data.line, "There is no structures/" + name + ".txt");
                auto& columns = made.big.emplace_back();
                for (const auto& [place, piece] : found->second.blocks) {
                    if (!settings.flat || place.z == 0) columns[{place.x, place.z}].emplace_back(place.y, block(piece.block, data.file, data.line));
                }
                made.bigReach = std::max(made.bigReach, found->second.reach);
                made.bigTall = std::max(made.bigTall, found->second.highest + 1);
            }
        }
        if (!caves.empty() && hollows.empty() && settings.caves) hollows.push_back({});
        if (!settings.caves) hollows.clear();
        const bool shaped = !volcanoes->empty() || !rares->empty() || !waters->empty() || std::any_of(biomes.begin(), biomes.end(), [](const Biome& biome) { return biome.land != LandShape{}; });
        const auto climate = std::make_shared<Climate>(base, settings, size.climate, size.core);
        // Mountains belong to a biome then, so the climate only follows from where a place is.
        if (shaped) climate->useLevel();
        if (size.warmth) climate->useOnly(*size.warmth);
        climate->startIn(size.start);
        if (!volcanoes->empty()) climate->useWarmth([volcanoes](int x, int z) { return volcanoes->warmth(x, z); });
        climates_[settings.scene] = climate;
        const Grown::Snow snow{size.snow.empty() ? air : block(size.snow, "", 0), size.snowBelow};
        if (!biomes.empty() || !growths.empty() || !pools.empty() || !ground.empty() || !hollows.empty() || snow.block != air) {
            const auto land = std::make_shared<const Land>(base, settings, std::move(biomes), size.biome, climate, volcanoes, rares, waters);
            if (shaped) climate->useHeights([land](int x, int z) { return land->surface(x, z); });
            auto under = std::make_unique<const Caves>(settings, base->lowest(), std::move(hollows), std::move(caves), size.caves, [land](int x, int z) { return land->surface(x, z); }, [land](int x, int z) { return land->biome(x, z); });
            base = std::make_shared<const Grown>(std::move(base), settings, land, climate, std::move(growths), std::move(pools), std::move(ground), std::move(under), volcanoes, rares, snow, above, std::move(substances));
        }
        const auto own = built_.find(settings.scene);
        if (own != built_.end()) {
            for (const auto& [at, one] : own->second) {
                if (!one.block.empty() && !kinds.find(one.block)) throw BlocksError("Something is built with '" + one.block + "', and there is no such block or tile");
            }
        }
        if (settings.roof > 0 || settings.islands > 0 || settings.sea != air) base = std::make_shared<const Shaped>(std::move(base), settings);
        const auto made = std::make_shared<Built>(std::move(base), settings.scene, settings.flat);
        made->use(own == built_.end() ? BuiltBlocks{} : own->second, kinds);
        worlds_.push_back(made);
        return made;
    }

    std::map<std::string, Structure> structures_;
    std::map<std::string, MakerData> makers_;
    std::map<std::string, RoomData> rooms_;
    Commands* commands_ = nullptr;
    Project* project_ = nullptr;
    std::string whenFound_;       // commands for a place with a name
    Section foundIn_;             // where they are written
    std::set<std::string> found_; // their names
    double until_ = 1;            // seconds until the next look
    std::vector<OreData> ores_;
    std::vector<RocksData> rocks_;
    std::vector<DepositData> deposits_;
    std::vector<HollowData> hollows_;
    std::vector<CaveData> caves_;
    std::vector<BiomeData> biomes_;
    std::vector<WaterData> waters_;
    std::map<std::string, WatersData> waterRules_; // by scene
    std::vector<VolcanoData> volcanoes_;
    std::vector<RareData> rares_;
    std::vector<GrowthData> growths_;
    std::map<std::string, Sizes> sizes_; // by scene
    std::map<std::string, std::shared_ptr<const Climate>> climates_; // by scene
    std::map<std::string, BuiltBlocks> built_; // by scene
    std::vector<std::weak_ptr<Built>> worlds_;
    std::string scene_;
    double warmer_ = 0; // see setWarmer
    World* world_ = nullptr;
    Blocks* blocks_ = nullptr;
    Assets* assets_ = nullptr;
    GameParts* parts_ = nullptr;
};

} // namespace

std::string wordsOf(const BuiltBlock& block) {
    std::string words = block.block.empty() ? "nothing" : block.block;
    if (block.turn == BlockTurn{}) return words;
    const Turn turn = degreesOf(block.turn);
    const auto whole = [](double degrees) { return std::to_string(static_cast<int>(std::lround(degrees))); };
    return words + " turned " + whole(turn.x) + ", " + whole(turn.y) + ", " + whole(turn.z);
}

BuiltBlocks readBuilt(const Section& section) {
    BuiltBlocks all;
    for (const auto& setting : section.settings) {
        const auto wrong = [&](const std::string& what) { throw ProjectError(setting.file, setting.line, what); };
        const auto at = setting.value.rfind(" at ");
        if (at == std::string::npos) wrong("Say what is where, such as: 1 = stone at 3 0 5, 3..7 1 5");
        const BuiltBlock block = readBlock(trimmed(setting.value.substr(0, at)), setting);
        std::istringstream places(setting.value.substr(at + 4));
        for (std::string place; std::getline(places, place, ',');) {
            std::array<std::pair<int, int>, 3> range;
            std::istringstream words(place);
            std::size_t count = 0;
            for (std::string word; words >> word; ++count) {
                const auto dots = word.find("..");
                const auto first = wholeNumbers(word.substr(0, dots)), last = dots == std::string::npos ? first : wholeNumbers(word.substr(dots + 2));
                if (count > 2 || !first || !last || first->size() != 1 || last->size() != 1 || last->front() < first->front()) wrong("'" + trimmed(place) + "' should be a place such as 3 0 5, or 3..7 0 5 for a row");
                range[count] = {first->front(), last->front()};
            }
            if (count != 3) wrong("'" + trimmed(place) + "' should be a place such as 3 0 5, or 3..7 0 5 for a row");
            double total = static_cast<double>(all.size());
            double own = 1;
            for (const auto& [first, last] : range) own *= last - first + 1.0;
            if (total + own > 1000000) wrong("That is more than a million blocks");
            for (int x = range[0].first; x <= range[0].second; ++x) {
                for (int y = range[1].first; y <= range[1].second; ++y) {
                    for (int z = range[2].first; z <= range[2].second; ++z) all[{x, y, z}] = block;
                }
            }
        }
    }
    return all;
}

std::vector<std::pair<std::string, std::string>> writeBuilt(const BuiltBlocks& blocks) {
    std::map<BuiltBlock, std::set<BlockPlace>> kinds;
    for (const auto& [at, block] : blocks) kinds[block].insert(at);
    std::vector<std::pair<std::string, std::string>> lines;
    for (auto& [block, places] : kinds) {
        std::string line;
        int count = 0;
        const auto end = [&] {
            if (!line.empty()) lines.emplace_back(std::to_string(lines.size() + 1), wordsOf(block) + " at " + line);
            line.clear();
            count = 0;
        };
        while (!places.empty()) {
            // The largest box that starts here: as long as it goes, then as wide, then as high.
            const BlockPlace low = *places.begin();
            BlockPlace high = low;
            const auto all = [&](const BlockPlace& from, const BlockPlace& to) {
                for (int x = from.x; x <= to.x; ++x) {
                    for (int y = from.y; y <= to.y; ++y) {
                        for (int z = from.z; z <= to.z; ++z) {
                            if (!places.contains({x, y, z})) return false;
                        }
                    }
                }
                return true;
            };
            while (places.contains({high.x + 1, low.y, low.z})) ++high.x;
            while (all({low.x, low.y, high.z + 1}, {high.x, low.y, high.z + 1})) ++high.z;
            while (all({low.x, high.y + 1, low.z}, {high.x, high.y + 1, high.z})) ++high.y;
            for (int x = low.x; x <= high.x; ++x) {
                for (int y = low.y; y <= high.y; ++y) {
                    for (int z = low.z; z <= high.z; ++z) places.erase({x, y, z});
                }
            }
            const auto range = [](int from, int to) { return std::to_string(from) + (to > from ? ".." + std::to_string(to) : ""); };
            line += (line.empty() ? "" : ", ") + range(low.x, high.x) + " " + range(low.y, high.y) + " " + range(low.z, high.z);
            if (++count == 24) end();
        }
        end();
    }
    return lines;
}

std::string structureText(const BuiltBlocks& blocks) {
    std::optional<BlockPlace> low, high;
    for (const auto& [at, block] : blocks) {
        if (block.block.empty()) continue;
        if (!low) low = high = at;
        low = BlockPlace{std::min(low->x, at.x), std::min(low->y, at.y), std::min(low->z, at.z)};
        high = BlockPlace{std::max(high->x, at.x), std::max(high->y, at.y), std::max(high->z, at.z)};
    }
    if (!low) throw BlocksError("There are no blocks in it");
    if (high->x - low->x >= 64 || high->y - low->y >= 64 || high->z - low->z >= 64) throw BlocksError("A building can be 64 blocks wide, high and deep at most");
    std::map<BuiltBlock, char> letters;
    std::set<char> used;
    const auto letterFor = [&](const BuiltBlock& block) {
        if (block.block.empty()) return '_';
        const auto known = letters.find(block);
        if (known != letters.end()) return known->second;
        // One from its own name when there is still one.
        for (const char letter : lowercase(block.block.starts_with("AI_") ? block.block.substr(3) : block.block) + "abcdefghijklmnopqrstuvwxyz0123456789!$%&*+-/:;<>?@^~|") {
            const bool fits = (letter >= 'a' && letter <= 'z') || (letter >= '0' && letter <= '9') || std::string("!$%&*+-/:;<>?@^~|").find(letter) != std::string::npos;
            if (fits && used.insert(letter).second) return letters[block] = letter;
        }
        throw BlocksError("There are too many different kinds of blocks in it");
    };
    std::string drawing;
    for (int y = low->y; y <= high->y; ++y) {
        drawing += "[layer]\n";
        for (int z = high->z; z >= low->z; --z) {
            drawing += std::to_string(high->z - z + 1) + " = ";
            for (int x = low->x; x <= high->x; ++x) {
                const auto found = blocks.find({x, y, z});
                drawing += found == blocks.end() ? '.' : letterFor(found->second);
            }
            drawing += "\n";
        }
    }
    std::string text = "# From the lowest layer up. Every line is a row from left to right, as seen from above.\n\n[blocks]\n";
    for (const auto& [block, letter] : letters) text += std::string(1, letter) + " = " + wordsOf(block) + "\n";
    return text + "\n" + drawing;
}

std::unique_ptr<Module> makeWorldBuilding() { return std::make_unique<WorldBuildingModule>(); }

} // namespace accursed
