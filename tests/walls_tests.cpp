// Made by AI
// Thin walls: panels against the sides of a place, built by hand or as the walls of a house, with room between them.

#include <iostream>

#include "accursed/building/building.hpp"
#include "accursed/gameplay/gameplay.hpp"
#include "accursed/network/network.hpp"
#include "accursed/physics/physics.hpp"
#include "accursed/project/project.hpp"
#include "accursed/rendering/rendering.hpp"
#include "playing.hpp"

using namespace accursed;

namespace {

const std::string stones = "[block stone]\nitem = stone\n[item stone]\ntitle = Stone\n[block wire]\nitem = wire\nmodel = block/wire\n[item wire]\n[block grass]\n";
const std::string flat = "environment = 3D\n[landscape]\nsurface = grass\nhills = 0\ncaves = no\nbuild = carried\n[object hero]\ncontrols = player\nposition = 0, 0, 0\n";

const BlockGrid& gridOf(Playing& playing) { return *playing.kernel.get<Blocks>().find("a"); }

// Clicks where the wanted thing is under the mouse.
template <typename Wanted> bool click(Playing& playing, MouseButton button, const Wanted& wanted) {
    for (int y = 5; y < 360; y += 2) {
        for (int x = 5; x < 640; x += 2) {
            const Sight sight = playing.kernel.get<Rendering>().sightAt(x + 0.5, y + 0.5);
            const auto hit = firstBlock(gridOf(playing), sight.from, sight.direction, 100);
            if (!hit || !wanted(*hit)) continue;
            playing.kernel.messages().publish(MouseMoved{x, y});
            playing.run(1.0 / 60);
            playing.kernel.messages().publish(MouseButtonChanged{button, true, x, y});
            playing.run(1.0 / 60);
            playing.kernel.messages().publish(MouseButtonChanged{button, false, x, y});
            playing.run(1.0 / 60);
            return true;
        }
    }
    return false;
}

} // namespace

int main() {
    test("four thin walls are made of one block, and four give it back", [] {
        TestFolder game;
        game.write("models/block/wire.txt", "[part main]\nposition = 0, 0.5, 0\nsize = 0.2, 0.2, 1\n");
        game.write("game.txt", stones).write("scenes/a.txt", flat);
        Playing playing(game.folder);
        playing.run(1);
        playing.say("give 1 stone");
        playing.run(1);
        const BlockGrid& grid = gridOf(playing);
        playing.press("tab");
        CHECK(playing.value("thin walls") == "yes" && playing.value("building thin") == "yes");
        // Near an edge it stands up there, and in the middle it lies flat.
        const auto ground = [](int x, double inX, double inZ) {
            return [=](const BlockHit& hit) { return hit.block == BlockPlace(x, -1, -2) && hit.side == 3 && std::abs(hit.point.x - x - inX) < 0.08 && std::abs(hit.point.z + 2 - inZ) < 0.12; };
        };
        CHECK(click(playing, MouseButton::right, ground(0, 0, 0)));
        CHECK(grid.panelAt({0, 0, -2}, 2) != air && playing.value("stone") == "0");
        CHECK(click(playing, MouseButton::right, ground(1, 0, -0.36)));
        CHECK(grid.panelAt({1, 0, -2}, 4) != air);
        CHECK(click(playing, MouseButton::right, ground(2, -0.4, 0)));
        CHECK(grid.panelAt({2, 0, -2}, 0) != air);
        CHECK(click(playing, MouseButton::right, ground(-1, 0, 0)));
        CHECK(grid.panelAt({-1, 0, -2}, 2) != air);
        playing.run(1);
        CHECK(!click(playing, MouseButton::right, ground(-2, 0, 0)) || grid.panelsAt({-2, 0, -2}) == Panels{}); // there is nothing left
        for (const auto& [place, side] : {std::pair{BlockPlace{0, 0, -2}, 2}, {BlockPlace{1, 0, -2}, 4}, {BlockPlace{2, 0, -2}, 0}, {BlockPlace{-1, 0, -2}, 2}}) {
            CHECK(playing.value("stone") == "0");
            CHECK(click(playing, MouseButton::left, [&](const BlockHit& hit) { return hit.block == place && hit.panel == side; }));
            playing.run(0.5);
            CHECK(grid.panelAt(place, side) == air);
        }
        CHECK(playing.value("stone") == "1");
    });

    test("a wire fits in a wall, and a body does not get through it", [] {
        TestFolder game;
        game.write("models/block/wire.txt", "[part main]\nposition = 0, 0.5, 0\nsize = 0.2, 0.2, 1\n");
        game.write("game.txt", stones).write("scenes/a.txt", flat);
        Playing playing(game.folder);
        playing.run(0.5);
        for (int x = -3; x <= 3; ++x) {
            for (int y = 0; y < 3; ++y) {
                const std::string at = " at " + std::to_string(x) + ", " + std::to_string(y) + ", -3";
                CHECK(playing.say("set block wire" + at) && playing.say("set panel south stone" + at) && playing.say("set panel north stone" + at));
            }
        }
        const BlockGrid& grid = gridOf(playing);
        CHECK(grid.panelAt({0, 1, -3}, 5) != air && grid.panelAt({0, 1, -3}, 4) != air && grid.kinds().kind(grid.at({0, 1, -3})).name == "wire");
        CHECK(!playing.say("set panel left stone at 0, 1, 0"));
        playing.key("s", true);
        playing.run(3);
        playing.key("s", false);
        CHECK(playing.at("hero").z > -2.5 && playing.at("hero").z < -1.5);
    });

    test("thin walls are saved, and other players get them", [] {
        TestFolder game;
        game.write("models/block/wire.txt", "[part main]\nposition = 0, 0.5, 0\nsize = 0.2, 0.2, 1\n");
        game.write("game.txt", stones + "[network]\nguests may build = yes\n").write("scenes/a.txt", flat);
        Playing host(game.folder), guest(game.folder);
        host.run(0.2);
        host.say("set panel north stone at 4, 1, 4; host");
        guest.say("join 127.0.0.1");
        const auto both = [&](double seconds) {
            for (int i = 0; i < seconds * 60; ++i) {
                host.run(1.0 / 60);
                guest.run(1.0 / 60);
            }
        };
        both(1);
        CHECK(gridOf(guest).panelAt({4, 1, 4}, 4) != air);
        guest.say("set panel above stone at 4, 1, 4; set panel north nothing at 4, 1, 4");
        both(0.5);
        CHECK(gridOf(host).panelAt({4, 1, 4}, 3) != air && gridOf(host).panelAt({4, 1, 4}, 4) == air);
        const SaveData saved = host.project().save();
        Playing again(game.folder);
        again.project().restore(saved);
        again.run(0.5);
        CHECK(gridOf(again).panelAt({4, 1, 4}, 3) != air && gridOf(again).panelAt({4, 1, 4}, 4) == air);
    });

    test("houses get walls of two panels from a version of the land on", [] {
        TestFolder game;
        game.write("models/block/wire.txt", "[part main]\nposition = 0, 0.5, 0\nsize = 0.2, 0.2, 1\n");
        std::string all;
        for (const char* name : {"stone", "plank", "log", "beam", "glass", "door", "tile", "grass"}) all += std::string("[block ") + name + "]\n";
        game.write("game.txt", all + "[building house]\nwalls = stone\ninside = plank\nbeams = beam\ncorners = log\nfloor = tile\nroof = tile\nwindow = glass\ndoor = door\nfloors = 2\nfewest floors = 2\nsmallest = 11\nthin walls since version = 3\n");
        const auto look = [&](int version) {
            game.write("scenes/a.txt", "environment = 3D\n[landscape]\nsurface = grass\nhills = 0\ncaves = no\nversion = " + std::to_string(version) + "\n[structures all]\npool = house\nevery = 100\nchance = 1\n[object hero]\ncontrols = player\n");
            Playing playing(game.folder);
            playing.run(0.1);
            const BlockGrid& grid = gridOf(playing);
            std::map<std::string, int> found;
            for (int x = 60; x <= 140; ++x) {
                for (int z = 60; z <= 140; ++z) {
                    for (int y = 0; y < 15; ++y) {
                        if (const BlockId block = grid.at({x, y, z}); block != air) ++found[grid.kinds().kind(block).name];
                        const Panels panels = grid.panelsAt({x, y, z});
                        for (const BlockId panel : panels) {
                            if (panel != air) ++found["thin " + grid.kinds().kind(panel).name];
                        }
                        if (panels != Panels{} && grid.at({x, y, z}) != air) ++found["full"];
                    }
                }
            }
            return found;
        };
        auto before = look(2), after = look(3);
        CHECK(before["stone"] > 100 && before["thin stone"] == 0 && before["log"] > 20);
        CHECK(after["stone"] == 0 && after["thin stone"] > 100 && after["thin plank"] > 100 && after["thin beam"] > 20 && after["full"] == 0);
        for (const char* same : {"log", "glass", "door", "tile"}) CHECK(before[same] == after[same]);
    });

    return failures == 0 ? 0 : 1;
}
