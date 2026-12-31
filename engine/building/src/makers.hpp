// Made by AI
#pragma once

// Buildings and dungeons that are made from rooms, another one at every place. The same seed and
// place always give the same one.

#include <algorithm>
#include <array>
#include <functional>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <utility>
#include <vector>

#include "rooms.hpp"

namespace accursed {

// Something drawn that stands in a village, by x and z from its middle.
struct Drawn {
    struct Block {
        int y = 0;
        MadeBlock made;
    };
    std::map<std::pair<int, int>, std::vector<Block>> columns;
};

// What a [building], a [dungeon] or a [village] is made of.
struct Maker {
    enum class Kind { building, dungeon, village };
    Kind kind = Kind::building;
    std::vector<BlockId> walls;    // one is picked for each block
    BlockId floor = air, roof = air, lamp = air, window = air; // window and lamp can be left out
    BlockId stairs = air, roofStairs = air, ridge = air, corner = air, foundation = air; // these too
    BlockId door = air, secretDoor = air, torch = air, sign = air, pillar = air;
    BlockId inside = air, beams = air; // of thin walls: what one sees in the rooms, and between the floors outside. These can be left out
    int thinSince = 0;                 // the version of the landscape from which its walls are two panels with room between them, or 0 for never
    bool thin = false;                 // whether this one is
    int plannedSince = 0;              // likewise, from which it is made by makeHouse: with real rooms, a clear way along its stairs and a bed
    bool planned = false;
    int basementFrom = 0;              // how wide such a one is at least when it has a basement, or 0 for none
    RoomPiece bed;                     // at least one of these is in such a one, unless this is air
    std::vector<BlockId> treasure; // blocks in rooms at the end of a way, or one on the highest floor of a building
    std::vector<RoomTheme> themes; // what is in the rooms
    int pieces = 0;                // of furniture without a theme on each floor, or 0 for as many as suit its size
    int fewest = 5, most = 9;      // of the inside of a room, or of the outside of a building
    int rooms = 10, floors = 1, fewestFloors = 1;
    int tall = 4;                  // inside
    int depth = 16;                // from the surface to the floor of the highest rooms
    int reach = 0;                 // furthest from its middle
    double hidden = 0;             // the chance of a hidden room
    bool entrance = false;         // a gate of stone where the stairs of a dungeon come out
    std::vector<std::string> local; // kinds of substance, such as wood, that it has of what there is around it
    int localSince = 0;             // the version of the landscape that has this
    // Of a village.
    std::vector<Maker> houses;
    std::vector<Drawn> middle, beside; // in its middle, and next to the road
    std::vector<Drawn> laterMiddle;    // instead of that, in land from a version on
    int laterSince = 0;
    BlockId road = air;
    int many = 8, streets = 1;

    [[nodiscard]] bool dungeon() const { return kind == Kind::dungeon; }
    // One room with its walls, and then the way to the next one.
    [[nodiscard]] int pitch() const { return most + tall + 3; }
};

// Which blocks are the same style of another substance, and which plants of each biome are made of any.
struct Substances {
    struct One {
        std::string group, material, style;
    };
    std::map<BlockId, One> blocks;
    std::map<std::pair<std::string, std::string>, BlockId> styled; // by material and style
    std::vector<std::map<std::string, std::map<std::string, double>>> plants; // of each biome: how much there is, by group and material
};

// The same with everything of these substances in the ones that are here, by group. Where there is none, such as wood in
// a desert, another one takes its place if it has such a style.
inline Maker inLocal(Maker maker, const Substances& all, const std::map<std::string, std::string>& here) {
    const auto isOne = [&](BlockId block) {
        const auto found = all.blocks.find(block);
        return found != all.blocks.end() && std::find(maker.local.begin(), maker.local.end(), found->second.group) != maker.local.end();
    };
    const auto other = [&](BlockId block) -> std::optional<BlockId> {
        if (block == air || !isOne(block)) return block;
        const Substances::One& one = all.blocks.at(block);
        const auto in = [&](const std::string& material) {
            const auto found = all.styled.find({material, one.style});
            return found == all.styled.end() ? std::nullopt : std::optional(found->second);
        };
        if (const auto own = here.find(one.group); own != here.end()) return in(own->second).value_or(block);
        for (const auto& [group, material] : here) {
            if (const auto found = in(material)) return found;
        }
        return std::nullopt;
    };
    const auto change = [&](BlockId& block) { block = other(block).value_or(block); };
    std::vector<BlockId> walls;
    for (const BlockId wall : maker.walls) {
        if (const auto made = other(wall)) walls.push_back(*made);
    }
    if (!walls.empty()) maker.walls = std::move(walls);
    if (maker.corner != air) maker.corner = other(maker.corner).value_or(air); // then it is like the walls
    for (BlockId* one : {&maker.floor, &maker.roof, &maker.stairs, &maker.roofStairs, &maker.ridge, &maker.foundation, &maker.pillar, &maker.road, &maker.inside, &maker.beams}) change(*one);
    for (auto& theme : maker.themes) change(theme.floor), change(theme.pillar);
    for (auto* drawings : {&maker.middle, &maker.beside, &maker.laterMiddle}) {
        for (auto& drawing : *drawings) {
            for (auto& [place, blocks] : drawing.columns) {
                for (auto& block : blocks) change(block.made.block);
            }
        }
    }
    for (auto& house : maker.houses) house = inLocal(std::move(house), all, here);
    return maker;
}

using SurfaceAt = std::function<int(int x, int z)>;

// Rooms on a grid below the ground, joined by corridors. Another floor is reached by stairs, and
// one long flight of stairs leads up to the surface.
inline void makeEntrance(const Maker& kind, Dice dice, Made& made, int x, int z, int y, int first, const std::pair<int, int>& up, const SurfaceAt& surface);
inline Made makeDungeon(const Maker& kind, Dice dice, int ox, int oz, int lowest, const SurfaceAt& surface) {
    struct Place {
        int x = 0, z = 0, level = 0; // on the grid of rooms
        int wide = 0, deep = 0;      // from its middle to its sides
        int ways = 0;
    };
    const int pitch = kind.pitch(), step = kind.tall + 3;
    const int top = std::max(surface(ox, oz) - kind.depth, lowest + 2 + step * (kind.floors - 1));
    const int furthest = std::max((kind.reach - pitch / 2 - 1) / pitch, 1);
    const auto up = ways[static_cast<std::size_t>(dice.from(0, 3))];
    std::set<std::array<int, 3>> open;
    const auto carve = [&](int x, int y, int z) { open.insert({x, y, z}); };
    std::set<std::array<int, 3>> lanes;              // where people walk, at the height of their feet
    std::map<std::array<int, 3>, BlockTurn> steps;   // floors that are stairs
    std::vector<std::pair<std::array<int, 3>, BlockTurn>> torches;

    std::map<std::array<int, 3>, std::size_t> at;
    std::vector<Place> rooms;
    const auto add = [&](int x, int z, int level) {
        at[{x, z, level}] = rooms.size();
        rooms.push_back({x, z, level, dice.from(kind.fewest, kind.most) / 2, dice.from(kind.fewest, kind.most) / 2});
    };
    add(0, 0, 0);
    for (int i = 0; i < kind.rooms * 20 && static_cast<int>(rooms.size()) < kind.rooms; ++i) {
        const std::size_t from = static_cast<std::size_t>(dice.from(0, static_cast<int>(rooms.size()) - 1));
        const Place room = rooms[from];
        const auto [dx, dz] = ways[static_cast<std::size_t>(dice.from(0, 3))];
        const int x = room.x + dx, z = room.z + dz;
        const bool down = room.level + 1 < kind.floors && dice.roll() < 0.3;
        const int level = room.level + (down ? 1 : 0);
        if (std::abs(x) > furthest || std::abs(z) > furthest || at.contains({x, z, level})) continue;
        // Stairs go through the space of the floors that they join.
        if (down && (at.contains({x, z, room.level}) || at.contains({room.x, room.z, level}))) continue;
        // The way up to the surface stays free.
        if (level == 0 && x * up.first >= 0 && z * up.second >= 0 && (up.first != 0 ? z == 0 : x == 0)) continue;
        if (down) at[{x, z, room.level}] = at[{room.x, room.z, level}] = rooms.size(); // nothing else fits there now
        add(x, z, level);
        ++rooms[from].ways;
        ++rooms.back().ways;
        const int startX = ox + room.x * pitch, startZ = oz + room.z * pitch, startY = top - room.level * step;
        // Down in the middle of the way, one block at a time.
        for (int along = 0; along <= pitch; ++along) {
            const auto fallenAt = [&](int far) { return down ? std::clamp(far - (pitch - step) / 2, 0, step) : 0; };
            const int fallen = fallenAt(along);
            for (int side = 0; side <= 1; ++side) {
                const int laneX = startX + dx * along + (dz != 0 ? side : 0), laneZ = startZ + dz * along + (dx != 0 ? side : 0);
                lanes.insert({laneX, startY - fallen, laneZ});
                if (fallenAt(along + 1) > fallen) steps[{laneX, startY - fallen - 1, laneZ}] = looking(dx, dz);
                if (side == 1 && along == pitch / 2 && !down) torches.push_back({{laneX, startY + 1, laneZ}, looking(dz != 0 ? -1 : 0, dx != 0 ? -1 : 0)});
                for (int y = 0; y < 3 + (down ? 1 : 0); ++y) carve(startX + dx * along + (dz != 0 ? side : 0), startY - fallen + y, startZ + dz * along + (dx != 0 ? side : 0));
            }
        }
    }
    for (const auto& room : rooms) {
        for (int x = -room.wide; x <= room.wide; ++x) {
            for (int z = -room.deep; z <= room.deep; ++z) {
                for (int y = 0; y < kind.tall; ++y) carve(ox + room.x * pitch + x, top - room.level * step + y, oz + room.z * pitch + z);
            }
        }
    }
    // Up to the surface, when it is near enough.
    std::set<std::array<int, 3>> stairs;
    bool out = false;
    int outX = 0, outZ = 0, outY = 0, outAlong = 0;
    for (int along = 0; along <= kind.reach - 2 && !out; ++along) {
        const int flat = up.first != 0 ? rooms[0].wide : rooms[0].deep, y = top + std::max(along - flat, 0);
        const int x = ox + up.first * along, z = oz + up.second * along;
        for (int side = 0; side <= 1; ++side) {
            const int laneX = x + (up.second != 0 ? side : 0), laneZ = z + (up.first != 0 ? side : 0);
            for (int i = 0; i < 4; ++i) stairs.insert({laneX, y + i, laneZ});
            lanes.insert({laneX, y, laneZ});
            if (along > flat) steps[{laneX, y - 1, laneZ}] = looking(-up.first, -up.second);
            if (side == 1 && along > flat && (along - flat) % 8 == 4) torches.push_back({{laneX, y + 2, laneZ}, looking(up.second != 0 ? -1 : 0, up.first != 0 ? -1 : 0)});
        }
        out = y >= surface(x, z);
        outX = x;
        outZ = z;
        outY = y;
        outAlong = along - flat;
    }
    if (out) open.insert(stairs.begin(), stairs.end());

    Made made;
    for (const auto& [x, y, z] : open) made[{x, z}][y] = air;
    for (const auto& [x, y, z] : open) {
        for (int dx = -1; dx <= 1; ++dx) {
            for (int dy = -1; dy <= 1; ++dy) {
                for (int dz = -1; dz <= 1; ++dz) {
                    if (y + dy >= surface(x + dx, z + dz) || open.contains({x + dx, y + dy, z + dz})) continue;
                    const bool under = dx == 0 && dz == 0 && dy == -1;
                    auto& column = made[{x + dx, z + dz}];
                    if (const auto stair = steps.find({x + dx, y + dy, z + dz}); under && kind.stairs != air && stair != steps.end()) column[y + dy] = {kind.stairs, stair->second};
                    else if (under && kind.floor != air) column[y + dy] = kind.floor;
                    else if (!column.contains(y + dy)) column[y + dy] = dice.oneOf(kind.walls);
                }
            }
        }
    }
    if (out && kind.entrance) makeEntrance(kind, dice.other(1), made, outX, outZ, outY, outAlong, up, surface);
    Dice more = dice.other(2);
    ThemeCards themes(kind.themes);
    if (kind.torch != air) {
        for (const auto& [place, turn] : torches) {
            const auto& [x, y, z] = place;
            const int back = turned({0, 0.5, -0.5}, turn).x < -0.4 ? 1 : 0;
            const auto& wall = made[{x + back, z + 1 - back}];
            // Only where there is a wall behind it, and not in the middle of a room.
            if (const auto behind = wall.find(y); behind != wall.end() && behind->second.block != air && made[{x, z}][y].block == air) made[{x, z}][y] = {kind.torch, turn};
        }
    }
    for (std::size_t i = 0; i < rooms.size(); ++i) {
        const Place& room = rooms[i];
        const int x = ox + room.x * pitch, z = oz + room.z * pitch, y = top - room.level * step;
        if (kind.lamp != air) made[{x, z}][y + kind.tall] = kind.lamp;
        // Rooms at the end of a way are worth the walk.
        if (i > 0 && room.ways == 1 && !kind.treasure.empty()) {
            const int sx = dice.roll() < 0.5 ? -1 : 1, sz = dice.roll() < 0.5 ? -1 : 1;
            for (int n = dice.from(1, 3); n > 0; --n) made[{x + sx * (room.wide - n + 1), z + sz * room.deep}][y] = {dice.oneOf(kind.treasure), looking(0, -sz)};
        }
        if (const RoomTheme* theme = themes.next(more, RoomTheme::Level::any)) {
            const Room inside{x - room.wide, x + room.wide, z - room.deep, z + room.deep, y, kind.tall};
            // The ways in stay free. The middle of the room is wide enough to walk around something.
            std::set<std::pair<int, int>> keep;
            for (const auto& [laneX, laneY, laneZ] : lanes) {
                if (laneY == y && inside.has(laneX, laneZ) && std::min({laneX - inside.fromX, inside.toX - laneX, laneZ - inside.fromZ, inside.toZ - laneZ}) < 2) keep.insert({laneX, laneZ});
            }
            if (i > 0 && room.ways == 1 && !theme->treasure.empty()) Decorator(made, more, inside, keep, air).stand({more.oneOf(theme->treasure), {}});
            Decorator(made, more, inside, keep, air).fill(*theme);
        }
    }
    return made;
}

// Where the stairs come out: a gate of stone with a roof, pillars, lamps, a sign, and old stones around it.
// The way up ends at x, z with feet at y, and began 'first' blocks before that.
inline void makeEntrance(const Maker& kind, Dice dice, Made& made, int x, int z, int y, int first, const std::pair<int, int>& up, const SurfaceAt& surface) {
    const auto place = [&](int along, int side) { return std::pair{x + up.first * along + (up.second != 0 ? side : 0), z + up.second * along + (up.first != 0 ? side : 0)}; };
    const auto set = [&](int along, int side, int height, MadeBlock block) { made[place(along, side)][y + height] = block; };
    const auto top = [&](int along, int side) { const auto [px, pz] = place(along, side); return surface(px, pz) - y; };
    const auto aside = [&](int side) { return up.second != 0 ? looking(side, 0) : looking(0, side); };
    const BlockId pillar = kind.pillar != air ? kind.pillar : kind.walls.front(), roof = kind.roof != air ? kind.roof : kind.walls.front();
    const int back = -std::min(first, 6);
    for (int along = back; along <= 1; ++along) {
        const int feet = std::min(along, 0);
        for (const int side : {-1, 2}) {
            for (int height = std::min(feet - 1, top(along, side) - 1); height <= 3; ++height) set(along, side, height, along == 1 ? pillar : dice.oneOf(kind.walls));
        }
        for (const int side : {0, 1}) {
            for (int height = feet + (along < 0 ? 4 : 0); height <= 3; ++height) set(along, side, height, along == back ? dice.oneOf(kind.walls) : air);
            if (along == 1) {
                set(along, side, -1, kind.floor);
                for (int height = top(along, side); height < -1; ++height) set(along, side, height, dice.oneOf(kind.walls));
            }
        }
        for (int side = -1; side <= 2; ++side) set(along, side, 4, roof);
        for (int side = 0; side <= 1; ++side) set(along, side, 5, kind.ridge != air ? kind.ridge : roof);
        if (kind.roofStairs != air) {
            for (const int side : {-2, 3}) set(along, side, 4, {kind.roofStairs, aside(side < 0 ? -1 : 1)});
            for (const int side : {-1, 2}) set(along, side, 5, {kind.roofStairs, aside(side < 0 ? -1 : 1)});
        }
    }
    // Out of the hill, when it goes on behind.
    for (int along = 2; along <= 5; ++along) {
        for (int side = -2; side <= 3; ++side) {
            for (int height = 0; height <= 4; ++height) {
                if (top(along, side) > height) set(along, side, height, air);
            }
        }
    }
    const auto stand = [&](int along, int side, const std::vector<MadeBlock>& blocks) {
        int height = std::min(top(along, side), along >= 2 && along <= 5 && side >= -2 && side <= 3 ? 0 : 1000);
        for (const auto& block : blocks) set(along, side, height++, block);
    };
    if (kind.lamp != air) {
        for (const int side : {-2, 3}) stand(2, side, {pillar, kind.lamp});
    }
    if (kind.sign != air) stand(4, 3, {MadeBlock{kind.sign, looking(up.first, up.second)}});
    // Stones in a ring, some of them broken.
    for (const auto& [along, side] : {std::pair{-3, -7}, {3, -7}, {8, -5}, {8, 6}, {3, 8}, {-3, 8}, {-9, -4}, {-9, 5}}) {
        std::vector<MadeBlock> blocks(static_cast<std::size_t>(dice.from(0, 4)));
        for (auto& block : blocks) block = dice.oneOf(kind.walls);
        if (std::abs(top(along, side)) <= 6) stand(along, side, blocks);
    }
}

// Makes two panels of each block of its walls, with room between them. Posts at the corners stay whole.
inline void makeThin(const Maker& kind, Made& made, const BlockPlace& at, int wide, int deep, int top, BlockId wall, const std::set<std::array<int, 3>>& inner, const SurfaceAt& surface) {
    const bool posts = kind.corner != air;
    const auto isCorner = [&](int x, int z) { return std::abs(x) == wide && std::abs(z) == deep; };
    std::set<std::array<int, 3>> walls;
    for (const auto& [column, pieces] : made) {
        const int x = column.first - at.x, z = column.second - at.z;
        if (std::abs(x) > wide || std::abs(z) > deep || (posts && isCorner(x, z))) continue;
        const bool edge = std::abs(x) == wide || std::abs(z) == deep;
        for (const auto& [height, one] : pieces) {
            const int y = height - at.y;
            if (y >= 0 && one.block == wall && (edge || inner.contains({x, y, z}))) walls.insert({x, y, z});
        }
    }
    for (const auto& [x, y, z] : walls) {
        MadeBlock thin;
        for (int side = 0; side < 6; ++side) {
            const BlockPlace next = placeBeside({x, y, z}, side);
            if (walls.contains({next.x, next.y, next.z}) || (posts && isCorner(next.x, next.z) && next.y < top) || (y == 0 && side == 2)) continue;
            const bool outside = std::abs(next.x) > wide || std::abs(next.z) > deep;
            const bool room = !outside && std::abs(next.x) < wide && std::abs(next.z) < deep;
            // A beam where a floor is behind it.
            const bool beam = outside && kind.beams != air && y < top && y % (kind.tall + 1) == kind.tall;
            thin.panels[static_cast<std::size_t>(side)] = beam ? kind.beams : room && kind.inside != air ? kind.inside : wall;
        }
        made[{at.x + x, at.z + z}][at.y + y] = thin;
    }
    if (kind.beams == air) return;
    // The posts and beams stand out from the walls between them.
    for (int x = -wide; x <= wide; ++x) {
        for (int z = -deep; z <= deep; ++z) {
            const bool corner = posts && isCorner(x, z);
            for (int y = 0; y < top; ++y) {
                if (!corner && (y % (kind.tall + 1) != kind.tall || !walls.contains({x, y, z}))) continue;
                for (const int side : {0, 1, 4, 5}) {
                    const BlockPlace out = placeBeside({at.x + x, at.y + y, at.z + z}, side);
                    if ((std::abs(out.x - at.x) <= wide && std::abs(out.z - at.z) <= deep) || out.y < surface(out.x, out.z)) continue;
                    MadeBlock& there = made[{out.x, out.z}][out.y];
                    if (there.block == air) there.panels[static_cast<std::size_t>(side ^ 1)] = corner ? kind.corner : kind.beams;
                }
            }
        }
    }
}


// The walls, floors and roof of a house that is empty inside. 'at' is its middle, and as high as its floor.
inline void makeShell(const Maker& kind, Made& made, const BlockPlace& at, int wide, int deep, int floors, BlockId wall, int lowest, const SurfaceAt& surface) {
    const int ox = at.x, base = at.y, oz = at.z;
    const auto set = [&](int x, int y, int z, MadeBlock block) { made[{ox + x, oz + z}][base + y] = block; };
    const auto edge = [&](int x, int z) { return std::abs(x) == wide || std::abs(z) == deep; };
    const int step = kind.tall + 1;
    const BlockId corner = kind.corner != air ? kind.corner : wall;
    const BlockId foundation = kind.foundation != air ? kind.foundation : wall;
    const int top = floors * step;
    const bool gable = kind.roofStairs != air, across = wide < deep; // across: the ridge goes along z
    for (int x = -wide; x <= wide; ++x) {
        for (int z = -deep; z <= deep; ++z) {
            const BlockId side = std::abs(x) == wide && std::abs(z) == deep ? corner : wall;
            for (int y = std::max(surface(ox + x, oz + z), lowest + 1) - base; y < 0; ++y) set(x, y, z, foundation);
            set(x, -1, z, edge(x, z) ? foundation : kind.floor);
            for (int y = 0; y < top; ++y) set(x, y, z, edge(x, z) ? side : y % step == kind.tall && (gable || y != top - 1) ? kind.floor : air);
            // The roof gets higher towards the middle, along the longer way.
            const int in = across ? wide - std::abs(x) : deep - std::abs(z);
            if (!gable) {
                for (int y = 0; y <= in / 2; ++y) set(x, top - 1 + y, z, kind.roof);
                continue;
            }
            const bool end = across ? std::abs(z) == deep : std::abs(x) == wide;
            for (int y = 0; y < in; ++y) set(x, top + y, z, end ? wall : air);
        }
    }
    if (gable) {
        // Stairs on both sides, one block over the walls, and a ridge on top.
        const int half = across ? wide : deep, length = (across ? deep : wide) + 1;
        for (int away = -half - 1; away <= half + 1; ++away) {
            for (int along = -length; along <= length; ++along) {
                const int x = across ? away : along, z = across ? along : away, y = top + half - std::abs(away);
                if (base + y < surface(ox + x, oz + z)) continue;
                const int out = away < 0 ? -1 : 1;
                if (away == 0) set(x, y, z, kind.ridge != air ? kind.ridge : kind.roof);
                else set(x, y, z, {kind.roofStairs, across ? looking(out, 0) : looking(0, out)});
            }
        }
    }
}

// A door in the middle of a side, with steps down to the ground and a torch next to it.
inline void makeDoorway(const Maker& kind, Made& made, const BlockPlace& at, int wide, int deep, int outX, int outZ, BlockId wall, const SurfaceAt& surface) {
    const int ox = at.x, base = at.y, oz = at.z;
    const auto set = [&](int x, int y, int z, MadeBlock block) { made[{ox + x, oz + z}][base + y] = block; };
    const bool gable = kind.roofStairs != air;
    const int doorX = outX * wide, doorZ = outZ * deep;
    const BlockId foundation = kind.foundation != air ? kind.foundation : wall;
    for (int y = 0; y < 3; ++y) set(doorX, y, doorZ, kind.door == air ? MadeBlock{} : y == 2 ? MadeBlock{wall} : MadeBlock{kind.door, looking(outX, outZ)});
    for (int i = 1; i <= kind.reach - std::max(wide, deep); ++i) {
        const int x = doorX + outX * i, z = doorZ + outZ * i, ground = surface(ox + x, oz + z) - base;
        if (ground > 0 && i <= 2) {
            for (int y = 0; y < (gable && i == 1 ? 3 : 4); ++y) set(x, y, z, air); // out of the hill
            continue;
        }
        if (ground >= 1 - i) break;
        for (int y = 1 - i; y < (gable && i == 1 ? 3 : 4); ++y) set(x, y, z, air);
        for (int y = ground; y <= -i; ++y) set(x, y, z, y == -i && kind.stairs != air ? MadeBlock{kind.stairs, looking(outX, outZ)} : MadeBlock{foundation});
    }
    if (kind.torch != air) {
        // Next to the door, outside.
        const int x = doorX + outX + outZ, z = doorZ + outZ + outX;
        if (surface(ox + x, oz + z) - base <= 1) set(x, 1, z, {kind.torch, looking(outX, outZ)});
    }
}

// A house that is planned from its stairs: they go along the wall across from the door, one flight above the other, and
// the way next to them stays free. Every room is at least three blocks wide each way, and one of them has a bed.
inline Made makeHouse(const Maker& kind, Dice dice, int ox, int oz, int lowest, const SurfaceAt& surface, int doorWay) {
    const int step = kind.tall + 1, floors = dice.from(std::min(kind.fewestFloors, kind.floors), kind.floors);
    // Half of its size along the wall with the stairs, and from there to the door.
    int along = dice.from(kind.fewest, kind.most) / 2, across = dice.from(kind.fewest, kind.most) / 2;
    const BlockId wall = dice.oneOf(kind.walls), foundation = kind.foundation != air ? kind.foundation : wall;
    const auto [outX, outZ] = ways[static_cast<std::size_t>(doorWay >= 0 ? doorWay : dice.from(0, 3))];
    const int mirror = dice.roll() < 0.5 ? -1 : 1;
    const bool large = kind.basementFrom > 0 && std::max(along, across) * 2 + 1 >= kind.basementFrom;
    if (floors > 1 || large) along = std::max(along, (step + 4) / 2), across = std::max(across, 4);
    const int wide = outX != 0 ? across : along, deep = outX != 0 ? along : across;
    int base = surface(ox, oz);
    for (int x = -wide; x <= wide; ++x) {
        for (int z = -deep; z <= deep; ++z) base = std::max(base, surface(ox + x, oz + z));
    }
    // From here on u goes along the stairs, and v from the door at -across to the stairs.
    const auto place = [&, outX = outX, outZ = outZ](int u, int v) { return std::pair{ox - outZ * mirror * u - outX * v, oz + outX * mirror * u - outZ * v}; };
    const auto way = [&, outX = outX, outZ = outZ](int u, int v) { return looking(-outZ * mirror * u - outX * v, outX * mirror * u - outZ * v); };
    Made made;
    std::set<std::array<int, 3>> inner; // where the walls inside are, from the middle of the house
    const auto set = [&](int u, int y, int v, MadeBlock block) { made[place(u, v)][base + y] = block; };
    const auto wallAt = [&](int u, int y, int v) {
        set(u, y, v, y < 0 ? foundation : wall);
        const auto [x, z] = place(u, v);
        inner.insert({x - ox, y, z - oz});
    };
    makeShell(kind, made, {ox, base, oz}, wide, deep, floors, wall, lowest, surface);
    const bool basement = large && base - step - 1 > lowest + 1, stairs = floors > 1 || basement;
    if (basement) {
        for (int u = -along; u <= along; ++u) {
            for (int v = -across; v <= across; ++v) {
                const bool edge = std::abs(u) == along || std::abs(v) == across;
                for (int y = -step - 1; y < -1; ++y) set(u, y, v, edge || y == -step - 1 ? foundation : air);
            }
        }
    }

    struct Part {
        int floor = 0, fromU = 0, toU = 0, fromV = 0, toV = 0;
        bool secret = false, bed = false;
        std::set<std::pair<int, int>> keep; // places that stay free
        const RoomTheme* theme = nullptr;
    };
    std::vector<Part> parts;
    const bool hall = stairs && across >= 5; // the stairs are in a hall of their own
    const int lowestFloor = basement ? -1 : 0, last = hall ? across - 5 : stairs ? across - 3 : across - 1; // the rooms end there
    Dice more = dice.other(3);
    const bool hidden = kind.secretDoor != air && more.roll() < kind.hidden;
    for (int floor = lowestFloor; floor < floors; ++floor) {
        const int y = floor * step;
        const auto lamp = [&](int u, int v) {
            if (kind.lamp != air) set(u, y + kind.tall, v, kind.lamp);
        };
        // Two rooms next to each other, and never a wall right behind the door.
        const bool split = along >= 5 && (hall || !stairs);
        const int side = dice.roll() < 0.5 ? -1 : 1, at = side * dice.from(1, std::max(along - 4, 1));
        const std::size_t first = parts.size();
        if (split) {
            parts.push_back({.floor = floor, .fromU = side > 0 ? -along + 1 : at + 1, .toU = side > 0 ? at - 1 : along - 1, .fromV = -across + 1, .toV = last});
            parts.push_back({.floor = floor, .fromU = side > 0 ? at + 1 : -along + 1, .toU = side > 0 ? along - 1 : at - 1, .fromV = -across + 1, .toV = last, .secret = hidden && floor == lowestFloor});
            Part &big = parts[first], &small = parts[first + 1];
            const int gap = dice.from(-across + 2, last - 1);
            for (int v = -across + 1; v <= last; ++v) {
                for (int up = 0; up < kind.tall; ++up) {
                    wallAt(at, y + up, v);
                    if (!hall && !small.secret && up < 3 && (v == gap || v == gap + 1)) set(at, y + up, v, air);
                }
            }
            if (small.secret) {
                for (int up = 0; up < 2; ++up) set(at, y + up, gap, {kind.secretDoor, way(-side, 0)});
                big.keep.insert(place(at - side, gap));
                small.keep.insert(place(at + side, gap));
            } else if (!hall) {
                for (const int v : {gap, gap + 1}) {
                    for (const int beside : {-1, 0, 1}) big.keep.insert(place(at + beside, v));
                    small.keep = big.keep;
                }
            }
        } else {
            parts.push_back({.floor = floor, .fromU = -along + 1, .toU = along - 1, .fromV = -across + 1, .toV = last});
        }
        if (hall) {
            const int v = across - 4;
            for (int u = -along + 1; u < along; ++u) {
                for (int up = 0; up < kind.tall; ++up) wallAt(u, y + up, v);
            }
            for (std::size_t i = first; i < parts.size(); ++i) {
                Part& part = parts[i];
                if (part.secret) continue;
                const bool middle = part.fromU <= 0 && part.toU >= 0; // straight on from the door
                const int gap = floor == 0 && middle ? (part.toU > 0 ? 0 : -1) : dice.from(part.fromU, part.toU - 1);
                for (const int u : {gap, gap + 1}) {
                    for (int up = 0; up < 3; ++up) set(u, y + up, v, air);
                    for (int near_ = v - 2; near_ <= v; ++near_) part.keep.insert(place(u, near_));
                }
            }
            lamp(0, across - 3);
            if (kind.torch != air) {
                for (const int u : {-along + 1, along - 1}) {
                    if (made[place(u, v)][base + y + 2].block != air) set(u, y + 2, v + 1, {kind.torch, way(0, 1)});
                }
            }
        } else if (stairs) {
            for (int u = -along + 1; u < along; ++u) parts[first].keep.insert(place(u, across - 2));
        }
        for (std::size_t i = first; i < parts.size(); ++i) {
            Part& part = parts[i];
            lamp((part.fromU + part.toU) / 2, (part.fromV + part.toV) / 2);
            for (int u = part.fromU; u <= part.toU && floor == 0; ++u) {
                for (int v = part.fromV; v <= part.toV; ++v) {
                    if (std::abs(u) + v + across <= 3) part.keep.insert(place(u, v));
                }
            }
        }
        if (floor < 0) continue;
        // Windows, but none behind the stairs, at the end of a wall inside, or where they show the hidden room.
        const bool flight = floor + 1 < floors;
        for (int u = -along; u <= along; ++u) {
            for (int v = -across; v <= across; ++v) {
                const bool end = std::abs(u) == along, front = std::abs(v) == across;
                if (end == front || ((end ? v : u) & 1) != 0 || std::abs(end ? v : u) == (end ? across : along) - 1) continue;
                if (front ? (split && u == at) || (v == across && flight) || (v < 0 && floor == 0 && u == 0) : hall && v == across - 4) continue;
                const Part& small = parts.back();
                if (small.secret && (end ? v <= last && (u > 0) == (side > 0) : u >= small.fromU && u <= small.toU)) continue;
                if (dice.roll() < 0.75) set(u, y + 1, v, kind.window);
            }
        }
    }
    // The stairs, with a free place before the first step and after the last one, and room for the head.
    for (int floor = lowestFloor; floor + 1 < floors; ++floor) {
        for (int i = 0; i < step; ++i) {
            const int u = -along + 2 + i, y = floor * step + i;
            set(u, y, across - 1, kind.stairs != air ? MadeBlock{kind.stairs, way(-1, 0)} : MadeBlock{kind.floor});
            if (floor == lowestFloor && i > 0) set(u, y - 1, across - 1, floor < 0 ? foundation : kind.floor);
            for (int up = 1; up <= 3; ++up) set(u, y + up, across - 1, air);
        }
    }
    makeDoorway(kind, made, {ox, base, oz}, wide, deep, outX, outZ, wall, surface);

    // Last, what is in the rooms.
    ThemeCards themes(kind.themes);
    std::vector<Decorator> decorators;
    for (Part& part : parts) {
        const auto [ax, az] = place(part.fromU, part.fromV);
        const auto [bx, bz] = place(part.toU, part.toV);
        decorators.emplace_back(made, more, Room{std::min(ax, bx), std::max(ax, bx), std::min(az, bz), std::max(az, bz), base + part.floor * step, kind.tall}, part.keep, kind.window);
        decorators.back().leaveWays();
        using Level = RoomTheme::Level;
        part.theme = themes.next(more, part.secret ? Level::hidden : part.floor < 0 ? Level::basement : part.floor == 0 ? Level::ground : Level::upstairs);
    }
    if (kind.bed.block != air) {
        bool any = false;
        const auto isBed = [&](const RoomPiece& piece) { return piece.block == kind.bed.block; };
        for (std::size_t i = 0; i < parts.size(); ++i) {
            const RoomTheme* theme = parts[i].theme;
            if (theme && std::any_of(theme->furniture.begin(), theme->furniture.end(), isBed) && decorators[i].stand(kind.bed)) parts[i].bed = any = true;
        }
        // Then anywhere, from the highest floor down.
        for (std::size_t i = parts.size(); i-- > 0 && !any;) any = !parts[i].secret && decorators[i].stand(kind.bed);
    }
    if (!kind.treasure.empty()) {
        std::vector<std::size_t> best;
        for (std::size_t i = 0; i < parts.size(); ++i) {
            if (parts[i].secret) decorators[i].stand({more.oneOf(kind.treasure), {}});
            else if (parts[i].floor == floors - 1) best.push_back(i);
        }
        decorators[more.oneOf(best)].stand({more.oneOf(kind.treasure), {}});
    }
    for (std::size_t i = 0; i < parts.size(); ++i) {
        if (parts[i].theme) decorators[i].fill(*parts[i].theme, parts[i].bed ? kind.bed.block : air);
    }
    if (kind.thin) makeThin(kind, made, {ox, base, oz}, wide, deep, floors * step, wall, inner, surface);
    return made;
}

// A house with a door, windows, floors with stairs between them, and a wall inside when it is wide
// enough. It stands on the highest ground below it, with walls down to the lowest.
inline Made makeBuilding(const Maker& kind, Dice dice, int ox, int oz, int lowest, const SurfaceAt& surface, int doorWay = -1) {
    if (kind.planned) return makeHouse(kind, dice, ox, oz, lowest, surface, doorWay);
    const int wide = dice.from(kind.fewest, kind.most) / 2, deep = dice.from(kind.fewest, kind.most) / 2, floors = dice.from(std::min(kind.fewestFloors, kind.floors), kind.floors), step = kind.tall + 1;
    const BlockId wall = dice.oneOf(kind.walls), corner = kind.corner != air ? kind.corner : wall;
    int base = surface(ox, oz);
    for (int x = -wide; x <= wide; ++x) {
        for (int z = -deep; z <= deep; ++z) base = std::max(base, surface(ox + x, oz + z));
    }
    Made made;
    const auto set = [&](int x, int y, int z, MadeBlock block) { made[{ox + x, oz + z}][base + y] = block; };
    const auto edge = [&](int x, int z) { return std::abs(x) == wide || std::abs(z) == deep; };
    const int top = floors * step;
    makeShell(kind, made, {ox, base, oz}, wide, deep, floors, wall, lowest, surface);
    std::set<std::array<int, 3>> inner;              // where the walls inside are
    std::set<std::pair<int, int>> openings;          // in walls inside, on every floor
    std::vector<std::vector<std::pair<int, int>>> parts; // of each floor, from one x to another
    for (int floor = 0; floor < floors; ++floor) {
        for (int x = -wide; x <= wide; ++x) {
            for (int z = -deep; z <= deep; ++z) {
                const bool cornerHere = std::abs(x) == wide && std::abs(z) == deep;
                const int along = std::abs(x) == wide ? z : x;
                if (!edge(x, z) || cornerHere || (along & 1) != 0 || std::abs(along) == (std::abs(x) == wide ? deep : wide) - 1) continue;
                if (dice.roll() < 0.75) set(x, floor * step + 1, z, kind.window);
            }
        }
        if (kind.lamp != air) set(0, floor * step + kind.tall, 0, kind.lamp);
        parts.push_back({{-wide + 1, wide - 1}});
        // A wall inside, with an opening.
        if (wide >= 5) {
            const int at = dice.from(0, 1) * 2 + 1, gap = dice.from(-deep + 2, deep - 3);
            for (int side = -1; side <= 1; ++side) openings.insert({{at + side, gap}, {at + side, gap + 1}});
            for (int z = -deep + 1; z < deep; ++z) {
                for (int y = 0; y < kind.tall; ++y) {
                    if ((z != gap && z != gap + 1) || y > 2) set(at, floor * step + y, z, wall);
                    inner.insert({at, floor * step + y, z});
                }
            }
            parts.back() = {{-wide + 1, at - 1}, {at + 1, wide - 1}};
        }
    }
    // Stairs along the wall, from the other end on each floor.
    const auto stairsAt = [&](int floor) { return floor % 2 == 0 ? deep - 1 : -deep + 1; };
    for (int floor = 0; floor + 1 < floors; ++floor) {
        const int way = floor % 2 == 0 ? 1 : -1, z = stairsAt(floor);
        const int start = -way * (wide - 1);
        for (int i = 0; i < step && std::abs(start + way * i) < wide; ++i) {
            const int x = start + way * i;
            for (int y = 0; y < step + 2 && floor * step + y < top - 1; ++y) set(x, floor * step + y, z, y != i ? MadeBlock{y == i - 1 ? kind.floor : air} : kind.stairs != air ? MadeBlock{kind.stairs, looking(-way, 0)} : MadeBlock{kind.floor});
        }
    }
    // The door, with steps down to the ground.
    const int chosen = dice.from(0, 3);
    const auto [outX, outZ] = ways[static_cast<std::size_t>(doorWay >= 0 ? doorWay : chosen)];
    const int doorX = outX * wide, doorZ = outZ * deep;
    makeDoorway(kind, made, {ox, base, oz}, wide, deep, outX, outZ, wall, surface);

    // Last, what is in the rooms.
    Dice more = dice.other(3);
    ThemeCards themes(kind.themes);
    std::set<std::pair<int, int>> secret; // cells of the hidden room and its walls, by x and z on the lowest floor
    const auto real = [&](int x, int z) { return std::pair{ox + x, oz + z}; };
    if (wide >= 5 && deep >= 3 && kind.secretDoor != air && more.roll() < kind.hidden && doorX != -wide) {
        // At one end of the lowest floor, behind something that looks like furniture.
        const int last = floors > 1 ? deep - 3 : deep - 1, wallX = -wide + 3, doorAt = more.from(-deep + 1, last);
        bool clear = true;
        for (int z = -deep + 1; z < deep; ++z) clear = clear && !openings.contains({wallX, z}) && !openings.contains({wallX + 1, z});
        if (clear) {
            for (int z = -deep; z <= last + 1; ++z) {
                for (int y = 0; y < kind.tall; ++y) {
                    if (z >= -deep + 1 && z < deep) set(wallX, y, z, wall);
                    inner.insert({wallX, y, z});
                    set(-wide, y, z, std::abs(z) == deep ? corner : wall); // no window shows it
                    if (z == last + 1 && z < deep) {
                        for (int x = -wide + 1; x < wallX; ++x) set(x, y, z, wall), inner.insert({x, y, z});
                    }
                }
                for (int x = -wide; x <= wallX; ++x) {
                    if (std::abs(z) == deep && x > -wide && x < wallX) set(x, 1, z, wall);
                    secret.insert(real(x, z));
                }
            }
            for (int y = 0; y < 2; ++y) set(wallX, y, doorAt, {kind.secretDoor, looking(1, 0)});
            secret.insert(real(wallX + 1, doorAt));
            const Room room{ox - wide + 1, ox + wallX - 1, oz - deep + 1, oz + last, base, kind.tall};
            const std::set<std::pair<int, int>> keep{real(wallX - 1, doorAt)};
            // It is too narrow for much, so the best of it stands at its far end.
            const int far = doorAt > (last - deep + 1) / 2 ? -deep + 1 : last;
            if (!kind.treasure.empty()) set(-wide + 1, 0, far, {more.oneOf(kind.treasure), looking(0, far == last ? -1 : 1)});
            if (const RoomTheme* theme = themes.next(more, RoomTheme::Level::hidden)) Decorator(made, more, room, keep, kind.window).fill(*theme);
        }
    }
    for (int floor = 0; floor < floors; ++floor) {
        const auto& all = parts[static_cast<std::size_t>(floor)];
        const std::size_t best = floor + 1 == floors && !kind.treasure.empty() ? static_cast<std::size_t>(more.from(0, static_cast<int>(all.size()) - 1)) : all.size();
        for (std::size_t i = 0; i < all.size(); ++i) {
            const Room room{ox + all[i].first, ox + all[i].second, oz - deep + 1, oz + deep - 1, base + floor * step, kind.tall};
            std::set<std::pair<int, int>> keep;
            for (int x = -wide; x <= wide; ++x) {
                for (int z = -deep; z <= deep; ++z) {
                    // The stairs of this floor, and those that come up from below.
                    const bool stairs = (floor + 1 < floors && z == stairsAt(floor)) || (floor > 0 && z == stairsAt(floor - 1));
                    if (stairs || openings.contains({x, z}) || (floor == 0 && (secret.contains(real(x, z)) || std::abs(x - doorX) + std::abs(z - doorZ) <= 3))) keep.insert(real(x, z));
                }
            }
            Decorator decorator(made, more, room, keep, kind.window);
            if (i == best) decorator.stand({more.oneOf(kind.treasure), {}});
            if (const RoomTheme* theme = themes.next(more, floor == 0 ? RoomTheme::Level::ground : RoomTheme::Level::upstairs)) decorator.fill(*theme);
        }
    }
    if (kind.thin) makeThin(kind, made, {ox, base, oz}, wide, deep, top, wall, inner, surface);
    return made;
}

// Houses on both sides of a road, or of two that cross, with something in the middle.
inline Made makeVillage(const Maker& kind, const Dice& dice, int ox, int oz, int lowest, const SurfaceAt& surface) {
    Dice own = dice;
    Made made;
    const auto drawn = [&](const Drawn& drawing, int x, int z) {
        const int y = surface(x, z);
        for (const auto& [place, blocks] : drawing.columns) {
            for (const auto& block : blocks) made[{x + place.first, z + place.second}][y + block.y] = block.made;
        }
    };
    int widest = 7;
    for (const auto& house : kind.houses) widest = std::max(widest, house.most);
    const int plot = widest + 4, beside = 3 + widest / 2 + 2; // from the middle of the road to the middle of a house
    const std::size_t turn = static_cast<std::size_t>(own.from(0, 1));
    struct Plot {
        int x = 0, z = 0, way = 0, far = 0;
    };
    std::vector<Plot> plots;
    std::array<int, 4> lengths{};
    const int arms = kind.streets * 2;
    for (int i = 0; static_cast<int>(plots.size()) < kind.many && i < 12; ++i) {
        for (int arm = 0; arm < arms && static_cast<int>(plots.size()) < kind.many; ++arm) {
            const std::size_t way = kind.streets == 1 ? turn + 2 * static_cast<std::size_t>(arm) : static_cast<std::size_t>(arm);
            const auto [dx, dz] = ways[way];
            // The second road starts further away, because the houses of the first one are in the corners.
            const int along = (way % 2 == turn ? 8 + widest / 2 : beside + widest + 4) + plot * i;
            for (const int side : {-1, 1}) {
                if (static_cast<int>(plots.size()) >= kind.many) break;
                const int x = dx * along + dz * side * beside, z = dz * along + dx * side * beside;
                if (std::max(std::abs(x), std::abs(z)) + widest / 2 + 2 > kind.reach) continue;
                // Its door looks at the road.
                const std::pair door{-dz * side, -dx * side};
                plots.push_back({x, z, static_cast<int>(std::find(ways.begin(), ways.end(), door) - ways.begin()), along});
                lengths[way] = std::max(lengths[way], along + widest / 2 + 1);
            }
        }
    }
    const auto pave = [&](int x, int z) {
        const int y = surface(ox + x, oz + z);
        auto& column = made[{ox + x, oz + z}];
        column[y - 1] = kind.road;
        for (int up = 0; up < 4; ++up) column[y + up] = air; // no tree stands on it
    };
    for (std::size_t way = 0; way < ways.size(); ++way) {
        const auto [dx, dz] = ways[way];
        for (int along = 0; along <= lengths[way]; ++along) {
            for (int side = -1; side <= 1; ++side) pave(dx * along + dz * side, dz * along + dx * side);
        }
    }
    for (int x = -4; x <= 4; ++x) {
        for (int z = -4; z <= 4; ++z) {
            if (std::abs(x) + std::abs(z) <= 6) pave(x, z);
        }
    }
    for (std::size_t i = 0; i < plots.size() && !kind.houses.empty(); ++i) {
        const Plot& one = plots[i];
        const Maker& house = kind.houses[i < kind.houses.size() ? i : static_cast<std::size_t>(own.from(0, static_cast<int>(kind.houses.size()) - 1))];
        // Not where the ground is too steep.
        int low = surface(ox + one.x, oz + one.z), high = low;
        for (const auto& [dx, dz] : ways) {
            const int there = surface(ox + one.x + dx * widest / 2, oz + one.z + dz * widest / 2);
            low = std::min(low, there);
            high = std::max(high, there);
        }
        if (high - low > 7) continue;
        const auto [dx, dz] = ways[static_cast<std::size_t>(one.way)];
        for (int along = widest / 2 - 2; along < beside - 1; ++along) pave(one.x + dx * along, one.z + dz * along);
        for (auto& [place, column] : makeBuilding(house, dice.other(100 + static_cast<std::uint32_t>(i)), ox + one.x, oz + one.z, lowest, surface, one.way)) {
            auto& into = made[place];
            // Trees that stood here are gone.
            for (int y = surface(place.first, place.second); y < surface(place.first, place.second) + 6; ++y) into[y] = air;
            for (const auto& [y, block] : column) into[y] = block;
        }
    }
    if (!kind.middle.empty()) drawn(own.oneOf(kind.middle), ox, oz);
    for (std::size_t way = 0; way < ways.size() && !kind.beside.empty(); ++way) {
        const auto [dx, dz] = ways[way];
        for (int along = 7, side = 1; along <= lengths[way]; along += plot / 2 + 2, side = -side) {
            const int x = ox + dx * along + dz * side * 2, z = oz + dz * along + dx * side * 2;
            const auto column = made.find({x, z});
            if (column == made.end()) drawn(own.oneOf(kind.beside), x, z);
        }
    }
    return made;
}

} // namespace accursed
