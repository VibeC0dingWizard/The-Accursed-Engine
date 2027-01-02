// Made by AI
// Attributes: what players see of them, what walking and jumping make of them, and what they change about spells.

#include "accursed/attributes/attributes.hpp"
#include "accursed/gameplay/gameplay.hpp"
#include "accursed/interface/interface.hpp"
#include "accursed/project/project.hpp"
#include "playing.hpp"

using namespace accursed;

namespace {

const std::string rules =
    "title = Numbers\nstart = one\n[value health]\nstart = 100\n[value life]\n[value hunger]\nstart = 100\n[value hunger_rate]\nstart = 100\n[value swiftness]\n[value leaping]\n"
    "[value blood_saving]\n[value item_saving]\n[value quick]\n[value soon]\n[value done]\n[item ash]\n"
    "[movement]\nfaster = swiftness\njumps = leaping\n"
    "[attribute swiftness]\ntitle = Walking speed\ngroup = Moving\nunit = %\n[attribute hunger_rate]\ntitle = Hunger rate\nunit = %\n[attribute most health]\nshows = {health} at most\n"
    "[magic]\nsaves health = blood_saving\nsaves items = item_saving\ncasts faster = quick\nwaits less = soon\n"
    "[spell cut]\nshape = self\ncosts = 10 health, 4 ash\nknown = yes\ncast time = 1\nwait = 2\nwhen cast = add 1 done\n";

struct Game {
    explicit Game(const std::string& more = "") {
        files.write("game.txt", rules + more).write("scenes/one.txt", flatScene);
        game = std::make_unique<Playing>(files.folder);
        game->run(0.5);
    }
    TestFolder files;
    std::unique_ptr<Playing> game;
    Playing* operator->() { return game.get(); }
    double value(const std::string& name) { return game->kernel.get<Gameplay>().value(name); }
    double walked() {
        const double before = game->at("hero").x;
        game->key("d", true);
        game->run(0.5);
        game->key("d", false);
        game->run(0.5);
        return game->at("hero").x - before;
    }
    double jumped() {
        const double before = game->at("hero").y;
        double most = before;
        game->key("space", true);
        for (int i = 0; i < 60; ++i) {
            game->run(1.0 / 60);
            if (i == 2) game->key("space", false);
            most = std::max(most, game->at("hero").y);
        }
        game->run(1);
        return most - before;
    }
};

} // namespace

int main() {
    test("players see attributes with their unit, and how much more they are", [] {
        Game game;
        const auto& attributes = game->kernel.get<Attributes>();
        CHECK(attributes.all().size() == 3);
        CHECK(attributes.shown(attributes.all()[0]) == "+0%" && attributes.shown(attributes.all()[1]) == "100%" && attributes.shown(attributes.all()[2]) == "100 at most");
        CHECK(game->say("add 15 swiftness; add -20 hunger_rate"));
        CHECK(attributes.shown(attributes.all()[0]) == "+15%" && attributes.shown(attributes.all()[1]) == "80%");
        CHECK(game->say("add -40 swiftness"));
        CHECK(attributes.shown(attributes.all()[0]) == "-25%");
        CHECK(game->say("attributes"));
        CHECK(game->kernel.get<Interface>().menu() != nullptr);
    });
    test("a fall from high up runs commands, and higher jumpers fall further", [] {
        const auto fall = [](double high, const std::string& commands) {
            TestFolder files;
            files.write("game.txt", "[value leaping]\n[value hurt]\n[value falls]\n[movement]\njumps = leaping\nsafe fall = 4\nwhen fallen = set hurt to fallen; add 1 falls\n")
                .write("scenes/a.txt", "environment = 2D\n[object floor]\nposition = 0, -1\nsize = 60, 1\nbody = still\n[object hero]\ncontrols = player\nsize = 1, 1\nposition = 0, 0\n");
            Playing game(files.folder);
            game.run(2.5);
            if (!commands.empty()) CHECK(game.say(commands));
            // As fast upwards as it takes to get that high.
            CHECK(game.say("push 0, " + std::to_string(std::sqrt(2 * 25 * high))));
            game.run(4);
            return std::pair{game.value("falls"), std::stod(game.value("hurt"))};
        };
        CHECK(fall(3, "").first == "0");
        const auto far_ = fall(12, "");
        CHECK(far_.first == "1" && far_.second > 7 && far_.second < 9);
        CHECK(fall(12, "add 100 leaping").first == "0"); // that is four times as high
        TestFolder wrong;
        wrong.write("game.txt", "[movement]\nwhen fallen = explode\n").write("scenes/a.txt", flatScene);
        CHECK(failsWith([&] { checkGame(wrong.folder); }, "explode"));
    });
    test("walking and jumping follow them", [] {
        Game game;
        const double walked = game.walked(), jumped = game.jumped();
        CHECK(walked > 0.5 && jumped > 0.3);
        CHECK(game->say("add 50 swiftness; add 40 leaping"));
        const double faster = game.walked(), higher = game.jumped();
        CHECK(faster > walked * 1.3 && faster < walked * 1.7);
        CHECK(higher > jumped * 1.5);
    });
    test("numbers can be multiplied and divided", [] {
        Game game;
        CHECK(game->say("add -0.5*hunger_rate/100 hunger"));
        CHECK(game.value("hunger") == 99.5);
        CHECK(game->say("add -80 hunger_rate; add -2*hunger_rate/100+1 hunger"));
        CHECK(std::abs(game.value("hunger") - 100.1) < 0.001);
        CHECK(game->say("add 5/0 hunger")); // nothing, and no crash
        CHECK(std::abs(game.value("hunger") - 100.1) < 0.001);
    });
    test("spells cost less health and fewer items, and are cast sooner", [] {
        Game game;
        CHECK(game->say("give 20 ash; cast cut"));
        game->run(0.8);
        CHECK(game.value("done") == 0);
        game->run(0.4);
        CHECK(game.value("done") == 1 && game.value("health") == 90 && game->kernel.get<Gameplay>().count("ash") == 16);
        game->run(2.5);
        CHECK(game->say("add 50 blood_saving; add 100 item_saving; add 100 quick; add 50 soon; cast cut"));
        game->run(0.6);
        CHECK(game.value("done") == 2 && game.value("health") == 85 && game->kernel.get<Gameplay>().count("ash") == 16);
        game->run(1.1);
        CHECK(game->say("cast cut"));
        game->run(0.6);
        CHECK(game.value("done") == 3);
    });
    test("a mistake in the files says what is wrong", [] {
        for (const std::string more : {"[attribute nothing]\n", "[movement]\nfaster = swiftness\n", "[attribute swiftness]\n"}) {
            bool said = false;
            try {
                Game game(more);
            } catch (const std::exception&) {
                said = true;
            }
            CHECK(said);
        }
    });
    return failures == 0 ? 0 : 1;
}
