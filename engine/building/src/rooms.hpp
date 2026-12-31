// Made by AI
#pragma once

// What stands, hangs and lies in the rooms of buildings and dungeons. A [room] is a theme, such as a
// library or a prison, and every room with that theme is filled in another way.

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <iterator>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <utility>
#include <vector>

#include "accursed/blocks/block_turn.hpp"
#include "climate.hpp"

namespace accursed {

// Every block of a building, by x and z, with the real height. Holes are air.
struct MadeBlock {
    BlockId block = air;
    BlockTurn turn;
    Panels panels{};
    MadeBlock() = default;
    MadeBlock(BlockId what, BlockTurn way = {}) : block(what), turn(way) {}
};
using Made = std::map<std::pair<int, int>, std::map<int, MadeBlock>>;

// The next number from 0 to 1 each time, for one place.
class Dice {
public:
    Dice(std::uint32_t seed, std::uint32_t what, int x, int z) : seed_(seed), what_(what), x_(x), z_(z) {}
    double roll() { return chance(seed_ + 977u * ++count_, x_, z_, what_); }
    int from(int low, int high) { return std::min(low + static_cast<int>(roll() * (high - low + 1)), high); }
    template <typename One> One oneOf(const std::vector<One>& all) { return all[static_cast<std::size_t>(from(0, static_cast<int>(all.size()) - 1))]; }
    // For something else at the same place, so that a change there leaves the rest as it was.
    [[nodiscard]] Dice other(std::uint32_t number) const { return {seed_, what_ + 7919u * number, x_, z_}; }

private:
    std::uint32_t seed_, what_, count_ = 0;
    int x_, z_;
};

constexpr std::array<std::pair<int, int>, 4> ways{std::pair{1, 0}, {0, 1}, {-1, 0}, {0, -1}};

// Turns the front of a model, which is the side of -z, this way.
inline BlockTurn looking(int dx, int dz) {
    for (const double degrees : {0.0, 90.0, 180.0, 270.0}) {
        const BlockTurn turn = blockTurn(Turn{0, degrees, 0});
        const Vec3 front = turned({0, 0.5, -0.5}, turn);
        if (std::abs(front.x - dx * 0.5) < 0.01 && std::abs(front.z - dz * 0.5) < 0.01) return turn;
    }
    return {};
}

// One thing for a room, and what comes with it: "desk < chair" has a chair in front that looks at the
// desk, "bed head > bed foot" has the other one in front that looks the same way, and "table ^ candle" one on top.
struct RoomPiece {
    BlockId block = air;
    std::vector<std::pair<char, BlockId>> with;
};
struct RoomTheme {
    enum class Level { any, ground, upstairs, hidden, basement };
    std::string name;
    Level level = Level::any;
    std::vector<RoomPiece> furniture, middle; // along the walls, and one in the middle
    std::vector<BlockId> around, onWalls, ceiling, scattered, treasure;
    int pieces = 0; // of furniture, or 0 for as many as suit its size
    double onWallsChance = 0.14, ceilingChance = 0.04, scatteredChance = 0.05;
    BlockId floor = air, pillar = air, bars = air; // bars make cells along a wall
};

// Themes in a shuffled order, where each gets its turn before any comes again.
class ThemeCards {
public:
    explicit ThemeCards(const std::vector<RoomTheme>& all) : all_(all) {}
    [[nodiscard]] const RoomTheme* next(Dice& dice, RoomTheme::Level level) {
        auto& cards = cards_[level];
        if (cards.empty()) {
            for (std::size_t i = 0; i < all_.size(); ++i) {
                if (all_[i].level == level || (level != RoomTheme::Level::hidden && level != RoomTheme::Level::basement && all_[i].level == RoomTheme::Level::any)) cards.push_back(i);
            }
        }
        if (cards.empty()) return level == RoomTheme::Level::basement ? next(dice, RoomTheme::Level::any) : nullptr;
        const auto card = cards.begin() + dice.from(0, static_cast<int>(cards.size()) - 1);
        const RoomTheme* theme = &all_[*card];
        cards.erase(card);
        return theme;
    }

private:
    const std::vector<RoomTheme>& all_;
    std::map<RoomTheme::Level, std::vector<std::size_t>> cards_;
};

// The inside of a room, without its walls.
struct Room {
    int fromX = 0, toX = 0, fromZ = 0, toZ = 0, y = 0, tall = 4;
    [[nodiscard]] bool has(int x, int z) const { return x >= fromX && x <= toX && z >= fromZ && z <= toZ; }
};

class Decorator {
public:
    // Nothing that is in the way goes in 'keep', by x and z. A window has nothing hanging before it.
    Decorator(Made& made, Dice& dice, const Room& room, const std::set<std::pair<int, int>>& keep, BlockId window) : made_(made), dice_(dice), room_(room), keep_(keep), window_(window) {
        for (int x = room.fromX; x <= room.toX; ++x) {
            for (int z = room.fromZ; z <= room.toZ; ++z) {
                if (!free(x, z) || keep.contains({x, z})) continue;
                for (const auto& [dx, dz] : ways) {
                    if (isAir(x - dx, room.y, z - dz) || !free(x + dx, z + dz) || !free(x + 2 * dx, z + 2 * dz)) continue;
                    spots_.push_back({x, z, dx, dz});
                    break;
                }
            }
        }
    }

    // From here on nothing gets where it would cut off a part of 'keep', or the front of what stands there, from the rest.
    void leaveWays() { guarded_ = true; }

    // Along a wall, with its front to the room and the way to it left free. Says whether there was a place for it.
    bool stand(const RoomPiece& piece) {
        while (!spots_.empty()) {
            const auto chosen = spots_.begin() + dice_.from(0, static_cast<int>(spots_.size()) - 1);
            const Spot spot = *chosen;
            spots_.erase(chosen);
            // Something else can be in its way by now.
            const std::pair front{spot.x + spot.dx, spot.z + spot.dz}, further{spot.x + 2 * spot.dx, spot.z + 2 * spot.dz};
            if (!free(spot.x, spot.z) || !free(front.first, front.second) || !free(further.first, further.second) || fronts_.contains({spot.x, spot.z})) continue;
            const bool wide = std::any_of(piece.with.begin(), piece.with.end(), [](const auto& one) { return one.first != '^'; });
            if (wide && (keep_.contains(front) || fronts_.contains(front))) continue;
            if (guarded_ && !stillOpen(wide ? std::set{std::pair{spot.x, spot.z}, front} : std::set{std::pair{spot.x, spot.z}}, wide ? std::set{further} : std::set{front})) continue;
            fronts_.insert({front, further});
            put(spot.x, room_.y, spot.z, piece.block, looking(spot.dx, spot.dz));
            add(piece, spot.x, spot.z, spot.dx, spot.dz);
            return true;
        }
        return false;
    }

    // 'has' is what it has of its furniture already, if anything.
    void fill(const RoomTheme& theme, BlockId has = air) {
        const int wide = room_.toX - room_.fromX + 1, deep = room_.toZ - room_.fromZ + 1;
        if (theme.floor != air) {
            for (int x = room_.fromX; x <= room_.toX; ++x) {
                for (int z = room_.fromZ; z <= room_.toZ; ++z) {
                    if (free(x, z) && !keep_.contains({x, z})) put(x, room_.y - 1, z, theme.floor);
                }
            }
        }
        if (theme.pillar != air && wide >= 7 && deep >= 7) {
            for (const int x : {room_.fromX + 1, room_.toX - 1}) {
                for (const int z : {room_.fromZ + 1, room_.toZ - 1}) {
                    if (!free(x, z) || keep_.contains({x, z}) || (guarded_ && !stillOpen({{x, z}}, {}))) continue;
                    for (int y = room_.y; y < room_.y + room_.tall && isAir(x, y, z); ++y) put(x, y, z, theme.pillar);
                }
            }
        }
        if (theme.bars != air && deep >= 6 && wide >= 5) cells(theme.bars);
        if (!theme.middle.empty()) center(theme);
        const int many = theme.pieces > 0 ? theme.pieces : std::max(wide * deep / 6, 2);
        std::vector<RoomPiece> cards; // each comes once before one comes twice
        if (has != air) {
            cards = theme.furniture;
            const auto found = std::find_if(cards.begin(), cards.end(), [&](const RoomPiece& piece) { return piece.block == has; });
            if (found != cards.end()) cards.erase(found);
        }
        for (int i = has != air ? 1 : 0; i < many && !theme.furniture.empty(); ++i) {
            if (cards.empty()) cards = theme.furniture;
            const auto card = cards.begin() + dice_.from(0, static_cast<int>(cards.size()) - 1);
            const RoomPiece piece = *card;
            cards.erase(card);
            stand(piece);
        }
        if (!theme.onWalls.empty()) hang(theme);
        for (int x = room_.fromX; x <= room_.toX; ++x) {
            for (int z = room_.fromZ; z <= room_.toZ; ++z) {
                const int top = room_.y + room_.tall - 1;
                if (!theme.ceiling.empty() && dice_.roll() < theme.ceilingChance && isAir(x, top, z) && !isAir(x, top + 1, z)) put(x, top, z, dice_.oneOf(theme.ceiling), looking(0, -1));
                if (!theme.scattered.empty() && dice_.roll() < theme.scatteredChance && free(x, z) && !keep_.contains({x, z}) && (!guarded_ || stillOpen({{x, z}}, {}))) {
                    const auto [dx, dz] = ways[static_cast<std::size_t>(dice_.from(0, 3))];
                    put(x, room_.y, z, dice_.oneOf(theme.scattered), looking(dx, dz));
                }
            }
        }
    }

private:
    struct Spot {
        int x = 0, z = 0, dx = 0, dz = 0; // and the way into the room
    };
    [[nodiscard]] std::optional<BlockId> at(int x, int y, int z) const {
        const auto column = made_.find({x, z});
        if (column == made_.end()) return std::nullopt;
        const auto found = column->second.find(y);
        return found == column->second.end() ? std::nullopt : std::optional(found->second.block);
    }
    [[nodiscard]] bool isAir(int x, int y, int z) const { return at(x, y, z) == air; } // and not the ground around it
    [[nodiscard]] bool free(int x, int z) const { return room_.has(x, z) && isAir(x, room_.y, z) && isAir(x, room_.y + 1, z) && !isAir(x, room_.y - 1, z); }
    // Whether one can still walk between all that has to stay free, with these places taken.
    [[nodiscard]] bool stillOpen(const std::set<std::pair<int, int>>& taken, const std::set<std::pair<int, int>>& also) const {
        const auto open = [&](const std::pair<int, int>& at) {
            const auto [x, z] = at;
            return !taken.contains(at) && (room_.has(x, z) || keep_.contains(at)) && isAir(x, room_.y, z) && isAir(x, room_.y + 1, z) && !isAir(x, room_.y - 1, z);
        };
        std::set<std::pair<int, int>> wanted;
        for (const auto* some : {&keep_, &fronts_, &also}) std::copy_if(some->begin(), some->end(), std::inserter(wanted, wanted.end()), open);
        if (wanted.empty()) return true;
        std::set<std::pair<int, int>> reached{*wanted.begin()};
        std::vector<std::pair<int, int>> next{*wanted.begin()};
        while (!next.empty()) {
            const auto [x, z] = next.back();
            next.pop_back();
            for (const auto& [dx, dz] : ways) {
                const std::pair there{x + dx, z + dz};
                if (open(there) && reached.insert(there).second) next.push_back(there);
            }
        }
        return std::includes(reached.begin(), reached.end(), wanted.begin(), wanted.end());
    }
    void put(int x, int y, int z, BlockId block, BlockTurn turn = {}) { made_[{x, z}][y] = {block, turn}; }

    void add(const RoomPiece& piece, int x, int z, int dx, int dz) {
        for (const auto& [how, block] : piece.with) {
            if (how == '^') put(x, room_.y + 1, z, block, looking(dx, dz));
            else if (free(x + dx, z + dz)) put(x + dx, room_.y, z + dz, block, how == '<' ? looking(-dx, -dz) : looking(dx, dz));
        }
    }
    void center(const RoomTheme& theme) {
        const int x = (room_.fromX + room_.toX) / 2, z = (room_.fromZ + room_.toZ) / 2;
        for (int dx = -1; dx <= 1; ++dx) {
            for (int dz = -1; dz <= 1; ++dz) {
                if (!free(x + dx, z + dz) || keep_.contains({x + dx, z + dz})) return;
            }
        }
        if (guarded_ && !stillOpen({{x, z}, {x + 1, z}, {x - 1, z}, {x, z + 1}, {x, z - 1}}, {})) return;
        const RoomPiece piece = dice_.oneOf(theme.middle);
        put(x, room_.y, z, piece.block, looking(0, -1));
        add(piece, x, z, 0, -1);
        if (theme.around.empty()) return;
        const BlockId seat = dice_.oneOf(theme.around);
        for (const auto& [dx, dz] : ways) {
            if (free(x + dx, z + dz)) put(x + dx, room_.y, z + dz, seat, looking(-dx, -dz));
        }
    }
    // On the walls, above what stands there, and never two next to each other.
    void hang(const RoomTheme& theme) {
        const int y = room_.y + (room_.tall >= 4 ? 2 : 1);
        std::set<std::pair<int, int>> there;
        for (int x = room_.fromX; x <= room_.toX; ++x) {
            for (int z = room_.fromZ; z <= room_.toZ; ++z) {
                if (!isAir(x, y, z)) continue;
                for (const auto& [dx, dz] : ways) {
                    if (room_.has(x - dx, z - dz) || dice_.roll() >= theme.onWallsChance) continue;
                    const auto wall = at(x - dx, y, z - dz);
                    if (!wall || *wall == air || *wall == window_ || there.contains({x + dz, z + dx}) || there.contains({x - dz, z - dx})) continue;
                    if (y == room_.y + 1 && keep_.contains({x, z})) continue;
                    put(x, y, z, dice_.oneOf(theme.onWalls), looking(dx, dz));
                    there.insert({x, z});
                    break;
                }
            }
        }
    }
    // Cells of three by two along one side, each with a way in.
    void cells(BlockId bars) {
        const bool low = dice_.roll() < 0.5;
        const int row = low ? room_.fromZ + 2 : room_.toZ - 2, way = low ? -1 : 1;
        for (int x = room_.fromX; x <= room_.toX; ++x) {
            const int place = (x - room_.fromX) % 4;
            const auto wall = [&](int z) {
                if (!free(x, z) || keep_.contains({x, z})) return;
                for (int y = room_.y; y < room_.y + room_.tall && isAir(x, y, z); ++y) put(x, y, z, bars);
            };
            if (place != 1) wall(row);
            if (place == 3) {
                wall(row + way);
                wall(row + 2 * way);
            }
        }
        spots_.erase(std::remove_if(spots_.begin(), spots_.end(), [&](const Spot& spot) { return !free(spot.x, spot.z); }), spots_.end());
    }

    Made& made_;
    Dice& dice_;
    Room room_;
    const std::set<std::pair<int, int>>& keep_;
    BlockId window_;
    bool guarded_ = false;
    std::vector<Spot> spots_;
    std::set<std::pair<int, int>> fronts_; // of what stands there already
};

} // namespace accursed
