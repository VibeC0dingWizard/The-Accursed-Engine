// Made by AI
// Potions and poisons that players mix from ingredients with hidden effects.

#include "accursed/alchemy/alchemy.hpp"
#include "accursed/equipment/equipment.hpp"
#include "accursed/gameplay/gameplay.hpp"
#include "accursed/interface/interface.hpp"
#include "accursed/project/project.hpp"
#include "playing.hpp"

using namespace accursed;

namespace {

const std::string rules =
    "start = one\n[value health]\nstart = 50\n[value damage]\nstart = 4\n[value might]\n[value craft]\n[value power]\n[value brewing]\n[value more]\n[value pots]\nstart = 1\n[value tongue]\nstart = 1\n[value mixed]\n[value failed]\n[value life]\nstart = 1000\nleast = 0\n"
    "[slot main hand]\nattack = left\n[fighting]\ndamage = damage\nwait = 0.3\n[item sword]\ntitle = Sword\n[gear sword]\nslot = main hand\nhits for = 20\n[item axe]\ntitle = Axe\n[gear axe]\nslot = main hand\nhits for = 10\n"
    "[item mint]\ntitle = Mint\n[item sage]\ntitle = Sage\n[item root]\ntitle = Root\n[item cap]\ntitle = Death cap\n[item fang]\ntitle = Fang\n[item stone]\n[item bottle]\ntitle = Bottle\n[item potion]\ntitle = Potion\n[item poison]\ntitle = Poison\n"
    "[quality poor]\ntitle = Poor\nfrom = -1000\ntimes = 0.5\n[quality plain]\nfrom = 0\n[quality great]\ntitle = Great\nfrom = 50\ntimes = 2\n"
    "[alchemy]\nquality = brewing\nluck = 0\npower = power\npotion = potion\npoison = poison\nneeds = 1 bottle\nhits = 2\nmakes = pots\ntastes = tongue\nwhen mixed = add 1 mixed\nwhen failed = add 1 failed\n"
    "[brew healing]\ntitle = Healing\ntext = Gives {} health\nadds = health\nstrength = 20\nstronger = more\n[brew might]\ntitle = Might\ntext = {} more damage\ngives = might\nstrength = 5\nseconds = 60\n"
    "[brew craft]\ntitle = Craft\ngives = craft\nstrength = 30\nseconds = 20\nmost = 50\n[brew venom]\ntitle = Venom\ntext = Hurts for {} more\nwhen hit = add -power life to this\nstrength = 7\n"
    "[ingredient mint]\nbrews = healing, might\n[ingredient sage]\nbrews = might, healing, craft\n[ingredient root]\nbrews = craft, venom\n[ingredient cap]\nbrews = venom, might\n[ingredient fang]\nbrews = venom\n";
const std::string scene = "environment = 2D\n[object hero]\ncontrols = player\n[object enemy]\nposition = 1.5, 0\nsize = 1, 1\nbody = still\nwhen hit = add -damage life to this; weapon poison\n[object floor]\nposition = 0, -1\nsize = 60, 1\nbody = still\n";

struct Game {
    explicit Game(const std::string& more = "") {
        files.write("game.txt", rules + more).write("scenes/one.txt", scene);
        game = std::make_unique<Playing>(files.folder);
        game->run(0.5);
        for (const char* one : {"mint", "sage", "root", "cap", "fang", "bottle"}) game->say("give 9 " + std::string(one));
    }
    TestFolder files;
    std::unique_ptr<Playing> game;
    Playing* operator->() { return game.get(); }
    Alchemy& pot() { return game->kernel.get<Alchemy>(); }
    Gameplay& play() { return game->kernel.get<Gameplay>(); }
    double value(const std::string& name, const std::string& object = "") { return play().value(name, object); }
    void click() {
        const WindowSize size = game->kernel.get<Platform>().windowSize();
        const int x = size.width / 2 + size.height / 8, y = size.height / 2;
        for (const bool down : {true, false}) game->kernel.messages().publish(MouseButtonChanged{MouseButton::left, down, x, y});
        game->run(0.4);
    }
    std::string refused(const std::function<void()>& what) {
        try {
            what();
        } catch (const CommandError& error) {
            return error.what();
        }
        return "";
    }
};

} // namespace

int main() {
    test("names of potions say everything, and only in one way", [] {
        const Brew brew{.base = "potion", .quality = "great", .parts = {{"healing", 40, 0}, {"might", 10, 90}}};
        CHECK(nameOf(brew) == "potion~great~healing:40~might:10:90" && brewOf(nameOf(brew)) && brewOf(nameOf(brew))->parts[1].seconds == 90);
        for (const char* wrong : {"potion", "potion~great", "potion~great~healing", "potion~great~healing:0", "potion~great~healing:04", "potion~great~healing:4:0", "potion~great~healing:4:5:6", "potion~great~healing:4.5", "potion~great~healing:4~"}) CHECK(!brewOf(wrong));
        Game game;
        CHECK(game.play().knowsItem("potion~great~healing:40") && game.play().items().at("potion~great~healing:40").title == "Great potion of healing" && game.play().items().at("potion~great~healing:40").text == "Gives 40 health");
        for (const char* wrong : {"potion~best~healing:40", "potion~great~nothing:40", "potion~great~venom:7", "poison~great~healing:7", "potion~great~healing:4~healing:5", "sword~great~healing:4"}) CHECK(!game.play().knowsItem(wrong));
    });
    test("what two of them share goes into the bottle", [] {
        Game game;
        CHECK(game.pot().mix({"mint", "sage"}) == "potion~plain~healing:20~might:5:60" && game.play().count("mint") == 8 && game.play().count("bottle") == 8 && game.value("mixed") == 1);
        CHECK(game.pot().knows("mint", "healing") && game.pot().knows("sage", "might") && !game.pot().knows("sage", "craft") && !game.pot().knows("root", "craft"));
        CHECK(game.pot().mix({"mint", "fang"}).empty() && game.value("failed") == 1 && game.play().count("fang") == 8);
        // More bad than good things make a poison. Three can share more than two.
        CHECK(game.pot().mix({"cap", "fang"}) == "poison~plain~venom:7");
        CHECK(game.pot().mix({"sage", "root", "mint"}) == "potion~plain~craft:30:20~healing:20~might:5:60");
        CHECK(game.refused([&] { (void)game.pot().mix({"mint"}); }) == "Choose two or three ingredients");
        CHECK(game.refused([&] { (void)game.pot().mix({"mint", "mint"}); }) == "Each has to be another one");
        CHECK(!game.refused([&] { (void)game.pot().mix({"mint", "stone"}); }).empty());
        // Better ones are stronger and last longer, and perks add to it.
        game->say("set brewing to 60");
        game->say("set more to 50");
        game->say("set pots to 2");
        CHECK(game.pot().mix({"mint", "sage"}) == "potion~great~healing:60~might:10:90" && game.play().count("potion~great~healing:60~might:10:90") == 2);
        CHECK(game.pot().mix({"sage", "root"}) == "potion~great~craft:50:30"); // never more than 50
        game->say("set bottle to 0");
        (void)game.play().give("bottle", -game.play().count("bottle"));
        CHECK(game.refused([&] { (void)game.pot().mix({"mint", "sage"}); }) == "Needs: 1 Bottle");
    });
    test("tasting shows the first effect, and more with practice", [] {
        Game game;
        game->say("taste sage");
        CHECK(game.pot().knows("sage", "might") && !game.pot().knows("sage", "healing") && game.play().count("sage") == 8);
        game->say("set tongue to 2");
        game->say("taste sage");
        CHECK(game.pot().knows("sage", "healing") && !game.pot().knows("sage", "craft"));
    });
    test("potions work for a while, never twice, and up to a limit", [] {
        Game game;
        game->say("give 3 potion~great~might:10:20");
        game->say("use item potion~great~might:10:20");
        game->say("use item potion~great~might:10:20");
        CHECK(game->failed.empty() && game.value("might") == 10 && game.play().count("potion~great~might:10:20") == 1);
        game->say("brew might 4 60"); // weaker, but for longer
        CHECK(game.value("might") == 10 && game.pot().active("might") == 10);
        game->say("brew craft 40 20");
        game->say("brew craft 500 20");
        CHECK(game.value("craft") == 50);
        game->run(21);
        CHECK(game.value("craft") == 0 && game.value("might") == 10 && game->value("brews").starts_with("Might 10"));
        game->run(41);
        CHECK(game.value("might") == 0 && game->value("brews") == "none");
        game->say("brew healing 30");
        CHECK(game.value("health") == 80);
        game->say("brew might 4 60");
        game->say("end brews");
        CHECK(game.value("might") == 0);
    });
    test("a poison is on one weapon for some hits", [] {
        Game game;
        game->say("give 2 poison~plain~venom:7");
        CHECK(!game.refused([&] { game.pot().coat("poison~plain~venom:7"); }).empty());
        game->say("give 1 sword");
        game->say("give 1 axe");
        game->say("equip sword");
        game->say("use item poison~plain~venom:7");
        CHECK(game->failed.empty() && game->value("poison hits") == "2" && game.play().count("poison~plain~venom:7") == 1);
        game->say("fight");
        game.click();
        CHECK(game.value("life", "enemy") == 1000 - 27 && game->value("poison hits") == "1" && game.value("power") == 0);
        game->say("equip axe");
        game.click();
        CHECK(game.value("life", "enemy") == 1000 - 37);
        game->say("equip sword");
        game.click();
        game.click();
        CHECK(game.value("life", "enemy") == 1000 - 37 - 27 - 20 && game->value("poison hits") == "0");
    });
    test("saved games keep what works and what is known", [] {
        Game game;
        game->say("brew might 6 60");
        (void)game.pot().mix({"cap", "fang"});
        game->say("give 1 sword");
        game->say("equip sword");
        game->say("coat poison~plain~venom:7");
        auto* part = dynamic_cast<GamePart*>(&game.pot());
        SaveData saved;
        part->save(saved);
        game->say("end brews");
        part->restore({});
        CHECK(!game.pot().knows("cap", "venom") && game->value("poison hits") == "0");
        game->say("set might to 6"); // the value is saved with it
        part->restore(saved);
        CHECK(game.pot().knows("cap", "venom") && game.pot().active("might") == 6 && game->value("poison hits") == "2");
        game->run(61);
        CHECK(game.value("might") == 0);
    });
    test("mistakes in the files are named", [] {
        const auto wrong = [](const std::string& more, const std::string& what) {
            TestFolder files;
            files.write("game.txt", rules + more).write("scenes/one.txt", scene);
            try {
                Playing game(files.folder);
                std::printf("no mistake in '%s'\n", more.c_str());
            } catch (const std::exception& error) {
                if (std::string(error.what()).find(what) != std::string::npos) return;
                std::printf("'%s' instead of '%s'\n", error.what(), what.c_str());
            }
            CHECK(false);
        };
        wrong("[brew x]\n", "Say what it does");
        wrong("[brew x]\ngives = nothing\n", "There is no [value nothing]");
        wrong("[brew x]\ngives = might\n", "for how long");
        wrong("[brew x]\nwhen hit = nonsense\n", "nonsense");
        wrong("[brew x]\nwhen hit = add 1 life to this\ngives = might\nseconds = 5\n", "A poison only");
        wrong("[ingredient stone]\nbrews = nothing\n", "There is no [brew nothing]");
        wrong("[ingredient stone]\nbrews = might, might\n", "twice");
        wrong("[ingredient nothing]\nbrews = might\n", "There is no [item nothing]");
        wrong("[alchemy]\n", "only be one [alchemy]");
    });
    return failures == 0 ? 0 : 1;
}
