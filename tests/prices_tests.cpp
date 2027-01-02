// Made by AI
// What things are worth by what they are made of and by how strong their effects are, and trading with it.

#include "accursed/equipment/equipment.hpp"
#include "accursed/gameplay/gameplay.hpp"
#include "accursed/interface/interface.hpp"
#include "accursed/prices/prices.hpp"
#include "accursed/project/project.hpp"
#include "playing.hpp"

using namespace accursed;

namespace {

const std::string rules =
    "start = one\n[value health]\nstart = 50\n[value damage]\nstart = 4\n[value might]\n[value armor]\n[value odd]\n[value power]\n[value coins]\nstart = 1000\n[value haggle]\n[value bargain]\n[value sold]\n[value bought]\n[value life]\nstart = 1000\nleast = 0\n"
    "[slot main hand]\nattack = left\n[slot body]\n[slot ring]\nplaces = 2\n[fighting]\ndamage = damage\nwait = 0.3\n[item iron]\n[item wood]\n[item sword]\ntitle = Sword\n[gear sword]\nslot = main hand\nhits for = 20\n[item mail]\ntitle = Mail\n[gear mail]\nslot = body\ngives = 8 armor\n"
    "[item band]\ntitle = Band\n[gear band]\nslot = ring\ngives = 1 might\n[item cup]\n[gear cup]\nslot = ring\n[item gem]\n[item tonic]\nwhen used = add 20 health\n[item oddity]\nwhen used = add 20 odd\n[item potion]\n[item poison]\n[item herb]\n"
    "[recipe sword]\nneeds = 3 iron, 1 wood\nmakes = 1 sword\n[recipe iron]\nneeds = 1 sword\nmakes = 2 iron\n[recipe mail]\nneeds = 5 iron\nmakes = 1 mail\n"
    "[item plate]\n[item grip]\n[item blade]\n[gear blade]\nslot = main hand\n[assembling]\nskill = armor\nlevels = Fine 14\nhits = 10\npower = power\n[assembly blade]\nparts = edge, grip\n[stuff iron]\nkind = metal\nhits = 14\n[stuff wood]\nkind = wood\n"
    "[component plate]\nplace = edge\nkinds = metal\nneeds = 2\nhits = 1\n[component grip]\nplace = grip\nkinds = wood\n"
    "[improving weapons]\nslot = main hand\nskill = armor\nlevels = Fine 14, Great 40\nhits = 10\nneeds = 1 iron\n[improving armor]\nslot = body\nskill = armor\nlevels = Fine 14, Great 40\nraises = armor\nby = 25\n"
    "[enchanting]\npower = power\ngems = gem 1 10\n[enchantment flames]\nslot = main hand\nwhen hit = afflict burning to this; add -power life to this\nstrength = 20\nuses = 1\n[enchantment strong]\nslot = ring, body\ngives = might\nstrength = 9\n"
    "[status burning]\nlasts = 4\nevery = 1\ndo = add -3 life to this\n"
    "[quality plain]\n[quality great]\ntitle = Great\nfrom = 50\ntimes = 2\n[alchemy]\npower = power\npotion = potion\npoison = poison\nhits = 3\n[brew healing]\nadds = health\nstrength = 20\n[brew might]\ngives = might\nstrength = 5\nseconds = 60\n[brew venom]\nwhen hit = add -power life to this\nstrength = 7\n"
    "[prices]\ncoins = coins\nhaggle = haggle\nbargain = bargain\npurse = 400\nmarket purse = 100\nalso buys = tonic\nwhen sold = add 1 sold\nwhen bought = add 1 bought\n[worth iron]\ncoins = 10\n[worth wood]\ncoins = 2\n[worth armor]\ncoins = 7\n[worth life]\ncoins = 0.4\n[worth health]\ncoins = 0.5\n"
    "[offer sword~1~flames:5]\n[offer band]\nwhen = coins >= 5000\n";
const std::string scene = "environment = 2D\n[object hero]\ncontrols = player\n[object floor]\nposition = 0, -1\nsize = 60, 1\nbody = still\n";

struct Game {
    explicit Game(const std::string& more = "") {
        files.write("game.txt", rules + more).write("scenes/one.txt", scene);
        game = std::make_unique<Playing>(files.folder);
        game->run(0.5);
    }
    TestFolder files;
    std::unique_ptr<Playing> game;
    Playing* operator->() { return game.get(); }
    Prices& prices() { return game->kernel.get<Prices>(); }
    Gameplay& play() { return game->kernel.get<Gameplay>(); }
    double worth(const std::string& item) {
        if (!play().knowsItem(item)) std::printf("no item %s\n", item.c_str());
        return prices().worth(item);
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
bool near(double a, double b) { return std::abs(a - b) < 0.01; }

} // namespace

int main() {
    test("things are worth their materials and what they do", [] {
        Game game;
        CHECK(game.worth("iron") == 10); // also when a recipe would make it cheaper
        CHECK(near(game.worth("sword"), 32 * 1.05 + std::pow(20 * 1.6, 1.15)));
        CHECK(near(game.worth("mail"), 50 * 1.05 + std::pow(8 * 7, 1.15)));
        // One might is a ninth of what a usual enchantment gives of it.
        CHECK(near(game.worth("band"), 2 + std::pow(10, 1.15)));
        CHECK(near(game.worth("tonic"), std::pow(10, 1.15)) && near(game.worth("oddity"), std::pow(80, 1.15))); // nothing says what an odd one is worth, so it is the usual
    });
    test("better, stronger and longer is worth more", [] {
        Game game;
        const auto more = [&](const std::string& a, const std::string& b) {
            if (game.worth(b) > game.worth(a) * 1.01) return true;
            std::printf("%s %.1f, %s %.1f\n", a.c_str(), game.worth(a), b.c_str(), game.worth(b));
            return false;
        };
        CHECK(more("sword", "sword~1") && more("sword~1", "sword~2") && more("mail", "mail~1"));
        CHECK(more("sword", "sword~0~flames:5~x40") && more("sword~0~flames:5~x40", "sword~0~flames:15~x40") && more("band~0~strong:2", "band~0~strong:5"));
        CHECK(more("potion~plain~healing:20", "potion~great~healing:40") && more("potion~plain~might:5:60", "potion~plain~might:5:120") && more("potion~plain~might:5:60", "potion~plain~might:10:60") && more("poison~plain~venom:5", "poison~plain~venom:9"));
        CHECK(more("potion~plain~might:5:60", "potion~plain~healing:20~might:5:60"));
        CHECK(more("blade~plate.iron.0~grip.wood.0", "blade~plate.iron.1~grip.wood.0") && more("blade~plate.iron.0~grip.wood.0", "blade~plate.iron.0.flames:5.x10~grip.wood.0") && more("plate~iron.0", "plate~iron.0.flames:5.x10"));
        CHECK(game.worth("blade~plate.iron.0~grip.wood.0") > 22);
        // Twice as strong is worth more than twice as much on top.
        CHECK(game.worth("band~0~strong:20") - 2 > 2 * (game.worth("band~0~strong:9") - 2) * 0.99);
    });
    test("a price can be given for anything", [] {
        Game game("[worth might]\ncoins = 100\n[worth flames]\ncoins = 50\n[worth burning]\ncoins = 1\n[worth tonic]\ncoins = 3\n");
        CHECK(near(game.worth("band"), 2 + std::pow(100, 1.15)) && game.worth("tonic") == 3);
        CHECK(near(game.worth("sword~0~flames:2~x9") - game.worth("sword"), std::pow(32 + 100, 1.15) - std::pow(32, 1.15)));
    });
    test("buying is always dearer than selling", [] {
        Game game;
        game->say("set haggle to 1000000");
        game->say("set bargain to 1000000");
        for (const char* item : {"iron", "sword", "mail", "band", "sword~2~flames:20~x90", "potion~great~might:10:90", "blade~plate.iron.1~grip.wood.0"}) CHECK(game.worth(item) > 0 && game.prices().paid(game.prices().asks(item)) > game.prices().earned(game.prices().pays(item)));
        CHECK(game.prices().earned(4) == 5 && game.prices().earned(100) == 140 && game.prices().paid(100) == 80 && game.prices().paid(1) == 1);
        game->say("set haggle to 3");
        game->say("set coins to 0");
        game->say("earn 20 coins");
        CHECK(game->failed.empty() && game.play().value("coins") == 23);
        CHECK(game->value("market purse") == "77");
        game->say("set bargain to 2");
        game->say("pay 20 coins");
        CHECK(game.play().value("coins") == 5);
    });
    test("traders buy what players made, until their purse of the day is empty", [] {
        Game game;
        game->say("give 2 sword~2~flames:20~x90");
        game->say("give 9 iron");
        game->say("give 1 cup");
        game->say("equip sword~2~flames:20~x90");
        const int price = game.prices().earned(game.prices().pays("sword~2~flames:20~x90"));
        CHECK(!game.refused([&] { game.prices().sell("iron"); }).empty() && !game.refused([&] { game.prices().sell("cup"); }).empty());
        game->say("sell sword~2~flames:20~x90");
        CHECK(game->failed.empty() && price > 0 && game.play().value("coins") == 1000 + price && game.play().value("sold") == 1 && game.prices().purse() == std::max(400 - price, 0));
        CHECK(game.refused([&] { game.prices().sell("sword~2~flames:20~x90"); }) == "You do not have it"); // the other one is worn
        game->say("give 9 mail");
        int sold = 0;
        while (sold < 9 && game.refused([&] { game.prices().sell("mail"); }).empty()) ++sold;
        CHECK(sold < 9 && game.prices().purse() == 0);
        CHECK(game.refused([&] { game.prices().sell("tonic"); }) == "You do not have it");
        game->say("buying");
        const MenuData* menu = game->kernel.get<Interface>().menu();
        CHECK(menu && menu->choices.size() == 1 && menu->choices[0].text.find(game->value("price of sword~1~flames:5")) != std::string::npos);
        const double before = game.play().value("coins");
        game.prices().buy("sword~1~flames:5");
        CHECK(game.play().value("coins") == before - game.prices().asks("sword~1~flames:5") && game.play().value("bought") == 1);
        game->kernel.get<Interface>().close();
        game->say("selling");
        menu = game->kernel.get<Interface>().menu();
        CHECK(menu && menu->choices.size() == 2); // mail, and the sword from the offer
    });
    test("mistakes in the files are named", [] {
        const auto wrong = [](std::string all, const std::string& what) {
            TestFolder files;
            files.write("game.txt", all).write("scenes/one.txt", scene);
            try {
                Playing game(files.folder);
                std::printf("no mistake: %s\n", what.c_str());
            } catch (const std::exception& error) {
                if (std::string(error.what()).find(what) != std::string::npos) return;
                std::printf("'%s' instead of '%s'\n", error.what(), what.c_str());
            }
            CHECK(false);
        };
        wrong(rules + "[worth nothing]\ncoins = 1\n", "named 'nothing'");
        wrong(rules + "[worth gem]\n", "such as: coins = 12");
        wrong(rules + "[offer nothing]\n", "There is no [item nothing]");
        wrong(rules + "[prices]\ncoins = coins\n", "only be one [prices]");
        std::string cheap = rules;
        cheap.insert(cheap.find("[prices]\n") + 9, "asks = 0.9\n");
        wrong(cheap, "traders would pay more than they ask");
    });
    return failures == 0 ? 0 : 1;
}
