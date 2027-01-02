// Made by AI
// Houses that are planned from their stairs: one can walk to every room and bed, nothing is in the way on the stairs,
// no room is too narrow, and large ones have a basement.

#include <algorithm>
#include <array>
#include <deque>
#include <iostream>
#include <map>
#include <set>
#include <string>
#include <vector>

#include "accursed/building/building.hpp"
#include "accursed/project/project.hpp"
#include "playing.hpp"

using namespace accursed;

namespace {

const std::array<std::pair<int, int>, 4>& ways4() {
    static const std::array<std::pair<int, int>, 4> all{std::pair{1, 0}, {0, 1}, {-1, 0}, {0, -1}};
    return all;
}

using At = std::array<int, 3>;

struct House {
    std::map<At, std::string> blocks; // air is ""
    [[nodiscard]] std::string at(const At& place) const {
        const auto found = blocks.find(place);
        return found == blocks.end() ? "ground" : found->second;
    }
    [[nodiscard]] bool passes(const At& place) const {
        const std::string block = at(place);
        return block.empty() || block == "door" || block == "secret" || block == "torch";
    }
    [[nodiscard]] bool stands(const At& place) const { return passes(place) && passes({place[0], place[1] + 1, place[2]}) && !passes({place[0], place[1] - 1, place[2]}); }
    [[nodiscard]] std::vector<At> all(const std::string& block) const {
        std::vector<At> found;
        for (const auto& [place, name] : blocks) {
            if (name == block) found.push_back(place);
        }
        return found;
    }
    // Where one gets on foot, with whole blocks climbed only by stairs.
    [[nodiscard]] std::set<At> reached(const At& from) const {
        std::set<At> found{from};
        std::deque<At> next{from};
        while (!next.empty()) {
            const At here = next.front();
            next.pop_front();
            for (const auto& [dx, dz] : {std::pair{1, 0}, {-1, 0}, {0, 1}, {0, -1}}) {
                for (const int dy : {0, 1, -1}) {
                    const At there{here[0] + dx, here[1] + dy, here[2] + dz};
                    if (!stands(there)) continue;
                    if (dy == 1 && (at({there[0], there[1] - 1, there[2]}) != "stairs" || !passes({here[0], here[1] + 2, here[2]}))) continue;
                    if (dy == -1 && (at({here[0], here[1] - 1, here[2]}) != "stairs" || !passes({there[0], there[1] + 2, there[2]}))) continue;
                    if (found.insert(there).second) next.push_back(there);
                }
            }
        }
        return found;
    }
};

const std::string pieces = "furniture = bed > foot, shelf, table < chair, shelf ^ lamp2, table\nmiddle = table ^ lamp2\naround = chair\non walls = torch\nscattered = rock\nscattered chance = 0.2\npieces = 14\n";

} // namespace

int main() {
    TestFolder game;
    std::string all;
    for (const char* name : {"brick", "stone", "tile", "lamp", "glass", "door", "secret", "stairs", "slope", "torch", "chest", "bed", "foot", "shelf", "table", "chair", "lamp2", "rock", "keg", "grass"}) all += std::string("[block ") + name + "]\n";
    all += "[room living]\nlevel = ground\n" + pieces + "[room sleeping]\nlevel = upstairs\n" + pieces + "[room cellar]\nlevel = basement\nfurniture = keg\n[room secret]\nlevel = hidden\nfurniture = shelf\n[room store]\nfurniture = keg, shelf\npieces = 20\n";
    const std::string look = "walls = brick\nfoundation = stone\nfloor = tile\nroof = tile\nroof stairs = slope\nstairs = stairs\nlamp = lamp\nwindow = glass\ndoor = door\nsecret door = secret\ntorch = torch\ntreasure = chest\nplanned since version = 1\nbed = bed > foot\n";
    all += "[building home]\nfloors = 3\nhidden rooms = 0.5\nbasement from = 11\nthemes = living, sleeping, cellar, secret\n" + look;
    all += "[building tall]\nheight = 4\nfloors = 2\nfewest floors = 2\nsmallest = 9\nbiggest = 9\nthemes = living, sleeping\n" + look;
    all += "[building shed]\nsmallest = 7\nbiggest = 13\nthemes = store\n" + look;
    game.write("game.txt", all).write("scenes/a.txt", "environment = 3D\n[landscape]\nsurface = grass\nhills = 0\ncaves = no\n[object hero]\ncontrols = player\n");
    Playing playing(game.folder);
    const WorldBuilding& building = playing.kernel.get<WorldBuilding>();
    const auto& kinds = playing.kernel.get<Blocks>().find("a")->kinds();
    const auto make = [&](const std::string& name, int number) {
        House house;
        for (const auto& one : building.planned("a", name, {number * 40, 0, number * 24}, number % 4)) house.blocks[{one.place.x, one.place.y, one.place.z}] = one.block == air ? "" : kinds.kind(one.block).name;
        return house;
    };
    const auto each = [&](const auto& check) {
        for (const char* name : {"home", "tall", "shed"}) {
            for (int number = 0; number < 150; ++number) {
                const House house = make(name, number);
                if (check(house, name)) continue;
                std::cout << "  " << name << " " << number << "\n";
                return false;
            }
        }
        return true;
    };
    // Inside, right behind the door: the door is the one with a floor of a house on one side only.
    const auto entry = [](const House& house) {
        for (const At& door : house.all("door")) {
            for (const auto& [dx, dz] : {std::pair{1, 0}, {-1, 0}, {0, 1}, {0, -1}}) {
                const At in{door[0] + dx, door[1], door[2] + dz};
                if (house.at({in[0], in[1] - 1, in[2]}) == "tile" && house.passes(in)) return in;
            }
        }
        return At{};
    };

    test("one can walk to every floor, and to the bed that each house has", [&] {
        CHECK(each([&](const House& house, const std::string&) {
            const auto reached = house.reached(entry(house));
            const auto beds = house.all("bed");
            const auto next = [&](const At& at) {
                return std::any_of(ways4().begin(), ways4().end(), [&](const auto& way) { return reached.contains({at[0] + way.first, at[1], at[2] + way.second}); });
            };
            const bool slept = std::any_of(beds.begin(), beds.end(), next) || std::any_of(beds.begin(), beds.end(), [&](const At& at) {
                const auto feet = house.all("foot");
                return std::any_of(feet.begin(), feet.end(), [&](const At& foot) { return std::abs(foot[0] - at[0]) + std::abs(foot[2] - at[2]) == 1 && foot[1] == at[1] && next(foot); });
            });
            // Every place inside where one can stand on a floor is reached.
            const auto stairs = house.all("stairs");
            const bool climbed = std::all_of(stairs.begin(), stairs.end(), [&](const At& at) { return !house.passes({at[0], at[1] + 1, at[2]}) || at[1] < entry(house)[1] - 1 || reached.contains({at[0], at[1] + 1, at[2]}); });
            return !beds.empty() && slept && climbed;
        }));
    });

    test("nothing is in the way on the stairs, before them or after them", [&] {
        int flights = 0;
        CHECK(each([&](const House& house, const std::string&) {
            for (const At& step : house.all("stairs")) {
                // Those of the inside: there are more next to them, one higher or lower.
                const bool inside = house.at({step[0], step[1] + 1, step[2]}).empty() && std::any_of(ways4().begin(), ways4().end(), [&](const auto& way) {
                    return house.at({step[0] + way.first, step[1] + 1, step[2] + way.second}) == "stairs" || house.at({step[0] + way.first, step[1] - 1, step[2] + way.second}) == "stairs";
                });
                if (!inside) continue;
                if (step[1] % 4 == 0) ++flights;
                for (int up = 1; up <= 3; ++up) {
                    if (!house.at({step[0], step[1] + up, step[2]}).empty()) return false;
                }
            }
            return true;
        }));
        CHECK(flights > 200);
    });

    test("no room is narrower than three blocks", [&] {
        CHECK(each([&](const House& house, const std::string&) {
            const auto isWall = [&](const At& at) {
                const std::string block = house.at(at);
                for (int up = 1; up < 4; ++up) {
                    if (house.at({at[0], at[1] + up, at[2]}) == "stairs") return false;
                } // steps, and what is below them
                return block == "brick" || block == "stone" || block == "glass" || block == "door" || block == "secret" || block == "ground";
            };
            const int base = entry(house)[1];
            const auto beds = house.reached(entry(house));
            for (const At& at : beds) {
                if ((at[1] - base) % 4 != 0 || house.at({at[0], at[1] - 1, at[2]}) == "ground" || house.at({at[0], at[1] - 1, at[2]}) == "stairs" || house.at(at) == "door" || house.at(at) == "secret") continue;
                if (house.at({at[0], at[1] - 1, at[2]}) != "tile" && at[1] >= base) continue; // outside
                bool wide = false;
                for (int fromX = -2; fromX <= 0 && !wide; ++fromX) {
                    for (int fromZ = -2; fromZ <= 0 && !wide; ++fromZ) {
                        wide = true;
                        for (int x = 0; x < 3 && wide; ++x) {
                            for (int z = 0; z < 3 && wide; ++z) wide = !isWall({at[0] + fromX + x, at[1], at[2] + fromZ + z});
                        }
                    }
                }
                // An opening between two rooms has walls beside it, two blocks away at most.
                const auto walled = [&](int dx, int dz) {
                    return (isWall({at[0] + dx, at[1], at[2] + dz}) || isWall({at[0] + 2 * dx, at[1], at[2] + 2 * dz})) && (isWall({at[0] - dx, at[1], at[2] - dz}) || isWall({at[0] - 2 * dx, at[1], at[2] - 2 * dz}));
                };
                if (!wide && !walled(1, 0) && !walled(0, 1)) return false;
            }
            return true;
        }));
    });

    test("large ones have a basement, and some of those a hidden room", [&] {
        int basements = 0, without = 0, hidden = 0;
        for (int number = 0; number < 150; ++number) {
            const House house = make("home", number);
            int low = 1000, wide[2] = {100000, -100000}, deep[2] = {100000, -100000};
            for (const auto& [place, block] : house.blocks) {
                if (block != "brick") continue;
                wide[0] = std::min(wide[0], place[0]), wide[1] = std::max(wide[1], place[0]);
                deep[0] = std::min(deep[0], place[2]), deep[1] = std::max(deep[1], place[2]);
            }
            for (const At& keg : house.all("keg")) low = std::min(low, keg[1]);
            const bool large = std::max(wide[1] - wide[0], deep[1] - deep[0]) + 1 >= 11, basement = low == entry(house)[1] - 4;
            CHECK(large == basement);
            const auto reached = house.reached(entry(house));
            CHECK(!basement || std::any_of(reached.begin(), reached.end(), [&](const At& at) { return at[1] == low; }));
            basements += basement, without += !basement, hidden += !house.all("secret").empty();
        }
        CHECK(basements > 40 && without > 5 && hidden > 15);
    });

    test("a player walks up the stairs from the basement to the highest floor", [&] {
        // One whose stairs lead to where the key goes: to -z.
        for (int number = 0; number < 150; ++number) {
            const House house = make("home", number);
            std::vector<At> steps;
            for (const At& step : house.all("stairs")) {
                if (house.at({step[0], step[1] + 1, step[2] - 1}) == "stairs" || house.at({step[0], step[1] - 1, step[2] + 1}) == "stairs") steps.push_back(step);
            }
            if (steps.size() != 12) continue; // three flights
            const int low = std::min_element(steps.begin(), steps.end(), [](const At& one, const At& other) { return one[1] < other[1]; })->at(1);
            TestFolder real;
            real.write("models/block/stairs.txt", "[part low]\nposition = 0, 0.25, 0\nsize = 1, 0.5, 1\n[part high]\nposition = 0, 0.75, 0.25\nsize = 1, 0.5, 0.5\n");
            std::string settings = all;
            settings.replace(settings.find("[block stairs]\n"), 15, "[block stairs]\nmodel = block/stairs\n");
            const At foot = *std::find_if(steps.begin(), steps.end(), [&](const At& step) { return step[1] == low; });
            real.write("game.txt", settings).write("scenes/a.txt", "environment = 3D\n[landscape]\nsurface = grass\nhills = 0\ncaves = no\n[object hero]\ncontrols = player\nposition = " + std::to_string(foot[0]) + ", 30, " + std::to_string(foot[2] + 1) + "\n");
            Playing walk(real.folder);
            walk.run(0.05);
            auto& blocks = walk.kernel.get<Blocks>();
            for (const auto& one : walk.kernel.get<WorldBuilding>().planned("a", "home", {number * 40, 0, number * 24}, number % 4)) blocks.setBlock("a", one.place, one.block, one.turn);
            const ObjectId hero = walk.project().find("hero")->id;
            for (int flight = 0; flight < 3; ++flight) {
                const int floor = low + flight * 4;
                Placement placement = walk.scene().placement(hero);
                placement.position = {static_cast<double>(foot[0]), floor + 0.95, static_cast<double>(foot[2] + 1)};
                walk.scene().place(hero, placement);
                walk.run(0.3);
                const double before = walk.at("hero").y;
                walk.key("s", true);
                walk.run(2.5);
                walk.key("s", false);
                walk.run(0.3);
                CHECK(std::abs(walk.at("hero").y - before - 4) < 0.1);
            }
            return;
        }
        CHECK(!"no such house");
    });

    test("villages have such houses from a version of the land on", [&] {
        const auto cellars = [&](int version) {
            TestFolder place;
            std::string settings = all + "[village hamlet]\nhouses = home\nroad = stone\n";
            const std::string since = "planned since version = 1\n";
            for (auto at = settings.find(since); at != std::string::npos; at = settings.find(since, at + 1)) settings.replace(at, since.size(), "planned since version = 3\n");
            place.write("game.txt", settings).write("scenes/a.txt", "environment = 3D\n[landscape]\nsurface = grass\nhills = 0\ncaves = no\nversion = " + std::to_string(version) + "\n[structures all]\npool = hamlet\nevery = 200\nchance = 1\n[object hero]\ncontrols = player\n");
            Playing visit(place.folder);
            visit.run(0.05);
            const BlockGrid& grid = *visit.kernel.get<Blocks>().find("a");
            int found = 0;
            for (int x = 140; x <= 260; ++x) {
                for (int z = 140; z <= 260; ++z) {
                    const BlockId block = grid.at({x, -4, z});
                    found += block != air && grid.kinds().kind(block).name == "keg";
                }
            }
            return found;
        };
        CHECK(cellars(2) == 0 && cellars(3) > 5);
    });

    test("mistakes in planned houses are found", [&] {
        const auto wrong = [&](const std::string& settings) {
            TestFolder bad;
            bad.write("game.txt", "[block stone]\n[building home]\nwalls = stone\n" + settings).write("scenes/a.txt", "environment = 3D\n[landscape]\nsurface = stone\n[structures all]\npool = home\n[object hero]\ncontrols = player\n");
            return failsWith([&] { Playing playing2(bad.folder); playing2.run(0.1); }, "game.txt");
        };
        CHECK(!wrong("planned since version = 1\nbed = stone\n") && wrong("bed = stone\n") && wrong("basement from = 11\n"));
        CHECK(wrong("planned since version = 1\nfloors = 2\nbiggest = 7\n") && wrong("planned since version = 1\nbed = nothing\n"));
    });

    return failures == 0 ? 0 : 1;
}
