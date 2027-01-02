// Made by AI
// Players choose one of the races that villagers have, and what happens to them goes on top of it.

#include <algorithm>
#include <map>
#include <set>

#include "accursed/gameplay/gameplay.hpp"
#include "accursed/interface/interface.hpp"
#include "accursed/looks/looks.hpp"
#include "accursed/outfits/outfits.hpp"
#include "accursed/people/people.hpp"
#include "accursed/races/races.hpp"
#include "playing.hpp"

using namespace accursed;

namespace {

const std::string looks = "[looks]\nstarts open = no\n[look skin]\nreplaces = #D8A47F\nusual = Tan\ncolors = Red #A03030, Pale #F0E0D0\n[look ears]\nchoice 1 = Plain\nchoice 2 = Pointed: hat\nchoice 3 = Horns: hat\n[look eyes]\nchoice 1 = Blue\nchoice 2 = Red: hat\n[look hair]\nchoice 1 = Short\nchoice 2 = Long: hat\n";
const std::string races =
    "[value bitten]\n[value armor]\n[value most health]\nstart = 100\n[value begun]\n[value ended]\n[attribute armor]\ntitle = Armor\n[attribute most health]\ntitle = Most health\n"
    "[race human]\ntitle = Human\nplayers = yes\nshare = 3\n[race elf]\ntitle = Elf\nplayers = yes\nshare = 3\nwears = ears: Pointed; hair: Long\nmarks = ears\ngives = 5 armor, -10 most health\nwhen chosen = add 1 begun\nwhen left = add 1 ended\n"
    "[race horned]\ntitle = Horned\nplayers = yes\nshare = 5\nsince version = 2\nwears = skin: Red; ears: Horns\nmarks = skin, ears\ngives = 2 armor\n"
    "[race vampire]\ntitle = Vampire\nshare = 0\nvillages = 1\nlayer = yes\nlayer since version = 2\nplayers when = bitten >= 1\nwears = skin: Pale; eyes: Red; ears: Pointed\nmarks = skin, eyes\ngives = 10 most health\n"
    "[blend elf vampire]\ntitle = Night elf\ntext = Quiet\ngives = 7 armor\nsays = We were here first\n";
const std::string scene = "environment = 3D\n[landscape]\nsurface = stone\nhills = 0\ncaves = no\ndepth = 40\n[structures all]\npool = oaks\nevery = 200\nchance = 1\n[object hero]\ncontrols = player\nmodel = hero\nposition = 1, 0, 0\n[object villager]\ncontrols = npc\nmodel = hero\nstarts = no\nwhen used = meet\n";
const std::string village =
    "[block stone]\n[block wall]\n[block planks]\n[block step]\n[block tilt]\n[block door]\n[block bed]\n[block gravel]\n[room home]\nfurniture = bed, bed\n[building house]\nwalls = wall\nfloor = planks\nstairs = step\nroof stairs = tilt\ndoor = door\nthemes = home\n"
    "[village oaks]\nhouses = house\nroad = gravel\nmany = 6\nstreets = 2\ncalled = Oak\nafter = -ford\n[people]\nobjects = villager\nlive in = oaks\nbeds = bed\nleast = 8\nmost = 12\nwomen = Ada, Mara\nmen = Tom, Bran\nfamilies = Reed\nsame race = 0\nstyle from = 0\n";

TestFolder& write(TestFolder& files, const std::string& more = races, int version = 2) {
    std::string land = scene;
    land.insert(land.find("surface"), "version = " + std::to_string(version) + "\n");
    return files.write("game.txt", "start = a\n" + village + looks + more).write("scenes/a.txt", land).write("models/hero.txt", "[part head]\nsize = 0.5, 1.8, 0.5\ncolor = #D8A47F\n").write("models/hat.txt", "[part head]\n[part hat]\nposition = 0, 1.2, 0\nattached to = head\n");
}
double value(Playing& game, const std::string& name) { return game.kernel.get<Gameplay>().value(name); }

} // namespace

int main() {
    test("a player gets what the race gives, and gives it back with another one", [] {
        TestFolder files;
        write(files);
        Playing game(files.folder);
        Races& own = game.kernel.get<Races>();
        Looks& look = game.kernel.get<Looks>();
        game.run(0.5);
        CHECK(own.race() == "human" && value(game, "armor") == 0);
        look.choose("hair=Long");
        own.choose("elf");
        game.run(0.5);
        CHECK(value(game, "armor") == 5 && value(game, "most health") == 90 && value(game, "begun") == 1 && look.chosen() == "ears=Pointed;hair=Long");
        game.kernel.get<Gameplay>().setValue("armor", 8);
        own.choose("horned");
        game.run(0.5);
        CHECK(value(game, "armor") == 5 && value(game, "most health") == 100 && value(game, "ended") == 1);
        CHECK(look.chosen() == "skin=Red;ears=Horns;hair=Long" && own.title() == "Horned");
    });

    test("what happens to a player goes on top of the race, and both together have something of their own", [] {
        TestFolder files;
        write(files);
        Playing game(files.folder);
        Races& own = game.kernel.get<Races>();
        Looks& look = game.kernel.get<Looks>();
        own.choose("elf");
        game.kernel.get<Gameplay>().setValue("bitten", 1);
        game.run(0.6);
        CHECK(own.layers() == std::vector<std::string>{"vampire"} && own.title() == "Night elf");
        CHECK(value(game, "armor") == 12 && value(game, "most health") == 100);
        CHECK(look.chosen() == "ears=Pointed" && look.shown() == "skin=Pale;ears=Pointed;eyes=Red");
        own.choose("horned");
        game.run(0.6);
        // Red skin is what makes them who they are.
        CHECK(value(game, "armor") == 2 && look.shown() == "skin=Red;ears=Horns;eyes=Red" && own.title() == "Horned, Vampire");
        game.kernel.get<Gameplay>().setValue("bitten", 0);
        game.run(0.6);
        CHECK(own.layers().empty() && value(game, "most health") == 100 && look.shown() == "skin=Red;ears=Horns");
    });

    test("the race is saved with the world, and nothing is given twice", [] {
        TestFolder files;
        write(files);
        SaveData kept;
        {
            Playing game(files.folder);
            game.kernel.get<Races>().choose("elf");
            game.kernel.get<Gameplay>().setValue("bitten", 1);
            game.run(0.6);
            for (const GamePart* part : game.kernel.get<GameParts>().all()) part->save(kept);
        }
        Playing game(files.folder);
        for (GamePart* part : game.kernel.get<GameParts>().all()) part->restore(kept);
        game.run(0.6);
        CHECK(game.kernel.get<Races>().race() == "elf" && value(game, "armor") == 12 && value(game, "begun") == 1);
    });

    test("the character menu has a page for the race", [] {
        TestFolder files;
        write(files);
        Playing game(files.folder);
        game.run(0.3);
        game.kernel.get<Looks>().open();
        Interface& interface = game.kernel.get<Interface>();
        CHECK(interface.menu() && interface.menu()->tabs.front() == "Race" && interface.menu()->choices.front().text == "Race");
        interface.menu()->choices.front().turned(1);
        game.run(0.6);
        CHECK(game.kernel.get<Races>().race() == "elf" && value(game, "armor") == 0); // not yet
        interface.closeAll();
        game.run(0.6);
        CHECK(value(game, "armor") == 5 && value(game, "begun") == 1);
    });

    test("villagers have a layer over their race too, but not in older land", [] {
        for (const int version : {1, 2}) {
            TestFolder files;
            write(files, races, version);
            Playing game(files.folder);
            game.run(3);
            std::set<std::string> kins;
            for (const auto& [object, person] : game.kernel.get<People>().here()) {
                CHECK(person.race == "vampire" && person.kin.empty() == (version == 1));
                kins.insert(person.kin);
                const bool horned = person.kin == "horned";
                CHECK((person.shown.find("skin=Red") != std::string::npos) == horned && (person.shown.find("ears=Horns") != std::string::npos) == horned);
                CHECK((person.shown.find("skin=Pale") != std::string::npos) == !horned && person.shown.find("eyes=Red") != std::string::npos);
            }
            CHECK(version == 1 ? kins.size() == 1 : kins.size() >= 2);
        }
    });

    test("a race that is new is not in older land", [] {
        std::string without = races;
        without.replace(without.find("villages = 1\n"), 13, "");
        for (const int version : {1, 2}) {
            TestFolder files;
            write(files, without, version);
            Playing game(files.folder);
            game.run(3);
            std::set<std::string> all;
            for (const auto& [object, person] : game.kernel.get<People>().here()) all.insert(person.race);
            CHECK(!all.empty() && all.contains("horned") == (version == 2));
        }
    });

    test("creatures can have a race too, and get what it adds only once", [] {
        TestFolder files;
        std::string land = scene + "[object ghoul]\ncontrols = npc\nmodel = hero\nstarts = no\nvalues = 30 life\nraces = yes\nlooks = skin: Pale; eyes: Red\n";
        std::string rules = races + "[value life]\n";
        rules.insert(rules.find("wears = skin: Red"), "creatures = 12 life\n");
        write(files, rules).write("scenes/a.txt", land);
        Playing game(files.folder);
        int horned = 0, others = 0;
        for (int i = 0; i < 24; ++i) {
            const Vec3 at{static_cast<double>(i), 1, 4};
            const ObjectId id = game.project().make("ghoul", &at);
            game.run(0.05);
            const std::string seen = game.kernel.get<Outfits>().of(id);
            const bool has = seen.find("ears=Horns") != std::string::npos;
            CHECK(has == (seen.find("skin=Red") != std::string::npos) && seen.find("eyes=Red") != std::string::npos);
            for (const auto& one : game.project().objects()) {
                if (one.id == id) CHECK(game.kernel.get<Gameplay>().value("life", one.name) == (has ? 42 : 30));
            }
            ++(has ? horned : others);
        }
        CHECK(horned > 2 && others > 2);
    });

    test("mistakes in races are found", [] {
        for (const std::string bad : {"[blend elf nobody]\n", "[race a]\nplayers = yes\ngives = 3 nothing\n", "[race a]\nmarks = skin\n", "[race a]\nlayer = yes\nplayers = yes\n", "[race a]\nplayers when = bitten >= 1\n", "[race a]\nwears = skin: Green\n", "[race a]\nplayers = yes\nwhen chosen = dance\n"}) {
            TestFolder files;
            write(files, races + bad);
            bool found = false;
            try {
                Playing game(files.folder);
            } catch (const std::exception&) {
                found = true;
            }
            CHECK(found);
        }
    });

    return failures == 0 ? 0 : 1;
}
