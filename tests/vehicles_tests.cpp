// Made by AI
// Vehicles and animals that players ride: on land, on water, in it and in the air.

#include <cmath>
#include <iostream>

#include "accursed/blocks/blocks.hpp"
#include "accursed/fluids/fluids.hpp"
#include "accursed/gameplay/gameplay.hpp"
#include "accursed/input/input.hpp"
#include "accursed/network/network.hpp"
#include "accursed/physics/physics.hpp"
#include "accursed/processing/processing.hpp"
#include "accursed/project/project.hpp"
#include "accursed/vehicles/vehicles.hpp"
#include "playing.hpp"

#include <chrono>
#include <thread>

using namespace accursed;

namespace {

const std::string rules = "[value tamed]\n[value thrown]\n[item coal]\n[item boat]\n[item car]\n[block stone]\n[block wall]\n[fluid water]\n"
                          "[vehicle boat]\nitem = boat\nmoves = water\nspeed = 6\nseats = 0, 0.2, -0.3 | 0, 0.2, 0.5\n"
                          "[vehicle car]\nitem = car\nspeed = 12\nfuel = 2 coal\nseats = 0, 0.3, 0\n"
                          "[vehicle plane]\nmoves = plane\nspeed = 20\nclimbs = 8\n"
                          "[vehicle balloon]\nmoves = balloon\nspeed = 5\nclimbs = 3\n"
                          "[vehicle diver]\nmoves = under water\nspeed = 5\nclimbs = 3\n"
                          "[vehicle horse]\nmoves = animal\nspeed = 9\njump = 10\nwhen tamed = add 1 tamed\n"
                          "[vehicle bull]\nmoves = animal\nthrows off = 0.95\nwhen thrown = add 1 thrown\n";
const std::string thing = "starts = no\nbody = moving\nwhen used = ride\nwhen hit = pack up\n";
const std::string scene = "environment = 3D\n[landscape]\nsurface = stone\nhills = 0\ncaves = no\ndepth = 40\n[object hero]\ncontrols = player\nposition = 0, 0, 0\nspeed = 6\n"
                          "[object boat]\nsize = 1, 0.6, 2\n" + thing + "[object car]\nsize = 1.4, 1, 1.4\n" + thing + "[object plane]\nsize = 1.4, 1, 1.4\n" + thing + "[object balloon]\nsize = 1.4, 2, 1.4\n" + thing + "[object diver]\nsize = 1.4, 1.5, 1.4\n" + thing +
                          "[object horse]\nmodel = beast\ncontrols = npc\nstarts = no\nwanders = 10\nspeed = 5\nwhen used = ride\n[object bull]\nmodel = beast\ncontrols = npc\nstarts = no\nwhen used = ride\n";

const std::string beast = "[part body]\nposition = 0, 1, 0\nsize = 0.5, 0.8, 0.9\n[part front left leg]\nposition = -0.2, 0.3, -0.35\nsize = 0.15, 0.6, 0.15\n[part back right leg]\nposition = 0.2, 0.3, 0.35\nsize = 0.15, 0.6, 0.15\n";

struct Trip {
    TestFolder game;
    std::unique_ptr<Playing> playing;
    explicit Trip(const std::string& more = "", const std::string& where = scene) {
        game.write("game.txt", more + rules).write("scenes/a.txt", where).write("models/beast.txt", beast);
        playing = std::make_unique<Playing>(game.folder);
        playing->run(0.3);
    }
    Vehicles& vehicles() { return playing->kernel.get<Vehicles>(); }
    // Makes one next to the player and gets on.
    void on(const std::string& name, const Vec3& at) {
        (void)playing->project().make(name, &at);
        playing->run(0.1);
        CHECK(vehicles().ride(name) && vehicles().riding() == name);
        playing->run(0.1);
    }
    void hold(const std::string& key, double seconds) {
        playing->key(key, true);
        playing->run(seconds);
        playing->key(key, false);
    }
    // A lake in the ground, deep enough to dive.
    void lake() {
        const BlockGrid& grid = *playing->kernel.get<Blocks>().find("a");
        const BlockId water = *grid.kinds().find("water 8");
        for (int x = -20; x <= 20; ++x) {
            for (int z = -30; z <= 6; ++z) {
                for (int y = -8; y < 0; ++y) playing->kernel.get<Blocks>().setBlock("a", {x, y, z}, water);
            }
        }
    }
    double far(const std::string& name) {
        const Vec3 at = playing->at(name);
        return std::hypot(at.x, at.z);
    }
};

int port() {
    static int last = 47300 + static_cast<int>(std::chrono::steady_clock::now().time_since_epoch().count() / 1000 % 8000);
    return ++last;
}

// Blocks that become a ship. A bag carries 8 blocks and a wing 6.
const std::string yard = "[value heavy]\n[block helm]\nwhen used = cast off\n[block frame]\n[block plank]\n[block bag]\n[block wing]\n[block engine]\n[block chest]\n[station chest]\nholds = 5\n"
                         "[ship bag]\nlifts = 8\n[ship wing]\nwings = 6\n[ship engine]\npushes = 40\n"
                         "[helm helm]\nobject = ship\nglue = frame\nspeed = 20\nclimbs = 5\nmost = 120\nwhen too heavy = add 1 heavy\n";
const std::string shipScene = scene + "[object ship]\nsize = 1, 1, 1\nstarts = no\nbody = moving\n";

std::string blockAtOf(Playing& one, const BlockPlace& at) {
    const BlockGrid& grid = *one.kernel.get<Blocks>().find("a");
    return grid.at(at) == air ? "air" : grid.kinds().kind(grid.at(at)).name;
}
void put(Playing& one, const std::string& block, int x, int y, int z) {
    auto& blocks = one.kernel.get<Blocks>();
    blocks.setBlock("a", {x, y, z}, block == "air" ? air : *blocks.find("a")->kinds().find(block));
}
// A deck of 3 by 5 frames with its middle at x, z. The helm is on its front, and looks at -z.
void deck(Playing& one, int x, int y, int z) {
    for (int across = -1; across <= 1; ++across) {
        for (int along = -2; along <= 2; ++along) put(one, "frame", x + across, y, z + along);
    }
    put(one, "helm", x, y + 1, z - 2);
}
void stand(Playing& one, const Vec3& feet) {
    Placement at = one.scene().placement(one.project().player());
    at.position = {feet.x, feet.y + one.kernel.get<Physics>().body("a", one.project().player()).size.y / 2 + 0.02, feet.z};
    one.scene().place(one.project().player(), at);
}
bool castOff(Playing& one, const Vec3& helm) {
    return one.kernel.get<Commands>().run("cast off", {.scene = "a", .player = one.project().player(), .at = helm});
}

} // namespace

int main() {
    test("blocks become an airship, and are blocks again where it stops", [] {
        Trip trip(yard, shipScene);
        Playing& p = *trip.playing;
        deck(p, 4, 6, 0);
        put(p, "plank", 5, 7, 0);
        put(p, "chest", 3, 7, 0);
        auto& chests = p.kernel.get<Processing>();
        CHECK(chests.put({3, 7, 0}, "coal", 4) == 4);
        stand(p, {4, 7, -1});
        p.run(0.1);
        (void)castOff(p, {4, 7, -2});
        p.run(0.1);
        CHECK(p.value("heavy") == "1" && trip.vehicles().riding().empty() && p.value("ship blocks") == "18" && p.value("ship lift") == "0");
        for (int x = 3; x <= 5; ++x) put(p, "bag", x, 5, 0);
        (void)castOff(p, {4, 7, -2});
        p.run(0.2);
        CHECK(p.failed.empty() && trip.vehicles().riding() == "ship" && blockAtOf(p, {4, 6, 0}) == "air" && blockAtOf(p, {4, 7, -2}) == "air");
        CHECK(blockAtOf(p, {3, 7, 0}) == "air");
        const double from = p.at("hero").y;
        CHECK(std::abs(p.at("hero").z + 1) < 0.2);
        trip.hold("space", 2);
        p.run(1);
        CHECK(p.at("hero").y > from + 5);
        trip.hold("w", 2);
        CHECK(p.at("ship").z > -2); // it has no engine
        trip.vehicles().getOff();
        p.run(0.3);
        CHECK(trip.vehicles().riding().empty() && !p.project().find("ship"));
        const double floor = p.at("hero").y;
        p.run(1);
        CHECK(std::abs(p.at("hero").y - floor) < 0.6 && p.at("hero").y > from + 4); // on its deck
        const BlockPlace chest{3, static_cast<int>(std::lround(p.at("hero").y - 1)), 0};
        CHECK(blockAtOf(p, chest) == "chest" && chests.state(chest).inside["coal"] == 4 && p.value("coal") == "0");
        int helms = 0;
        for (const auto& [place, change] : p.kernel.get<Blocks>().find("a")->changes()) helms += change.block != air && blockAtOf(p, place) == "helm";
        CHECK(helms == 1);
    });

    test("a ship with an engine goes, turns, stops at a wall, and is saved on its way", [] {
        Trip trip(yard, shipScene);
        Playing& p = *trip.playing;
        deck(p, 0, 6, 0);
        for (int x = -1; x <= 1; ++x) put(p, "bag", x, 5, 0);
        put(p, "engine", 0, 6, 3);
        put(p, "chest", 1, 7, 1);
        CHECK(p.kernel.get<Processing>().put({1, 7, 1}, "coal", 3) == 3);
        for (int x = -6; x <= 6; ++x) {
            for (int y = 3; y <= 12; ++y) put(p, "wall", x, y, -20);
        }
        stand(p, {0, 7, -1});
        (void)castOff(p, {0, 7, -2});
        p.run(0.2);
        trip.hold("w", 4);
        const double z = p.at("ship").z;
        CHECK(z < -14 && z > -17.6);
        const SaveData saved = p.project().save();
        CHECK(saved.contains("ships") && saved.at("ships").size() == 1);
        trip.hold("s", 1.5);
        trip.hold("a", 2);
        trip.hold("w", 2);
        CHECK(std::abs(p.at("ship").x) > 3);
        trip.vehicles().getOff();
        p.run(0.3);
        CHECK(!p.project().find("ship") && p.at("hero").y > 6);
        p.project().restore(saved);
        p.run(0.5);
        CHECK(!p.project().find("ship") && trip.vehicles().riding().empty());
        CHECK(blockAtOf(p, {0, 7, static_cast<int>(std::lround(z)) - 2}) == "helm" && blockAtOf(p, {0, 6, static_cast<int>(std::lround(z)) + 3}) == "engine");
        CHECK(p.at("hero").y > 6.5);
        CHECK(p.kernel.get<Processing>().state({1, 7, static_cast<int>(std::lround(z)) + 1}).inside["coal"] == 3);
    });

    test("a plane of blocks needs speed, and a boat of blocks floats and stays dry", [] {
        Trip trip(yard, shipScene);
        Playing& p = *trip.playing;
        deck(p, 0, 0, -6);
        for (const int x : {-3, -2, 2, 3}) put(p, "wing", x, 0, -6);
        put(p, "frame", 0, 0, -3);
        put(p, "plank", 0, -1, -6); // a floor that somebody built stays where it is
        put(p, "engine", 0, 1, -3);
        stand(p, {0, 1, -7});
        (void)castOff(p, {0, 1, -8});
        p.run(0.2);
        CHECK(trip.vehicles().riding() == "ship" && blockAtOf(p, {0, -1, -6}) == "plank");
        trip.hold("space", 1);
        CHECK(p.at("ship").y < 1);
        trip.hold("w", 3);
        trip.hold("space", 3);
        CHECK(p.at("ship").y > 5);

        Trip wet(yard, shipScene);
        Playing& w = *wet.playing;
        wet.lake();
        // A hull with walls around it, from -1 down to -2.
        for (int x = -2; x <= 2; ++x) {
            for (int along = -9; along <= -4; ++along) {
                put(w, "frame", x, -2, along);
                if (std::abs(x) == 2 || along == -9 || along == -4) {
                    put(w, "frame", x, -1, along);
                    put(w, "frame", x, 0, along);
                } else {
                    put(w, "air", x, -1, along);
                }
            }
        }
        put(w, "engine", 0, 1, -4);
        put(w, "helm", 0, 1, -9);
        stand(w, {0, -1, -7});
        w.run(0.3);
        (void)castOff(w, {0, 1, -9});
        w.run(1.5);
        CHECK(wet.vehicles().riding() == "ship");
        const double y = w.at("ship").y;
        CHECK(y > -2.6 && y < 0);
        wet.hold("w", 2.5);
        CHECK(w.at("ship").z < -10 && std::abs(w.at("ship").y - y) < 0.4);
        const Vec3 there = w.at("ship");
        wet.vehicles().getOff();
        w.run(0.5);
        CHECK(!w.project().find("ship"));
        int inside = 0;
        for (int along = -1; along <= 1; ++along) inside += blockAtOf(w, {0, static_cast<int>(std::lround(there.y - 0.5)) + 1, static_cast<int>(std::lround(there.z)) + along}) != "air";
        CHECK(inside == 0);
    });

    test("a guest steers a ship of blocks, and everybody sees it and rides along", [] {
        const std::string both = "start = a\n[network]\nport = " + std::to_string(port()) + "\nreach = this computer\n";
        Trip host(both + yard, shipScene);
        Playing ann(host.game.folder);
        const auto run = [&](double seconds) {
            for (int i = 0; i < static_cast<int>(seconds * 60); ++i) {
                host.playing->run(1.0 / 60);
                ann.run(1.0 / 60);
                std::this_thread::sleep_for(std::chrono::milliseconds(1));
            }
        };
        Playing& p = *host.playing;
        CHECK(p.say("host"));
        deck(p, 0, 6, 0);
        for (int x = -1; x <= 1; ++x) {
            for (int z = -1; z <= 2; ++z) put(p, "bag", x, 5, z); // enough blocks for more than one message
        }
        for (int x = -1; x <= 1; ++x) {
            for (int z = -1; z <= 2; ++z) put(p, "plank", x, 4, z);
        }
        for (int x = -1; x <= 1; ++x) {
            for (int z = 0; z <= 2; ++z) put(p, "bag", x, 9, z);
        }
        for (int y = 7; y <= 9; ++y) put(p, "frame", 0, y, 2);
        put(p, "engine", 0, 6, 3);
        CHECK(ann.say("nickname Ann; join 127.0.0.1"));
        run(1);
        stand(ann, {0, 7, -1});
        stand(p, {1, 7, 1});
        run(0.5);
        (void)castOff(ann, {0, 7, -2});
        run(0.8);
        Vehicles& hers = ann.kernel.get<Vehicles>();
        CHECK(!hers.riding().empty() && !host.vehicles().riding().empty());
        CHECK(blockAtOf(ann, {0, 6, 0}) == "air" && blockAtOf(p, {0, 6, 0}) == "air");
        ann.key("w", true);
        run(2);
        ann.key("w", false);
        run(1);
        CHECK(p.at("ship").z < -4 && std::abs(p.at("hero").z - ann.at("hero").z - 2) < 0.8);
        hers.getOff();
        run(1);
        CHECK(hers.riding().empty() && host.vehicles().riding().empty() && !p.project().find("ship"));
        CHECK(p.at("hero").y > 7 && ann.at("hero").y > 7);
        // Both have the same blocks.
        const auto& theirs = p.kernel.get<Blocks>().find("a")->changes();
        int different = 0;
        for (const auto& [place, change] : theirs) different += blockAtOf(p, place) != blockAtOf(ann, place);
        CHECK(different == 0);
    });

    test("a car drives, turns, burns fuel, climbs a step and stops at a wall", [] {
        Trip trip;
        trip.on("car", {2, 0.55, 0});
        CHECK(trip.playing->at("car").y < 0.6);
        trip.hold("w", 1);
        CHECK(trip.far("car") < 2.5); // without fuel
        trip.playing->say("give 5 coal");
        for (int x = -3; x < 8; ++x) CHECK(trip.playing->say("set block wall at " + std::to_string(x) + ", 0, -10"));
        for (int x = -3; x < 8; ++x) CHECK(trip.playing->say("set block wall at " + std::to_string(x) + ", 0, -25; set block wall at " + std::to_string(x) + ", 1, -25; set block wall at " + std::to_string(x) + ", 2, -25"));
        trip.hold("w", 3.5);
        const Vec3 at = trip.playing->at("car");
        CHECK(at.z < -20 && at.z > -25 && std::abs(at.x - 2) < 0.1 && at.y < 1.6);
        CHECK(trip.playing->value("coal") == "3" && trip.playing->value("riding") == "car");
        const Vec3 me = trip.playing->at("hero");
        CHECK(std::abs(me.x - at.x) < 0.3 && std::abs(me.z - at.z) < 0.3);
        // Back and around.
        trip.hold("s", 1);
        trip.playing->key("a", true);
        trip.hold("w", 2);
        trip.playing->key("a", false);
        CHECK(std::abs(trip.playing->at("car").x - 2) > 1);
        trip.playing->press("x");
        CHECK(trip.vehicles().riding().empty());
        trip.playing->run(1.5);
        const Vec3 left = trip.playing->at("car"), walked = trip.playing->at("hero");
        CHECK(std::hypot(left.x - walked.x, left.z - walked.z) > 0.8 && walked.y > 0);
        trip.hold("w", 0.5);
        CHECK(std::hypot(trip.playing->at("hero").x - walked.x, trip.playing->at("hero").z - walked.z) > 1);
        CHECK(std::hypot(left.x - trip.playing->at("car").x, left.z - trip.playing->at("car").z) < 0.01);
    });

    test("a boat floats, and is slow on land", [] {
        Trip trip;
        trip.lake();
        trip.on("boat", {0, 0.5, -4});
        trip.playing->run(2);
        const double y = trip.playing->at("boat").y;
        CHECK(y > -0.5 && y < 0.3);
        trip.hold("w", 2);
        CHECK(trip.playing->at("boat").z < -11 && std::abs(trip.playing->at("boat").y - y) < 0.15);
        trip.hold("s", 1);
        trip.playing->key("a", true);
        trip.hold("w", 0.5);
        trip.playing->key("a", false);
        trip.vehicles().getOff();
        trip.playing->run(0.2);
        CHECK(trip.vehicles().riding().empty() && trip.playing->failed.empty());
        Trip dry;
        dry.on("boat", {2, 0.4, 0});
        dry.hold("w", 2);
        CHECK(dry.playing->at("boat").z > -4);
    });

    test("a plane needs speed to fly, a balloon does not, and one under water dives and comes up", [] {
        Trip trip;
        trip.on("plane", {2, 0.55, 0});
        trip.hold("space", 1);
        CHECK(trip.playing->at("plane").y < 1);
        trip.hold("w", 2);
        trip.playing->run(2);
        trip.hold("space", 3);
        trip.playing->run(1);
        const double high = trip.playing->at("plane").y;
        CHECK(high > 10);
        trip.playing->run(2);
        CHECK(std::abs(trip.playing->at("plane").y - high) < 2); // it goes on by itself
        trip.hold("s", 2);
        trip.playing->run(6);
        CHECK(trip.playing->at("plane").y < 1);

        Trip other;
        other.on("balloon", {2, 1.05, 0});
        other.hold("space", 3);
        const double up = other.playing->at("balloon").y;
        CHECK(up > 7);
        other.playing->run(2);
        CHECK(std::abs(other.playing->at("balloon").y - up) < 1);
        other.hold("w", 2);
        CHECK(other.playing->at("balloon").z < -5);
        other.vehicles().getOff();
        other.playing->run(12);
        CHECK(other.playing->at("balloon").y < 1.5);

        Trip wet;
        wet.lake();
        wet.on("diver", {0, 0.8, -4});
        wet.playing->run(1.5);
        CHECK(wet.playing->at("diver").y > -1.5);
        wet.hold("shift", 2);
        const double deep = wet.playing->at("diver").y;
        CHECK(deep < -4);
        wet.playing->run(1);
        CHECK(std::abs(wet.playing->at("diver").y - deep) < 0.6);
        wet.hold("w", 1.5);
        wet.hold("space", 4);
        CHECK(wet.playing->at("diver").y > -1.5 && wet.playing->at("diver").y < 0.6 && wet.playing->at("diver").z < -8);
    });

    test("an animal becomes tame or throws its rider off, jumps, and stays where it is left", [] {
        Trip trip;
        trip.on("horse", {2, 0.75, 0});
        trip.hold("w", 2);
        CHECK(std::abs(trip.playing->at("horse").z) > 5); // where the camera looks
        trip.playing->key("space", true);
        trip.playing->run(0.25);
        trip.playing->key("space", false);
        CHECK(trip.playing->at("horse").y > 1.5);
        trip.playing->run(2);
        CHECK(trip.playing->value("tamed") == "1" && trip.vehicles().riding() == "horse");
        const SaveData saved = trip.playing->project().save();
        trip.vehicles().getOff();
        trip.playing->run(0.5);
        const Vec3 left = trip.playing->at("horse");
        trip.playing->run(6);
        CHECK(std::hypot(left.x - trip.playing->at("horse").x, left.z - trip.playing->at("horse").z) < 0.3);
        trip.playing->project().restore(saved);
        trip.playing->run(6);
        CHECK(trip.vehicles().riding().empty() && std::hypot(left.x - trip.playing->at("horse").x, left.z - trip.playing->at("horse").z) < 3);
        CHECK(trip.vehicles().ride("horse"));
        trip.playing->run(4);
        CHECK(trip.playing->value("tamed") == "1"); // it already was

        // One in twenty becomes tame at once, so another one gets a turn then.
        bool thrown = false;
        for (int bulls = 0; bulls < 6 && !thrown; ++bulls) {
            Trip wild;
            const Vec3 at{2, 0.75, 0};
            (void)wild.playing->project().make("bull", &at);
            wild.playing->run(0.2);
            CHECK(wild.vehicles().ride("bull"));
            wild.playing->run(3.5);
            thrown = wild.playing->value("thrown") == "1";
            CHECK(wild.vehicles().riding().empty() == thrown);
        }
        CHECK(thrown);
    });

    test("a value of its rider makes an animal faster", [] {
        std::string fast = scene;
        const auto ride = [&](const std::string& commands) {
            Trip trip("[value reins]\n[vehicle pony]\nmoves = animal\nspeed = 4\nfaster = reins\n", fast + "[object pony]\nmodel = beast\ncontrols = npc\nstarts = no\nwhen used = ride\n");
            if (!commands.empty()) CHECK(trip.playing->say(commands));
            trip.on("pony", {2, 0.75, 0});
            trip.hold("w", 1);
            const double from = trip.playing->at("pony").z;
            trip.hold("w", 1);
            return std::abs(trip.playing->at("pony").z - from);
        };
        const double usual = ride(""), faster = ride("add 100 reins");
        CHECK(usual > 3 && usual < 5 && faster > usual * 1.7 && faster < usual * 2.3);
    });
    test("an animal goes where its rider looks, and other vehicles are seen from behind", [] {
        const auto way = [](const Vec3& from, const Vec3& to) { return std::atan2(-(to.x - from.x), -(to.z - from.z)) * 180 / std::numbers::pi; };
        const auto near = [](double a, double b) { return std::abs(std::remainder(a - b, 360)) < 25; };
        for (const double turned : {0.0, 70.0, 180.0}) {
            for (const auto& [key, side] : std::map<std::string, double>{{"w", 0}, {"a", -90}, {"d", 90}, {"s", 180}}) {
                Trip trip;
                trip.on("horse", {2, 0.75, 0});
                trip.playing->project().turnCamera(turned, 0);
                trip.playing->run(0.1);
                CHECK(trip.playing->project().cameraTurns());
                const WindowSize window = trip.playing->kernel.get<Platform>().windowSize();
                const double wide = window.width, tall = window.height;
                const Vec3 looks = trip.playing->kernel.get<Rendering>().sightAt(wide / 2, tall / 2).direction;
                trip.hold(key, 0.6);
                const Vec3 from = trip.playing->at("horse");
                trip.hold(key, 0.4);
                CHECK(near(way(from, trip.playing->at("horse")), way({}, looks) + side));
            }
        }
        Trip trip;
        trip.playing->project().turnCamera(120, 0);
        trip.on("car", {2, 0.55, 0});
        const WindowSize window = trip.playing->kernel.get<Platform>().windowSize();
        const double wide = window.width, tall = window.height;
        const Rendering& rendering = trip.playing->kernel.get<Rendering>();
        CHECK(near(way({}, rendering.sightAt(wide / 2, tall / 2).direction), 0));
        // Right is where the right of the picture is.
        trip.playing->say("give 1 coal");
        const Vec3 right = rendering.sightAt(wide * 0.9, tall / 2).direction, left = rendering.sightAt(wide * 0.1, tall / 2).direction, from = trip.playing->at("car");
        trip.playing->key("d", true);
        trip.hold("w", 0.8);
        trip.playing->key("d", false);
        const Vec3 to = trip.playing->at("car");
        CHECK(std::hypot(to.x - from.x, to.z - from.z) > 1 && (to.x - from.x) * (right.x - left.x) + (to.z - from.z) * (right.z - left.z) > 0.5);
    });

    test("a vehicle is an item, and is saved with its fuel", [] {
        Trip trip;
        trip.playing->say("give 1 car; give 1 coal");
        const Vec3 at{2, 0.55, 0};
        (void)trip.playing->project().make("car", &at);
        trip.playing->run(0.2);
        CHECK(trip.vehicles().ride("car"));
        trip.playing->run(0.1);
        trip.hold("w", 0.5);
        CHECK(trip.playing->value("ride fuel") == "2");
        const SaveData saved = trip.playing->project().save();
        CHECK(saved.contains("vehicles") && saved.at("vehicles").contains("car"));
        const ObjectId id = trip.playing->project().find("car")->id;
        Commands& commands = trip.playing->kernel.get<Commands>();
        CHECK(commands.run("pack up", {"a", trip.playing->project().player(), id}) && trip.playing->value("car") == "1"); // somebody is in it
        trip.vehicles().getOff();
        CHECK(commands.run("pack up", {"a", trip.playing->project().player(), id}) && trip.playing->value("car") == "2");
        trip.playing->project().restore(saved);
        trip.playing->run(0.3);
        CHECK(trip.vehicles().ride("car") && trip.playing->value("ride fuel") == "2" && trip.playing->value("car") == "1");
    });

    test("a vehicle is put down where the player points, and only for its item", [] {
        Trip trip;
        trip.playing->run(1);
        // Somewhere on the ground that is close enough.
        for (double y = 40; y < 350 && !trip.playing->project().pointed(false); y += 20) {
            trip.playing->kernel.get<Input>().setPointer({250, y});
            trip.playing->run(0.05);
        }
        CHECK(trip.playing->project().pointed(false).has_value());
        trip.playing->say("launch car");
        CHECK(!trip.playing->project().find("car"));
        trip.playing->say("give 2 car; launch car");
        trip.playing->run(0.5);
        CHECK(trip.playing->project().find("car") && trip.playing->value("car") == "1" && trip.playing->failed.empty());
        CHECK(trip.vehicles().ride("car"));
    });

    test("a guest drives, and the host rides along", [] {
        const std::string both = "start = a\n[network]\nport = " + std::to_string(port()) + "\nreach = this computer\n";
        Trip host(both);
        Playing ann(host.game.folder);
        const auto run = [&](double seconds) {
            for (int i = 0; i < static_cast<int>(seconds * 60); ++i) {
                host.playing->run(1.0 / 60);
                ann.run(1.0 / 60);
                std::this_thread::sleep_for(std::chrono::milliseconds(1));
            }
        };
        CHECK(host.playing->say("host"));
        CHECK(ann.say("nickname Ann; join 127.0.0.1"));
        run(1);
        const Vec3 at{2, 0.5, 0};
        (void)host.playing->project().make("boat", &at);
        run(0.5);
        Vehicles& hers = ann.kernel.get<Vehicles>();
        CHECK(ann.project().find("boat") && hers.ride("boat"));
        run(0.4);
        CHECK(hers.riding() == "boat");
        CHECK(host.vehicles().ride("boat"));
        run(0.2);
        const double from = host.playing->at("boat").z;
        ann.key("w", true);
        run(2);
        ann.key("w", false);
        run(0.5);
        const Vec3 there = host.playing->at("boat"), here = ann.at("boat");
        CHECK(there.z < from - 1 && std::abs(there.z - here.z) < 0.4);
        CHECK(std::abs(ann.at("hero").z - here.z) < 0.6 && std::abs(host.playing->at("hero").z - there.z) < 0.8);
        hers.getOff();
        run(0.4);
        CHECK(hers.riding().empty() && host.vehicles().riding() == "boat");
    });

    test("mistakes in vehicles say where they are", [] {
        for (const std::string wrong : {"[vehicle ghost]\n", "[vehicle hero]\n", "[vehicle boat2]\nmoves = sideways\n", "[helm ghost]\n", "[block a]\n[helm a]\nglue = a\nobject = hero\n", "[ship ghost]\n"}) {
            TestFolder game;
            game.write("game.txt", wrong).write("scenes/a.txt", "environment = 3D\n[object hero]\ncontrols = player\n[object boat2]\nbody = moving\n");
            std::string problem;
            try {
                Playing playing(game.folder);
                playing.run(0.1);
                problem = playing.project().problem();
            } catch (const std::exception& error) {
                problem = error.what();
            }
            CHECK(problem.find("game.txt, line") != std::string::npos);
        }
    });

    return failures == 0 ? 0 : 1;
}
