// Made by AI
#include "accursed/blocks/blocks.hpp"
#include "accursed/gameplay/gameplay.hpp"
#include "accursed/interface/interface.hpp"
#include "accursed/magic/magic.hpp"
#include "accursed/physics/physics.hpp"
#include "accursed/project/project.hpp"
#include "accursed/skills/skills.hpp"
#include "playing.hpp"

using namespace accursed;

namespace {

const std::string rules =
    "[value health]\nstart = 50\nmost = 100\n[value life]\nstart = 100\n[value mana]\nstart = 60\n[value frugal]\n[value strong]\n[value deep]\n[value power]\n[value casts]\n[item ash]\n"
    "[skill will]\nstart = 10\nfirst = 100\ngrowth = 1\n[skill fire]\nstart = 10\nfirst = 1000\n"
    "[pool mana]\nmost = 50\neach level = 1\nreturns = 10\npause = 1\nskill = will\nmore = deep\n"
    "[school fire]\nskill = fire\neach level = 0\npower = strong\nsaving = frugal\n"
    "[magic]\npower = power\nhelpers = 2\n"
    "[status burning]\nlasts = 2\nevery = 0.5\ndo = add -5 life to this\npace = 0.5\n"
    "[status quick]\nlasts = 1\npace = 2\nwhen starts = add 1 casts\nwhen ends = add 10 casts\n"
    "[spell fire bolt]\nschool = fire\ncosts = 20 mana\ndamage = 30\ngives = burning\nknown = yes\nwhen cast = add 1 casts\n"
    "[spell big fire]\nschool = fire\ncosts = 5 mana\nlevel = 50\nknown = yes\n"
    "[spell blood beam]\nschool = fire\ncosts = 10 health, 1 ash\nshape = beam\ndamage = 40\ndrains = 0.5\nwait = 5\n"
    "[spell howl]\nshape = self\nwhen = strong >= 1\nwhen not = Only for the strong\nwhen cast = add 100 casts\n"
    "[spell chain]\nschool = fire\nshape = beam\ndamage = 10\njumps = 3\n"
    "[spell wave]\nschool = fire\nshape = burst\nradius = 12\ndamage = 5\npushes = 6\n"
    "[spell cloud]\nschool = fire\nshape = touch\nradius = 12\ndamage = 4\nlasts = 2\nevery = 0.5\n"
    "[spell mend]\nshape = self\nheals = 20\ngives = quick\n"
    "[spell step]\nshape = self\nblinks = 6\n"
    "[spell call]\nshape = self\nsummons = wisp\nstays = 3\n";

// The player at the left, and creatures to the right of them. None of them moves by itself.
const std::string field = flatScene + "position = -4, 0\n"
                                      "[object rat]\nposition = 0, 0\ncontrols = npc\nmodel = npc/a\n"
                                      "[object cat]\nposition = 4, 0\ncontrols = npc\nmodel = npc/a\nweak to = fire\n"
                                      "[object owl]\nposition = 8, 0\ncontrols = npc\nmodel = npc/a\nresists = fire\n"
                                      "[object wisp]\nstarts = no\nbody = none\nmodel = npc/a\nfriendly = yes\nhelps = add -7 life to this\nhelper every = 0.5\n";

const std::string smallModel = "[part body]\nsize = 0.8, 0.9, 0.8\nposition = 0, 0.45, 0\n";

struct Casting : Playing {
    explicit Casting(const std::filesystem::path& folder) : Playing(folder) {
        run(0.5);
        pointAt(at("rat"));
    }
    Magic& magic() { return kernel.get<Magic>(); }
    // By looking for the pixel where it is.
    void pointAt(const Vec3& place) {
        auto& rendering = kernel.get<Rendering>();
        const Sight zero = rendering.sightAt(0, 0), one = rendering.sightAt(100, 100);
        kernel.get<Input>().setPointer({(place.x - zero.from.x) / (one.from.x - zero.from.x) * 100, (place.y - zero.from.y) / (one.from.y - zero.from.y) * 100});
    }
    double life(const std::string& object) { return kernel.get<Gameplay>().value("life", object); }
    double number(const std::string& name) { return std::stod(value(name)); }
};

} // namespace

int main() {
    const std::string usual = rules;

    test("a pool fills by itself, holds more with its skill, and trains it", [&] {
        TestFolder game;
        game.write("game.txt", usual).write("models/npc/a.txt", smallModel).write("scenes/a.txt", field);
        Casting playing(game.folder);
        CHECK(playing.value("most mana") == "60" && playing.value("mana") == "60");
        playing.say("add -20 mana");
        CHECK(playing.value("progress of will") == "20");
        playing.run(0.8);
        CHECK(playing.value("mana") == "40"); // it waits first
        playing.run(1.2);
        CHECK(playing.number("mana") > 48 && playing.number("mana") < 54);
        playing.say("train 480 will; add 30 deep");
        CHECK(playing.kernel.get<Skills>().level("will") == 15 && playing.value("most mana") == "95");
        playing.run(8);
        CHECK(playing.value("mana") == "95");
        playing.say("add -30 deep");
        playing.run(0.1);
        CHECK(playing.value("mana") == "65");
    });

    test("a bolt flies, costs mana, hurts what it hits and leaves something behind", [&] {
        TestFolder game;
        game.write("game.txt", usual).write("models/npc/a.txt", smallModel).write("scenes/a.txt", field);
        Casting playing(game.folder);
        CHECK(playing.say("cast fire bolt") && playing.value("mana") == "40" && playing.magic().flying() == 1 && playing.value("casts") == "1");
        CHECK(playing.life("rat") == 100);
        playing.run(0.4);
        CHECK(playing.magic().flying() == 0 && playing.life("rat") == 70 && playing.magic().has("burning", "rat") && playing.life("cat") == 100);
        playing.run(3);
        CHECK(playing.life("rat") <= 55 && playing.life("rat") >= 50 && !playing.magic().has("burning", "rat"));
        playing.say("add 100 strong; add 50 frugal; add 100 mana; add -40 life to rat");
        playing.run(0.1);
        CHECK(playing.value("mana") == "60");
        playing.say("cast fire bolt");
        CHECK(playing.value("mana") == "50" && playing.value("power") == "2");
        playing.run(0.5);
        CHECK(playing.life("rat") <= 0);
        // Not enough, or not good enough yet.
        playing.run(5);
        playing.say("cast big fire");
        CHECK(playing.kernel.get<Interface>().said().find("50") != std::string::npos);
        playing.say("add -100 mana; cast fire bolt");
        CHECK(playing.magic().flying() == 0 && playing.value("casts") == "2");
        CHECK(!playing.say("cast nothing at all"));
    });

    test("a beam can cost health and items, gives health back, and rests", [&] {
        TestFolder game;
        game.write("game.txt", usual).write("models/npc/a.txt", smallModel).write("scenes/a.txt", field);
        Casting playing(game.folder);
        playing.say("cast blood beam");
        CHECK(playing.life("rat") == 100);
        playing.say("give 2 ash; cast blood beam; cast blood beam");
        CHECK(playing.life("rat") == 60 && playing.value("ash") == "1" && playing.value("health") == "60");
        playing.run(5.1);
        playing.say("cast blood beam");
        CHECK(playing.life("rat") == 20);
        playing.run(5.1);
        playing.say("add -60 health; give 1 ash; cast blood beam"); // it would be the last health
        CHECK(playing.value("health") == "10" && playing.life("rat") == 20);
    });

    test("spells do not hit friendly ones, until those come after the player", [&] {
        TestFolder game;
        std::string calm = field;
        const std::string rat = "[object rat]\n";
        calm.insert(calm.find(rat) + rat.size(), "friendly = yes\nchases = 0.1\nchases when = strong >= 1\nspeed = 0\n");
        game.write("game.txt", usual).write("models/npc/a.txt", smallModel).write("scenes/a.txt", calm);
        Casting playing(game.folder);
        playing.say("give 2 ash; cast blood beam");
        CHECK(playing.life("rat") == 100);
        playing.run(5.1);
        playing.say("add 1 strong; cast blood beam");
        CHECK(playing.life("rat") < 100);
    });

    test("some spells have a condition", [&] {
        TestFolder files;
        files.write("game.txt", usual).write("models/npc/a.txt", smallModel).write("scenes/a.txt", field);
        Casting game(files.folder);
        const auto casts = [&] { return game.kernel.get<Commands>().read("casts", {}).value_or("?"); };
        (void)game.say("learn howl; cast howl");
        game.run(0.2);
        CHECK(casts() == "0");
        CHECK(game.say("add 1 strong"));
        (void)game.say("learn howl; cast howl");
        game.run(0.2);
        CHECK(casts() == "100");
    });
    test("schools are strong and weak against creatures, and spells reach many", [&] {
        TestFolder game;
        game.write("game.txt", usual).write("models/npc/a.txt", smallModel).write("scenes/a.txt", field);
        Casting playing(game.folder);
        playing.say("cast chain");
        CHECK(playing.life("rat") == 90 && playing.life("cat") == 85 && playing.life("owl") == 95);
        const double before = playing.at("rat").x;
        playing.say("cast wave");
        CHECK(playing.life("rat") == 85 && playing.life("cat") == 77.5 && playing.life("owl") == 92.5);
        playing.run(0.1);
        CHECK(playing.at("rat").x > before);
        playing.say("cast cloud");
        const double now = playing.life("rat");
        playing.run(2.2);
        CHECK(now - playing.life("rat") >= 12 && playing.magic().flying() == 0);
    });

    test("spells can be critical, and go through what a creature resists", [&] {
        TestFolder game;
        std::string more = usual;
        more.replace(more.find("[magic]\n"), 8, "[value sharp]\n[value keen]\n[value through]\n[magic]\ncritical chance = sharp\ncritical damage = keen\npierces = through\n");
        game.write("game.txt", more).write("models/npc/a.txt", smallModel).write("scenes/a.txt", field);
        Casting playing(game.folder);
        playing.say("cast chain");
        CHECK(playing.life("rat") == 90 && playing.life("cat") == 85 && playing.life("owl") == 95);
        playing.say("add 50 through; cast chain");
        CHECK(playing.life("rat") == 80 && playing.life("cat") == 70 && playing.life("owl") == 87.5);
        playing.say("add 100 through; add 100 sharp; add 100 keen; cast chain"); // no more than all of it
        CHECK(playing.life("rat") == 60 && playing.life("cat") == 40 && playing.life("owl") == 67.5);
    });
    test("spells on the player heal, change their pace and bring them somewhere", [&] {
        TestFolder game;
        game.write("game.txt", usual).write("models/npc/a.txt", smallModel).write("scenes/a.txt", field);
        Casting playing(game.folder);
        const auto walked = [&] {
            const double from = playing.at("hero").x;
            playing.key("left", true);
            playing.run(0.3);
            playing.key("left", false);
            playing.run(0.3);
            return from - playing.at("hero").x;
        };
        const double slow = walked();
        playing.say("cast mend");
        CHECK(playing.value("health") == "70" && playing.value("casts") == "1" && playing.value("status quick") == "yes");
        CHECK(walked() > slow * 1.7);
        playing.run(1);
        CHECK(playing.value("casts") == "11" && playing.value("status quick") == "no");
        CHECK(std::abs(walked() - slow) < 0.2);
        const Vec3 from = playing.at("hero");
        playing.say("mark");
        playing.pointAt({from.x + 20, from.y + 4, 0});
        playing.say("cast step");
        CHECK(playing.at("hero").x - from.x > 5 && playing.at("hero").x - from.x < 6.5);
        playing.say("recall");
        CHECK(std::abs(playing.at("hero").x - from.x) < 0.1);
    });

    test("helpers come, fight and leave", [&] {
        TestFolder game;
        game.write("game.txt", usual).write("models/npc/a.txt", smallModel).write("scenes/a.txt", field);
        Casting playing(game.folder);
        playing.say("cast call; cast call; cast call");
        CHECK(playing.magic().helpers() == 2);
        playing.run(2.5);
        CHECK(playing.life("rat") < 100);
        const SaveData saved = playing.project().save();
        playing.run(1);
        CHECK(playing.magic().helpers() == 0);
        playing.project().restore(saved);
        playing.run(0.1);
        CHECK(playing.magic().helpers() == 2);
        playing.run(1);
        CHECK(playing.magic().helpers() == 0);
    });

    test("players learn spells and make their own out of runes", [&] {
        TestFolder game;
        game.write("game.txt", usual + "[rune fast]\npart = form\nshape = beam\ncosts = 5 mana\nknown = yes\n[rune heat]\npart = act\ndamage = 10\nschool = fire\ncosts = 5 mana\nknown = yes\n[rune more]\npart = change\nstronger = 2\ncosts times = 2\n")
            .write("models/npc/a.txt", smallModel).write("scenes/a.txt", field);
        Casting playing(game.folder);
        auto& interface_ = playing.kernel.get<Interface>();
        CHECK(!playing.magic().knows("chain") && playing.magic().known().size() == 2);
        playing.say("learn chain; forget spell chain");
        CHECK(!playing.magic().knows("chain") && playing.magic().ready() != "chain");
        playing.say("learn chain; learn more");
        CHECK(playing.magic().knows("chain") && playing.magic().ready() == "chain" && playing.value("knows more") == "yes");
        CHECK(!playing.magic().make("Zap", {"fast"}) && !playing.magic().make("Zap", {"heat"}) && !playing.magic().make("chain", {"fast", "heat"}));
        CHECK(!playing.magic().make("Zap", {"fast", "heat", "heat", "heat", "heat"})); // three of a sort at most
        CHECK(playing.magic().make("Zap", {"fast", "heat", "more"}) && playing.magic().ready() == "Zap");
        playing.say("cast");
        CHECK(playing.life("rat") == 80 && playing.value("mana") == "40");
        playing.say("next spell");
        CHECK(playing.magic().ready() == "chain");
        // The same in the menu.
        playing.say("make spell");
        CHECK(interface_.menu() && interface_.menu()->choices.size() == 5);
        for (const int category : {0, 1}) {
            interface_.move(category); // from the one before
            interface_.choose(); // the category
            interface_.choose(); // the first rune in it
            CHECK(interface_.back());
        }
        CHECK(interface_.menu() && !interface_.menu()->choices.back().dim);
        interface_.move(-2); // from the second line back to the last one
        interface_.choose();
        CHECK(!interface_.menu() && playing.magic().known().size() == 5);
        const SaveData saved = playing.project().save();
        playing.say("forget spell Zap");
        CHECK(playing.magic().known().size() == 4);
        playing.project().restore(saved);
        playing.run(0.1);
        CHECK(playing.magic().known().size() == 5 && playing.magic().knows("Zap") && playing.magic().knows("chain"));
        playing.say("spells");
        CHECK(interface_.menu() && interface_.menu()->choices.size() == 3);
    });

    test("spells dig and change blocks, and ore gives more with luck but only once", [&] {
        TestFolder game;
        game.write("game.txt", "[value luck]\n[value found]\n[value health]\n[value life]\n[item gem]\n[item stone]\n"
                               "[block stone]\nitem = stone\n[block ore]\nitem = gem\nbonus = luck\nwhen found = add 1 found\n[block ice]\n"
                               "[spell drill]\nshape = touch\nreach = 8\ndigs = 2\n[spell freeze]\nshape = touch\nreach = 8\nradius = 2\nchanges = stone > ice, ore > nothing\n")
            .write("scenes/a.txt", "environment = 3D\n[landscape]\nhills = 0\ndepth = 8\nsurface = stone\nunder = stone\ndeep = stone\n[object hero]\ncontrols = player\nposition = 0, 0, 0\n");
        Playing playing(game.folder);
        playing.run(0.5);
        playing.kernel.get<Input>().setPointer({160, 170});
        playing.say("cast drill");
        CHECK(std::stoi(playing.value("stone")) >= 4);
        const BlockPlace at = blockAt(playing.at("hero"));
        const auto grid = [&] { return playing.kernel.get<Blocks>().find("a"); };
        const auto put = [&](const std::string& block, int x) {
            playing.say("set block " + block + " at " + std::to_string(at.x + x) + ", " + std::to_string(at.y) + ", " + std::to_string(at.z + 3));
            return BlockPlace{at.x + x, at.y, at.z + 3};
        };
        CHECK(playing.project().digUp(put("ore", 0)) && playing.value("gem") == "1" && playing.value("found") == "1");
        CHECK(!playing.project().digUp({at.x, at.y, at.z + 3})); // nothing there now
        playing.say("add 3 luck");
        for (int i = 0; i < 60; ++i) (void)playing.project().digUp(put("ore", 0));
        const int gems = std::stoi(playing.value("gem")) - 1;
        CHECK(gems > 60 + 50 && gems < 60 + 130 && std::stoi(playing.value("found")) == gems + 1); // about 1.2 more each
        playing.kernel.get<Input>().setPointer({160, 170});
        playing.say("cast freeze");
        int ice = 0;
        for (int x = -10; x <= 10; ++x) {
            for (int y = -8; y <= 4; ++y) {
                for (int z = -10; z <= 10; ++z) ice += grid()->at({at.x + x, at.y + y, at.z + z}) == *grid()->kinds().find("ice");
            }
        }
        CHECK(ice > 3);
    });

    test("ore that a player puts back gives nothing new", [&] {
        TestFolder game;
        game.write("game.txt", "[value luck]\nstart = 50\n[value found]\n[item gem]\n[block stone]\n[block ore]\nitem = gem\nbonus = luck\nwhen found = add 1 found\n")
            .write("scenes/a.txt", "environment = 3D\n[landscape]\nhills = 0\ndepth = 8\nsurface = stone\nunder = stone\ndeep = stone\n[object hero]\ncontrols = player\nposition = 0, 0, 0\n");
        Playing playing(game.folder);
        playing.run(0.5);
        playing.say("give 1 gem; build with ore");
        playing.kernel.get<Input>().setPointer({160, 170});
        playing.press("mouse right");
        CHECK(playing.value("gem") == "0");
        const SaveData saved = playing.project().save();
        playing.press("mouse left");
        CHECK(playing.value("gem") == "1" && playing.value("found") == "0");
        playing.project().restore(saved);
        playing.run(0.1);
        playing.press("mouse left");
        CHECK(playing.value("gem") == "1" && playing.value("found") == "0");
    });

    test("mistakes in magic say where they are", [] {
        TestFolder game;
        game.write("scenes/a.txt", flatScene);
        for (const auto& [text, problem] : {std::pair<std::string, std::string>{"[spell a]\nshape = round\n", "'shape' should be"}, {"[spell a]\ncosts = 5 gold\n", "no value or item named 'gold'"}, {"[spell a]\nschool = b\n", "no [school b]"},
                                            {"[spell a]\ngives = b\n", "no [status b]"}, {"[spell a]\ndamage = 5\n", "[value life]"}, {"[spell a]\nsummons = b\n", "no [object b]"}, {"[pool a]\n", "[value a]"}, {"[rune a]\n", "'part' should be"},
                                            {"[spell a]\nwhen cast = dance\n", "dance"}, {"[status a]\npace = 50\n", "from 0 to 10"}, {"[magic]\nhelpers = many\n", "'helpers' should be"}, {"[value a]\n[ability a]\nkey = q\ndo = cast b\n", "no [spell b]"}}) {
            game.write("game.txt", text);
            CHECK_FAILS(checkGame(game.folder), problem);
        }
    });

    test("a grimoire holds scrolls, which are stronger than a spell by hand and burn without one", [] {
        TestFolder game;
        std::string more = rules;
        more.replace(more.find("[magic]\n"), 8, "[value room]\n[item paper]\n[item storm scroll]\n[magic]\npages = room\nbook power = 100\nwriting = 2 paper\n");
        game.write("game.txt", more + "[spell storm]\nschool = fire\nby = book\nscroll = storm scroll\nshape = beam\nlevel = 90\ncosts = 10 mana\ndamage = 15\n"
                                     "[spell flames]\nschool = fire\nshape = beam\ncosts = 2 mana\ndamage = 3\nstreams = 1\nstream every = 0.2\n"
                                     "[rune ray]\npart = form\nshape = beam\nknown = yes\n[rune hurt]\npart = act\ndamage = 10\ncosts = 3 mana\nknown = yes\n")
            .write("scenes/a.txt", field).write("models/npc/a.txt", smallModel);
        Casting playing(game.folder);
        auto& magic = playing.magic();
        // Not by hand, and not without a book.
        CHECK(!magic.cast("storm"));
        playing.say("give 3 storm scroll; cast page");
        playing.run(0.2);
        CHECK(playing.life("rat") == 100);
        // Burned: twice as strong, and no mana.
        const double mana = playing.number("mana");
        playing.say("read scroll storm");
        playing.run(0.1);
        CHECK(playing.project().paused());
        playing.press("down");
        playing.press("enter");
        playing.run(0.3);
        CHECK(playing.life("rat") == 70 && playing.number("mana") >= mana && playing.value("storm scroll") == "2");
        // In the book it stays, and costs mana.
        playing.say("set room to 1; read scroll storm");
        playing.run(0.1);
        playing.press("enter");
        playing.run(0.2);
        CHECK(playing.value("storm scroll") == "1" && playing.value("page") == "Storm" && playing.value("scrolls in grimoire") == "1");
        for (int i = 0; i < 2; ++i) {
            playing.say("cast page");
            playing.run(0.2);
        }
        CHECK(playing.life("rat") == 10 && playing.number("mana") < mana - 15 && playing.value("storm scroll") == "1");
        // One of the player's own is written on paper.
        CHECK(!magic.make("Zap", {"ray", "hurt"}));
        playing.say("give 5 paper; set room to 2");
        CHECK(magic.make("Zap", {"ray", "hurt"}) && playing.value("paper") == "3" && playing.value("page") == "Zap" && !magic.cast("Zap"));
        playing.say("next page");
        CHECK(playing.value("page") == "Storm");
        playing.say("next page");
        const SaveData saved = playing.project().save();
        playing.say("forget spell Zap");
        CHECK(playing.value("scrolls in grimoire") == "1");
        playing.project().restore(saved);
        playing.run(0.2);
        CHECK(playing.value("scrolls in grimoire") == "2" && playing.value("page") == "Zap");
        playing.say("set room to 0");
        CHECK(playing.value("page") == "None");
        // A stream goes on by itself until its time is over, or until the same spell again.
        playing.say("learn flames; set mana to 50; set life to 100 for rat");
        playing.pointAt(playing.at("cat"));
        playing.kernel.get<Gameplay>().setValue("life", 100, "rat");
        CHECK(magic.cast("flames"));
        playing.run(2);
        const double burnt = 100 - playing.life("rat");
        CHECK(burnt >= 12 && burnt <= 18);
        CHECK(magic.cast("flames"));
        playing.run(0.3);
        CHECK(!magic.cast("flames"));
        const double then = playing.life("rat");
        playing.run(1);
        CHECK(playing.life("rat") == then);
    });

    test("each hand has a spell of its own, some take both, and the same in both can be stronger", [] {
        TestFolder game;
        std::string more = rules;
        more.replace(more.find("[magic]\n"), 8, "[value room]\n[value dual]\n[value enhanced]\n[value together]\n[item big scroll]\n[magic]\npages = room\nboth hands = together\ndual power = dual\nenhanced power = enhanced\n");
        game.write("game.txt", more + "[spell needle]\nschool = fire\nshape = beam\ncosts = 2 mana\ndamage = 2\nknown = yes\n"
                                     "[spell pin]\nschool = fire\nshape = beam\ncosts = 1 mana\ndamage = 3\nknown = yes\n"
                                     "[spell wide]\nschool = fire\nshape = beam\nhands = 2\ncosts = 4 mana\ndamage = 10\nknown = yes\n"
                                     "[spell big]\nschool = fire\nshape = beam\nhands = 2\nby = book\nscroll = big scroll\ncosts = 4 mana\ndamage = 20\n")
            .write("scenes/a.txt", field).write("models/npc/a.txt", smallModel);
        Casting playing(game.folder);
        auto& magic = playing.magic();
        const auto hurt = [&](const std::string& commands) {
            playing.kernel.get<Gameplay>().setValue("life", 100, "rat");
            playing.kernel.get<Gameplay>().setValue("mana", 50);
            playing.say(commands);
            playing.run(0.2);
            return 100 - playing.life("rat");
        };
        playing.pointAt(playing.at("rat"));
        playing.say("ready needle; ready off hand pin");
        CHECK(magic.inHand(true) == "needle" && magic.inHand(false) == "pin" && playing.value("off spell") == "Pin");
        const double needle = hurt("cast"), pin = hurt("cast off hand");
        CHECK(needle > 0 && std::abs(pin - needle * 1.5) < 0.01);
        // Both at once is something to learn.
        CHECK(hurt("cast both") == 0);
        playing.say("set together to 1");
        CHECK(std::abs(hurt("cast both") - needle - pin) < 0.01);
        // The same in both: two of them, until it can be one that is stronger.
        playing.say("ready off hand needle");
        CHECK(std::abs(hurt("cast both") - 2 * needle) < 0.01);
        playing.say("set dual to 150; set enhanced to 400");
        CHECK(std::abs(hurt("cast both") - 2.5 * needle) < 0.01);
        playing.say("set room to 2");
        CHECK(std::abs(hurt("cast both") - 5 * needle) < 0.01);
        // One for both hands takes the place of the others, and goes away for them.
        playing.say("ready wide");
        CHECK(magic.inHand(true) == "wide" && magic.inHand(false) == "wide" && std::abs(hurt("cast off hand") - 5 * needle) < 0.01);
        playing.say("ready off hand pin");
        CHECK(magic.inHand(true).empty() && magic.inHand(false) == "pin");
        playing.say("ready needle");
        const SaveData saved = playing.project().save();
        playing.say("ready off hand");
        CHECK(magic.inHand(false).empty());
        playing.project().restore(saved);
        playing.run(0.1);
        CHECK(magic.inHand(true) == "needle" && magic.inHand(false) == "pin");
        // Hands and a book: it is in both hands while its page is open.
        playing.say("give 1 big scroll; read scroll big");
        playing.run(0.1);
        playing.press("enter");
        playing.run(0.2);
        CHECK(magic.onPage() == "big" && magic.inHand(true) == "big" && magic.inHand(false) == "big");
        CHECK(std::abs(hurt("cast") - 10 * needle) < 0.01);
        CHECK(magic.lookOf("big").school == "fire" && magic.lookOf("nothing").spell.empty());
    });

    return failures == 0 ? 0 : 1;
}
