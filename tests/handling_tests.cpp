// Made by AI
// Funnels, depots, presses, deployers and arms, which work with what lies on conveyors.

#include <chrono>
#include <cmath>
#include <thread>

#include "accursed/belts/belts.hpp"
#include "accursed/blocks/blocks.hpp"
#include "accursed/gameplay/gameplay.hpp"
#include "accursed/handling/handling.hpp"
#include "accursed/interface/interface.hpp"
#include "accursed/machines/machines.hpp"
#include "accursed/processing/processing.hpp"
#include "accursed/project/project.hpp"
#include "playing.hpp"

using namespace accursed;

namespace {

const std::string rules = "[item iron]\n[item plate]\n[item gear]\n[item motor]\n[item half motor]\n[item wire]\n[item log]\n[item planks]\n[item rock]\n[item coal]\n[item brick]\n"
                          "[block stone]\n[block chest]\n[station chest]\nholds = 60\n[block belt]\n[conveyor belt]\nspeed = 2\n[block depot]\nwhen used = handle\n[depot depot]\nholds = 8\n"
                          "[block funnel out]\nwhen used = handle\n[handler funnel out]\nis = funnel\nmoves = out\nother way = funnel in\nseconds = 0.2\n"
                          "[block funnel in]\n[handler funnel in]\nis = funnel\nmoves = in\nother way = funnel out\nstops with signal = yes\n[machine funnel in]\nis = device\n[block lever]\n[machine lever]\nis = switch\n"
                          "[block press]\n[station press]\n[handler press]\nis = press\nhead = 0.5, 0.2, 0.5\n"
                          "[block hand]\n[station hand]\nholds = 20\n[handler hand]\nis = press\nhead = 0.2, 0.2, 0.2\n"
                          "[block saw]\n[station saw]\n[handler saw]\nis = press\nseconds = 0.3\nturns = yes\n[turning saw]\nis = user\naround = side\n[block motor block]\n[turning motor block]\nis = source\naround = side\nspeed = 64\nstrength = 9\n"
                          "[block arm]\nwhen used = handle\n[handler arm]\nis = arm\nreaches = 4\nseconds = 0.2\n"
                          "[recipe plates]\nneeds = 1 iron\nmakes = 2 plate\nstation = press\nseconds = 0.4\n"
                          "[recipe bricks]\nneeds = 3 coal\nmakes = 1 brick\nstation = press\nseconds = 0.4\n"
                          "[recipe half]\nneeds = 1 plate, 1 gear\nmakes = 1 half motor\nstation = hand\nseconds = 0.3\n"
                          "[recipe whole]\nneeds = 1 half motor, 2 wire\nmakes = 1 motor\nstation = hand\nseconds = 0.3\n"
                          "[recipe planks]\nneeds = 1 log\nmakes = 3 planks\nstation = saw\n";
const std::string ground = "environment = 3D\n[landscape]\nsurface = stone\nhills = 0\ncaves = no\ndepth = 8\n[object hero]\ncontrols = player\nposition = 0, 0, 0\n";

// The turn that makes a front of -z look this way.
int facing(const BlockPlace& way) {
    for (const int degrees : {0, 90, 180, 270}) {
        const Vec3 front = turned({0, 0.5, -0.5}, blockTurn(Turn{0, static_cast<double>(degrees), 0}));
        if (std::lround(front.x * 2) == way.x && std::lround(front.z * 2) == way.z) return degrees;
    }
    return 0;
}
const int east = facing({1, 0, 0}), west = facing({-1, 0, 0}), north = facing({0, 0, -1}), south = facing({0, 0, 1});

int port() {
    static int last = 38300 + static_cast<int>(std::chrono::steady_clock::now().time_since_epoch().count() / 1000 % 8000);
    return ++last;
}

struct Yard {
    TestFolder game;
    std::unique_ptr<Playing> playing;
    explicit Yard(const std::string& more = "") {
        game.write("game.txt", more + rules).write("scenes/a.txt", ground);
        playing = std::make_unique<Playing>(game.folder);
        playing->run(0.2);
    }
    // Saves, and goes on with a new one from that.
    void again() {
        const SaveData saved = playing->project().save();
        playing.reset();
        playing = std::make_unique<Playing>(game.folder);
        playing->project().restore(saved);
        playing->run(0.05); // the scene starts then
    }
    Processing& work() { return playing->kernel.get<Processing>(); }
    Belts& belts() { return playing->kernel.get<Belts>(); }
    Handling& hands() { return playing->kernel.get<Handling>(); }
    Interface& menus() { return playing->kernel.get<Interface>(); }
    const BlockGrid& grid() { return *playing->kernel.get<Blocks>().find("a"); }
    void put(const BlockPlace& at, const std::string& block, int degrees = 0) {
        playing->kernel.get<Blocks>().setBlock("a", at, block == "air" ? air : *grid().kinds().find(block), blockTurn(Turn{0, static_cast<double>(degrees), 0}));
    }
    int inside(const BlockPlace& at, const std::string& item) {
        const auto all = work().state(at).inside;
        return all.contains(item) ? all.at(item) : 0;
    }
    int lies(const BlockPlace& at, const std::string& item) {
        int all = 0;
        for (const auto& thing : belts().lying(at)) all += thing.item == item ? 1 : 0;
        return all;
    }
    int has(const std::string& item) { return playing->kernel.get<Gameplay>().count(item); }
};

} // namespace

int main() {
    test("funnels put things from a chest onto a belt, and take only what is chosen off it", [] {
        Yard yard;
        for (int x = 0; x <= 6; ++x) yard.put({x, 10, 0}, "belt", east);
        yard.put({7, 10, 0}, "chest");
        yard.put({0, 11, 1}, "chest");
        yard.put({0, 11, 0}, "funnel out", north); // above the belt, with the chest behind it
        yard.put({4, 11, 1}, "chest");
        yard.put({4, 11, 0}, "funnel in", north);
        CHECK(yard.hands().handlers() == 2 && yard.hands().setFilter({4, 11, 0}, {"gear", "nonsense"}) && yard.hands().filter({4, 11, 0}).size() == 1);
        yard.work().put({0, 11, 1}, "gear", 10);
        yard.work().put({0, 11, 1}, "rock", 7);
        yard.playing->run(2);
        yard.again();
        yard.playing->run(14);
        CHECK(yard.inside({4, 11, 1}, "gear") == 10 && yard.inside({4, 11, 1}, "rock") == 0 && yard.inside({7, 10, 0}, "rock") == 7 && yard.belts().carried() == 0);
        // With a signal it lets everything by.
        yard.put({5, 11, 0}, "lever");
        yard.playing->kernel.get<Machines>().operate({5, 11, 0});
        yard.playing->run(0.3);
        yard.work().put({0, 11, 1}, "gear", 2);
        yard.playing->run(6);
        CHECK(yard.inside({4, 11, 1}, "gear") == 10 && yard.inside({7, 10, 0}, "gear") == 2);
    });

    test("a funnel goes right into the next chest, its menu turns it around, and what it moves stays", [] {
        Yard yard;
        yard.put({0, 10, 0}, "chest");
        yard.put({1, 10, 0}, "funnel out", east);
        yard.put({2, 10, 0}, "chest");
        yard.work().put({0, 10, 0}, "gear", 4);
        yard.work().put({0, 10, 0}, "rock", 4);
        yard.hands().setFilter({1, 10, 0}, {"rock"});
        yard.playing->run(2);
        CHECK(yard.inside({2, 10, 0}, "rock") == 4 && yard.inside({0, 10, 0}, "gear") == 4);
        CHECK(yard.playing->kernel.get<Commands>().run("handle", {"a", yard.playing->project().player(), 0, Vec3{1, 10.5, 0}}));
        yard.playing->run(0.1);
        CHECK(yard.menus().menu() && yard.menus().menu()->choices.size() == 3);
        yard.menus().menu()->choices.front().chosen();
        CHECK(yard.grid().at({1, 10, 0}) == *yard.grid().kinds().find("funnel in") && yard.hands().filter({1, 10, 0}).contains("rock"));
    });

    test("a press works on what comes by on a belt, and everything it makes goes on", [] {
        Yard yard;
        yard.put({0, 10, 0}, "chest");
        for (int x = 1; x <= 6; ++x) yard.put({x, 10, 0}, "belt", east);
        yard.put({7, 10, 0}, "chest");
        yard.put({3, 12, 0}, "press");
        yard.work().put({0, 10, 0}, "iron", 6);
        yard.work().put({0, 10, 0}, "rock", 3);
        yard.playing->run(2.5);
        yard.again();
        yard.playing->run(14);
        CHECK(yard.inside({7, 10, 0}, "plate") == 12 && yard.inside({7, 10, 0}, "iron") == 0 && yard.inside({7, 10, 0}, "rock") == 3 && yard.belts().carried() == 0);
        // Something between them is in its way.
        yard.put({3, 11, 0}, "stone");
        yard.work().put({0, 10, 0}, "iron", 2);
        yard.playing->run(6);
        CHECK(yard.inside({7, 10, 0}, "iron") == 2);
    });

    test("on a depot it takes as many as it needs, and leaves what it made", [] {
        Yard yard;
        yard.put({3, 10, 0}, "depot");
        yard.put({3, 12, 0}, "press");
        CHECK(yard.belts().isDepot({3, 10, 0}) && yard.belts().lay({3, 10, 0}, "coal") && yard.belts().lay({3, 10, 0}, "coal"));
        yard.playing->run(1);
        CHECK(yard.lies({3, 10, 0}, "coal") == 2);
        for (int i = 0; i < 2; ++i) yard.belts().lay({3, 10, 0}, "coal");
        yard.playing->run(1);
        CHECK(yard.lies({3, 10, 0}, "coal") == 1 && yard.lies({3, 10, 0}, "brick") == 1);
        for (int i = 0; i < 10; ++i) yard.belts().lay({3, 10, 0}, "rock");
        CHECK(yard.lies({3, 10, 0}, "rock") == 6);
        // What lies on it is for who takes it away.
        yard.put({3, 10, 0}, "air");
        yard.playing->run(0.2);
        CHECK(yard.has("rock") == 6 && yard.has("brick") == 1 && yard.has("coal") == 1);
    });

    test("deployers on one belt make a whole thing, with parts from the chests beside them", [] {
        Yard yard;
        yard.put({0, 10, 0}, "chest");
        for (int x = 1; x <= 10; ++x) yard.put({x, 10, 0}, "belt", east);
        yard.put({11, 10, 0}, "chest");
        yard.put({2, 12, 0}, "press");
        yard.put({5, 12, 0}, "hand");
        yard.put({5, 12, 1}, "chest");
        yard.put({8, 12, 0}, "hand");
        yard.put({8, 12, 1}, "chest");
        yard.work().put({0, 10, 0}, "iron", 3);
        yard.work().put({5, 12, 1}, "gear", 6);
        yard.work().put({8, 12, 1}, "wire", 12);
        yard.playing->run(20);
        CHECK(yard.inside({11, 10, 0}, "motor") == 6 && yard.inside({5, 12, 1}, "gear") == 0 && yard.inside({8, 12, 1}, "wire") == 0 && yard.belts().carried() == 0);
    });

    test("a saw without a time of its own needs turning", [] {
        Yard yard;
        yard.put({0, 10, 0}, "chest");
        for (int x = 1; x <= 4; ++x) yard.put({x, 10, 0}, "belt", east);
        yard.put({5, 10, 0}, "chest");
        yard.put({2, 12, 0}, "saw");
        yard.work().put({0, 10, 0}, "log", 2);
        yard.playing->run(4);
        CHECK(yard.inside({5, 10, 0}, "planks") == 0 && yard.belts().carried() == 1); // the one it works on is in the saw
        yard.again();
        yard.put({3, 12, 0}, "motor block");
        yard.playing->run(8);
        CHECK(yard.inside({5, 10, 0}, "planks") == 6);
        // What it works on comes back when somebody takes it away.
        yard.put({3, 12, 0}, "air");
        yard.work().put({0, 10, 0}, "log", 1);
        yard.playing->run(3);
        yard.put({2, 12, 0}, "air");
        yard.playing->run(1);
        CHECK(yard.has("log") + yard.inside({5, 10, 0}, "log") == 1);
    });

    test("an arm takes from some places and puts into others, each in its turn, and nothing gets lost", [] {
        Yard yard;
        yard.put({0, 10, 0}, "arm");
        yard.put({3, 10, 0}, "chest");
        yard.put({-3, 10, 0}, "chest");
        yard.put({0, 10, 3}, "depot");
        yard.put({9, 10, 0}, "chest");
        CHECK(!yard.hands().setUse({0, 10, 0}, {9, 10, 0}, ArmUse::takes) && yard.hands().setUse({0, 10, 0}, {3, 10, 0}, ArmUse::takes));
        CHECK(yard.hands().setUse({0, 10, 0}, {-3, 10, 0}, ArmUse::puts) && yard.hands().setUse({0, 10, 0}, {0, 10, 3}, ArmUse::puts));
        yard.hands().setFilter({0, 10, 0}, {"gear"});
        yard.work().put({3, 10, 0}, "gear", 12);
        yard.work().put({3, 10, 0}, "rock", 5);
        const auto all = [&] { return yard.inside({3, 10, 0}, "gear") + yard.inside({-3, 10, 0}, "gear") + yard.lies({0, 10, 3}, "gear") + (yard.hands().inHand({0, 10, 0}).empty() ? 0 : 1); };
        for (int i = 0; i < 20; ++i) {
            yard.playing->run(0.1);
            CHECK(all() == 12);
        }
        while (yard.hands().inHand({0, 10, 0}).empty()) yard.playing->run(0.05);
        yard.again();
        CHECK(yard.hands().inHand({0, 10, 0}) == "gear" && all() == 12);
        yard.playing->run(12);
        CHECK(yard.inside({3, 10, 0}, "gear") == 0 && yard.inside({3, 10, 0}, "rock") == 5 && yard.lies({0, 10, 3}, "gear") == 6 && yard.inside({-3, 10, 0}, "gear") == 6);
    });

    test("an arm takes only what is done from under a press", [] {
        Yard yard;
        yard.put({0, 10, 0}, "chest");
        for (int x = 1; x <= 4; ++x) yard.put({x, 10, 0}, "belt", east);
        yard.put({5, 10, 0}, "depot");
        yard.put({5, 12, 0}, "press");
        yard.put({5, 10, 2}, "arm");
        yard.put({5, 10, 4}, "chest");
        yard.hands().setUse({5, 10, 2}, {5, 10, 0}, ArmUse::takes);
        yard.hands().setUse({5, 10, 2}, {5, 10, 4}, ArmUse::puts);
        yard.work().put({0, 10, 0}, "iron", 5);
        yard.playing->run(20);
        CHECK(yard.inside({5, 10, 4}, "plate") == 10 && yard.inside({5, 10, 4}, "iron") == 0);
        CHECK(yard.playing->kernel.get<Commands>().run("handle", {"a", yard.playing->project().player(), 0, Vec3{5, 10.5, 2}}));
        yard.playing->run(0.1);
        CHECK(yard.menus().menu() && yard.menus().menu()->choices.size() >= 2);
    });

    test("a guest uses a depot, a funnel and an arm of the host", [] {
        Yard host("start = a\n[network]\nport = " + std::to_string(port()) + "\nreach = this computer\n");
        Playing ann(host.game.folder);
        const auto run = [&](double seconds) {
            for (int i = 0; i < static_cast<int>(seconds * 60); ++i) {
                host.playing->run(1.0 / 60);
                ann.run(1.0 / 60);
                std::this_thread::sleep_for(std::chrono::milliseconds(1));
            }
        };
        host.put({2, 0, 3}, "depot");
        host.put({0, 0, 3}, "arm");
        host.put({-2, 0, 3}, "chest");
        host.put({4, 0, 3}, "funnel out");
        CHECK(host.playing->say("host") && ann.say("nickname Ann; join 127.0.0.1"));
        run(1.5);
        ann.say("give 5 gear");
        auto& menus = ann.kernel.get<Interface>();
        const auto use = [&](const Vec3& at) { return ann.kernel.get<Commands>().run("handle", {.scene = "a", .player = ann.project().player(), .at = at}); };
        const auto choose = [&](const std::string& line) {
            if (!menus.menu()) return false;
            const auto choices = menus.menu()->choices;
            for (const auto& choice : choices) {
                if (lowercase(choice.text).find(line) == std::string::npos) continue;
                choice.chosen();
                return true;
            }
            return false;
        };
        const auto has = [&] { return ann.kernel.get<Gameplay>().count("gear"); };
        CHECK(use({2, 0.5, 3}));
        menus.openTab(1);
        run(0.1);
        CHECK(choose("gear"));
        run(0.5);
        CHECK(has() == 0 && host.lies({2, 0, 3}, "gear") == 5);
        menus.openTab(0);
        run(1);
        CHECK(choose("gear"));
        run(0.5);
        CHECK(has() == 5 && host.lies({2, 0, 3}, "gear") == 0);
        menus.closeAll();
        // She says what the arm does, and sees what it was told.
        CHECK(use({0, 0.5, 3}) && choose("depot") && choose("chest"));
        run(0.3);
        CHECK(choose("chest"));
        run(1);
        CHECK(host.hands().use({0, 0, 3}, {2, 0, 3}) == ArmUse::takes && host.hands().use({0, 0, 3}, {-2, 0, 3}) == ArmUse::puts);
        CHECK(ann.kernel.get<Handling>().use({0, 0, 3}, {-2, 0, 3}) == ArmUse::puts);
        host.belts().lay({2, 0, 3}, "rock");
        run(2);
        CHECK(host.inside({-2, 0, 3}, "rock") == 1);
        menus.closeAll();
        CHECK(use({4, 0.5, 3}) && choose("gear") && choose("way"));
        run(0.5);
        CHECK(host.hands().filter({4, 0, 3}).contains("gear") && host.grid().at({4, 0, 3}) == *host.grid().kinds().find("funnel in"));
    });

    test("mistakes in depots and handlers say where they are", [] {
        for (const std::string wrong : {"[depot ghost]\n", "[block a]\n[depot a]\nholds = 0\n", "[block a]\n[handler a]\nis = ladle\n", "[block a]\n[handler a]\nis = press\n", "[block a]\n[handler a]\nis = funnel\nother way = b\n", "[block a]\n[handler a]\nis = arm\nreaches = 90\n", "[block a]\n[handler a]\nis = arm\nturns = yes\n", "[block a]\n[handler a]\nis = funnel\nstops with signal = yes\n"}) {
            TestFolder game;
            game.write("game.txt", "[block stone]\n" + wrong).write("scenes/a.txt", ground);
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
