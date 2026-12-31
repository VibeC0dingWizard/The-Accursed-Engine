// Made by AI
#pragma once

// Caves of several shapes, and what they are like inside: each [cave] has its own floor, walls and ceiling,
// and things that grow and hang there. Everything only depends on the seed and the place.

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <functional>
#include <map>
#include <memory>
#include <mutex>
#include <string>
#include <tuple>
#include <utility>
#include <vector>

#include "accursed/blocks/block_grid.hpp"
#include "climate.hpp"
#include "land.hpp"

namespace accursed {

// ---- Numbers worth changing ----
constexpr int noiseStep = 4;    // blocks. In between, the shape of a cave is a mix of the places around
constexpr int longestHang = 7;  // blocks
constexpr int longestGrow = 4;  // from the floor
constexpr int deepestFall = 12; // blocks that something big looks for a floor below it
constexpr double slopeAhead = 1.6;  // meters ahead for each meter that a way in goes down, so that anyone can walk it
constexpr int slopeRoof = 3;    // blocks of ground that a way in keeps above it, once it is under the ground
constexpr int safeStart = 40;   // meters around the middle of the world without a cave that is open at the top

// A [hollow]: one shape of cave.
struct Hollow {
    enum class Shape { tunnels, halls, cracks, shafts, slopes };
    Shape shape = Shape::tunnels;
    double size = 18, wide = 4.5; // meters from one to the next, and across
    double share = 1;             // of the world that has them
    double from = 5, to = 10000;  // meters below the surface. From 0 they are open at the top
};
// A [cave]: what a part of the underground is like.
struct Cave {
    std::string name;
    std::vector<std::string> groups;
    BlockId floor = air, walls = air, ceiling = air; // or air to leave the rock
    double from = 0, to = 10000;                     // meters below the usual ground
    double share = 1;                                // of its turns that it takes. The others go to caves that are not rare
    std::vector<std::size_t> biomes;                 // that are above it, or empty for any
    std::vector<BlockId> grows, hangs;               // on the floor, and down from the ceiling
    double growsChance = 0.1, hangsChance = 0.08;
    int hangsLength = 3, growsLength = 1;
    BlockId pond = air;
    double pondShare = 0.25;
    // Bigger things on the floor. The blocks of each, by x and z from its middle.
    using Columns = std::map<std::pair<int, int>, std::vector<std::pair<int, BlockId>>>;
    std::vector<Columns> big;
    int bigReach = 0, bigTall = 0, bigEvery = 10;
    double bigChance = 0.5;
};
struct CaveSizes {
    double size = 80, tall = 40; // meters from one [cave] to the next
    double share = 0.75;         // of the underground that has one at all
};

class Caves {
public:
    using Height = std::function<int(int, int)>;
    using Above = std::function<std::size_t(int, int)>;
    Caves(const LandscapeSettings& settings, int lowest, std::vector<Hollow> hollows, std::vector<Cave> caves, const CaveSizes& sizes, Height top, Above biome)
        : s_(settings), floor_(lowest + settings.coreDepth), hollows_(std::move(hollows)), caves_(std::move(caves)), sizes_(sizes), top_(std::move(top)), biome_(std::move(biome)) {
        open_ = std::any_of(hollows_.begin(), hollows_.end(), [](const Hollow& one) { return one.from < 2 || one.shape == Hollow::Shape::slopes; });
        big_ = std::any_of(caves_.begin(), caves_.end(), [](const Cave& cave) { return !cave.big.empty(); });
    }

    [[nodiscard]] bool empty() const { return hollows_.empty(); }
    [[nodiscard]] bool anyOpen() const { return open_; }
    static constexpr std::size_t none = static_cast<std::size_t>(-1);
    [[nodiscard]] const Cave& cave(std::size_t number) const { return caves_[number]; }

    [[nodiscard]] bool hollow(int x, int y, int z) const {
        return !hollows_.empty() && cubeAt(cellOf(x, chunkSize), cellOf(y, chunkSize), cellOf(z, chunkSize))->at(x, y, z);
    }

    // Digs the caves out of one column, and then puts in what belongs there. rock has the ground without
    // ore and other patches, which stay as they are.
    void dig(int x, int z, int lowY, std::span<BlockId, chunkSize> blocks) const {
        eachPart(lowY, [&](const auto& cubeOf, int i, int y) {
            if (cubeOf->at(x, y, z)) blocks[static_cast<std::size_t>(i)] = air;
        }, x, z);
    }
    void dress(int x, int z, int top, int lowY, const std::array<BlockId, chunkSize>& rock, std::span<BlockId, chunkSize> blocks) const {
        if (caves_.empty()) return;
        eachPart(lowY, [&](const auto& cube, int i, int y) {
            if (cube->nothing) return;
            BlockId& block = blocks[static_cast<std::size_t>(i)];
            const auto open = [&](int dx, int dy, int dz) { return cube->at(x + dx, y + dy, z + dz); };
            if (open(0, 0, 0)) {
                if (block != air || y >= top - 1) return;
                const bool onFloor = !open(0, -1, 0);
                int up = 1;
                while (up <= longestHang && open(0, up, 0)) ++up;
                int down = 1; // to the floor
                while (down <= longestGrow && open(0, -down, 0)) ++down;
                if (!onFloor && up > longestHang && down > longestGrow) return;
                const std::size_t number = caveAt(x, y, z);
                if (number == none) return;
                const Cave& own = caves_[number];
                // Everything about it follows from the lowest block of it.
                const int foot = y - down + 1;
                if (!own.grows.empty() && down <= own.growsLength && chance(s_.seed + static_cast<std::uint32_t>(foot), x, z, 5101) < own.growsChance &&
                    down <= 1 + static_cast<int>(chance(s_.seed + static_cast<std::uint32_t>(foot), x, z, 5106) * own.growsLength)) {
                    const std::size_t under = caveAt(x, foot - 1, z);
                    if (under == none || !isPond(*cube, caves_[under], x, foot - 1, z)) block = pick(own.grows, x, foot, z, 5102);
                } else if (!own.hangs.empty() && up <= longestHang && y + up < top - 1) {
                    // Everything about it follows from where it hangs.
                    const int from = y + up;
                    if (chance(s_.seed + static_cast<std::uint32_t>(from), x, z, 5103) < own.hangsChance &&
                        up <= 1 + static_cast<int>(chance(s_.seed + static_cast<std::uint32_t>(from), x, z, 5104) * own.hangsLength)) block = pick(own.hangs, x, from, z, 5105);
                }
                return;
            }
            // Only the bare rock changes, so that ore can still be seen.
            if (block == air || block != rock[static_cast<std::size_t>(i)] || y <= floor_ || y >= top - 1 - s_.topsoil) return;
            const bool above = open(0, 1, 0), below = open(0, -1, 0);
            if (!above && !below && !open(1, 0, 0) && !open(-1, 0, 0) && (s_.flat || (!open(0, 0, 1) && !open(0, 0, -1)))) return;
            const std::size_t number = caveAt(x, y, z);
            if (number == none) return;
            const Cave& own = caves_[number];
            const BlockId made = above ? (isPond(*cube, own, x, y, z) ? own.pond : own.floor) : below ? own.ceiling : own.walls;
            if (made != air) block = made;
        }, x, z);
        if (!big_) return;
        for (const int part : {0, 1}) {
            const int cy = cellOf(lowY, chunkSize) + part;
            if (part == 1 && cellOf(lowY, chunkSize) * chunkSize == lowY) break;
            const auto things = thingsAt(cellOf(x, chunkSize), cy, cellOf(z, chunkSize));
            const auto found = things->find({x, z});
            if (found == things->end()) continue;
            for (const auto& [y, block] : found->second) {
                if (y >= lowY && y < lowY + chunkSize && y < top && hollow(x, y, z)) blocks[static_cast<std::size_t>(y - lowY)] = block;
            }
        }
    }

    // Which [cave] a place under the ground belongs to, or none.
    [[nodiscard]] std::size_t caveAt(int x, int y, int z) const {
        if (caves_.empty()) return none;
        const int size = static_cast<int>(sizes_.size);
        const double wave = 10 * (softly(s_.seed, 5201, x / 24.0, z / 24.0) - 0.5) + 4 * (softly(s_.seed, 5202, x / 5.0, z / 5.0) - 0.5);
        const int band = static_cast<int>(std::floor((s_.ground - y + wave) / sizes_.tall));
        const double wx = x + 12 * (softly(s_.seed, 5203, (x + y) / 14.0, z / 14.0) - 0.5), wz = s_.flat ? 0 : z + 12 * (softly(s_.seed, 5204, x / 14.0, (z + y) / 14.0) - 0.5);
        const int cx = static_cast<int>(std::floor(wx / size)), cz = static_cast<int>(std::floor(wz / size));
        const std::uint32_t seed = s_.seed + 7919u * static_cast<std::uint32_t>(band);
        double nearest = 1e30;
        std::tuple<int, int, int> best{band, cx, cz};
        for (int ax = cx - 1; ax <= cx + 1; ++ax) {
            for (int az = s_.flat ? 0 : cz - 1; az <= (s_.flat ? 0 : cz + 1); ++az) {
                const double px = (ax + chance(seed, ax, az, 5205)) * size - wx, pz = s_.flat ? 0 : (az + chance(seed, ax, az, 5206)) * size - wz;
                if (px * px + pz * pz >= nearest) continue;
                nearest = px * px + pz * pz;
                best = {band, ax, az};
            }
        }
        {
            const std::scoped_lock lock(lock_);
            if (const auto found = regions_.find(best); found != regions_.end()) return found->second;
        }
        const std::size_t made = choose(seed, band, std::get<1>(best), std::get<2>(best));
        const std::scoped_lock lock(lock_);
        if (regions_.size() > 20000) regions_.clear();
        return regions_[best] = made;
    }

private:
    // A cube of the world with a little around it, so that a block can see what is next to it.
    struct Cube {
        static constexpr int around = 1, below = longestGrow + 2, above = longestHang + 1, wide = chunkSize + 2 * around, tall = chunkSize + below + above;
        int x = 0, y = 0, z = 0; // of its first own block
        bool nothing = true;
        std::vector<char> open;
        [[nodiscard]] std::size_t slot(int ax, int ay, int az) const { return static_cast<std::size_t>(((ax - x + around) * wide + (az - z + around)) * tall + (ay - y + below)); }
        [[nodiscard]] bool at(int ax, int ay, int az) const { return !nothing && open[slot(ax, ay, az)] != 0; }
    };
    using Things = std::map<std::pair<int, int>, std::vector<std::pair<int, BlockId>>>;

    // A column can start anywhere, so it can go through two cubes.
    template <typename Each> void eachPart(int lowY, const Each& each, int x, int z) const {
        std::shared_ptr<const Cube> cube;
        int now = 0;
        for (int i = 0; i < chunkSize; ++i) {
            const int y = lowY + i, cy = cellOf(y, chunkSize);
            if (!cube || cy != now) cube = cubeAt(cellOf(x, chunkSize), now = cy, cellOf(z, chunkSize));
            each(cube, i, y);
        }
    }

    [[nodiscard]] BlockId pick(const std::vector<BlockId>& pool, int x, int y, int z, std::uint32_t what) const {
        return pool[std::min(static_cast<std::size_t>(chance(s_.seed + static_cast<std::uint32_t>(y), x, z, what) * static_cast<double>(pool.size())), pool.size() - 1)];
    }
    // A fluid lies in the floor, with rock on all sides, so that it has nowhere to go.
    [[nodiscard]] bool isPond(const Cube& cube, const Cave& cave, int x, int y, int z) const {
        if (cave.pond == air || softly(s_.seed, 5301, x / 9.0, z / 9.0) < softlyAbove(cave.pondShare)) return false;
        const auto open = [&](int dx, int dy, int dz) { return cube.at(x + dx, y + dy, z + dz); };
        return open(0, 1, 0) && !open(0, 0, 0) && !open(0, -1, 0) && !open(1, 0, 0) && !open(-1, 0, 0) && !open(0, 0, 1) && !open(0, 0, -1);
    }

    // In each part of the underground, the caves that can be there take turns.
    [[nodiscard]] std::size_t choose(std::uint32_t seed, int band, int cx, int cz) const {
        const std::size_t first = choose(seed, band, cx, cz, true);
        if (first == none || caves_[first].share >= 1 || chance(seed, cx, cz, 5211) < caves_[first].share) return first;
        return choose(seed, band, cx, cz, false);
    }
    [[nodiscard]] std::size_t choose(std::uint32_t seed, int band, int cx, int cz, bool rare) const {
        if (chance(seed, cx, cz, 5207) >= sizes_.share) return none;
        const int x = static_cast<int>((cx + chance(seed, cx, cz, 5205)) * sizes_.size), z = s_.flat ? 0 : static_cast<int>((cz + chance(seed, cx, cz, 5206)) * sizes_.size);
        const double depth = (band + 0.5) * sizes_.tall;
        const std::size_t biome = biome_(x, z);
        std::vector<std::size_t> can;
        std::uint32_t which = 0;
        for (std::size_t i = 0; i < caves_.size(); ++i) {
            const Cave& one = caves_[i];
            if (!rare && one.share < 1) continue;
            if (depth < one.from || depth > one.to || (!one.biomes.empty() && !std::binary_search(one.biomes.begin(), one.biomes.end(), biome))) continue;
            can.push_back(i);
            which = which * 31 + static_cast<std::uint32_t>(i) + 1;
        }
        return can.empty() ? none : can[Rotation(seed, 5208 + which * 7u, can.size(), s_.flat).at(cx, cz)];
    }

    // Smooth from 0 to 1 in all directions.
    [[nodiscard]] double soft(std::uint32_t what, double x, double y, double z) const {
        const int iy = static_cast<int>(std::floor(y));
        const double t = y - iy, ty = t * t * (3 - 2 * t);
        const double low = softly(s_.seed + 104729u * static_cast<std::uint32_t>(iy), what, x, z), high = softly(s_.seed + 104729u * static_cast<std::uint32_t>(iy + 1), what, x, z);
        return low + (high - low) * ty;
    }
    // The same as softlyAbove, for soft.
    [[nodiscard]] static double softAbove(double share) {
        static const auto measured = [] {
            LandscapeSettings settings;
            settings.seed = 77;
            const Caves some(settings, 0, {}, {}, {}, {}, {});
            std::vector<double> all;
            for (int i = 0; i < 8192; ++i) all.push_back(some.soft(3, chance(5, i, 0, 1) * 512, chance(5, i, 0, 2) * 512, chance(5, i, 0, 3) * 512));
            std::sort(all.begin(), all.end(), std::greater<>());
            return all;
        }();
        return share <= 0 ? 2 : share >= 1 ? -1 : measured[static_cast<std::size_t>(share * static_cast<double>(measured.size() - 1))];
    }

    [[nodiscard]] std::shared_ptr<const Cube> cubeAt(int cx, int cy, int cz) const {
        const std::tuple<int, int, int> at{cx, cy, cz};
        {
            const std::scoped_lock lock(lock_);
            if (last_.second && last_.first == at) return last_.second;
            if (const auto found = cubes_.find(at); found != cubes_.end()) {
                last_ = *found;
                return found->second;
            }
        }
        auto made = make(cx * chunkSize, cy * chunkSize, cz * chunkSize);
        const std::scoped_lock lock(lock_);
        if (cubes_.size() >= mostCubes) cubes_.clear();
        last_ = {at, made};
        return cubes_[at] = std::move(made);
    }

    [[nodiscard]] std::shared_ptr<const Cube> make(int fromX, int fromY, int fromZ) const {
        auto made = std::make_shared<Cube>();
        made->x = fromX;
        made->y = fromY;
        made->z = fromZ;
        constexpr int wide = Cube::wide, tall = Cube::tall;
        const int deep = s_.flat ? 1 : wide, lowY = fromY - Cube::below, highY = lowY + tall - 1;
        std::array<int, wide * wide> tops{};
        int highest = std::numeric_limits<int>::min();
        const auto placeX = [&](int i) { return fromX - Cube::around + i; };
        const auto placeZ = [&](int j) { return s_.flat ? 0 : fromZ - Cube::around + j; };
        for (int i = 0; i < wide; ++i) {
            for (int j = 0; j < deep; ++j) highest = std::max(highest, tops[static_cast<std::size_t>(i * wide + j)] = top_(placeX(i), placeZ(j)));
        }
        if (lowY >= highest || highY <= floor_) return made;
        std::vector<char> open(static_cast<std::size_t>(wide * wide * tall), 0);
        bool any = false;
        // Each column asks for a function that says whether a height is open.
        const auto fill = [&](const Hollow& one, const auto& column) {
            for (int i = 0; i < wide; ++i) {
                for (int j = 0; j < deep; ++j) {
                    const int x = placeX(i), z = placeZ(j), top = tops[static_cast<std::size_t>(i * wide + j)];
                    if (one.from < 2 && x * x + z * z < safeStart * safeStart) continue;
                    const int high = std::min(highY, top - 1 - static_cast<int>(std::ceil(one.from))), low = std::max({lowY, floor_ + 1, top - 1 - static_cast<int>(std::min(one.to, 1e6))});
                    if (high < low) continue;
                    char* to = &open[static_cast<std::size_t>((i * wide + (s_.flat ? Cube::around : j)) * tall)];
                    column(i, j, x, z, top, [&](const auto& isOpen) {
                        for (int y = low; y <= high; ++y) {
                            if (isOpen(y)) any = (to[y - lowY] = 1) != 0;
                        }
                    });
                }
            }
        };
        // Values of a smooth field in this cube, worked out at some places and mixed in between.
        const int stepsX = wide / noiseStep + 3, stepsY = tall / noiseStep + 3;
        const int gridX = cellOf(fromX - Cube::around, noiseStep), gridZ = s_.flat ? 0 : cellOf(fromZ - Cube::around, noiseStep), gridY = cellOf(lowY, noiseStep);
        const auto field = [&](std::uint32_t what, double sizeX, double sizeY) {
            std::vector<float> values(static_cast<std::size_t>(stepsX * stepsX * stepsY));
            for (int i = 0; i < stepsX; ++i) {
                for (int j = 0; j < (s_.flat ? 1 : stepsX); ++j) {
                    for (int k = 0; k < stepsY; ++k) values[static_cast<std::size_t>((i * stepsX + j) * stepsY + k)] = static_cast<float>(soft(what, (gridX + i) * noiseStep / sizeX, (gridY + k) * noiseStep / sizeY, (gridZ + j) * noiseStep / sizeX));
                }
            }
            return values;
        };
        // The field in one column, for each height.
        const auto line = [&](const std::vector<float>& values, int x, int z, std::array<float, tall>& to) {
            const int i = cellOf(x, noiseStep) - gridX, j = s_.flat ? 0 : cellOf(z, noiseStep) - gridZ;
            const float u = static_cast<float>(x - (gridX + i) * noiseStep) / noiseStep, v = s_.flat ? 0.0f : static_cast<float>(z - (gridZ + j) * noiseStep) / noiseStep;
            const float* a = &values[static_cast<std::size_t>((i * stepsX + j) * stepsY)];
            const float* b = a + stepsX * stepsY;
            const auto mixed = [&](int k) {
                const float front = a[k] * (1 - u) + b[k] * u;
                return s_.flat ? front : front * (1 - v) + (a[stepsY + k] * (1 - u) + b[stepsY + k] * u) * v;
            };
            int k = 0, at = lowY - gridY * noiseStep;
            float low = mixed(0), high = mixed(1);
            for (int n = 0; n < tall; ++n, ++at) {
                if (at == noiseStep) {
                    at = 0;
                    ++k;
                    low = high;
                    high = mixed(k + 1);
                }
                to[static_cast<std::size_t>(n)] = low + (high - low) * static_cast<float>(at) / noiseStep;
            }
        };
        for (std::size_t h = 0; h < hollows_.size(); ++h) {
            const Hollow& one = hollows_[h];
            const auto what = 5401 + 10 * static_cast<std::uint32_t>(h);
            const double half = one.wide / one.size / 3, sharing = softlyAbove(one.share);
            // From 0 where there are none to 1 where they are as wide as they get.
            const auto here = [&](int x, int z) { return one.share >= 1 ? 1.0 : std::clamp((softly(s_.seed, what, x / (one.size * 4), z / (one.size * 4)) - sharing) * 10, 0.0, 1.0); };
            std::array<float, tall> first{}, second{};
            if (one.shape == Hollow::Shape::tunnels) {
                // They follow the places where two fields are both close to a half.
                const auto a = field(what + 1, one.size, one.size / 1.5), b = s_.flat ? std::vector<float>{} : field(what + 2, one.size, one.size / 1.5);
                fill(one, [&](int, int, int x, int z, int, const auto& set) {
                    const auto width = static_cast<float>(half * here(x, z));
                    if (width <= 0) return;
                    line(a, x, z, first);
                    if (!s_.flat) line(b, x, z, second);
                    set([&](int y) {
                        const auto n = static_cast<std::size_t>(y - lowY);
                        return std::abs(first[n] - 0.5f) < width && (s_.flat || std::abs(second[n] - 0.5f) < width);
                    });
                });
            } else if (one.shape == Hollow::Shape::halls) {
                const auto a = field(what + 1, one.size, one.wide);
                const auto above = static_cast<float>(softAbove(one.share));
                fill(one, [&](int, int, int x, int z, int, const auto& set) {
                    line(a, x, z, first);
                    set([&](int y) { return first[static_cast<std::size_t>(y - lowY)] > above; });
                });
            } else if (one.shape == Hollow::Shape::cracks) {
                fill(one, [&](int, int, int x, int z, int top, const auto& set) {
                    const double part = here(x, z);
                    if (part <= 0) return;
                    const double off = std::abs(softly(s_.seed, what + 1, x / one.size, z / one.size) - 0.5), rough = 0.8 + 0.4 * softly(s_.seed, what + 2, x / 4.0, z / 4.0);
                    if (off >= half * part * rough) return;
                    const double deepest = std::min(one.to, 200.0) - one.from;
                    // Narrow at the bottom, and less deep at its ends.
                    set([&](int y) {
                        const double down = (top - 1 - y - one.from) / std::max(deepest * part, 1.0);
                        return down <= 1 && off < half * part * rough * (1 - 0.75 * down);
                    });
                });
            } else if (one.shape == Hollow::Shape::slopes) {
                const int every = static_cast<int>(one.size), reach = static_cast<int>(std::min(one.to, 100.0) * slopeAhead + one.wide + slopeBend);
                for (int cx = cellOf(placeX(0) - reach, every); cx <= cellOf(placeX(wide - 1) + reach, every); ++cx) {
                    for (int cz = s_.flat ? 0 : cellOf(placeZ(0) - reach, every); cz <= (s_.flat ? 0 : cellOf(placeZ(deep - 1) + reach, every)); ++cz) {
                        const WayIn way = wayIn(h, cx, cz);
                        if (way.length <= 0) continue;
                        for (int i = 0; i < wide; ++i) {
                            for (int j = 0; j < deep; ++j) {
                                const int x = placeX(i), z = placeZ(j);
                                const double dx = x - way.x, dz = z - way.z, along = dx * way.aheadX + dz * way.aheadZ;
                                if (along < 0 || along > way.length) continue;
                                const double side = s_.flat ? 0 : dz * way.aheadX - dx * way.aheadZ - way.bend(s_.seed, along);
                                if (std::abs(side) > one.wide / 2 * (0.85 + 0.3 * softly(s_.seed, what + 6, x / 4.0, z / 4.0))) continue;
                                const int low = way.floor(along), high = low + way.tall(one.wide, std::abs(side));
                                const int top = tops[static_cast<std::size_t>(i * wide + j)];
                                for (int y = std::max({low, lowY, floor_ + 1}); y <= std::min({high, highY, top - 1}); ++y) {
                                    any = (open[static_cast<std::size_t>((i * wide + (s_.flat ? Cube::around : j)) * tall + (y - lowY))] = 1) != 0;
                                }
                            }
                        }
                    }
                }
            } else {
                const int every = static_cast<int>(one.size), reach = static_cast<int>(std::ceil(one.wide));
                for (int cx = cellOf(placeX(0) - reach, every); cx <= cellOf(placeX(wide - 1) + reach, every); ++cx) {
                    for (int cz = s_.flat ? 0 : cellOf(placeZ(0) - reach, every); cz <= (s_.flat ? 0 : cellOf(placeZ(deep - 1) + reach, every)); ++cz) {
                        if (chance(s_.seed, cx, cz, what + 1) >= one.share) continue;
                        const double mx = (cx + chance(s_.seed, cx, cz, what + 2)) * every, mz = s_.flat ? 0 : (cz + chance(s_.seed, cx, cz, what + 3)) * every;
                        fill(one, [&](int, int, int x, int z, int, const auto& set) {
                            if (std::abs(x - mx) > reach || std::abs(z - mz) > reach) return;
                            set([&](int y) {
                                const double wx = mx + 3 * (softly(s_.seed, what + 4, y / 9.0, cx) - 0.5), wz = s_.flat ? 0 : mz + 3 * (softly(s_.seed, what + 5, y / 9.0, cz) - 0.5);
                                const double radius = one.wide / 2 * (0.75 + 0.5 * softly(s_.seed, what + 6, y / 6.0, cx + cz * 0.5));
                                return (x - wx) * (x - wx) + (z - wz) * (z - wz) < radius * radius;
                            });
                        });
                    }
                }
            }
        }
        if (any) {
            made->nothing = false;
            made->open = std::move(open);
        }
        return made;
    }

    // One of the slopes: a tunnel that begins at the surface, and goes down into a hill if there is one.
    struct WayIn {
        int x = 0, z = 0, top = 0;
        double aheadX = 1, aheadZ = 0, length = 0; // without a length there is none
        std::uint32_t what = 0;
        [[nodiscard]] int floor(double along) const { return top - 1 - static_cast<int>(along / slopeAhead); }
        [[nodiscard]] static int tall(double wide, double side) { return std::max(static_cast<int>(wide * 0.8 - side * 0.7), 2); }
        [[nodiscard]] double bend(std::uint32_t seed, double along) const { return std::min(along / 20, 1.0) * 2 * slopeBend * (softly(seed, what, along / 22, x + z * 0.37) - 0.5); }
    };
    static constexpr double slopeBend = 7; // meters to each side

    [[nodiscard]] WayIn wayIn(std::size_t number, int cx, int cz) const {
        const std::tuple<int, int, int> at{static_cast<int>(number), cx, cz};
        {
            const std::scoped_lock lock(lock_);
            if (const auto found = waysIn_.find(at); found != waysIn_.end()) return found->second;
        }
        const Hollow& one = hollows_[number];
        const auto what = 5401 + 10 * static_cast<std::uint32_t>(number);
        const double length = std::min(one.to, 100.0) * slopeAhead;
        WayIn made;
        made.what = what + 5;
        made.x = static_cast<int>((cx + chance(s_.seed, cx, cz, what + 2)) * one.size);
        made.z = s_.flat ? 0 : static_cast<int>((cz + chance(s_.seed, cx, cz, what + 3)) * one.size);
        if (chance(s_.seed, cx, cz, what + 1) < one.share && std::hypot(made.x, made.z) > safeStart + one.wide) {
            made.top = top_(made.x, made.z);
            const int ways = s_.flat ? 2 : 8, first = static_cast<int>(chance(s_.seed, cx, cz, what + 4) * ways);
            double best = -1e30;
            for (int n = 0; n < ways; ++n) {
                const double turn = 6.283185307179586 * ((n + first) % ways) / ways;
                WayIn tried = made;
                tried.aheadX = std::cos(turn);
                tried.aheadZ = s_.flat ? 0 : std::sin(turn);
                tried.length = length;
                // The ground above it: not too little anywhere, and the sooner there is a roof the better.
                double least = 1e30;
                for (double along = 12; along <= length; along += 6) {
                    const double side = s_.flat ? 0 : tried.bend(s_.seed, along);
                    const int ground = top_(static_cast<int>(std::lround(tried.x + tried.aheadX * along - tried.aheadZ * side)), static_cast<int>(std::lround(tried.z + tried.aheadZ * along + tried.aheadX * side)));
                    least = std::min(least, static_cast<double>(ground - 1 - tried.floor(along) - WayIn::tall(one.wide, 0)));
                }
                if (least >= slopeRoof && least > best) {
                    best = least;
                    made.length = length;
                    made.aheadX = tried.aheadX;
                    made.aheadZ = tried.aheadZ;
                }
            }
        }
        const std::scoped_lock lock(lock_);
        if (waysIn_.size() > 5000) waysIn_.clear();
        return waysIn_[at] = made;
    }

    // The blocks of big things in one cube, by column.
    [[nodiscard]] std::shared_ptr<const Things> thingsAt(int cx, int cy, int cz) const {
        const std::tuple<int, int, int> at{cx, cy, cz};
        {
            const std::scoped_lock lock(lock_);
            if (const auto found = things_.find(at); found != things_.end()) return found->second;
        }
        auto made = std::make_shared<Things>();
        const int fromX = cx * chunkSize, fromY = cy * chunkSize, fromZ = cz * chunkSize, last = chunkSize - 1;
        for (std::size_t i = 0; i < caves_.size() && fromY <= s_.ground + s_.hills * 4; ++i) {
            const Cave& one = caves_[i];
            if (one.big.empty()) continue;
            const auto what = 5601 + 10 * static_cast<std::uint32_t>(i);
            const int every = one.bigEvery, reach = one.bigReach;
            for (int ax = cellOf(fromX - reach, every); ax <= cellOf(fromX + last + reach, every); ++ax) {
                for (int az = s_.flat ? 0 : cellOf(fromZ - reach, every); az <= (s_.flat ? 0 : cellOf(fromZ + last + reach, every)); ++az) {
                    for (int ay = cellOf(fromY - one.bigTall, every); ay <= cellOf(fromY + last + deepestFall, every); ++ay) {
                        const std::uint32_t seed = s_.seed + 2654435761u * static_cast<std::uint32_t>(ay);
                        if (chance(seed, ax, az, what) >= one.bigChance) continue;
                        const auto along = [&](int cell, std::uint32_t way) { return cell * every + static_cast<int>(chance(seed, ax, az, what + way) * every); };
                        const int x = along(ax, 1), z = s_.flat ? 0 : along(az, 2);
                        int y = along(ay, 3);
                        if (x < fromX - reach || x > fromX + last + reach || z < fromZ - reach || z > fromZ + last + reach) continue;
                        if (y >= top_(x, z) - 1 || y <= floor_ || caveAt(x, y, z) != i || !hollow(x, y, z)) continue;
                        const int start = y;
                        while (start - y < deepestFall && hollow(x, y - 1, z)) --y;
                        if (hollow(x, y - 1, z) || y - 1 <= floor_) continue;
                        const auto& columns = one.big[std::min(static_cast<std::size_t>(chance(seed, ax, az, what + 4) * static_cast<double>(one.big.size())), one.big.size() - 1)];
                        for (const auto& [place, pieces] : columns) {
                            const int px = x + place.first, pz = z + place.second;
                            if (px < fromX || px > fromX + last || pz < fromZ || pz > fromZ + last) continue;
                            for (const auto& [up, block] : pieces) (*made)[{px, pz}].emplace_back(y + up, block);
                        }
                    }
                }
            }
        }
        const std::scoped_lock lock(lock_);
        if (things_.size() >= mostCubes) things_.clear();
        return things_[at] = std::move(made);
    }

    LandscapeSettings s_;
    int floor_; // the highest block of the core
    std::vector<Hollow> hollows_;
    std::vector<Cave> caves_;
    CaveSizes sizes_;
    Height top_;
    Above biome_;
    bool open_ = false, big_ = false;
    static constexpr std::size_t mostCubes = 800;
    mutable std::mutex lock_;
    mutable std::map<std::tuple<int, int, int>, std::shared_ptr<const Cube>> cubes_;
    mutable std::pair<std::tuple<int, int, int>, std::shared_ptr<const Cube>> last_;
    mutable std::map<std::tuple<int, int, int>, std::shared_ptr<const Things>> things_;
    mutable std::map<std::tuple<int, int, int>, std::size_t> regions_;
    mutable std::map<std::tuple<int, int, int>, WayIn> waysIn_;
};

} // namespace accursed
