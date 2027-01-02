// Made by AI
// Other dimensions: land of their own, the way there and back, and friends in different ones.

#include <chrono>
#include <cmath>
#include <thread>

#include "accursed/blocks/blocks.hpp"
#include "accursed/building/building.hpp"
#include "accursed/creatures/creatures.hpp"
#include "accursed/physics/physics.hpp"
#include "accursed/project/project.hpp"
#include "playing.hpp"

using namespace accursed;

namespace {

const std::string rules = "[block stone]\n[block ash]\n[block cheese]\n[block roofrock]\n[block gate]\n[fluid water]\n";
const std::string home = "environment = 3D\nbackground = #80A0FF\n[landscape]\nsurface = stone\nhills = 0\ncaves = no\ndepth = 12\n"
                         "[object hero]\ncontrols = player\nposition = 0, 0, 0\n[object rat]\nbody = moving\nstarts = no\nposition = 0, 0, 0\nsize = 0.5, 0.5, 0.5\n[biome plain]\nsurface = stone\n";
const std::string under = "environment = 3D\nregion of = a\nregion = 1\ntitle = The Hot Place\nscale = 0.125\ntemperature = 300\nbackground = #401000\n"
                          "[landscape]\nsurface = ash\ndeep = roofrock\nhills = 4\ncaves = no\ndepth = 12\nroof = 30\n[biome ashes]\nsurface = ash\n[spawns rats]\npool = rat\nevery = 0.5\nmost = 3\nnearest = 3\nfurthest = 12\n";
const std::string moon = "environment = 3D\nregion of = a\nregion = 2\npull = 0.2\n[landscape]\nsurface = cheese\nhills = 0\ncaves = no\ndepth = 40\nislands = 60\n";
const std::string deep = "environment = 3D\nregion of = a\nregion = 3\n[landscape]\nsurface = stone\nhills = 0\nground = -20\ncaves = no\ndepth = 12\nsea = water\nsea level = 0\n";

struct Worlds {
    TestFolder game;
    std::unique_ptr<Playing> playing;
    explicit Worlds(const std::string& more = "") {
        game.write("game.txt", more + rules).write("scenes/a.txt", home).write("scenes/hot.txt", under).write("scenes/moon.txt", moon).write("scenes/deep.txt", deep);
        if (more.empty()) {
            game.write("game.txt", "start = a\n" + rules);
        }
        playing = std::make_unique<Playing>(game.folder);
        playing->run(0.3);
    }
    const BlockGrid& grid() { return *playing->kernel.get<Blocks>().find("a"); }
    std::string name(const BlockPlace& at) { return grid().at(at) == air ? "air" : grid().kinds().kind(grid().at(at)).name; }
    Vec3 where() { return playing->scene().placement(playing->project().player()).position; }
    std::string read(const std::string& what) { return playing->kernel.get<Commands>().read(what, {.scene = "a", .player = playing->project().player()}).value_or("?"); }
};
constexpr int wide = LandscapeSettings::regionWidth;
int port() {
    static int last = 47300 + static_cast<int>(std::chrono::steady_clock::now().time_since_epoch().count() / 1000 % 8000);
    return ++last;
}

} // namespace

int main() {
    test("a dimension has land, a climate and creatures of its own", [] {
        Worlds one;
        const auto& grid = one.grid();
        const int x = wide + 5, top = grid.landscape().surface(x, 7);
        CHECK(one.name({x, top - 1, 7}) == "ash" && one.name({5, grid.landscape().surface(5, 7) - 1, 7}) == "stone");
        CHECK(one.name({x, 46, 7}) == "roofrock" && one.name({x, 12, 7}) == "air" && one.name({5, 46, 7}) == "air");
        const auto& building = one.playing->kernel.get<WorldBuilding>();
        CHECK(building.biome("a", x, 7) == "ashes" && building.biome("a", 5, 7) == "plain");
        CHECK(building.temperature("a", {x, top, 7}) == 300 && building.temperature("a", {5, 0, 7}) < 41);
        CHECK(one.name({3 * wide, -5, 0}) == "water 8" && one.name({3 * wide, 0, 0}) == "air" && one.name({3 * wide, -21, 0}) == "stone");
        // Islands: ground in the middle, holes further on, and nothing below.
        CHECK(one.name({2 * wide, -1, 0}) == "cheese" && one.name({2 * wide, -40, 0}) == "air");
        int holes = 0, ground = 0;
        for (int i = 0; i < 40; ++i) ++(one.name({2 * wide + i * 25, -1, i * 13}) == "air" ? holes : ground);
        CHECK(holes > 5 && ground > 3);
        one.playing->run(3);
        CHECK(one.playing->kernel.get<Creatures>().count("rats") == 0); // nobody is there
        CHECK(one.playing->say("travel hot"));
        one.playing->run(6);
        CHECK(one.playing->kernel.get<Creatures>().count("rats") > 0);
    });

    test("there and back again, through a gate that is made on the other side", [] {
        Worlds one;
        one.playing->scene().place(one.playing->project().player(), {{80, 1, -40}, {}});
        one.playing->run(0.5);
        CHECK(one.read("dimension") == "a");
        CHECK(one.playing->say("travel hot with gate"));
        one.playing->run(1);
        const Vec3 there = one.where();
        CHECK(one.read("dimension") == "hot" && one.read("dimension title") == "The Hot Place");
        std::cout << there.x - wide << " " << there.y << " " << there.z << "\n";
        CHECK(std::abs(there.x - wide - 640) < 40 && std::abs(there.z + 320) < 40); // one meter there is an eighth of one here
        const auto gates = [&] {
            int all = 0;
            for (const auto& [at, change] : one.grid().changes()) all += one.name(at) == "gate";
            return all;
        };
        CHECK(gates() == 1);
        CHECK(one.playing->say("travel hot with gate")); // home, with a gate there too
        one.playing->run(1);
        CHECK(one.read("dimension") == "a" && gates() == 2 && std::abs(one.where().x - 80) < 6);
        CHECK(one.playing->say("travel hot with gate"));
        one.playing->run(1);
        CHECK(gates() == 2 && std::abs(one.where().x - there.x) < 3); // the same gates again
        CHECK(one.playing->say("travel moon"));
        one.playing->run(1);
        CHECK(one.read("dimension") == "moon" && one.playing->kernel.get<Physics>().onGround("a", one.playing->project().player()));

        // It is all there after loading, and so is who is there.
        const SaveData saved = one.playing->project().save();
        const Vec3 before = one.where();
        one.playing->say("travel a");
        one.playing->run(0.5);
        one.playing->project().restore(saved);
        one.playing->run(0.5);
        CHECK(one.read("dimension") == "moon" && std::abs(one.where().x - before.x) < 1 && gates() == 2);
        CHECK(!one.playing->say("travel nowhere"));
    });

    test("things fall slowly on a moon, and who falls off an island starts again", [] {
        Worlds one;
        const auto drop = [&] {
            const ObjectId player = one.playing->project().player();
            one.playing->run(0.5);
            const Vec3 ground = one.where();
            one.playing->scene().place(player, {{ground.x, ground.y + 5, ground.z}, {}});
            one.playing->kernel.get<Physics>().setVelocity("a", player, {});
            one.playing->run(0.6);
            return ground.y + 5 - one.where().y;
        };
        const double here = drop();
        CHECK(one.playing->say("travel moon"));
        const double there = drop();
        std::cout << "fell " << here << " and " << there << "\n";
        CHECK(here > 2 * there && there > 0);
        for (int i = 0; i < 400; ++i) {
            if (one.name({2 * wide + i * 25, -1, 0}) != "air") continue;
            one.playing->scene().place(one.playing->project().player(), {{2.0 * wide + i * 25, 3, 0}, {}});
            break;
        }
        one.playing->run(12);
        CHECK(one.read("dimension") == "a");
    });

    test("friends are in different dimensions at once", [] {
        Worlds host("start = a\n[network]\nport = " + std::to_string(port()) + "\nreach = this computer\nguests may build = yes\n");
        Playing ann(host.game.folder);
        const auto run = [&](double seconds) {
            for (int i = 0; i < static_cast<int>(seconds * 60); ++i) {
                host.playing->run(1.0 / 60);
                ann.run(1.0 / 60);
                std::this_thread::sleep_for(std::chrono::milliseconds(1));
            }
        };
        CHECK(host.playing->say("host") && ann.say("nickname Ann; join 127.0.0.1"));
        run(1.5);
        CHECK(ann.say("travel moon with gate"));
        run(1.5);
        const Vec3 hers = ann.scene().placement(ann.project().player()).position;
        CHECK(hers.x > 1.5 * wide && host.read("dimension") == "a");
        const auto everyone = host.playing->project().everyone();
        CHECK(everyone.size() == 2);
        double far_ = 1e9;
        for (const ObjectId id : everyone) far_ = std::min(far_, std::hypot(host.playing->scene().placement(id).position.x - hers.x, host.playing->scene().placement(id).position.z - hers.z));
        std::cout << "the host sees them " << far_ << " from there\n";
        CHECK(far_ < 0.2);
        int gates = 0;
        for (const auto& [at, change] : host.grid().changes()) gates += host.name(at) == "gate";
        CHECK(gates == 1);
        CHECK(host.playing->say("travel moon with gate"));
        run(1);
        CHECK(std::hypot(host.where().x - hers.x, host.where().z - hers.z) < 4);
    });

    test("mistakes in dimensions say where they are", [] {
        for (const std::string wrong : {"region of = nothing\nregion = 1\n", "region of = a\n", "region of = a\nregion = 2.5\n", "region of = a\nregion = 1\nscale = 0\n"}) {
            TestFolder game;
            game.write("game.txt", "start = a\n" + rules).write("scenes/a.txt", home).write("scenes/b.txt", "environment = 3D\n" + wrong + "[landscape]\nsurface = ash\n");
            std::string problem;
            try {
                Playing playing(game.folder);
                playing.run(0.1);
                problem = playing.project().problem();
            } catch (const std::exception& error) {
                problem = error.what();
            }
            CHECK(problem.find("b.txt, line") != std::string::npos);
        }
    });

    return failures == 0 ? 0 : 1;
}
