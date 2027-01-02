// Made by AI
// Gear that players improve and enchant.

#include "accursed/equipment/equipment.hpp"
#include "accursed/gameplay/gameplay.hpp"
#include "accursed/interface/interface.hpp"
#include "accursed/project/project.hpp"
#include "accursed/tools/tools.hpp"
#include "accursed/workmanship/workmanship.hpp"
#include "playing.hpp"

using namespace accursed;

namespace {

const std::string rules =
    "start = one\n[value health]\nstart = 100\n[value damage]\nstart = 4\n[value armor]\n[value luck]\n[value power]\n[value craft]\nstart = 20\n[value magic]\nstart = 100\n[value more]\n[value done]\n[value life]\nstart = 1000\nleast = 0\n"
    "[slot main hand]\nattack = left\nempty = Bare hand\n[slot off hand]\nattack = right\n[slot ring]\nplaces = 2\n[slot body]\n[fighting]\ndamage = damage\nwait = 0.3\n"
    "[item sword]\ntitle = Sword\nused up = no\nwhen used = equip sword\n[item mail]\ntitle = Mail\n[item band]\ntitle = Band\n[item cup]\n[item iron]\ntitle = Iron\n[item hide]\n[item small gem]\ntitle = Small gem\n[item gem]\ntitle = Gem\n[item dust]\n"
    "[gear sword]\nslot = main hand, off hand\nhits for = 20\nrunes = 2\n[gear mail]\nslot = body\ngives = 8 armor, -5 health\n[gear band]\nslot = ring\ngives = 1 luck\n[gear cup]\nslot = main hand\n"
    "[tool sword]\ndigs = wood\nlasts = 30\n[carving edge]\nslot = main hand\nhits for = 2\nlevels = 3\nneeds = 1 dust\nknown = yes\n"
    "[improving weapons]\nslot = main hand, off hand\nskill = craft+craft*more/100\nlevels = Fine 14, Superior 22, Great 40\nbeyond = 20\nhits = 10\nneeds = 1 iron\nenchanted when = craft >= 60\nwhen improved = add 1 done\n"
    "[improving armor]\nslot = body\nskill = craft\nlevels = Fine 14\nraises = armor\nby = 25\n[improves mail]\nneeds = 2 hide\n"
    "[enchanting]\nskill = magic\npower = power\ngems = small gem 0.5 3, gem 1 10\ntwo when = magic >= 150\nwhen unmade = add 1 done\n"
    "[enchantment flames]\ntitle = flames\ntext = Fire for {}\nslot = main hand, off hand\nwhen hit = add -power life to this\nstrength = 20\nuses = 2\n"
    "[enchantment life]\ntitle = life\nslot = ring, body\ngives = health\nstrength = 10\nknown = yes\n[enchantment luck]\ntitle = luck\nslot = ring, main hand\ngives = luck\nstrength = 6\nknown = yes\n";
const std::string scene = "environment = 2D\n[object hero]\ncontrols = player\n[object enemy]\nposition = 1.5, 0\nsize = 1, 1\nbody = still\nwhen hit = add -damage life to this; weapon enchantments\n[object floor]\nposition = 0, -1\nsize = 60, 1\nbody = still\n";

struct Game {
    explicit Game(const std::string& more = "", const std::string& enchanting = "") {
        std::string all = rules + more;
        const std::string before = "when unmade = add 1 done\n";
        all.insert(all.find(before) + before.size(), enchanting);
        files.write("game.txt", all).write("scenes/one.txt", scene);
        game = std::make_unique<Playing>(files.folder);
        game->run(0.5);
    }
    TestFolder files;
    std::unique_ptr<Playing> game;
    Playing* operator->() { return game.get(); }
    Equipment& gear() { return game->kernel.get<Equipment>(); }
    Works& works() { return game->kernel.get<Works>(); }
    Gameplay& play() { return game->kernel.get<Gameplay>(); }
    double value(const std::string& name, const std::string& object = "") { return play().value(name, object); }
    void click(MouseButton button = MouseButton::left) {
        const WindowSize size = game->kernel.get<Platform>().windowSize();
        const int x = size.width / 2 + size.height / 8, y = size.height / 2;
        for (const bool down : {true, false}) game->kernel.messages().publish(MouseButtonChanged{button, down, x, y});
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
    void choose(const std::string& start) {
        const MenuData* menu = game->kernel.get<Interface>().menu();
        CHECK(menu);
        if (!menu) return;
        for (const auto& one : menu->choices) {
            if (!one.text.starts_with(start)) continue;
            const auto chosen = one.chosen; // a copy, because the menu goes away
            const bool closes = one.closes;
            if (closes) game->kernel.get<Interface>().close();
            return chosen();
        }
        std::printf("no choice '%s'\n", start.c_str());
        CHECK(false);
    }
};

} // namespace

int main() {
    test("names of worked items say what was done, and only in one way", [] {
        CHECK(nameOf({.base = "sword"}) == "sword" && nameOf({.base = "sword", .quality = 3}) == "sword~3");
        CHECK(nameOf({.base = "steel sword", .enchantments = {{"flames", 12}, {"frost", 3}}, .charge = 90}) == "steel sword~0~flames:12~frost:3~x90");
        const auto work = workOf("steel sword~2~flames:12~x90");
        CHECK(work && work->base == "steel sword" && work->quality == 2 && work->enchantments.size() == 1 && work->enchantments[0].strength == 12 && work->charge == 90);
        for (const char* wrong : {"sword~", "sword~0", "sword~a", "sword~1~", "sword~1~flames", "sword~1~flames:0", "sword~01", "sword~1~x5~flames:2", "sword~100", "sword~1~flames:1.5"}) CHECK(!workOf(wrong));
        CHECK(workOf("sword") && workOf("sword")->base == "sword");
    });
    test("gear gets as good as the skill allows", [] {
        Game game;
        game->say("give 2 sword");
        game->say("give 1 mail");
        game->say("equip sword");
        CHECK(game.value("damage") == 20 && game.works().reachable("sword") == 1);
        CHECK(game.refused([&] { (void)game.works().improve("sword"); }) == "Needs: 1 Iron");
        game->say("give 5 iron");
        game->say("improve sword");
        // One of the two, and the one that is worn.
        CHECK(game->failed.empty() && game.play().count("sword") == 1 && game.play().count("sword~1") == 1 && game.play().count("iron") == 4);
        CHECK(game.gear().worn("main hand") == "sword~1" && game.value("damage") == 22 && game.value("done") == 1);
        CHECK(game->value("worn main hand") == "Sword (Fine)" && game->value("item in main hand") == "sword");
        CHECK(game.refused([&] { (void)game.works().improve("sword~1"); }) == "You cannot make it any better yet");
        // Whatever makes the player better at it counts.
        game->say("set more to 100");
        CHECK(game.works().reachable("sword~1") == 3 && game.works().improve("sword~1") == "sword~3" && game.value("damage") == 26);
        game->say("set craft to 45");
        CHECK(game.works().reachable("sword~3") == 5 && game.works().improve("sword~3") == "sword~5" && game->value("worn main hand") == "Sword (Great +2)" && game.value("damage") == 30);
        // Armor has what it raises, and its own material.
        game->say("give 2 hide");
        game->say("equip mail");
        CHECK(game.value("armor") == 8 && game.works().improve("mail") == "mail~1" && game.value("armor") == 10 && game.value("health") == 95 && game.play().count("hide") == 0);
        CHECK(game.refused([&] { (void)game.works().improve("cup"); }) == "Nobody can improve this");
        CHECK(game.play().items().at("sword~5").text == "Use it to hit for 30" && game.play().items().at("sword~5").whenUsed == "equip sword~5");
        game->say("use item sword~5");
        CHECK(game.gear().worn("main hand").empty());
    });
    test("runes and tools go along", [] {
        Game game;
        game->say("give 1 sword");
        game->say("give 1 iron");
        game->say("give 1 dust");
        game->say("equip sword");
        game->say("carve edge");
        CHECK(game.value("damage") == 22);
        game->say("improve sword");
        CHECK(game.gear().level("sword~1", "edge") == 1 && game.value("damage") == 24);
        const ToolKind* tool = game->kernel.get<Tools>().carried("wood");
        CHECK(tool && tool->item == "sword" && game->kernel.get<Tools>().left("sword~1") == 30);
        game->kernel.get<Tools>().wear("sword");
        CHECK(game->kernel.get<Tools>().left("sword~1") == 29 && game.play().count("sword~1") == 1);
    });
    test("enchantments are learned from what has them, and then put on something else", [] {
        Game game;
        game->say("give 1 sword~0~flames:4");
        game->say("give 2 sword");
        game->say("give 1 gem");
        game->say("give 2 small gem");
        CHECK(game->failed.empty() && game.play().items().at("sword~0~flames:4").title == "Sword of flames");
        CHECK(game.refused([&] { (void)game.works().enchant("sword", {"flames"}, "gem"); }) == "You do not know this enchantment yet");
        game.works().unmake("sword~0~flames:4");
        CHECK(game.works().knows("flames") && game.play().count("sword~0~flames:4") == 0 && game.value("done") == 1);
        game->say("equip sword");
        CHECK(game.works().enchant("sword", {"flames"}, "gem") == "sword~0~flames:20~x10" && game.gear().worn("main hand") == "sword~0~flames:20~x10" && game.play().count("gem") == 0);
        CHECK(game.refused([&] { (void)game.works().enchant("sword~0~flames:20~x10", {"luck"}, "small gem"); }) == "There is an enchantment on it already");
        // A hit uses 1 of 10, because the skill halves the 2 that it needs.
        game->say("fight");
        game.click();
        CHECK(game.value("life", "enemy") == 1000 - 20 - 20 && game.works().charge("sword~0~flames:20~x10") == 9 && game.value("power") == 0);
        for (int i = 0; i < 9; ++i) game.click();
        CHECK(game.value("life", "enemy") == 1000 - 400 && game->value("charge of main hand") == "0");
        game.click();
        CHECK(game.value("life", "enemy") == 1000 - 420);
        game.works().recharge("sword~0~flames:20~x10", "small gem");
        CHECK(game->value("charge of main hand") == "3" && game.play().count("small gem") == 1);
        // Less skill and a smaller gem make a weaker one.
        game->say("set magic to 0");
        game->say("give 1 band");
        CHECK(game.works().enchant("band", {"life"}, "small gem") == "band~0~life:2");
        game->say("equip band~0~life:2");
        CHECK(game.value("health") == 102 && game.value("luck") == 1);
        CHECK(game.refused([&] { (void)game.works().improve("sword~0~flames:20~x10"); }) == "You cannot improve enchanted things yet");
        game->say("set craft to 60");
        game->say("give 1 iron");
        CHECK(game.works().improve("sword~0~flames:20~x10") == "sword~4~flames:20~x10" && game->value("charge of main hand") == "3" && game->value("worn main hand") == "Sword of flames (Great +1)");
    });
    test("taking something apart can do less when it has nothing new to teach", [] {
        Game game;
        game->say("give 2 sword~0~flames:4");
        game.works().unmake("sword~0~flames:4");
        game.works().unmake("sword~0~flames:4");
        CHECK(game.value("done") == 2); // the same again when the files say nothing else
        Game other("[value small]\n", "when unmade known = add 1 small\n");
        other->say("give 2 sword~0~flames:4");
        other->say("give 1 sword~0~flames:4~luck:2");
        other.works().unmake("sword~0~flames:4");
        CHECK(other.value("done") == 1 && other.value("small") == 0);
        other.works().unmake("sword~0~flames:4");
        other.works().unmake("sword~0~flames:4~luck:2"); // luck is known from the start
        CHECK(other.value("done") == 1 && other.value("small") == 2);
    });
    test("two on one thing, and saved games", [] {
        Game game;
        game->say("give 1 band");
        game->say("give 3 gem");
        CHECK(game.refused([&] { (void)game.works().enchant("band", {"life", "luck"}, "gem"); }) == "You cannot put this many on one thing");
        game->say("set magic to 200");
        CHECK(game.works().enchant("band", {"life", "luck"}, "gem") == "band~0~life:17~luck:10");
        game->say("equip band~0~life:17~luck:10");
        game->say("learn enchantment flames");
        game->say("give 1 sword");
        const std::string blade = game.works().enchant("sword", {"flames"}, "gem");
        game->say("equip " + blade);
        game->say("fight");
        game.click();
        const double left = game.works().charge(blade);
        CHECK(game.value("health") == 117 && game.value("luck") == 11 && left < 10 && left > 9);
        const SaveData saved = game->project().save();
        Game other;
        other->project().restore(saved);
        other->run(0.2);
        CHECK(other.value("health") == 117 && other.value("luck") == 11 && other.gear().worn("main hand") == blade && other.works().knows("flames") && std::abs(other.works().charge(blade) - left) < 0.01);
        CHECK(other.play().items().at("band~0~life:17~luck:10").title == "Band of life and luck");
        // The files change while it is played.
        other.files.write("game.txt", rules + "[value new]\n");
        other->run(2);
        CHECK(other.gear().worn("main hand") == blade && other.value("health") == 117 && other.play().items().at(blade).title == "Sword of flames");
    });
    test("the menus do all of it", [] {
        Game game;
        game->say("give 1 sword");
        game->say("give 1 iron");
        game->say("give 1 gem");
        game->say("give 1 band");
        game->say("improving");
        const MenuData* menu = game->kernel.get<Interface>().menu();
        CHECK(menu && menu->text == "The best that you can do now: Fine" && menu->choices.size() == 1 && menu->choices[0].text == "Sword   Fine   20 > 22 damage   Needs: 1 Iron");
        game.choose("Sword");
        CHECK(game.play().count("sword~1") == 1);
        game->kernel.get<Interface>().close();
        game->say("enchanting");
        game.choose("Enchant something");
        game.choose("Band");
        game.choose("life   life 10");
        game.choose("Gem (1)");
        CHECK(game.play().count("band~0~life:10") == 1);
    });
    test("mistakes in the files are named", [] {
        const auto wrong = [](const std::string& more, const std::string& problem) {
            try {
                Game game(more);
            } catch (const std::exception& error) {
                if (std::string(error.what()).find(problem) == std::string::npos) std::printf("%s\n", error.what());
                CHECK(std::string(error.what()).find(problem) != std::string::npos);
                return;
            }
            CHECK(false);
        };
        wrong("[improving x]\nslot = nose\nlevels = Fine 1\n", "There is no [slot nose]");
        wrong("[improving x]\nslot = body\nlevels = Fine 10, Better 5\n", "each higher than the one before");
        wrong("[improving x]\nslot = body\nlevels = Fine 10\nskill = cleverness\n", "should be a sum");
        wrong("[enchantment x]\nslot = body\n", "Say what it does");
        wrong("[enchantment x]\nslot = body\ngives = beauty\n", "There is no [value beauty]");
        wrong("[enchantment x]\nslot = body\nwhen hit = sing\n", "sing");
        wrong("[improves stone]\nneeds = 1 iron\n", "There is no [gear stone]");
        wrong("[recipe x]\nneeds = 1 sword~1~nothing:3\nmakes = 1 iron\n", "sword~1~nothing:3");
    });
    return failures == 0 ? 0 : 1;
}
