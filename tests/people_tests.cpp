// Made by AI
// Villages with people who have names, faces and moods, who can be talked to, given things, and asked to come along.

#include <chrono>
#include <cmath>
#include <set>
#include <thread>

#include "accursed/blocks/blocks.hpp"
#include "accursed/building/building.hpp"
#include "accursed/creatures/creatures.hpp"
#include "accursed/creatures/creatures.hpp"
#include "accursed/gameplay/gameplay.hpp"
#include "accursed/interface/interface.hpp"
#include "accursed/looks/looks.hpp"
#include "accursed/names/names.hpp"
#include "accursed/network/network.hpp"
#include "accursed/people/people.hpp"
#include "accursed/project/project.hpp"
#include "playing.hpp"

using namespace accursed;

namespace {

const std::string blocks = "[block stone]\n[block wall]\n[block planks]\n[block step]\n[block tilt]\n[block door]\n[block bed]\n[block oven]\n[block gravel]\n";
const std::string village =
    "[room home]\nfurniture = bed, bed, oven\n[building house]\nwalls = wall\nfloor = planks\nstairs = step\nroof stairs = tilt\ndoor = door\nthemes = home\n"
    "[village oaks]\nhouses = house\nroad = gravel\nmany = 6\nstreets = 2\ncalled = Oak\nafter = -ford\n";
const std::string rules =
    "[value coins]\n[item loaf]\ncounts as = food\n[group food]\n[item rock]\n[names]\n[looks]\nstarts open = no\n[look hat]\nchoice 1 = None\nchoice 2 = Tall: hat\nchoice 3 = Crown: hat\n"
    "[people]\nobjects = villager, child\nlive in = oaks\nbeds = bed\nleast = 6\nmost = 9\nwomen = Ada, Mara, Ines\nmen = Tom, Bran, Olaf\nfamilies = Miller, Reed, Stone\nnever = hat: Crown\nusually = hat 0\n"
    "children = 0.3\ntraits = 0.5\nfriends from = 20\nfollow from = 5\ngreets = Welcome to <village>, I am <me>\nagrees = Fine\nrefuses = No\nthanks = Thank you\ndeclines = Keep it\ngives = add 5 coins\ngives every = 100\n"
    "[job baker]\nplaces = oven\nlikes = food\ntrade = add 1 coins\n[job guard]\nmost = 1\n[personality calm]\nmood = 10\n[personality wild]\nwins = 2\n[trait tough]\ndislikes = rock\n"
    "[mood sad]\n[mood fine]\nfrom = 0\n[mood merry]\nfrom = 40\n"
    "[way chat]\nchance = 1\nhearts = 6\nfits = calm 5, wild 5\ngood = Good\nbad = Bad\n[way tease]\nchance = 0\nfails = 3\ngood = Good\nbad = Bad\n[way hug]\nneeds = 50\ngood = Good\nbad = Bad\n";
const std::string scene =
    "environment = 3D\n[landscape]\nsurface = stone\nhills = 0\ncaves = no\ndepth = 40\n[structures all]\npool = oaks\nevery = 200\nchance = 1\n[object hero]\ncontrols = player\nmodel = hero\nposition = 1, 0, 0\n"
    "[object villager]\ncontrols = npc\nmodel = hero\nstarts = no\nwanders = 6\nspeed = 3\njump = 8\nwhen used = meet\n[object child]\ncontrols = npc\nmodel = hero\nscale = 0.5\nstarts = no\nwanders = 6\nspeed = 3\nwhen used = meet\n";

TestFolder& write(TestFolder& files, const std::string& first = "start = a\n", const std::string& more = "") {
    return files.write("game.txt", first + blocks + village + rules + more).write("scenes/a.txt", scene).write("models/hero.txt", "[part head]\nsize = 0.5, 1.8, 0.5\n").write("models/hat.txt", "[part head]\n[part hat]\nposition = 0, 1.2, 0\nattached to = head\n");
}
People& people(Playing& game) { return game.kernel.get<People>(); }
std::pair<ObjectId, Person> grownUp(Playing& game) {
    for (const auto& one : people(game).here()) {
        if (one.second.age >= 18) return one;
    }
    throw std::runtime_error("nobody is grown up");
}
void beside(Playing& game, ObjectId who) {
    Placement at = game.scene().placement(who);
    at.position.x += 1.5;
    at.position.y += 0.6;
    game.scene().place(game.project().player(), at);
}

} // namespace

int main() {
    test("a village has the same people each time, with a name, an age, a face and a home", [] {
        TestFolder files;
        write(files);
        std::map<std::string, Person> before;
        for (int time = 0; time < 2; ++time) {
            Playing game(files.folder);
            game.run(3);
            const auto all = people(game).here();
            CHECK(all.size() >= 6 && all.size() <= 9);
            std::map<std::string, Person> now;
            std::set<std::string> guards;
            bool worked = false;
            for (const auto& [object, person] : all) {
                now[person.id] = person;
                CHECK(!person.first.empty() && !person.family.empty() && !person.personality.empty() && person.looks == "hat=Tall" && person.mood >= 0);
                CHECK((person.age >= 18) == !person.job.empty());
                if (person.job == "guard") guards.insert(person.id);
                worked = worked || person.job == "baker";
                const Vec3 at = game.scene().placement(object).position;
                CHECK(std::hypot(at.x - person.home.x, at.z - person.home.z) < 40);
            }
            CHECK(guards.size() <= 1 && worked && now.size() == all.size());
            if (time == 1) {
                CHECK(before.size() == now.size());
                for (const auto& [id, person] : now) CHECK(before.contains(id) && before.at(id).first == person.first && before.at(id).age == person.age && before.at(id).looks == person.looks && before.at(id).job == person.job);
            }
            before = now;
        }
    });

    test("only grown women have the figures that are for them, and nobody else changes", [] {
        std::map<std::string, Person> before;
        int women = 0, others = 0, young = 0;
        std::set<std::string> figures;
        for (const bool with : {false, true}) {
            TestFolder files;
            std::string all = "start = a\n" + blocks + village + rules;
            if (with) all.insert(all.find("[people]\n") + 9, "women wear = figure: Small, Large\n"), all += "[look figure]\nunder clothes = yes\nchoice 1 = Flat\nchoice 2 = Small: hat\nchoice 3 = Large: hat\n";
            write(files).write("game.txt", all);
            Playing game(files.folder);
            game.run(3);
            for (const auto& [object, person] : people(game).here()) {
                if (!with) {
                    before[person.id] = person;
                    continue;
                }
                CHECK(before.contains(person.id) && before.at(person.id).looks == person.looks && before.at(person.id).first == person.first && before.at(person.id).job == person.job);
                const bool has = person.shown.find("figure=") != std::string::npos;
                CHECK(has == (person.woman && person.age >= 18));
                if (has) figures.insert(person.shown);
                ++(person.age < 18 ? young : person.woman ? women : others);
            }
        }
        CHECK(women > 0 && others > 0 && young > 0 && !figures.empty());
    });

    test("talking and gifts change hearts, and friends have a present", [] {
        TestFolder files;
        write(files);
        Playing game(files.folder);
        game.run(3);
        const auto [object, person] = grownUp(game);
        People& all = people(game);
        CHECK(all.hearts(person.id) == 0);
        all.talk(object, "chat");
        const double after = all.hearts(person.id);
        CHECK((after == 6 || after == 12) && all.answer() == "Good" && all.who(object)->mood > person.mood);
        all.talk(object, "tease");
        CHECK(all.hearts(person.id) <= after && all.answer().size() > 2);
        const double then = all.hearts(person.id);
        all.talk(object, "hug"); // not enough hearts, so nothing happens
        CHECK(all.hearts(person.id) == then && all.answer() == "Bad");
        // The bakers like food, and everybody else takes it as well.
        game.say("give 3 loaf");
        all.give(object, "loaf");
        const double gift = all.hearts(person.id) - then;
        CHECK((gift == 8 || gift == 2) && all.answer() == "Thank you" && game.kernel.get<Gameplay>().count("loaf") == 2);
        CHECK((person.job == "baker") == (gift == 8));
        all.give(object, "loaf");
        CHECK(std::abs(all.hearts(person.id) - then - gift * 1.5) < 0.05);
        all.give(object, "rock"); // they do not have one
        CHECK(game.kernel.get<Gameplay>().count("loaf") == 1);
        all.addHearts(person.id, 100);
        all.meet(object);
        CHECK(game.value("coins") == "5" && all.answer() == "Welcome to Oakford, I am " + person.first);
        all.meet(object);
        CHECK(game.value("coins") == "5"); // only now and then
    });

    test("the menu says who they are, and one who is asked comes along or stays", [] {
        TestFolder files;
        write(files);
        Playing game(files.folder);
        game.run(3);
        const auto [object, person] = grownUp(game);
        People& all = people(game);
        Interface& interface = game.kernel.get<Interface>();
        CHECK(game.kernel.get<Commands>().run("meet", {"a", game.project().player(), object}));
        game.run(0.1);
        CHECK(interface.menu() && interface.menu()->title == person.first + " " + person.family && interface.menu()->text.find(std::to_string(person.age)) != std::string::npos);
        interface.closeAll();
        beside(game, object);
        all.ask(object, "follow");
        CHECK(all.answer() == "No" && all.who(object)->order.empty());
        all.addHearts(person.id, 30);
        all.ask(object, "stay");
        CHECK(all.answer() == "Fine");
        const Vec3 stood = game.scene().placement(object).position;
        game.run(3);
        const Vec3 stands = game.scene().placement(object).position;
        CHECK(std::hypot(stands.x - stood.x, stands.z - stood.z) < 1.5);
        all.ask(object, "follow");
        CHECK(all.who(object)->order == "follow");
        // Far away, but not lost.
        Placement far = game.scene().placement(game.project().player());
        far.position.x += 45;
        far.position.y = 1.5;
        game.scene().place(game.project().player(), far);
        game.run(3);
        const Vec3 at = game.scene().placement(object).position, mine = game.scene().placement(game.project().player()).position;
        CHECK(std::hypot(at.x - mine.x, at.z - mine.z) < 8);
        all.ask(object, "");
        CHECK(all.who(object)->order.empty());
    });

    test("a friend lets the player change what they look like, and it lasts", [] {
        TestFolder files;
        write(files);
        std::string text = rules;
        text.replace(text.find("friends from"), 0, "style from = 30\nlater = hat: Tall\nlater since version = 5\n");
        files.write("game.txt", "start = a\n" + blocks + village + text);
        SaveData saved;
        std::string id;
        {
            Playing game(files.folder);
            game.run(3);
            const auto [object, person] = grownUp(game);
            id = person.id;
            for (const auto& [who, one] : people(game).here()) CHECK(one.looks.find("Tall") == std::string::npos); // this land is older
            Interface& interface = game.kernel.get<Interface>();
            const auto offers = [&] {
                CHECK(game.kernel.get<Commands>().run("meet", {"a", game.project().player(), object}));
                game.run(0.1);
                for (const auto& one : interface.menu()->choices) {
                    if (one.text != "Change what they look like") continue;
                    const auto chosen = one.chosen;
                    chosen();
                    return true;
                }
                interface.closeAll();
                return false;
            };
            CHECK(!offers());
            people(game).addHearts(id, 33);
            beside(game, object);
            CHECK(offers() && interface.menu()->title == person.first);
            interface.menu()->choices.at(0).turned(1);
            interface.close();
            game.run(0.2);
            CHECK(people(game).who(object)->shown == "hat=Tall" && people(game).who(object)->looks == person.looks);
            CHECK(game.kernel.get<Looks>().chosen().empty());
            saved = game.project().save();
        }
        Playing game(files.folder);
        game.project().restore(saved);
        game.run(3);
        CHECK(people(game).person(id) && people(game).person(id)->shown == "hat=Tall" && people(game).person(id)->order.empty());
    });
    test("a saved world keeps hearts, moods and orders, and everybody is there once", [] {
        TestFolder files;
        write(files);
        SaveData saved;
        std::string id;
        std::size_t count = 0;
        {
            Playing game(files.folder);
            game.run(3);
            const auto [object, person] = grownUp(game);
            id = person.id;
            people(game).addHearts(id, 33);
            people(game).ask(object, "stay");
            count = people(game).here().size();
            saved = game.project().save();
        }
        Playing game(files.folder);
        game.project().restore(saved);
        game.run(3);
        const auto all = people(game).here();
        std::set<std::string> ids;
        for (const auto& [object, person] : all) {
            ids.insert(person.id);
            if (person.id == id) CHECK(person.order == "stay" && !person.first.empty());
        }
        CHECK(all.size() == count && ids.size() == count && people(game).hearts(id) == 33);
        // They are gone when nobody is near, and the same when somebody comes back.
        Placement far = game.scene().placement(game.project().player());
        const Placement near = far;
        far.position.x += 60000;
        game.scene().place(game.project().player(), far);
        game.run(3);
        for (const auto& [object, person] : people(game).here()) CHECK(!ids.contains(person.id));
        game.scene().place(game.project().player(), near);
        game.run(3);
        CHECK(people(game).here().size() >= count && people(game).hearts(id) == 33);
    });

    test("a guest meets the same people, and is liked for themselves", [] {
        TestFolder files;
        write(files, "start = a\n[network]\nport = " + std::to_string(49200 + std::chrono::steady_clock::now().time_since_epoch().count() / 1000 % 8000) + "\nreach = this computer\n");
        Playing host(files.folder), guest(files.folder);
        const auto run = [&](double seconds) {
            for (int i = 0; i < static_cast<int>(seconds * 60); ++i) {
                host.run(1.0 / 60);
                guest.run(1.0 / 60);
                std::this_thread::sleep_for(std::chrono::milliseconds(1));
            }
        };
        host.run(2);
        CHECK(host.say("host") && guest.say("nickname Ann") && guest.say("join 127.0.0.1"));
        run(2);
        CHECK(people(guest).here().size() == people(host).here().size() && people(guest).here().size() >= 6);
        const auto [object, person] = grownUp(host);
        ObjectId same = 0;
        for (const auto& [id, one] : people(guest).here()) {
            if (one.id == person.id) same = id;
        }
        CHECK(same != 0 && people(guest).who(same)->first == person.first && people(guest).who(same)->looks == person.looks);
        // From far away nothing happens.
        people(guest).talk(same, "chat");
        run(0.3);
        const Vec3 there = guest.scene().placement(same).position, mine = guest.scene().placement(guest.project().player()).position;
        if (std::hypot(there.x - mine.x, there.z - mine.z) > 16) CHECK(people(guest).hearts(person.id) == 0);
        beside(guest, same);
        run(0.4);
        people(guest).talk(same, "chat");
        run(0.4);
        CHECK(people(guest).hearts(person.id) >= 6 && people(guest).answer() == "Good" && people(host).hearts(person.id) == 0);
        guest.say("give 1 loaf");
        people(guest).give(same, "loaf");
        run(0.4);
        CHECK(guest.kernel.get<Gameplay>().count("loaf") == 0 && people(guest).answer() == "Thank you");
        people(guest).ask(same, "follow");
        run(0.4);
        CHECK(people(host).who(object)->follows == "Ann" && people(guest).who(same)->order == "follow");
        const SaveData saved = host.project().save();
        CHECK(saved.contains("hearts") && saved.at("hearts").contains(person.id + "/Ann"));
    });

    test("those who fight go after monsters, and after a player who hurts one of them", [] {
        TestFolder files;
        std::string all = village + rules;
        const std::string guard = "[job guard]\nmost = 1\n";
        all.replace(all.find(guard), guard.size(), "[job guard]\nplaces = bed\nshare = 1000\nfights = add -5 life to this\nfights every = 0.5\nsees = 60\nfights ray = fire\n[school fire]\n");
        all.replace(all.find("[people]\n"), 9, "[people]\npunishes = add -1 health\noffense = 9\nangry for = 20\nhurt = Ouch\nhire needs = coins >= 10\nhire pays = add -10 coins\nhire lasts = 6\n");
        write(files).write("game.txt", "start = a\n[value life]\n[value health]\nstart = 100\n" + blocks + all)
            .write("scenes/a.txt", scene + "[object wolf]\ncontrols = npc\nmodel = hero\nstarts = no\nspeed = 1\nchases = 3\nvalues = 20 life\n");
        Playing game(files.folder);
        game.run(3);
        const auto [object, person] = grownUp(game);
        CHECK(person.job == "guard");
        beside(game, object);
        // Where somebody else stands, because by chance it could be on a roof.
        for (const auto& [other, one] : people(game).here()) {
            if (one.id == person.id) continue;
            const Vec3 there = game.scene().placement(other).position;
            (void)game.project().make("wolf", &there);
            break;
        }
        const auto wolf = [&]() -> std::string {
            for (const auto& one : game.project().objects()) {
                if (one.name.starts_with("wolf")) return one.name;
            }
            return "";
        };
        CHECK(!wolf().empty());
        const Gameplay& gameplay = game.kernel.get<Gameplay>();
        int blows = 0;
        const Subscription attacks = game.kernel.messages().subscribe<ObjectAttacks>([&](const ObjectAttacks& attack) { blows += attack.ray == "fire" && !attack.far && attack.target != 0 ? 1 : 0; });
        // The way there can be long.
        for (int i = 0; i < 45 && !wolf().empty() && gameplay.value("life", wolf()) >= 20; ++i) game.run(1);
        CHECK(wolf().empty() || gameplay.value("life", wolf()) < 20);
        CHECK(blows > 0);
        CHECK(game.value("health") == "100");
        if (!wolf().empty()) game.say("disappear " + wolf());
        // Somebody is hurt.
        beside(game, object);
        CHECK(game.kernel.get<Commands>().run("offend", {"a", game.project().player(), object}));
        CHECK(people(game).hearts(person.id) == -9);
        game.run(12);
        CHECK(gameplay.value("health") < 100);
        game.run(15); // they calm down
        const double then = gameplay.value("health");
        game.run(5);
        CHECK(gameplay.value("health") == then);
    });

    test("one who is paid comes along for a while, also without being a friend", [] {
        TestFolder files;
        std::string all = village + rules;
        all.replace(all.find("[people]\n"), 9, "[people]\nhire needs = coins >= 10\nhire pays = add -10 coins\nhire lasts = 6\n");
        write(files).write("game.txt", "start = a\n" + blocks + all);
        Playing game(files.folder);
        game.run(3);
        const auto [object, person] = grownUp(game);
        Interface& screen = game.kernel.get<Interface>();
        const auto hire = [&, object = object] {
            screen.closeAll();
            CHECK(game.kernel.get<Commands>().run("meet", {"a", game.project().player(), object}));
            const auto choices = screen.menu()->choices;
            for (const auto& one : choices) {
                if (one.text.starts_with("Hire") && one.chosen) one.chosen();
            }
            screen.closeAll();
        };
        beside(game, object);
        hire();
        CHECK(people(game).who(object)->hired == 0);
        game.say("add 15 coins");
        hire();
        CHECK(game.value("coins") == "5" && people(game).who(object)->order == "follow" && people(game).who(object)->hired > 0);
        const SaveData saved = game.project().save();
        CHECK(saved.at("people").at(person.id).find("follow;6;") != std::string::npos);
        game.run(7);
        CHECK(people(game).who(object)->order.empty() && people(game).who(object)->hired == 0);
    });

    test("mistakes in the files are found", [] {
        TestFolder files;
        const auto refused = [&](const std::string& more, const std::string& problem) {
            write(files, "start = a\n", more);
            CHECK_FAILS(Playing(files.folder), problem);
        };
        refused("[job smith]\nlikes = gold\n", "no [item gold]");
        refused("[job smith]\nwears = hat: Cap\n", "no choice named 'Cap'");
        refused("[way sing]\ngood = La\nbad = Oh\nfits = shy 1\n", "named 'shy'");
        refused("[way sing]\n", "'good' and 'bad'");
        refused("[people]\nobjects = villager\nlive in = oaks\nwomen = Ada\nmen = Tom\n", "only be one [people]");
    });
    test("at night people go to their beds, and in the morning they come out", [] {
        TestFolder files;
        write(files, "start = a\n", "[day]\nstarts = 12\n");
        Playing game(files.folder);
        game.run(2);
        const auto away = [&](const std::pair<ObjectId, Person>& one) {
            const Vec3 at = game.scene().placement(one.first).position;
            return std::hypot(at.x - one.second.home.x, at.z - one.second.home.z);
        };
        CHECK(!people(game).here().empty());
        game.say("sleep until 22");
        game.run(45);
        std::size_t inBed = 0;
        for (const auto& one : people(game).here()) inBed += away(one) < 5;
        CHECK(inBed == people(game).here().size());
        game.say("sleep until 8");
        game.run(1);
        std::size_t out = 0;
        for (const auto& one : people(game).here()) {
            const Vec3 at = game.scene().placement(one.first).position;
            const int ground = game.kernel.get<Blocks>().find("a")->landscape().surface(static_cast<int>(std::lround(at.x)), static_cast<int>(std::lround(at.z)));
            out += at.y > ground && away(one) > 1;
        }
        CHECK(out == people(game).here().size());
    });
    return failures == 0 ? 0 : 1;
}
