// Made by AI
// Values, items, recipes, quests, conversations and abilities.

#include "accursed/gameplay/gameplay.hpp"
#include "accursed/interface/interface.hpp"
#include "playing.hpp"

using namespace accursed;

int main() {
    test("values count, stay between their limits, and can do something there", [] {
        TestFolder game;
        game.write("game.txt", "start = a\n[value coins]\nstart = 2\n[value health]\nstart = 3\nleast = 0\nmost = 3\nwhen least = say ouch\n[value air]\nstart = 1\nmost = 2\neach second = 1\n[value steps]\nresets = yes\n")
            .write("scenes/a.txt", flatScene).write("scenes/b.txt", flatScene);
        Playing playing(game.folder);
        CHECK(playing.value("coins") == "2" && playing.say("add 3 coins; add -1 coins") && playing.value("coins") == "4");
        CHECK(playing.say("set coins to 10") && playing.value("coins") == "10" && playing.say("add 5 health") && playing.value("health") == "3");
        CHECK(playing.kernel.get<Interface>().said().empty());
        playing.say("add -9 health");
        CHECK(playing.value("health") == "0" && playing.kernel.get<Interface>().said() == "ouch");
        playing.run(0.5);
        CHECK(playing.kernel.get<Gameplay>().value("air") > 1.4 && playing.kernel.get<Gameplay>().value("air") < 1.6);
        playing.run(1);
        CHECK(playing.value("air") == "2");
        playing.say("add 1 steps; go to b");
        playing.run(0.1);
        CHECK(playing.value("steps") == "0" && playing.value("coins") == "10");
        CHECK(!playing.say("add 1 gold") && !playing.say("add coins") && playing.failed.find("such as 'add 1 coins'") != std::string::npos);
    });

    test("objects have values of their own", [] {
        TestFolder game;
        game.write("models/npc/a.txt", "[part body]\nsize = 0.8, 2, 0.8\nposition = 0, 1, 0\n").write("game.txt", "[value health]\nstart = 2\nleast = 0\nwhen least = disappear\n")
            .write("scenes/a.txt", flatScene + "[object wolf]\ncontrols = npc\nmodel = npc/a\nposition = 2, 0.6\ncopies = 2, 1\nspacing = 8, 1\n[object spikes]\nposition = 20, 0\n");
        Playing playing(game.folder);
        CHECK(playing.say("add -1 health to wolf 2") && playing.value("health of wolf") == "2" && playing.value("health of wolf 2") == "1" && playing.value("health") == "2");
        CHECK(playing.say("add -1 health to nearest") && playing.value("health of wolf") == "1");
        const SaveData saved = playing.project().save();
        playing.say("add -1 health to nearest");
        CHECK(!playing.project().find("wolf") && playing.project().find("wolf 2"));
        CHECK(playing.say("add -1 health to nearest") && playing.value("health of wolf 2") == "1");
        playing.project().restore(saved);
        playing.run(0.1);
        CHECK(playing.project().find("wolf") && playing.value("health of wolf") == "1");
        CHECK(!playing.say("add 1 health to nobody"));
    });


    test("crafting does not use up ingredients when the result does not fit", [] {
        TestFolder game;
        game.write("game.txt", "[item wood]\n[item torch]\nmost = 2\n[recipe torch]\nneeds = 1 wood\nmakes = 2 torch\n")
            .write("scenes/a.txt", flatScene);
        Playing playing(game.folder);
        auto& gameplay = playing.kernel.get<Gameplay>();
        playing.say("give 1 wood; give 2 torch");
        CHECK(playing.value("wood") == "1" && playing.value("torch") == "2");
        CHECK(!gameplay.craft("torch") && playing.value("wood") == "1" && playing.value("torch") == "2");
        playing.say("take 2 torch");
        CHECK(gameplay.craft("torch") && playing.value("wood") == "0" && playing.value("torch") == "2");
    });

    test("items are given, used, crafted and saved", [] {
        TestFolder game;
        game.write("game.txt", "[value health]\nstart = 1\n[item wood]\nmost = 5\n[item iron]\n[item axe]\ntitle = Great axe\n[item potion]\nwhen used = add 1 health\n[recipe axe]\nneeds = 2 wood, iron\n").write("scenes/a.txt", flatScene);
        Playing playing(game.folder);
        auto& gameplay = playing.kernel.get<Gameplay>();
        auto& interface_ = playing.kernel.get<Interface>();
        playing.say("give 9 wood");
        CHECK(playing.value("wood") == "5" && !gameplay.canCraft("axe"));
        playing.say("craft axe");
        CHECK(!interface_.said().empty() && playing.value("wood") == "5");
        playing.say("give 1 iron; craft axe; give 2 potion; use item potion");
        CHECK(playing.value("axe") == "1" && playing.value("wood") == "3" && playing.value("iron") == "0" && playing.value("potion") == "1" && playing.value("health") == "2");
        playing.say("inventory");
        CHECK(interface_.menu() && interface_.menu()->choices.size() == 3 && interface_.menu()->choices[0].text == "Great axe   x1");
        interface_.move(1);
        interface_.choose();
        CHECK(interface_.menu() && interface_.menu()->choices.size() == 2 && playing.value("health") == "3" && playing.value("potion") == "0"); // it stays open
        interface_.closeAll();
        // With more than one of something that is used up, it asks how many.
        playing.say("give 4 potion; inventory");
        interface_.move(1);
        interface_.choose();
        CHECK(playing.value("potion") == "4" && interface_.menu()->choices.size() == 3 && interface_.menu()->choices[0].value() == "1 / 4");
        interface_.menu()->choices[0].turned(1);
        interface_.menu()->choices[0].turned(1);
        interface_.move(1);
        interface_.choose();
        CHECK(playing.value("potion") == "1" && playing.value("health") == "6" && interface_.menu() && interface_.menu()->choices.size() == 3);
        interface_.closeAll();
        playing.say("take 1 potion; take 3 health");
        CHECK(!playing.say("use item potion"));
        const SaveData saved = playing.project().save();
        playing.say("take 99 wood");
        CHECK(playing.value("wood") == "0");
        playing.project().restore(saved);
        playing.run(0.1);
        CHECK(playing.value("wood") == "3" && playing.value("health") == "6");
    });

    test("walking with a heavy load can train something", [] {
        TestFolder game;
        game.write("game.txt", "[value miles]\n[item stone]\nweight = 10\n[carrying]\nmost = 100\nwhen carried = add 1 miles\nevery = 2\nfrom = 0.5\n").write("scenes/a.txt", flatScene + "speed = 4\n");
        Playing playing(game.folder);
        playing.run(0.5);
        const auto walk = [&](double seconds) {
            playing.key("d", true);
            playing.run(seconds);
            playing.key("d", false);
            playing.run(0.1);
        };
        playing.say("give 4 stone");
        walk(1.2);
        CHECK(playing.value("miles") == "0");
        playing.say("give 1 stone");
        playing.run(1);
        CHECK(playing.value("miles") == "0"); // standing still is no work
        walk(1.2);
        CHECK(playing.value("miles") == "2");
    });

    test("carrying too much ends sprinting, and twice as much is a crawl", [] {
        TestFolder game;
        game.write("game.txt", "[value strength]\nstart = 100\n[item stone]\nweight = 10\n[item feather]\n[carrying]\nmost = strength\ncrawl = 0.25\n")
            .write("scenes/a.txt", flatScene + "speed = 4\nsprint = 2\n");
        Playing playing(game.folder);
        playing.run(0.5);
        const auto speed = [&](bool sprints) {
            playing.key("shift", sprints);
            playing.key("d", true);
            playing.run(0.1);
            const double before = playing.at("hero").x;
            playing.run(0.5);
            const double after = playing.at("hero").x;
            playing.key("d", false);
            playing.key("shift", false);
            playing.run(0.1);
            return (after - before) * 2;
        };
        const auto about = [](double a, double b) { return std::abs(a - b) < 0.2; };
        CHECK(about(speed(false), 4) && about(speed(true), 8));
        playing.say("give 10 stone; give 50 feather");
        CHECK(playing.value("weight") == "100" && playing.value("most weight") == "100" && about(speed(true), 8));
        playing.say("give 1 stone");
        CHECK(about(speed(true), 4));
        playing.say("give 9 stone");
        CHECK(playing.value("weight") == "200" && about(speed(true), 1));
        playing.say("set strength to 300"); // such as from a skill
        CHECK(about(speed(true), 8));
        playing.say("inventory");
        CHECK(playing.kernel.get<Interface>().menu()->text == "Weight 200 / 300");
        game.write("game.txt", "[carrying]\nmost = strength\n");
        CHECK_FAILS(checkGame(game.folder), "no [value strength]");
    });

    test("quests notice when they are done", [] {
        TestFolder game;
        game.write("game.txt", "[value coins]\n[quest rich]\ntext = Find 3 coins\ndone when = coins >= 3\nwhen done = start quest next\n[quest next]\nstarts = no\n").write("scenes/a.txt", flatScene);
        Playing playing(game.folder);
        CHECK(playing.value("quest rich") == "open" && playing.value("quest next") == "hidden");
        playing.say("add 3 coins");
        playing.run(0.1);
        CHECK(playing.value("quest rich") == "done" && playing.value("quest next") == "open");
        playing.say("quests");
        CHECK(playing.kernel.get<Interface>().menu()->text.find("Next") != std::string::npos);
    });

    test("conversations have answers that lead somewhere", [] {
        TestFolder game;
        game.write("game.txt", "[value coins]\n[talk hello]\nwho = Guard\ntext = Do you want a coin?\nanswer 1 = Yes: add 1 coins; talk bye\nanswer 2 = No\n[talk bye]\ntext = Bye. You have {coins}\nthen = say done\n").write("scenes/a.txt", flatScene);
        Playing playing(game.folder);
        auto& interface_ = playing.kernel.get<Interface>();
        playing.say("talk hello");
        CHECK(interface_.menu()->title == "Guard" && interface_.menu()->choices.size() == 2 && playing.project().paused());
        interface_.choose();
        CHECK(playing.value("coins") == "1" && interface_.menu()->text == "Bye. You have {coins}" && interface_.menu()->choices.size() == 1);
        interface_.choose();
        CHECK(!interface_.menu() && !playing.project().paused() && interface_.said() == "done");
    });

    test("abilities have a key, a price and a wait", [] {
        TestFolder game;
        game.write("game.txt", "[value power]\nstart = 3\n[value jumps]\n[ability leap]\nkey = q\ncosts = 1 power\nwait = 1\ndo = add 1 jumps\nneeds = jumps < 9\n").write("scenes/a.txt", flatScene);
        Playing playing(game.folder);
        playing.run(0.1);
        playing.press("q");
        playing.press("q");
        CHECK(playing.value("jumps") == "1" && playing.value("power") == "2");
        playing.run(1);
        playing.press("q");
        playing.run(1);
        playing.press("q");
        playing.run(1);
        playing.press("q");
        CHECK(playing.value("jumps") == "3" && playing.value("power") == "0");
    });

    test("hunting can depend on the game", [] {
        TestFolder game;
        game.write("models/npc/a.txt", "[part body]\nsize = 0.8, 2, 0.8\nposition = 0, 1, 0\n").write("game.txt", "[value trust]\n")
            .write("scenes/a.txt", flatScene + "[object wolf]\ncontrols = npc\nmodel = npc/a\nposition = 7, 0.6\nchases = 10\nchases when = trust < 0\n");
        Playing playing(game.folder);
        playing.run(1.5);
        CHECK(playing.at("wolf").x > 6.5);
        playing.say("add -1 trust");
        playing.run(1.5);
        CHECK(playing.at("wolf").x < 4);
    });

    test("resistance that comes from several values has one limit", [] {
        TestFolder game;
        game.write("game.txt", "[value health]\nstart = 100\n[value magic]\n[value fire]\n[value blow]\nleast = 0\n[value shelter]\nmost = 95\n"
            "[ability burn]\ndo = set blow to 40; set shelter to 0; add magic+fire shelter; add -1-blow+blow*shelter/100 health\n")
            .write("scenes/a.txt", flatScene);
        Playing playing(game.folder);
        playing.say("use ability burn");
        CHECK(playing.value("health") == "59");
        playing.say("add 100 magic; add 100 fire; use ability burn"); // 200%, which must not heal
        CHECK(playing.value("shelter") == "95" && playing.value("health") == "56");
        playing.say("add -250 fire; use ability burn"); // less than none hurts more
        CHECK(playing.value("shelter") == "-50" && playing.value("health") == "-5");
    });

    test("dice are for chances that a value says, set can copy a value, and throw pushes away", [] {
        TestFolder game;
        game.write("game.txt", "[value luck]\nstart = 100\n[value none]\n[value some]\nstart = 25\n[value hits]\n[value life]\nstart = 7\n[value seen]\n")
            .write("scenes/a.txt", flatScene + "[object wolf]\nposition = 3, 0.5\nsize = 1, 1\nbody = moving\nvalues = 30 life\n");
        Playing playing(game.folder);
        CHECK(playing.say("if dice <= luck: add 1 hits") && playing.value("hits") == "1");
        CHECK(playing.say("if dice <= none: add 1 hits") && playing.value("hits") == "1");
        CHECK(playing.say("set hits to 0"));
        for (int i = 0; i < 1000; ++i) (void)playing.say("if dice <= some: add 1 hits");
        const double hits = std::stod(playing.value("hits"));
        CHECK(hits > 170 && hits < 330);
        CHECK(playing.say("set seen to life of wolf") && playing.value("seen") == "30");
        CHECK(playing.say("set seen to life") && playing.value("seen") == "7");
        CHECK(!playing.say("set seen to nonsense") && playing.value("seen") == "7");
        const double before = playing.at("wolf").x - playing.at("hero").x;
        CHECK(playing.say("set seen to 8; throw wolf seen"));
        playing.run(0.4);
        CHECK(playing.at("wolf").x - playing.at("hero").x > before + 0.5);
        CHECK(playing.say("throw wolf 0") && !playing.say("throw wolf"));
    });
    test("mistakes say where they are", [] {
        TestFolder game;
        game.write("scenes/a.txt", flatScene);
        const auto refused = [&](const std::string& text, const std::string& words) {
            game.write("game.txt", text);
            return failsWith([&] { checkGame(game.folder); }, words);
        };
        CHECK(refused("[value a]\n[item a]\n", "two of these named 'a'"));
        CHECK(refused("[value a]\nwhen least = disappear\n", "needs a 'least'"));
        CHECK(refused("[value a]\nleast = 0\nwhen least = explode\n", "explode"));
        CHECK(refused("[item a]\n[recipe b]\nneeds = 0 a\n", "should be a list such as"));
        CHECK(refused("[item a]\n[recipe a]\nneeds = 2 b\n", "no [item b]"));
        CHECK(refused("[talk a]\ntext = Hi\nanswer 1 = Yes: talk b\n", "no [talk b]"));
        CHECK(refused("[ability a]\nkey = wing\ndo = restart\n", "wing"));
    });

    return failures == 0 ? 0 : 1;
}
