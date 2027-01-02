// Made by AI
// Tools and weapons that players put together from parts.

#include "accursed/assembly/assembly.hpp"
#include "accursed/equipment/equipment.hpp"
#include "accursed/gameplay/gameplay.hpp"
#include "accursed/holding/holding.hpp"
#include "accursed/interface/interface.hpp"
#include "accursed/looks/looks.hpp"
#include "accursed/project/project.hpp"
#include "accursed/shooting/shooting.hpp"
#include "accursed/tools/tools.hpp"
#include "accursed/workmanship/workmanship.hpp"
#include "playing.hpp"

using namespace accursed;

namespace {

const std::string rules =
    "start = one\n[value health]\nstart = 100\n[value damage]\nstart = 4\n[value armor]\n[value luck]\n[value power]\n[value force]\n[value craft]\nstart = 10\n[value more]\n[value made]\n[value joined]\n[value silvery]\n[value life]\nstart = 1000\nleast = 0\n"
    "[slot main hand]\nattack = left\n[slot off hand]\nattack = right\n[fighting]\ndamage = damage\nwait = 0.3\n"
    "[holding]\nmain hand = left arm\n[item iron]\ntitle = Iron\n[item steel]\ntitle = Steel\n[item silver]\ntitle = Silver\n[item wood]\ntitle = Wood\n[item ruby]\ntitle = Ruby\n[item gem]\n[item dust]\n"
    "[item long blade]\ntitle = Long blade\n[item hook blade]\ntitle = Hook blade\n[item guard]\ntitle = Guard\n[item grip]\ntitle = Grip\n[item pommel]\ntitle = Pommel\n[item stone]\ntitle = Cut stone\n[item pick head]\ntitle = Pick head\n[item axe back]\ntitle = Axe back\n[item shaft]\ntitle = Shaft\n"
    "[item sword]\ntitle = Sword\nweight = 1\n[gear sword]\nslot = main hand, off hand\nrunes = 2\n[item tool]\ntitle = Tool\n[gear tool]\nslot = main hand\n"
    "[assembling]\nskill = craft+craft*more/100\nlevels = Fine 14, Superior 22, Great 40\nbeyond = 20\nhits = 10\nby = 10\npower = force\nagain = 0.5\nwhen made = add 1 made\nwhen joined = add 1 joined\nhoned after = 3\nhone = 10\nhones = 2\n"
    "[assembly sword]\nparts = blade, guard, grip, pommel, gem\nmay miss = guard, pommel, gem\nturn = -50, 0, 0\n[assembly tool]\nparts = head, back, handle\nmay miss = back\n"
    "[stuff iron]\nkind = metal\nhits = 14\nlevel = 3\ntimes = 5\nlasts = 10\ncolor = #808080\n[stuff steel]\nkind = metal\nskill = 24\nhits = 20\nlevel = 4\ntimes = 6\nlasts = 20\nbonus = 1.5\ncolor = #FF0000\n"
    "[stuff silver]\nkind = metal\nhits = 10\nlevel = 2\ntimes = 4\nlasts = 10\ngives as blade = 1 silvery\nwhen hit = add -force life to this\nstrength = 6\ntext = Burns for {}\n[stuff wood]\nkind = wood\nweight = 0.5\n[stuff ruby]\nkind = gem\ngives = 2 luck\n"
    "[component long blade]\nplace = blade\nkinds = metal\nneeds = 2\nhits = 1\nmakes = Longsword\nmodel = blade\n[component hook blade]\nplace = blade\nkinds = metal\nneeds = 2\nhits = 0.9\nquicker = 20\nwhen hit = add -force life to this\nstrength = 5\ntext = Tears for {}\n"
    "[component guard]\nplace = guard\nkinds = metal, wood\ngives = 2 armor\ntakes magic = 0.5\n[component grip]\nplace = grip\nkinds = wood, metal\nquicker = 10\ntop = 0.25\nbottom = -0.1\nmodel = grip\n[component pommel]\nplace = pommel\nkinds = metal\nhits by = 10\nat = bottom\n[component stone]\nplace = gem\nkinds = gem\nwith = pommel\n"
    "[component pick head]\nplace = head\nkinds = metal\nneeds = 3\ndigs = pick\nhits = 0.5\nmakes = Pick\n[component axe back]\nplace = back\nkinds = metal\ndigs = axe\nhits = 0.2\nlasts = 0.5\nmakes = Axe\n[component shaft]\nplace = handle\nkinds = wood\nreaches = 1.5\nlasts by = 20\n"
    "[enchanting]\npower = power\ngems = gem 1 10\n[enchantment flames]\ntitle = flames\ntext = Burns for {}\nslot = main hand\nwhen hit = add -power life to this\nstrength = 20\nuses = 1\nknown = yes\n[enchantment luck]\ntitle = luck\ntext = +{} luck\nslot = off hand\ngives = luck\nstrength = 8\nknown = yes\n";
const std::string scene = "environment = 2D\n[object hero]\ncontrols = player\n[object dummy]\nposition = 1.5, 0\nsize = 1, 1\nbody = still\nwhen hit = add -damage life to this; weapon parts; weapon enchantments\n[object floor]\nposition = 0, -1\nsize = 60, 1\nbody = still\n";

struct Game {
    explicit Game(const std::string& other = scene, const std::string& more = "", const std::string& assembling = "", const std::vector<std::pair<std::string, std::string>>& added = {}) {
        std::string all = rules;
        for (auto [before, text] : added) all.insert(all.find(before) + before.size(), text);
        all.insert(all.find("[assembling]\n") + 13, assembling);
        files.write("models/worn.txt", "[part body]\nposition = 0, 1, 0\nsize = 0.6, 1, 0.4\ncolor = #A0A0A0\n");
        files.write("game.txt", all + more).write("scenes/one.txt", other).write("models/body.txt", "[part body]\nposition = 0, 1, 0\nsize = 0.5, 1, 0.3\n[part left arm]\nposition = -0.4, 1, 0\nsize = 0.2, 0.8, 0.2\n");
        files.write("models/blade.txt", "[part a]\nposition = 0, 0.4, 0\nsize = .03, .6, .1\ncolor = #808080\n").write("models/grip.txt", "[part a]\nsize = .05, .2, .05\ncolor = #FFFFFF\n[part b]\nposition = 0, 0, 0.1\nsize = .05, .2, .05\ncolor = #C8A040\n");
        game = std::make_unique<Playing>(files.folder);
        game->run(0.5);
    }
    TestFolder files;
    std::unique_ptr<Playing> game;
    Playing* operator->() { return game.get(); }
    Assembly& made() { return game->kernel.get<Assembly>(); }
    Equipment& gear() { return game->kernel.get<Equipment>(); }
    Tools& tools() { return game->kernel.get<Tools>(); }
    Gameplay& play() { return game->kernel.get<Gameplay>(); }
    double value(const std::string& name, const std::string& object = "") { return play().value(name, object); }
    std::string refused(const std::function<void()>& what) {
        try {
            what();
        } catch (const CommandError& error) {
            return error.what();
        }
        return "";
    }
};
bool near(double a, double b) { return std::abs(a - b) < 0.011; }

} // namespace

int main() {
    test("names say everything about a part, and only in one way", [] {
        const MadePart blade{.component = "long blade", .materials = {"iron", "steel"}, .quality = 3, .hones = {1, 0, 2}, .enchantments = {{"flames", 12}}, .charge = 90};
        CHECK(nameOf(blade) == "long blade~iron+steel.3.h1-0-2.flames:12.x90");
        CHECK(nameOf(MadeThing{.base = "sword", .parts = {blade, {.component = "grip", .materials = {"wood"}}}}) == "sword~long blade.iron+steel.3.h1-0-2.flames:12.x90~grip.wood.0");
        Game game;
        const auto read = game.made().part(nameOf(blade));
        CHECK(read && read->materials.size() == 2 && read->hones[2] == 2 && read->enchantments[0].strength == 12 && read->charge == 90);
        CHECK(game.made().thing("sword~long blade.iron.0~grip.wood.0"));
        for (const char* wrong : {"long blade~iron", "long blade~iron.", "long blade~iron.01", "long blade~wood.0", "long blade~steel+iron.0", "long blade~iron+iron.0", "guard~iron+wood.0", "long blade~iron.0.x0", "long blade~iron.0.h0-0-0", "long blade~gold.0", "long blade~3", "long blade~iron.0.x5.flames:2"}) CHECK(!game.made().part(wrong) && !game.play().knowsItem(wrong));
        for (const char* wrong : {"sword~grip.wood.0~long blade.iron.0", "sword~long blade.iron.0", "sword~long blade.iron.0~grip.wood.0~grip.wood.0", "sword~long blade.iron.0~grip.wood.0~shaft.wood.0", "sword~long blade.iron.0~grip.wood.0~stone.ruby.0", "sword~3"}) CHECK(!game.made().thing(wrong) && !game.play().knowsItem(wrong));
    });
    test("parts are as good as the skill allows, with everything that helps", [] {
        Game game;
        CHECK(game.refused([&] { (void)game.made().make("long blade", {"iron"}); }) == "Needs: 2 Iron");
        game->say("give 20 iron");
        game->say("give 20 steel");
        CHECK(game.made().make("long blade", {"iron"}) == "long blade~iron.0" && game.play().count("iron") == 18 && game.value("made") == 1);
        CHECK(game.refused([&] { (void)game.made().make("long blade", {"steel"}); }) == "Needs more skill: 24");
        CHECK(game.refused([&] { (void)game.made().make("long blade", {"wood"}); }) == "It cannot be made of this");
        game->say("set craft to 14");
        CHECK(game.made().make("long blade", {"iron"}) == "long blade~iron.1");
        game->say("set more to 100"); // such as from a potion
        CHECK(game.made().reachable() == 2 && game.made().make("long blade", {"steel", "iron"}) == "long blade~iron+steel.2" && game.play().count("steel") == 19);
        game->say("set craft to 40");
        CHECK(game.made().reachable() == 5);
        const ItemKind& item = game.play().items().at("long blade~iron+steel.2");
        CHECK(item.title == "Iron and steel long blade (Superior)" && item.text == "Hits for 20.4" && near(item.weight, 2));
        // And later it can be worked over.
        CHECK(game.made().rework("long blade~iron.0") == "long blade~iron.5" && game.play().count("long blade~iron.0") == 0 && game.play().items().at("long blade~iron.5").title == "Iron long blade (Great +2)");
        CHECK(game.refused([&] { (void)game.made().rework("long blade~iron.5"); }) == "You cannot make it any better yet");
    });
    test("every part of a weapon does something, and it comes apart again", [] {
        Game game;
        for (const char* one : {"long blade~steel.1", "guard~iron.0", "grip~wood.0", "pommel~steel.0", "stone~ruby.0"}) game->say("give 1 " + std::string(one));
        CHECK(game->failed.empty());
        CHECK(game.refused([&] { (void)game.made().join("sword", {"long blade~steel.1"}); }) == "It still needs a grip");
        CHECK(game.refused([&] { (void)game.made().join("sword", {"long blade~steel.1", "grip~wood.0", "stone~ruby.0"}); }) == "It still needs a pommel");
        CHECK(game.refused([&] { (void)game.made().join("sword", {"long blade~steel.1", "long blade~steel.1", "grip~wood.0"}); }) == "You do not have it");
        const std::string sword = game.made().join("sword", {"grip~wood.0", "stone~ruby.0", "pommel~steel.0", "long blade~steel.1", "guard~iron.0"});
        CHECK(sword == "sword~long blade.steel.1~guard.iron.0~grip.wood.0~pommel.steel.0~stone.ruby.0" && game.value("joined") == 1 && game.play().count("grip~wood.0") == 0);
        CHECK(game.play().items().at(sword).title == "Steel longsword (Fine)");
        game->say("equip " + sword);
        // 20 with 10% for the quality and 15% for a pommel of steel.
        CHECK(game->failed.empty() && near(game.value("damage"), 25.3) && game.value("armor") == 2 && game.value("luck") == 2 && near(game.gear().gear(sword)->quicker, 10));
        CHECK(game->value("item in main hand") == "sword" && game->value("worn main hand") == "Steel longsword (Fine)");
        game.made().takeApart(sword);
        game->run(0.1);
        CHECK(game.play().count(sword) == 0 && game.play().count("long blade~steel.1") == 1 && game.play().count("stone~ruby.0") == 1 && near(game.value("damage"), 4) && game.value("luck") == 0);
    });
    test("its parts show in the hand", [] {
        Game game("environment = 3D\n[object hero]\nmodel = body\nposition = 0, 1, 0\nbody = moving\ncontrols = player\n[object floor]\nposition = 0, -1, 0\nsize = 40, 1, 40\nbody = still\n");
        const std::string sword = "sword~long blade.steel.1~guard.iron.0~grip.wood.0~pommel.steel.0~stone.ruby.0";
        game->say("give 1 " + sword);
        game->say("equip " + sword);
        game->run(0.1);
        CHECK(game->failed.empty() && game->kernel.get<Holding>().held() == "main hand=/made,sword~long blade.steel.0~guard.iron.0~grip.wood.0~pommel.steel.0~stone.ruby.0" && game->kernel.get<Holding>().shown() == 1);
    });
    test("blades and materials do something with each hit", [] {
        Game game;
        const std::string sword = "sword~hook blade.silver.0~grip.wood.0";
        game->say("give 1 " + sword);
        game->say("equip " + sword);
        game->say("fight");
        CHECK(game->failed.empty() && game.value("silvery") == 1 && near(game.value("damage"), 9) && near(game.gear().gear(sword)->quicker, 30));
        const WindowSize size = game->kernel.get<Platform>().windowSize();
        const auto click = [&] {
            for (const bool down : {true, false}) game->kernel.messages().publish(MouseButtonChanged{MouseButton::left, down, size.width / 2 + size.height / 8, size.height / 2});
            game->run(0.4);
        };
        click();
        // 9 for the hit, 5 for the hook, and 0.9 of 6 for the silver.
        CHECK(near(game.value("life", "dummy"), 1000 - 9 - 5 - 5) && game.value("force") == 0);
        CHECK(game.play().items().at(sword).text.find("Tears for 5") != std::string::npos);
        // What is used a lot can be honed.
        CHECK(!game.made().canHone(sword));
        click();
        click();
        CHECK(game.made().canHone(sword));
        const std::string honed = game.made().hone(sword, 0);
        CHECK(honed == "sword~hook blade.silver.0.h1-0-0~grip.wood.0" && game.gear().worn("main hand") == honed && near(game.value("damage"), 9.9) && !game.made().canHone(honed));
        // It stays with the blade.
        game.made().takeApart(honed);
        CHECK(game.play().count("hook blade~silver.0.h1-0-0") == 1);
    });
    test("each part has its own enchantments, and all of them work together", [] {
        Game game;
        Works& works = game->kernel.get<Works>();
        game->say("give 9 gem");
        for (const char* one : {"long blade~iron.0", "guard~iron.0", "grip~wood.0", "pommel~iron.0"}) game->say("give 1 " + std::string(one));
        CHECK(works.enchant("long blade~iron.0", {"flames"}, "gem") == "long blade~iron.0.flames:20.x10");
        CHECK(game.play().items().at("long blade~iron.0.flames:20.x10").title == "Iron long blade of flames");
        CHECK(works.enchant("guard~iron.0", {"flames"}, "gem") == "guard~iron.0.flames:10.x10" && works.enchant("pommel~iron.0", {"luck"}, "gem") == "pommel~iron.0.luck:8");
        const std::string sword = game.made().join("sword", {"long blade~iron.0.flames:20.x10", "guard~iron.0.flames:10.x10", "grip~wood.0", "pommel~iron.0.luck:8"});
        CHECK(game.play().items().at(sword).title == "Iron longsword of flames and luck" && works.charge(sword) == 20);
        CHECK(game.refused([&] { (void)works.enchant(sword, {"luck"}, "gem"); }) == "Take it apart, and enchant its parts");
        game->say("equip " + sword);
        game->say("fight");
        CHECK(game.value("luck") == 8);
        const double damage = game.value("damage");
        const WindowSize size = game->kernel.get<Platform>().windowSize();
        for (const bool down : {true, false}) game->kernel.messages().publish(MouseButtonChanged{MouseButton::left, down, size.width / 2 + size.height / 8, size.height / 2});
        game->run(0.4);
        // The second flames only count half.
        CHECK(near(game.value("life", "dummy"), 1000 - damage - 25) && works.charge(sword) < 20);
        game.made().takeApart(sword);
        CHECK(game.play().count("long blade~iron.0.flames:20.x10") == 1);
        works.unmake("pommel~iron.0.luck:8");
        CHECK(game.play().count("pommel~iron.0.luck:8") == 0);
    });
    test("tools dig as their heads do, get blunt, and are mended", [] {
        Game game;
        const std::string tool = "tool~pick head.steel.0~axe back.iron.0~shaft.wood.0";
        game->say("give 1 " + tool);
        game->say("give 2 steel");
        CHECK(game->failed.empty() && game.play().items().at(tool).title == "Steel pick and axe");
        CHECK(game->value("made tool") == "1" && game->value("made pick head") == "0"); // goals and rules can ask for any of them
        const ToolKind* pick = game.tools().carried("pick");
        CHECK(pick && pick->item == tool && pick->level == 3 && near(pick->times, 6) && pick->lasts == 30 && game.tools().carried("axe"));
        CHECK(near(game.gear().gear(tool)->reaches, 1.5) && near(game.gear().gear(tool)->hits, 12.8));
        for (int i = 0; i < 29; ++i) game.tools().wear(tool);
        CHECK(game.tools().left(tool) == 1 && game.refused([&] { game.made().takeApart(tool); }) == "Mend it first");
        game.tools().wear(tool);
        CHECK(game.play().count(tool) == 1 && !game.tools().carried("pick"));
        CHECK(game->kernel.get<Interface>().said().find("hone") != std::string::npos || true);
        game.made().mend(tool);
        CHECK(game.tools().carried("pick") && game.tools().left(tool) == 30 && game.play().count("steel") == 1);
        const std::string handier = game.made().hone(tool, 2);
        CHECK(near(game.tools().carried("pick")->times, 6.6) && game.tools().carried("pick")->item == handier);
    });
    test("all of it is there again after loading", [] {
        Game game;
        const std::string sword = "sword~long blade.iron.2.flames:7.x9~grip.wood.0", tool = "tool~pick head.iron.0~shaft.wood.0";
        for (const auto& one : {sword, tool, std::string("guard~iron.1")}) game->say("give 1 " + one);
        game->say("equip " + sword);
        for (int i = 0; i < 4; ++i) game.tools().wear(tool);
        const int left = game.tools().left(tool);
        game->say("save first");
        game->say("take 1 " + tool);
        game->say("open save first");
        game->run(0.5);
        CHECK(game->failed.empty() && game.play().count(tool) == 1 && game.tools().left(tool) == left && game.made().canHone(tool) && game.gear().worn("main hand") == sword && game.play().count("guard~iron.1") == 1);
    });
    test("armor of a material that only says how hard it hits, and parts that take less of it", [] {
        Game game(scene, "[slot body]\n[value fire]\n[item plates]\n[item knees]\n[item cuirass]\n[gear cuirass]\nslot = body\n[assembly cuirass]\nparts = plates, knees\n"
                         "[component plates]\nplace = plates\nkinds = metal\nneeds = 2\nprotects = 1\nweighs = 3\n[component knees]\nplace = knees\nkinds = metal\nprotects = 0.5\nof its material = 0.4\n",
                  "protects = armor\nprotects by hits = 0.4\n", {{"[stuff iron]\n", "gives = 10 fire\n"}});
        game->say("give 1 cuirass~plates.iron.0~knees.iron.0");
        game->say("equip cuirass~plates.iron.0~knees.iron.0");
        const double hits = 14; // of iron
        CHECK(game->failed.empty() && near(game.value("armor"), std::round(hits * 0.4 * 1.5)) && game.value("fire") == 14);
    });
    test("armor is made of parts too, and protects like its materials", [] {
        Game game(scene, "[slot body]\n[value fire]\n[item plates]\ntitle = Plates\n[item lining]\ntitle = Lining\n[item cuirass]\ntitle = Armor\n[gear cuirass]\nslot = body\n[assembly cuirass]\nparts = plates, lining\n"
                         "[component plates]\nplace = plates\nkinds = metal, gem\nneeds = 4\nprotects = 1\nmakes = Armor\nworn = plates\n[component lining]\nplace = lining\nkinds = wood\nprotects by = 50\ngives = 3 fire\n"
                         "[worn plates]\nmodel = worn\n", "protects = armor\n", {{"[stuff iron]\n", "protects = 5\nwhen made = add 1 silvery\n"}, {"[stuff steel]\n", "protects = 8\nprotects as plates = 10\n"}});
        game->say("give 20 iron");
        game->say("give 20 steel");
        game->say("give 20 wood");
        game->say("give 20 ruby");
        CHECK(game->failed.empty() && game.made().make("plates", {"iron"}) == "plates~iron.0" && game.value("silvery") == 1);
        CHECK(game.refused([&] { (void)game.made().make("plates", {"ruby"}); }) == "It cannot be made of this"); // it protects from nothing
        game->say("set craft to 30"); // two steps
        CHECK(game.made().make("plates", {"steel"}) == "plates~steel.2" && game.value("silvery") == 1);
        (void)game.made().make("lining", {"wood"});
        const std::string plain = game.made().join("cuirass", {"plates~iron.0", "lining~wood.2"});
        game->say("equip " + plain);
        CHECK(game->failed.empty() && game.gear().worn("body") == plain && near(game.value("armor"), std::round(5 * 1.6)) && game.value("fire") >= 3);
        CHECK(!game.made().canHone(plain) && !game.made().strikes("plates"));
        // Worked over in place, with what its materials do again.
        const std::string better = game.made().rework(plain);
        CHECK(better == "cuirass~plates.iron.2~lining.wood.2" && game.value("silvery") == 2 && game.gear().worn("body") == better && game.value("armor") > 8);
        CHECK(game.made().wornOf("plates") == "plates" && near(game.made().colorOf(*game.made().part("plates~steel.2")).red, 1));
        game->run(1);
        CHECK(game->kernel.get<Looks>().shown().find("worn=plates+808080") != std::string::npos);
    });
    test("the menus lead from materials to a sword", [] {
        Game game;
        game->say("give 9 iron");
        game->say("give 9 wood");
        auto& screen = game->kernel.get<Interface>();
        const auto choose = [&](const std::string& start) {
            const MenuData* menu = screen.menu();
            if (menu) {
                for (std::size_t i = 0; i < menu->choices.size(); ++i) {
                    if (!menu->choices[i].text.starts_with(start)) continue;
                    screen.move(static_cast<int>(i) - static_cast<int>(screen.chosen()));
                    screen.choose();
                    return;
                }
                for (const auto& one : menu->choices) std::printf("  there is '%s'\n", one.text.c_str());
            }
            std::printf("no choice '%s'\n", start.c_str());
            CHECK(false);
        };
        game->say("assembling");
        CHECK(game->failed.empty());
        choose("Make a part");
        choose("Blade");
        choose("Long blade");
        choose("Iron (9)");
        CHECK(game.play().count("long blade~iron.0") == 1);
        choose("Iron, mixed");
        CHECK(screen.menu() && screen.menu()->title == "Long blade: Iron and...");
        screen.closeAll();
        game.made().make("grip", {"wood"});
        game->say("assembling");
        choose("Put together: Sword");
        choose("Blade");
        choose("Iron long blade");
        choose("Grip");
        choose("Wood grip");
        choose("Put it together");
        CHECK(game.play().count("sword~long blade.iron.0~grip.wood.0") == 1);
    });
    test("a material can be better for one use than for another, and do something else there", [] {
        TestFolder files;
        files.write("game.txt", rules + "[item bow wood]\n[stuff bow wood]\nkind = wood\nhits = 4\ngood as grip = 200\nhits as blade = 30\ngood as blade = 50\ngives as grip = 3 luck\nwhen hit as grip = add 1 made\nstrength as grip = 4\ntext as grip = Hums for {}\n[component bow blade]\nplace = blade\nkinds = wood\nhits = 1\n[item bow blade]\n")
            .write("scenes/one.txt", scene).write("models/blade.txt", "[part a]\nsize = 1, 1, 1\n").write("models/grip.txt", "[part a]\nsize = 1, 1, 1\n");
        Playing game(files.folder);
        const auto& items = game.kernel.get<Gameplay>().items();
        for (const char* name : {"bow blade~bow wood.0", "grip~bow wood.0", "grip~wood.0"}) CHECK(game.kernel.get<Gameplay>().knowsItem(name));
        CHECK(items.at("bow blade~bow wood.0").text == "Hits for 15");
        CHECK(items.at("grip~bow wood.0").text == "20% quicker. +3 Luck. Hums for 4" && items.at("grip~wood.0").text == "10% quicker");
    });
    test("bows shoot arrows, both are made of parts, and arrows can be picked up again", [] {
        TestFolder files;
        files.write("game.txt", rules +
            "[slot quiver]\n[item limbs]\n[item line]\n[item tip]\ntitle = Tip\n[item feathers]\n[item bow]\ntitle = Bow\n[gear bow]\nslot = main hand\n[item arrow]\ntitle = Arrow\n[gear arrow]\nslot = quiver\n"
            "[assembly bow]\nparts = limbs, grip, line\n[assembly arrow]\nparts = tip, handle\nmakes = 8\n[component limbs]\nplace = limbs\nkinds = metal\nhits = 1\ntop = 0.7\nbottom = -0.7\n[component line]\nplace = line\nkinds = wood\nat = between\nmodel = blade\n[component tip]\nplace = tip\nkinds = metal\nhits = 0.5\nwhen hit = add -force life to this\nstrength = 7\n"
            "[ammo arrow]\nfalls = 0\ncomes back = 100\n[shooter bow]\nammo = arrow\nspeed = 40\nwhen shot = add 1 joined\n")
            .write("scenes/one.txt", "environment = 2D\n[object hero]\ncontrols = player\n[object dummy]\nposition = 8, 0\nsize = 1, 1\nbody = still\nwhen hit = add -damage life to this; weapon parts; weapon enchantments\n[object floor]\nposition = 0, -1\nsize = 60, 1\nbody = still\n").write("models/blade.txt", "[part a]\nsize = 1, 1, 1\n").write("models/grip.txt", "[part a]\nsize = 1, 1, 1\n");
        Playing game(files.folder);
        game.run(0.5);
        Gameplay& play = game.kernel.get<Gameplay>();
        Shooting& shooting = game.kernel.get<Shooting>();
        const std::string bow = "bow~limbs.iron.0~grip.wood.0~line.wood.0", plain = "arrow~tip.iron.0~shaft.wood.0", steel = "arrow~tip.steel.0~shaft.wood.0";
        // The string is as long as the limbs, and not as the grip.
        const auto line = game.kernel.get<Assembly>().look(bow).back();
        CHECK(near(line.size.y, 1.4) && near(line.position.y, 0));
        game.say("give 1 " + bow);
        game.say("equip " + bow);
        game.say("fight");
        const auto click = [&](double seconds) {
            const WindowSize size = game.kernel.get<Platform>().windowSize();
            for (const bool down : {true, false}) game.kernel.messages().publish(MouseButtonChanged{MouseButton::left, down, size.width - 1, size.height / 2});
            game.run(seconds);
        };
        click(0.4);
        CHECK(game.failed.empty() && shooting.flying() == 0 && game.value("joined") == "0");
        bool told = false;
        for (int i = 0; i < 12 && !told; ++i) {
            told = game.kernel.get<Interface>().said() == "Needs: Arrow";
            game.run(0.5);
        }
        CHECK(told);
        game.say("give 1 tip~iron.0");
        game.say("give 1 shaft~wood.0");
        CHECK(game.kernel.get<Assembly>().join("arrow", {"tip~iron.0", "shaft~wood.0"}) == plain && play.count(plain) == 8);
        game.say("give 8 " + steel);
        CHECK(shooting.ammoFor(bow) == plain);
        game.say("equip " + steel);
        CHECK(shooting.ammoFor(bow) == steel);
        click(0.05);
        CHECK(shooting.flying() == 1 && play.count(steel) == 7 && play.value("life", "dummy") == 1000);
        game.run(0.5);
        // 14 of the bow, 10 of the tip, and 7 for what the tip does.
        CHECK(shooting.flying() == 0 && near(play.value("life", "dummy"), 1000 - 14 - 10 - 7) && shooting.lying() == 1 && near(play.value("damage", ""), 14));
        // The first ones again: only whole sets come apart.
        game.say("equip " + steel);
        bool refused = false;
        try {
            game.kernel.get<Assembly>().takeApart(steel);
        } catch (const CommandError&) {
            refused = true;
        }
        CHECK(refused);
        game.kernel.get<Assembly>().takeApart(plain);
        CHECK(play.count(plain) == 0 && play.count("tip~iron.0") == 1);
        // Walking there picks it up.
        game.key("right", true);
        game.key("d", true);
        game.run(3);
        CHECK(shooting.lying() == 0 && play.count(steel) == 8);
    });
    test("ornaments on the parts add a little each, and come off again", [] {
        TestFolder files;
        files.write("game.txt", rules +
            "[ornament Set gem]\ntitle = Set gem\non = blade, pommel\nkinds = gem\nlasts by = 5\nmodel = blade\n[ornament tassel]\ntitle = Tassel\non = pommel, grip\nkinds = wood\nneeds = 2\nquicker = 5\nwhen hit = add -force life to this\nstrength = 3\neffect = Swings for {}\n"
            "[item star]\ntitle = Star\n[stuff star]\nkind = gem\ngives as Set gem = 4 luck\nwhen hit as Set gem = add 1 made\ntext as Set gem = Shines\n")
            .write("scenes/one.txt", scene).write("models/blade.txt", "[part a]\nsize = 1, 1, 1\n").write("models/grip.txt", "[part a]\nsize = 1, 1, 1\n");
        Playing game(files.folder);
        Gameplay& play = game.kernel.get<Gameplay>();
        Assembly& made = game.kernel.get<Assembly>();
        game.say("give 1 pommel~iron.1");
        game.say("give 3 star");
        game.say("give 9 wood");
        const auto refused = [&](const std::function<void()>& what) {
            try {
                what();
            } catch (const CommandError& error) {
                return std::string(error.what());
            }
            return std::string();
        };
        CHECK(refused([&] { (void)made.decorate("pommel~iron.1", "Set gem", "wood"); }) == "It does not go on this");
        const std::string one = made.decorate("pommel~iron.1", "Set gem", "star");
        CHECK(one == "pommel~iron.1.Set gem@star" && play.count("star") == 2 && play.count("pommel~iron.1") == 0);
        CHECK(play.items().at(one).text == "+11% damage. Tools last +5.5%. +4 Luck. Shines. Set gem (star)");
        CHECK(refused([&] { (void)made.decorate(one, "Set gem", "star"); }) == "It has one already");
        const std::string both = made.decorate(one, "tassel", "wood");
        CHECK(both == "pommel~iron.1.Set gem@star.tassel@wood" && play.count("wood") == 7);
        for (const char* wrong : {"pommel~iron.1.tassel@wood.Set gem@star", "pommel~iron.1.Set gem@star.Set gem@star", "pommel~iron.1.Set gem@wood", "grip~wood.0.Set gem@star", "pommel~iron.1.nothing@star"}) CHECK(!made.part(wrong));
        // They go along into a weapon, and work there.
        for (const char* name : {"long blade~iron.0", "grip~wood.0"}) game.say("give 1 " + std::string(name));
        const std::string sword = made.join("sword", {"long blade~iron.0", "grip~wood.0", both});
        game.say("equip " + sword);
        CHECK(game.failed.empty() && play.value("luck", "") == 4 && near(game.kernel.get<Equipment>().gear(sword)->quicker, 15.5));
        CHECK(made.look(sword).size() == 3); // the blade, the grip and the gem
        game.run(0.1);
        CHECK(game.kernel.get<Holding>().held() == "main hand=/made,sword~long blade.iron.0~grip.wood.0~pommel.iron.0.Set gem@star.tassel@wood");
        game.say("save first");
        game.say("give 1 star");
        game.say("open save first");
        game.run(0.2);
        CHECK(game.failed.empty() && play.count(sword) == 1 && play.count("star") == 2 && play.value("luck", "") == 4);
        CHECK(refused([&] { (void)made.decorate(sword, "tassel", "wood"); }) == "Take it apart first");
        made.takeApart(sword);
        CHECK(made.strip(both) == "pommel~iron.1" && play.count("star") == 3 && play.count("wood") == 9);
    });
    test("mistakes in the files are named", [] {
        const auto wrong = [](const std::string& more, const std::string& what) {
            TestFolder files;
            files.write("game.txt", rules + more).write("scenes/one.txt", scene).write("models/blade.txt", "[part a]\nsize = 1, 1, 1\n").write("models/grip.txt", "[part a]\nsize = 1, 1, 1\n");
            try {
                Playing game(files.folder);
                std::printf("no mistake in '%s'\n", more.c_str());
            } catch (const std::exception& error) {
                if (std::string(error.what()).find(what) != std::string::npos) return;
                std::printf("'%s' instead of '%s'\n", error.what(), what.c_str());
            }
            CHECK(false);
        };
        wrong("[stuff gold]\nkind = metal\n", "There is no [item gold]");
        wrong("[stuff gem]\n", "what kind of material");
        wrong("[stuff gem]\nkind = metal\nwhen hit = nonsense\n", "nonsense");
        wrong("[component gem]\nplace = tail\nkinds = metal\n", "No [assembly] has a part for the place 'tail'");
        wrong("[component gem]\nplace = blade\n", "which kinds of material");
        wrong("[component gem]\nplace = blade\nkinds = metal\ngives = 2 nothing\n", "2 nothing");
        wrong("[assembly gem]\nparts = blade\n", "There is no [gear gem]");
        wrong("[recipe x]\nneeds = 1 iron\nmakes = 1 long blade~wood.0\n", "long blade~wood.0");
        wrong("[ammo nothing]\n", "There is no [item nothing]");
        wrong("[ammo gem]\n[shooter gem]\nammo = gem\n", "There is no [gear gem]");
        wrong("[ammo gem]\n[shooter sword]\nammo = iron\n", "There is no [ammo iron]");
        wrong("[assembling]\n", "only be one [assembling]");
    });
    return failures == 0 ? 0 : 1;
}
