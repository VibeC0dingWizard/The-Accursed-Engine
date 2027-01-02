// Made by AI
// Background work, assets and saved games.

#include <atomic>
#include <chrono>
#include <iterator>
#include <thread>

#include "accursed/project/assets.hpp"
#include "accursed/saves/saves.hpp"
#include "accursed/work/work.hpp"
#include "playing.hpp"

using namespace accursed;
namespace fs = std::filesystem;

namespace {

std::string textIn(const fs::path& file) {
    std::ifstream from(file, std::ios::binary);
    return {std::istreambuf_iterator<char>(from), {}};
}

} // namespace

int main() {
    test("work is done in the background, and reported during updates", [] {
        Kernel kernel;
        kernel.add(makeWork(3));
        kernel.start();
        auto& work = kernel.get<Work>();
        const auto here = std::this_thread::get_id();
        std::atomic<int> sum = 0, elsewhere = 0;
        int done = 0;
        for (int i = 1; i <= 100; ++i) {
            work.start([&, i] {
                sum += i;
                if (std::this_thread::get_id() != here) ++elsewhere;
            }, [&](const std::string& problem) {
                CHECK(problem.empty() && std::this_thread::get_id() == here);
                ++done;
            });
        }
        CHECK(done == 0 && work.unfinished() == 100);
        work.finish();
        CHECK(done == 100 && sum == 5050 && elsewhere == 100 && work.unfinished() == 0);
        std::string problem, sent;
        const auto listens = kernel.messages().subscribe<WorkFailed>([&](const WorkFailed& message) { sent = message.problem; });
        work.start([] { throw std::runtime_error("no disk"); }, [&](const std::string& text) { problem = text; });
        work.start([] { throw std::runtime_error("no luck"); });
        work.finish();
        CHECK(problem == "no disk" && sent == "no luck");
        // Work that was started still gets done when everything stops.
        std::atomic<bool> last = false;
        work.start([&] {
            std::this_thread::sleep_for(std::chrono::milliseconds(20));
            last = true;
        });
        kernel.stop();
        CHECK(last);
    });

    test("assets come from the last folder, are read once, and can have other endings", [] {
        TestFolder game, pack;
        game.write("models/item/gem.txt", "[part a]\ncolor = red\n").write("models/item/key.txt", "[part a]\n").write("scenes/a.txt", "x").write("saves/game.txt", "x");
        pack.write("models/item/gem.txt", "[part a]\n[part b]\n").write("models/item/ship.cube", "4").write("scenes/b.txt", "x").write("scenes/a.txt", "y");
        const auto assets = openAssets({game.folder});
        const auto gem = assets->model("item/gem");
        CHECK(gem->parts.size() == 1 && assets->model("item/gem") == gem);
        game.write("models/item/gem.txt", "[part a]\n[part b]\n[part c]\n");
        CHECK(assets->model("item/gem")->parts.size() == 3);
        // The same size and the same time, but other parts. A lately written file is hashed.
        const auto before = assets->model("item/gem");
        const auto gemFile = game.folder / "models/item/gem.txt";
        const auto gemWhen = fs::last_write_time(gemFile);
        game.write("models/item/gem.txt", "[part d]\n[part e]\n[part f]\n");
        fs::last_write_time(gemFile, gemWhen);
        CHECK(fs::file_size(gemFile) == std::string("[part a]\n[part b]\n[part c]\n").size());
        const auto after = assets->model("item/gem");
        CHECK(after != before && after->parts.front().name == "d");
        assets->setFolders({game.folder, pack.folder});
        CHECK(assets->model("item/gem")->parts.size() == 2 && assets->model("item/key")->parts.size() == 1);
        CHECK((assets->list("scenes", {".txt"}) == std::vector<std::string>{"scenes/a.txt", "scenes/b.txt"}));
        CHECK(textIn(*assets->find("scenes/a.txt")) == "y");
        CHECK(!assets->find("scenes/../scenes/a.txt") && !assets->find("C:/Windows/win.ini") && !assets->find("/scenes/a.txt"));
        CHECK_FAILS((void)assets->model("item/ship"), "There is no model named 'item/ship'");
        assets->addModelImporter(".cube", [](const fs::path& file, const std::string&) {
            Model model;
            model.parts.resize(std::stoul(textIn(file)));
            return model;
        });
        CHECK(assets->model("item/ship")->parts.size() == 4 && assets->modelEndings().size() == 3);
        pack.write("models/item/both.obj", "v 0 0 0\nv 1 0 0\nv 0 1 0\nf 1 2 3\n");
        CHECK(assets->model("item/both")->parts.size() == 1);
        pack.write("models/item/both.txt", "[part a]\n[part b]\n");
        CHECK(assets->model("item/both")->parts.size() == 2);
        CHECK_FAILS((void)assets->picture("nope.png"), "no file named pictures/nope.png");
        pack.write("sounds/a.ogg", "x");
        CHECK_FAILS((void)assets->sound("a.ogg"), "The endings that can are: .wav");
        const SaveTimes times = assets->times();
        CHECK(times.size() == 10 && !times.contains(game.folder / "saves" / "game.txt"));
    });

    test("games are saved to files and opened again", [] {
        TestFolder game;
        game.write("game.txt", "start = a\n[saves]\nsave new scenes = yes\n")
            .write("scenes/a.txt", flatScene + "[object coin]\nposition = 3, 0\nwhen touched = disappear\n[object door]\nposition = 9, 0\nwhen touched = go to b\n")
            .write("scenes/b.txt", flatScene);
        {
            Playing playing(game.folder);
            auto& saves = playing.kernel.get<Saves>();
            playing.key("d", true);
            playing.run(0.6);
            playing.key("d", false);
            playing.run(0.1);
            CHECK(!playing.project().find("coin") && playing.value("saved") == "0");
            CHECK(playing.say("save; save my game 2"));
            CHECK(saves.list().size() == 2 && playing.value("saved") == "1" && playing.value("saved my game 2") == "1");
            CHECK(saves.list()[0].scene == "a" && saves.list()[0].when.size() == 19);
            CHECK(!playing.say("save a/b") && playing.failed.find("cannot be the name") != std::string::npos);
            CHECK(!playing.say("save game.txt") && playing.failed.find("cannot be the name") != std::string::npos);
            CHECK(!playing.say("open save nothing") && playing.failed.find("no saved game named 'nothing'") != std::string::npos);
            playing.say("go to b");
            playing.run(0.1);
            CHECK(playing.value("saved autosave") == "1");
            saves.remove("my game 2");
            CHECK(saves.list().size() == 2);
        }
        Playing later(game.folder);
        later.run(0.1);
        CHECK(later.project().find("coin") && later.at("hero").x < 0.1);
        CHECK(later.say("open save"));
        later.run(0.1);
        CHECK(!later.project().find("coin") && later.at("hero").x > 2);
        CHECK(later.say("open save autosave"));
        later.run(0.1);
        CHECK(later.project().currentScene() == "b");
        CHECK(!fs::exists(game.folder / "saves" / "game.txt.saving"));
    });

    test("older saves are upgraded, and games save by themselves", [] {
        TestFolder game;
        game.write("game.txt", "[saves]\nautosave = 0.5\n").write("scenes/a.txt", flatScene + "[object apple]\nposition = 5, 0\n");
        {
            Playing playing(game.folder);
            playing.say("remove apple");
            playing.run(0.7);
            CHECK(playing.value("saved autosave") == "1");
        }
        game.write("game.txt", "[saves]\nversion = 3\n[save upgrade 1]\napple = pear\n[save upgrade 2]\npear = fig\n").write("scenes/a.txt", flatScene + "[object fig]\ncopies = 2, 1\nposition = 5, 0\n");
        Playing playing(game.folder);
        int upgraded = 0;
        playing.kernel.get<Saves>().addUpgrade(2, [&](SaveData& data) {
            ++upgraded;
            CHECK(data.at("gone").contains("fig"));
        });
        CHECK(playing.say("open save autosave"));
        playing.run(0.1);
        CHECK(upgraded == 1 && !playing.project().find("fig") && playing.project().find("fig 2"));
        playing.say("save new");
        playing.run(0.1);
        game.write("game.txt", "[saves]\nversion = 2\n");
        playing.run(0.6);
        CHECK(!playing.say("open save new") && playing.failed.find("newer version") != std::string::npos);
        const auto refused = [&](const std::string& text, const std::string& words) {
            game.write("game.txt", text);
            return failsWith([&] { Playing again(game.folder); }, words);
        };
        CHECK(refused("[saves]\nversion = 1.5\n", "whole number"));
        CHECK(refused("[saves]\nstorage = moon\n", "no storage named 'moon'"));
        CHECK(refused("[save upgrade]\n", "[save upgrade <version>]"));
    });

    test("an upgrade can give items and blocks new names, and leave objects with the old one alone", [] {
        TestFolder game;
        const std::string scene = flatScene + "[object gem]\nposition = 5, 0\n";
        game.write("game.txt", "[item gem]\n").write("scenes/a.txt", scene);
        {
            Playing playing(game.folder);
            playing.say("give 2 gem; remove gem; save old");
            playing.run(0.1);
        }
        game.write("game.txt", "[item AI_gem]\n[saves]\nversion = 3\n[save upgrade 2]\nitem gem = AI_gem\nblock stone = AI_stone\n");
        Playing playing(game.folder);
        playing.kernel.get<Saves>().addUpgrade(1, [](SaveData& data) {
            data["blocks"] = {{"1 2 3", "4|stone"}, {"stone", "0|dirt"}};
            data["kept b/blocks"] = {{"1 2 3", "0|stone"}};
        });
        bool seen = false;
        playing.kernel.get<Saves>().addUpgrade(2, [&](SaveData& data) {
            seen = data.at("blocks").at("1 2 3") == "4|AI_stone" && data.at("blocks").at("stone") == "0|dirt" && data.at("kept b/blocks").at("1 2 3") == "0|AI_stone";
            CHECK(data.at("gone").contains("gem"));
            data.erase("blocks");
            data.erase("kept b/blocks");
        });
        CHECK(playing.say("open save old"));
        playing.run(0.1);
        CHECK(seen && playing.value("AI_gem") == "2" && !playing.project().find("gem"));
    });

    return failures == 0 ? 0 : 1;
}
