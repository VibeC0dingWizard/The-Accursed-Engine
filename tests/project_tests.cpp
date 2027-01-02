// Made by AI
#include <chrono>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <memory>
#include <string>

#include "accursed/project/assets.hpp"
#include "accursed/blocks/blocks.hpp"
#include "accursed/ai/ai.hpp"
#include "accursed/commands/commands.hpp"
#include "accursed/kernel/kernel.hpp"
#include "accursed/platform/platform.hpp"
#include "accursed/project/project.hpp"
#include "accursed/world/geometry.hpp"
#include "accursed/animation/animation.hpp"
#include "accursed/rigging/rigging.hpp"
#include "accursed/world/world_module.hpp"
#include "check.hpp"

using namespace accursed;
namespace fs = std::filesystem;

namespace {

// A game in a temporary folder, removed again afterwards.
class TestGame {
public:
    TestGame() {
        static int number = 0;
        const auto now = std::chrono::steady_clock::now().time_since_epoch().count();
        folder = fs::temp_directory_path() / ("accursed-test-" + std::to_string(now) + "-" + std::to_string(++number));
        fs::create_directories(folder / "scenes");
    }
    ~TestGame() {
        std::error_code ignored;
        fs::remove_all(folder, ignored);
    }
    TestGame& write(const std::string& file, const std::string& text) {
        std::ofstream(folder / file, std::ios::binary) << text;
        // Saving twice in quick succession must still look like two different times.
        fs::last_write_time(folder / file, fs::file_time_type::clock::now() + std::chrono::seconds(++saves_));
        return *this;
    }
    fs::path folder;

private:
    int saves_ = 0;
};

struct Running {
    Kernel kernel;
    explicit Running(const fs::path& folder) {
        kernel.add(makePlatform({.width = 320, .height = 240, .visible = false}));
        kernel.add(std::make_unique<WorldModule>(EnvironmentChoice{.environment = "3D"}));
        kernel.add(makePhysics());
        kernel.add(makeRendering());
        kernel.add(makeBlocks());
        kernel.add(makeRigging());
        kernel.add(makeAnimation());
        kernel.add(makeAudio("silent"));
        kernel.add(makeInput());
        kernel.add(makeAi());
        kernel.add(makeAssets());
        kernel.add(makeCommands());
        kernel.add(makeGameParts());
        kernel.add(makeProject(folder));
        kernel.start();
    }
    Project& project() { return kernel.get<Project>(); }
    Scene& scene() { return *kernel.get<World>().findScene(project().currentScene()); }
    void key(const std::string& name, bool down) { kernel.messages().publish(KeyChanged{name, down}); }
    void run(double seconds) {
        for (int i = 0; i < static_cast<int>(std::lround(seconds * 60)); ++i) kernel.update(1.0 / 60);
    }
};

const std::string floorText = "[object floor]\nposition = 0, -1\nsize = 60, 1, 60\nbody = still\n";

} // namespace

int main() {
    test("files are read, with templates, copies and notes", [] {
        TestGame game;
        game.write("game.txt", "\xEF\xBB\xBF# a note\r\nTitle = Caf\xC3\xA9\r\nwindow = 800, 600\r\n[template box]\r\ncolor = #FF0000\r\nsize = 2, 3\r\n")
            .write("scenes/one.txt", "environment = 2d\n[Object a]\ntemplate = box\nsize = 4, 5, 6\n[object]\ncopies = 3, 2\nbody = moving\nbounce = 0.5\n");
        const GameData data = loadGame(game.folder);
        CHECK(data.title == "Caf\xC3\xA9" && data.start == "one" && data.width == 800);
        const auto& objects = data.scenes.at("one").objects;
        CHECK(objects.size() == 2 && objects[0].name == "a");
        CHECK(objects[0].look->color.red == 1 && objects[0].look->color.green == 0);
        CHECK((objects[0].look->size == Vec3{4, 5, 6}));
        CHECK(!objects[0].body && objects[1].body->bounce == 0.5);
        Running engine(game.folder);
        CHECK(engine.scene().environment().names.name == "2D");
        CHECK(engine.scene().objectCount() == 7);
    });

    test("mistakes name the file and line", [] {
        const auto refused = [](const std::string& scene, const std::string& words) {
            TestGame game;
            game.write("game.txt", "start = a\n").write("scenes/a.txt", scene);
            const bool failed = failsWith([&] { Running engine(game.folder); }, words);
            if (!failed) std::cerr << "for: " << scene << "\n";
            return failed;
        };
        CHECK(refused("environment = 2D\n\n[object x]\ncolour = red\n", "scenes/a.txt, line 4: There is no setting named 'colour'"));
        CHECK(refused("environment = 2D\n[object x]\ncolor = redd\n", "line 3: 'redd' is not a colour"));
        CHECK(refused("environment = 2D\n[object x]\nposition = 1\n", "line 3: 'position' should be two or three numbers"));
        CHECK(refused("environment = 2D\n[object x]\nposition = 1, two\n", "two or three numbers"));
        CHECK(refused("environment = 2D\n[object x]\nbounce = lots\n", "line 3: 'bounce' should be a number"));
        CHECK(refused("environment = 2D\n[object x]\nbody = moving\nbounce = 5\n", "line 2: Bounce must be from 0 to 1"));
        CHECK(refused("environment = 2D\n[object x\n", "line 2: This heading needs a ]"));
        CHECK(refused("environment = 2D\nhello\n", "line 2: Expected 'name = value'"));
        CHECK(refused("environment = 2D\nstyle =\n", "line 2: 'style' has no value"));
        CHECK(refused("environment = 2D\nenvironment = 3D\n", "already set on line 1"));
        CHECK(refused("environment = 2D\n[object x]\nlight = orang\n", "line 3: 'orang' is not a colour"));
        CHECK(refused("environment = 2D\n[object x]\nlight reach = 5\n", "line 3: 'light reach' also needs a color"));
        CHECK(refused("environment = 2D\ndaylight strength = 101\n", "line 2: 'daylight strength' should be from 0 to 100"));
        CHECK(refused("environment = 2D\nshade = 2\n", "line 2: 'shade' should be from 0 to 1"));
        CHECK(refused("environment = 3D\ndaylight from = 0, 0, 0\n", "line 2: 'daylight from' cannot be 0, 0, 0"));
        CHECK(refused("environment = 2D\n[light x]\nreach = 0\n", "line 3: 'reach' should be more than 0 and at most 200"));
        CHECK(refused("environment = 2D\n[light x]\nstrength = 101\n", "line 3: 'strength' should be from 0 to 100"));
        CHECK(refused("environment = 2D\n[light x]\nbody = still\n", "There is no setting named 'body'"));
        CHECK(refused("environment = 5D\n", "There is no environment named '5D'. The choices are: 2.5D, 2D, 3D"));
        CHECK(refused("[object x]\n", "needs a line such as 'environment = 2D'"));
        CHECK(refused("environment = 2D\ncamera = nope\n", "no camera named 'nope'"));
        CHECK(refused("environment = 2D\n[object x]\ntemplate = nope\n", "no template named 'nope'"));
        CHECK(refused("environment = 2D\n[object x]\nwhen touched = go to nope\n", "but the scenes are: a"));
        CHECK(refused("environment = 2D\n[object x]\nwhen touched = go to \n", "'when touched' should be"));
        CHECK(refused("environment = 2D\n[object x]\ncopies = 1000, 1000\n", "more than 100000"));
        CHECK(refused("environment = 2D\n[object x]\ncopies = 1.5, 1\n", "whole numbers"));
        CHECK(refused("environment = 2D\n[object x]\ncontrols = player\nbody = still\n", "needs 'body = moving'"));

        TestGame empty;
        CHECK_FAILS((void)loadGame(empty.folder), "no game.txt");
        empty.write("game.txt", "title = x\n");
        CHECK_FAILS((void)loadGame(empty.folder), "no scenes");
        empty.write("scenes/a.txt", "environment = 2D\n").write("scenes/b.txt", "environment = 2D\n");
        CHECK_FAILS((void)loadGame(empty.folder), "needs a line such as 'start = a'");
        empty.write("game.txt", "start = c\n");
        CHECK_FAILS((void)loadGame(empty.folder), "The choices are: a, b");
    });

    test("lights are read from objects, blocks and [light]", [] {
        TestGame game;
        game.write("game.txt", "[block lamp]\nlight = red\nlight reach = 3\n[block rock]\n[template torch]\nlight = orange\nlight strength = 2\n[template any]\nlight reach = 4\n")
            .write("scenes/a.txt", "environment = 3D\ndaylight = #000000\n[landscape]\nshape = level\nsurface = rock\n"
                "[object t]\ntemplate = torch\n[object dim]\ntemplate = torch\nglows = no\n[object plain]\n[object own]\ntemplate = any\nlight = green\n"
                "[light sky]\nposition = 1, 2, 3\ncolor = #0000FF\nreach = 20\ncopies = 3, 1\nspacing = 5, 0\non ground = yes\n");
        const SceneData scene = loadGame(game.folder).scenes.at("a");
        CHECK(scene.daylight.color.red == 0 && scene.objects.size() == 5);
        CHECK(scene.objects[0].light->strength == 2 && scene.objects[0].light->reach == 8 && scene.objects[0].look->glow);
        CHECK(scene.objects[1].light && !scene.objects[1].look->glow);
        CHECK(!scene.objects[2].light && !scene.objects[2].look->glow);
        CHECK(scene.objects[3].light->reach == 4);
        const ObjectData& sky = scene.objects[4];
        CHECK(!sky.look && !sky.body && sky.light->color.blue == 1 && sky.light->color.red == 0 && sky.light->reach == 20);
        const auto places = placesOf(sky, nullptr);
        CHECK(places.size() == 3 && places[2].position.x == 11);
        CHECK(scene.landscape->kinds->kind(1).light->reach == 3 && !scene.landscape->kinds->kind(2).light);

        // A block's light sits in its middle, and goes out once the block is buried.
        BlockGrid grid(scene.landscape->kinds, makeLandscape(scene.landscape->settings), false);
        grid.set({3, 0, 0}, 1);
        const auto lights = grid.chunkLights({0, 0, 0});
        CHECK(lights.size() == 1);
        const Vec3 at = geometry::plus(grid.chunkMiddle({0, 0, 0}), lights[0].position);
        CHECK(at.x == 3 && at.y == 0.5 && at.z == 0);
        const auto mesh = grid.chunkMesh({0, 0, 0}, false);
        CHECK(mesh->faceGlows.size() == mesh->faces.size() && mesh->faceGlows[0]);
        for (const BlockPlace& p : {BlockPlace{2, 0, 0}, {4, 0, 0}, {3, 1, 0}, {3, 0, 1}, {3, 0, -1}}) grid.set(p, 2);
        CHECK(grid.chunkLights({0, 0, 0}).empty());
        Running engine(game.folder);
        engine.run(0.1);
    });

    test("the daylight is read, and it fades in the ground of a 2D world", [] {
        TestGame game;
        game.write("game.txt", "start = a\n[block rock]\n")
            .write("scenes/a.txt", "environment = 2D\ndaylight = #FF8000\ndaylight strength = 1.5\ndaylight from = 1, 2, 0\nshade = 0.1\nshadows = no\n"
                "[landscape]\nshape = level\nsurface = rock\ndepth = 40\ndaylight reach = 5\n")
            .write("scenes/b.txt", "environment = 2D\n");
        const auto scenes = loadGame(game.folder).scenes;
        const Daylight& light = scenes.at("a").daylight;
        CHECK(light.strength == 1.5 && light.from->y == 2 && light.shade == 0.1 && !light.shadows && light.color.red == 1);
        const Daylight& usual = scenes.at("b").daylight;
        CHECK(usual.strength == 1 && !usual.from && usual.shade == 0.4 && usual.shadows);

        const auto& land = *scenes.at("a").landscape;
        BlockGrid grid(land.kinds, makeLandscape(land.settings), true, land.settings.daylightReach);
        const auto darkest = [&](int y) { // of the tile at 4, y
            const BlockPlace chunk = BlockGrid::chunkOf({4, y, 0});
            const auto mesh = grid.chunkMesh(chunk, false);
            float least = 2;
            for (std::size_t i = 0; i < mesh->points.size(); ++i) {
                const Vec3 at = geometry::plus(geometry::times(mesh->points[i], chunkSize), grid.chunkMiddle(chunk));
                if (std::abs(at.x - 4) < 0.6 && at.y > y - 0.1 && at.y < y + 1.1) least = std::min(least, mesh->pointDaylight.at(i));
            }
            return least;
        };
        int ground = 60;
        while (grid.at({4, ground, 0}) == air) --ground;
        CHECK(darkest(ground) > 0.8f && darkest(ground - 2) < 0.8f && darkest(ground - 2) > 0.3f && darkest(ground - 9) == 0);
        // A shaft lets the daylight in.
        for (int y = ground; y > ground - 9; --y) grid.set({4, y, 0}, air);
        CHECK(darkest(ground - 9) > 0.8f);
        Running engine(game.folder);
        engine.run(0.1);
    });

    test("players walk and jump in every kind of world", [] {
        for (const std::string world : {"environment = 2D", "environment = 2.5D", "environment = 2.5D\nstyle = angled-view", "environment = 3D"}) {
            const bool angled = world.find("angled") != std::string::npos;
            TestGame game;
            game.write("game.txt", "title = x\n")
                .write("scenes/a.txt", world + "\n" + (angled ? "" : floorText) + "[object p]\ncontrols = player\n");
            Running engine(game.folder);
            const ObjectId player = angled ? 1 : 2;
            const auto at = [&] { return engine.scene().placement(player).position; };
            engine.run(0.2);
            engine.key("d", true);
            engine.key("up", true);
            engine.run(1);
            CHECK(std::abs(at().x - 6) < 0.3);
            CHECK(std::abs(at().z - (world == "environment = 3D" ? 6 : 0)) < 0.3);
            CHECK(std::abs(at().y - (angled ? 6 : 0)) < 0.3);
            engine.key("d", false);
            engine.key("up", false);
            engine.key("space", true);
            engine.run(0.3);
            CHECK((angled ? at().z : at().y) > 1.5);
        }
    });

    test("the camera stays in front of a wall, and not of something that moves", [] {
        for (const std::string body : {"still", "moving", "none"}) {
            TestGame game;
            game.write("game.txt", "title = x\n").write("scenes/a.txt", "environment = 3D\n" + floorText + "[object p]\ncontrols = player\n[object wall]\nposition = 0, 3, -4\nsize = 8, 8, 1\n" + (body == "none" ? "" : "body = " + body + "\n"));
            Running engine(game.folder);
            engine.run(0.2);
            const auto size = engine.kernel.get<Platform>().windowSize();
            const Vec3 eye = engine.kernel.get<Rendering>().sightAt(size.width / 2.0, size.height / 2.0).from;
            if (body == "still") CHECK(eye.z > -3.5 && eye.z < -2.5);
            else CHECK(eye.z < -10);
            // Back to its usual place when the wall is gone.
            if (body != "still") continue;
            engine.scene().remove(3);
            engine.run(3);
            CHECK(engine.kernel.get<Rendering>().sightAt(size.width / 2.0, size.height / 2.0).from.z < -10);
        }
    });

    test("touching can collect, restart and change scene", [] {
        TestGame game;
        game.write("game.txt", "start = a\n")
            .write("scenes/a.txt", "environment = 2D\n" + floorText +
                "[object p]\ncontrols = player\n[object coin]\nposition = 2, 0\nwhen touched = disappear\n"
                "[object crate]\nposition = -3, 0\nbody = moving\n"
                "[object door]\nposition = 6, 0\nwhen touched = go to b\n")
            .write("scenes/b.txt", "environment = 3D\n" + floorText +
                "[object p]\ncontrols = player\n[object spike]\nposition = 3, 0\nwhen touched = restart\n");
        Running engine(game.folder);
        engine.run(0.2);
        CHECK(engine.scene().objectCount() == 5);
        engine.key("right", true);
        engine.run(0.5);
        CHECK(engine.project().currentScene() == "a" && engine.scene().objectCount() == 4);
        engine.run(0.5);
        CHECK(engine.project().currentScene() == "b");
        engine.key("right", false);
        engine.project().goTo("b");
        engine.run(0.1);
        engine.key("right", true);
        engine.run(0.25);
        const double before = engine.scene().placement(2).position.x;
        engine.run(0.15);
        CHECK(before > 1 && engine.scene().placement(2).position.x < before);
        CHECK_FAILS(engine.project().goTo("nope"), "no scene named 'nope'");
    });

    test("a fallen player starts again", [] {
        TestGame game;
        game.write("game.txt", "title = x\n")
            .write("scenes/a.txt", "environment = 2D\nfall limit = -5\n[object p]\ncontrols = player\nposition = 1, 2\n");
        Running engine(game.folder);
        double lowest = 0;
        for (int i = 0; i < 180; ++i) {
            engine.run(1.0 / 60);
            lowest = std::min(lowest, engine.scene().placement(1).position.y);
        }
        CHECK(lowest > -6 && lowest < -4);
    });

    test("saving a file updates the running game, and a mistake does not stop it", [] {
        TestGame game;
        game.write("game.txt", "start = a\n").write("scenes/a.txt", "environment = 2D\n[object x]\n").write("scenes/b.txt", "environment = 2D\n");
        Running engine(game.folder);
        engine.project().goTo("b");
        engine.run(1);
        CHECK(engine.project().currentScene() == "b" && engine.scene().objectCount() == 0);

        game.write("scenes/b.txt", "environment = 2D\n[object x]\ncopies = 4, 1\n");
        engine.run(1);
        CHECK(engine.project().currentScene() == "b" && engine.scene().objectCount() == 4);

        game.write("scenes/b.txt", "environment = 2D\n[object x]\nbody = moving\nbounce = 9\n");
        engine.run(1);
        CHECK(engine.project().problem().find("scenes/b.txt, line 2") != std::string::npos);
        CHECK(engine.scene().objectCount() == 4);

        game.write("scenes/b.txt", "environment = 3D\n[object x]\n");
        engine.run(1);
        CHECK(engine.project().problem().empty() && engine.scene().objectCount() == 1);
        fs::remove(game.folder / "scenes/b.txt");
        engine.run(1);
        CHECK(engine.project().currentScene() == "a");
    });


    test("a saved file is noticed even when its time stays the same", [] {
        TestGame game;
        game.write("game.txt", "start = a\n").write("scenes/a.txt", "environment = 2D\n[object x]\n");
        Running engine(game.folder);
        engine.run(1);
        CHECK(engine.project().find("x") != nullptr);
        const auto file = game.folder / "scenes/a.txt";
        // The same size, written again just now. A coarse clock can keep the same time.
        std::ofstream(file, std::ios::binary) << "environment = 2D\n[object y]\n";
        fs::last_write_time(file, fs::file_time_type::clock::now());
        CHECK(fs::file_size(file) == std::string("environment = 2D\n[object x]\n").size());
        engine.run(1.5);
        CHECK(engine.project().find("y") != nullptr && engine.project().find("x") == nullptr);
    });


    test("the first look hashes only a file written lately", [] {
        TestGame game;
        game.write("game.txt", "start = a\n").write("scenes/old.txt", "environment = 2D\n").write("scenes/new.txt", "environment = 2D\n");
        const auto ago = fs::file_time_type::clock::now() - std::chrono::seconds(10);
        fs::last_write_time(game.folder / "game.txt", ago);
        fs::last_write_time(game.folder / "scenes/old.txt", ago);
        fs::last_write_time(game.folder / "scenes/new.txt", fs::file_time_type::clock::now());
        const SaveTimes first = openAssets({game.folder})->times();
        CHECK(first.at(game.folder / "scenes/old.txt").hash == 0 && first.at(game.folder / "game.txt").hash == 0);
        CHECK(first.at(game.folder / "scenes/new.txt").hash != 0);
    });

    return failures == 0 ? 0 : 1;
}
