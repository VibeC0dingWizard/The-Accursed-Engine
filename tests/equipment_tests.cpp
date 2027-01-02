// Made by AI
// Slots, gear, hands that fight, and runes that are learned and carved.

#include "accursed/equipment/equipment.hpp"
#include "accursed/gameplay/gameplay.hpp"
#include "accursed/interface/interface.hpp"
#include "accursed/project/project.hpp"
#include "playing.hpp"

using namespace accursed;

namespace {

const std::string rules =
    "title = Gear\nstart = one\n[value health]\nstart = 100\n[value damage]\nstart = 4\n[value armor]\n[value life]\nstart = 1000\nleast = 0\n"
    "[value fights]\n[value waved]\n"
    "[slot main hand]\nattack = left\nempty = Bare hand\n[slot off hand]\nattack = right\n[slot ring]\nplaces = 2\n[slot body]\n"
    "[value haste]\n[fighting]\ndamage = damage\nwait = 0.3\nquicker = haste\nwhen fighting = add 1 fights\n"
    "[item sword]\ntitle = Sword\n[item knife]\n[item staff]\n[item band]\n[item mail]\n[item dust]\n"
    "[gear sword]\nslot = main hand, off hand\nhits for = 14\nrunes = 1\n[gear knife]\nslot = main hand, off hand\nhits for = 9\nrunes = 2\n";
const std::string rest =
    "[gear staff]\nslot = main hand\nwhen swung = add 1 waved\n[gear band]\nslot = ring\ngives = 3 armor\n[gear mail]\nslot = body\ngives = 5 armor, -10 health\n"
    "[carving edge]\ntitle = Edge\nslot = main hand\nhits for = 2\nlevels = 3\nneeds = 2 dust\n[carving ward]\nslot = body, main hand\ngives = 1 armor\nknown = yes\n";
// The enemy is right in front of the player, and the middle of the picture is on it.
const std::string scene = "environment = 2D\n[object hero]\ncontrols = player\n[object enemy]\nposition = 1.5, 0\nsize = 1, 1\nbody = still\nwhen hit = add -damage life to this\n[object floor]\nposition = 0, -1\nsize = 60, 1\nbody = still\n";

struct Game {
    Game() {
        files.write("game.txt", rules + rest).write("scenes/one.txt", scene);
        game = std::make_unique<Playing>(files.folder);
        game->run(0.5);
    }
    TestFolder files;
    std::unique_ptr<Playing> game;
    Playing* operator->() { return game.get(); }
    Equipment& gear() { return game->kernel.get<Equipment>(); }
    double value(const std::string& name, const std::string& object = "") { return game->kernel.get<Gameplay>().value(name, object); }
    void click(MouseButton button) {
        const WindowSize size = game->kernel.get<Platform>().windowSize();
        // 1.5 meters right of the middle, where 12 meters fit from top to bottom.
        const int x = size.width / 2 + size.height / 8, y = size.height / 2;
        for (const bool down : {true, false}) game->kernel.messages().publish(MouseButtonChanged{button, down, x, y});
        game->run(0.05);
    }
};

} // namespace

int main() {
    test("what is worn gives something, for as long as it is worn", [] {
        Game game;
        CHECK(game->say("give 1 mail; give 2 band; equip mail; equip band; equip band"));
        CHECK(game.value("armor") == 11 && game.value("health") == 90);
        CHECK(game.gear().worn("ring 1") == "band" && game.gear().worn("ring 2") == "band");
        CHECK(game->say("equip band")); // again takes one off
        CHECK(game.value("armor") == 8);
        CHECK(game->say("take off body"));
        CHECK(game.value("armor") == 3 && game.value("health") == 100);
        CHECK(game->say("take 2 band"));
        game->run(0.1);
        CHECK(game.value("armor") == 0 && game.gear().worn("ring 1").empty() && game.gear().worn("ring 2").empty()); // it is gone
        CHECK(!game->say("equip mail; equip band"));                                                              // there is none left
        CHECK(!game->say("equip dust"));
    });
    test("each hand attacks with its own mouse button", [] {
        Game game;
        CHECK(game->value("fighting") == "no");
        CHECK(game->say("give 1 sword; give 1 knife; equip sword; equip knife; fight"));
        CHECK(game->value("fighting") == "yes" && game.value("fights") == 1);
        CHECK(game->value("damage of main hand") == "14" && game->value("damage of off hand") == "9" && game.value("damage") == 14);
        game.click(MouseButton::left);
        CHECK(game.value("life", "enemy") == 986);
        game.click(MouseButton::left); // too soon
        CHECK(game.value("life", "enemy") == 986);
        game.click(MouseButton::right); // but the other hand is ready
        CHECK(game.value("life", "enemy") == 977 && game.value("damage") == 14);
        game->run(0.5);
        CHECK(game->say("take off off hand"));
        game.click(MouseButton::right); // a bare hand
        CHECK(game.value("life", "enemy") == 973);
        CHECK(game->say("fight"));
        game->run(0.5);
        game.click(MouseButton::right); // this builds, where there is something to build
        CHECK(game.value("life", "enemy") == 973);
        CHECK(game->say("give 1 staff; equip staff; fight"));
        CHECK(game.gear().worn("main hand") == "staff" && game.value("damage") == 4);
        game->run(0.5);
        game.click(MouseButton::left);
        CHECK(game.value("waved") == 1);
    });
    test("a value makes attacks follow each other faster", [] {
        Game game;
        CHECK(game->say("give 1 sword; equip sword; fight"));
        game.click(MouseButton::left);
        game->run(0.05);
        game.click(MouseButton::left); // 0.3 seconds have not passed
        CHECK(game.value("life", "enemy") == 986);
        game->run(0.5);
        CHECK(game->say("add 300 haste"));
        game.click(MouseButton::left);
        game->run(0.05);
        game.click(MouseButton::left);
        CHECK(game.value("life", "enemy") == 958);
        CHECK(failsWith([&] { TestFolder other; other.write("scenes/a.txt", flatScene).write("game.txt", "[value damage]\n[slot hand]\nattack = left\n[fighting]\ndamage = damage\nquicker = hurry\n"); checkGame(other.folder); }, "no [value hurry]"));
    });
    test("one thing cannot be in two hands", [] {
        Game game;
        CHECK(game->say("give 1 sword"));
        game.gear().wear("sword", "main hand");
        game.gear().wear("sword", "off hand");
        CHECK(game.gear().worn("main hand").empty() && game.gear().worn("off hand") == "sword" && game.value("damage") == 4);
    });
    test("runes are learned, and then carved", [] {
        Game game;
        CHECK(game->say("give 1 sword; give 9 dust; equip sword"));
        CHECK(!game->say("carve edge") && game.value("damage") == 14); // not learned yet
        CHECK(game->value("knows rune edge") == "no" && game->say("learn rune edge") && game->value("knows rune edge") == "yes");
        CHECK(game->say("carve edge; carve edge"));
        CHECK(game.value("damage") == 18 && game.gear().level("sword", "edge") == 2 && game.value("armor") == 0);
        CHECK(game->kernel.get<Gameplay>().count("dust") == 5);
        CHECK(game->value("worn main hand") == "Sword (Edge 2)");
        CHECK(!game->say("carve ward")); // there is only room for one kind
        CHECK(game->say("carve edge") && !game->say("carve edge")); // three levels
        CHECK(game->say("give 1 knife; equip knife; take off main hand; take off off hand; equip knife; carve ward"));
        CHECK(game.value("armor") == 1 && game.value("damage") == 9);
        CHECK(game->say("take 1 sword; give 1 sword"));
        CHECK(game->say("take 1 sword"));
        game->run(0.1);
        CHECK(game.gear().level("sword", "edge") == 0);
    });
    test("saved games keep it all, and count nothing twice", [] {
        Game game;
        CHECK(game->say("give 1 sword; give 1 band; give 2 dust; equip sword; equip band; learn rune edge; carve edge; fight"));
        const SaveData saved = game->project().save();
        CHECK(game->say("take off main hand; take off ring 1; fight"));
        CHECK(game.value("armor") == 0);
        game->project().restore(saved);
        game->run(0.2);
        CHECK(game.value("damage") == 16 && game.value("armor") == 3 && game->value("fighting") == "yes");
        CHECK(game.gear().worn("ring 1") == "band" && game.gear().knows("edge"));
        CHECK(game->say("take off ring 1"));
        CHECK(game.value("armor") == 0);
        // From before there was any of this.
        SaveData old = saved;
        for (const char* group : {"equipment", "worn", "worn gives", "carved", "runes"}) old.erase(group);
        game->project().restore(old);
        game->run(0.2);
        CHECK(game.value("damage") == 4 && game.gear().worn("main hand").empty());
    });
    test("the menu shows every place, and what fits there", [] {
        Game game;
        auto& menus = game->kernel.get<Interface>();
        CHECK(game->say("give 1 sword; give 1 band; equipment"));
        CHECK(menus.menu() && menus.menu()->choices.size() == 7); // five places, the mouse buttons and the runes
        CHECK(menus.menu()->choices.at(0).value() == "Bare hand");
        menus.choose();
        CHECK(menus.menu()->choices.size() == 1 && menus.menu()->choices.at(0).text == "Sword   +14 damage");
        menus.choose();
        game->run(0.5);
        CHECK(game.gear().worn("main hand") == "sword" && menus.menu()->choices.at(0).value() == "Sword");
    });
    test("mistakes in the files are named", [] {
        const auto problem = [](const std::string& more) -> std::string {
            TestFolder files;
            files.write("game.txt", "title = Gear\nstart = one\n[value damage]\n[item sword]\n[slot hand]\nattack = left\n" + more).write("scenes/one.txt", scene.substr(0, scene.find("[object enemy]")));
            try {
                Playing game(files.folder);
                return "";
            } catch (const std::exception& error) {
                return error.what();
            }
        };
        const auto has = [&](const std::string& more, const std::string& text) { return problem(more).find(text) != std::string::npos; };
        CHECK(problem("[gear sword]\nslot = hand\n[fighting]\ndamage = damage\n").empty());
        CHECK(has("[gear sword]\nslot = foot\n", "no [slot foot]"));
        CHECK(has("[gear spoon]\nslot = hand\n", "no [item spoon]"));
        CHECK(has("[gear sword]\nslot = hand\ngives = 2 luck\n", "no [value luck]"));
        CHECK(has("[gear sword]\nslot = hand\nhits for = 3\n", "[fighting]"));
        CHECK(has("[slot foot]\nattack = up\n", "left or right"));
        CHECK(has("[carving edge]\nslot = hand\nstation = forge\n", "no [station forge]"));
    });
    return failures == 0 ? 0 : 1;
}
