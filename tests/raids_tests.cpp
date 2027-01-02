// Made by AI
// Totems in the middle of villages, who takes them, and the raids that this begins.

#include <algorithm>
#include <chrono>
#include <cmath>
#include <thread>

#include "accursed/blocks/blocks.hpp"
#include "accursed/commands/commands.hpp"
#include "accursed/day/day.hpp"
#include "accursed/factions/factions.hpp"
#include "accursed/gameplay/gameplay.hpp"
#include "accursed/people/people.hpp"
#include "accursed/project/project.hpp"
#include "accursed/raids/raids.hpp"
#include "playing.hpp"

using namespace accursed;

namespace {

const std::string town =
    "start = a\n[value life]\nleast = 0\nwhen least = disappear\n[value news]\n[value won]\n[value lost]\n[value waves]\n"
    "[block stone]\n[block wall]\n[block planks]\n[block step]\n[block tilt]\n[block door]\n[block bed]\n[block gravel]\n[block well]\n[block totem]\n[block red totem]\n"
    "[room home]\nfurniture = bed, bed\n[building house]\nwalls = wall\nfloor = planks\nstairs = step\nroof stairs = tilt\ndoor = door\nthemes = home\n"
    "[village oaks]\nhouses = house\nroad = gravel\nmany = 4\nmiddle = well\nlater middle = heart\nlater since version = 3\n"
    "[people]\nobjects = villager\nlive in = oaks\nbeds = bed\nleast = 4\nmost = 4\nwomen = Ada\nmen = Tom\nfamilies = Reed\n[day]\nstarts = 12\n[job baker]\n"
    "[faction night]\ntitle = The night\nmembers = biter\nsees = 1\nattacks = day\n[faction day]\ntitle = The day\npeople = yes\nattacks = night\n[factions]\nhits people = no\n";
const std::string raids =
    "[raids]\nvillages = oaks\ntotem = totem\nplayers = day\nreach = 6\ntakes = 2\ncomes from = 14\nmany = 2\nwaves = 2\nevery = 100\nlasts = 60\nkeeps = 2\nkeeps every = 1\n"
    "when coming = add 1 news\nwhen taken = add 10 news\nwhen wave = add 1 waves\nwhen saved = add 1 won\nwhen claimed = add 100 won\nwhen lost = add 1 lost\nwhen driven off = add 10 won\n"
    "[raid night]\ntotem = red totem\ncreatures = biter\ncomes = 1\n";

struct Game {
    explicit Game(int version = 3, const std::string& more = raids, const std::string& at = "20, 1, 20") {
        files.write("game.txt", town + more)
            .write("scenes/a.txt", "environment = 3D\n[landscape]\nsurface = stone\nhills = 0\ncaves = no\nversion = " + std::to_string(version) + "\ndepth = 20\n[structures all]\npool = oaks\nevery = 400\nchance = 1\n[object hero]\ncontrols = player\nmodel = hero\nposition = " + at +
                                       "\n[object villager]\nvalues = 10 life\nstarts = no\nmodel = hero\ncontrols = npc\n[object biter]\nvalues = 10 life\nstarts = no\nmodel = hero\ncontrols = npc\nspeed = 9\n")
            .write("models/hero.txt", "[part head]\nposition = 0, 0.9, 0\nsize = 0.5, 1.8, 0.5\n")
            .write("structures/well.txt", "[blocks]\nw = well\n[layer]\n1 = w\n")
            .write("structures/heart.txt", "[blocks]\nt = totem\n[layer]\n1 = t\n");
        game = std::make_unique<Playing>(files.folder);
        game->run(3);
    }
    Playing* operator->() { return game.get(); }
    TotemState totem() {
        const auto all = game->kernel.get<Raids>().totems();
        return all.empty() ? TotemState{} : all.front();
    }
    std::string block() {
        const BlockGrid& grid = *game->kernel.get<Blocks>().find("a");
        return grid.kinds().kind(grid.at(totem().place)).name;
    }
    std::vector<std::string> biters() {
        std::vector<std::string> all;
        for (const auto& one : game->project().objects()) {
            if (one.data->name == "biter" && game->scene().has(one.id)) all.push_back(one.name);
        }
        return all;
    }
    void beat(const std::string& name) { CHECK(game->kernel.get<Commands>().run("disappear", {"a", game->project().player(), game->project().find(name)->id})); }
    void beatAll() {
        for (const auto& name : biters()) beat(name);
        game->run(1.2);
    }
    void go(double x, double z) {
        Placement to = game->scene().placement(game->project().player());
        to.position = {x, to.position.y, z};
        game->scene().place(game->project().player(), to);
        game->run(0.1);
    }
    TestFolder files;
    std::unique_ptr<Playing> game;
};

} // namespace

int main() {
    test("larger villages of new land have a totem, and it belongs to those who live there", [] {
        Game game;
        CHECK(game.totem().holder == "day" && game.totem().home == "day" && game.totem().raiders.empty());
        CHECK(game.block() == "totem" && game->value("totem holder") == "The day" && game->value("raiders") == "none");
        Game old(2);
        CHECK(old.totem().village.empty() && old->value("totem holder") == "none");
        CHECK(game->failed.empty() && old->failed.empty());
    });
    test("raiders take the totem and come in waves, and whoever beats them saves the village", [] {
        Game game;
        game->say("raid night");
        game->run(0.6);
        CHECK(game->value("news") == "1" && game.biters().size() == 2 && game->value("raiders") == "The night" && game->value("raid wave") == "0");
        for (int i = 0; i < 30 && game->value("news") == "1"; ++i) game->run(0.5);
        game->run(1);
        CHECK(game->value("news") == "11" && game.totem().holder == "night" && game.block() == "red totem");
        CHECK(game->value("raid wave") == "1" && game.biters().size() == 4);
        game.beatAll();
        CHECK(game->value("raid wave") == "2" && game.biters().size() == 2 && game->value("won") == "0");
        game.beatAll();
        CHECK(game->value("won") == "1" && game->value("lost") == "0" && game.totem().holder == "day" && game.totem().raiders.empty());
        game->run(1);
        CHECK(game.block() == "totem" && game->value("waves") == "2" && game->failed.empty());
    });
    test("those who are beaten before they have it are driven off, and somebody at the totem holds it", [] {
        Game game;
        game->say("raid night");
        game->run(0.6);
        game.beatAll();
        CHECK(game->value("won") == "10" && game->value("news") == "1" && game.totem().raiders.empty());
        game.go(game.totem().place.x + 2.0, game.totem().place.z + 2.0);
        game->say("raid night");
        game->run(8);
        CHECK(game.totem().holder == "day" && game.totem().share == 0 && game->value("news") == "2");
        // One alone does not take it when it needs more.
        std::string all = raids;
        all.replace(all.find("many = 2"), 8, "many = 1\nfewest = 2");
        Game few(3, all);
        few->say("raid night");
        few->run(8);
        CHECK(few.biters().size() == 1 && few.totem().share == 0 && few.totem().holder == "day");
    });
    test("a village that is lost is kept by them, also in a saved game, until a player takes the totem back", [] {
        std::string shorter = raids;
        shorter.replace(shorter.find("lasts = 60"), 10, "lasts = 14");
        Game game(3, shorter);
        game->say("raid night");
        for (int i = 0; i < 80 && game->value("lost") == "0"; ++i) game->run(0.5);
        CHECK(game->value("lost") == "1" && game->value("won") == "0" && game.totem().holder == "night" && game.totem().raiders.empty());
        CHECK(game.biters().size() == 4);
        game.beatAll();
        game->run(1.5);
        CHECK(game.biters().size() == 2); // some keep it
        const SaveData saved = game->project().save();
        CHECK(saved.contains("raids"));
        game->project().restore(saved);
        game->run(3);
        CHECK(game.totem().holder == "night" && game.totem().home == "day" && game.block() == "red totem");
        // They do not have to be beaten first for the claim, but they are in the way.
        game.go(game.totem().place.x + 2.0, game.totem().place.z + 2.0);
        for (int i = 0; i < 12 && game.totem().raiders.empty(); ++i) {
            for (const auto& name : game.biters()) game.beat(name);
            game->say("claim totem");
            game->run(0.5);
        }
        CHECK(game.totem().holder == "day" && game.totem().raiders == "night" && game->value("news") == "21");
        for (int i = 0; i < 6 && !game.totem().raiders.empty(); ++i) {
            game->run(1);
            game.beatAll();
        }
        CHECK(game->value("won") == "1" && game.totem().holder == "day" && game.totem().raiders.empty());
        CHECK(game->failed.empty());
    });
    test("they come by themselves at night, once", [] {
        std::string all = raids;
        all.replace(all.find("reach = 6"), 9, "reach = 6\nchance = 1");
        Game game(3, all);
        CHECK(game.biters().empty());
        game->kernel.get<Day>().setHours(21.1);
        game->run(1.1);
        CHECK(game->value("news") == "1" && game.biters().size() == 2);
        game.beatAll();
        game->run(2);
        CHECK(game->value("news") == "1" && game.biters().empty());
    });
    test("a guest sees whose the totem is, and can take it for the players", [] {
        const std::string net = "[network]\nport = " + std::to_string(49200 + std::chrono::steady_clock::now().time_since_epoch().count() / 1000 % 8000) + "\nreach = this computer\n";
        std::string all = raids + net;
        all.replace(all.find("lasts = 60"), 10, "lasts = 8");
        Game host(3, all), guest(3, all);
        const auto run = [&](double seconds) {
            for (int i = 0; i < static_cast<int>(seconds * 60); ++i) {
                host->run(1.0 / 60);
                guest->run(1.0 / 60);
                std::this_thread::sleep_for(std::chrono::milliseconds(1));
            }
        };
        CHECK(host->say("host") && guest->say("nickname Ann") && guest->say("join 127.0.0.1"));
        for (int i = 0; i < 1800 && (guest->value("network") != "guest" || host->project().everyone().size() < 2 || guest.totem().holder != "day"); ++i) run(1.0 / 60);
        CHECK(guest.totem().holder == "day" && host->project().everyone().size() == 2);
        host->say("raid night");
        for (int i = 0; i < 30 && host->value("lost") == "0"; ++i) run(0.5);
        run(0.5);
        CHECK(host->value("lost") == "1" && guest->value("lost") == "1" && guest->value("news") == "11");
        CHECK(guest->value("totem holder") == "The night" && guest.block() == "red totem");
        guest.go(guest.totem().place.x + 2.0, guest.totem().place.z + 2.0);
        run(0.5);
        for (int i = 0; i < 16 && host.totem().holder == "night"; ++i) {
            for (const auto& name : host.biters()) host.beat(name);
            guest->say("claim totem");
            run(0.5);
        }
        run(0.5);
        CHECK(host.totem().holder == "day" && guest.totem().holder == "day");
        CHECK(host->failed.empty() && guest->failed.empty());
    });
    test("mistakes about raids say where they are", [] {
        const auto fails = [](const std::string& more, const std::string& problem) {
            try {
                Game game(3, more);
            } catch (const std::exception& error) {
                CHECK(std::string(error.what()).find(problem) != std::string::npos);
                return;
            }
            CHECK(false);
        };
        fails("[raids]\n", "Say which block it is");
        fails("[raids]\ntotem = tree\n", "There is no [block tree]");
        fails("[raid night]\ncreatures = biter\n", "This needs a [raids]");
        fails("[raids]\ntotem = totem\n[raid elves]\n", "There is no [faction elves]");
        fails("[raids]\ntotem = totem\n[raid night]\ncreatures = bear\n", "There is no [object bear]");
        fails("[raids]\ntotem = totem\nchance = 2\n", "out of range");
        fails("[raids]\ntotem = totem\nwhen lost = dance\n", "dance");
    });
    return failures == 0 ? 0 : 1;
}
