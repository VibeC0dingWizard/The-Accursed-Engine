// Made by AI
#include <algorithm>
#include <array>
#include <cmath>
#include <set>

#include "accursed/equipment/equipment.hpp"
#include "accursed/gameplay/gameplay.hpp"
#include "accursed/holding/holding.hpp"
#include "accursed/interface/interface.hpp"
#include "accursed/looks/dressing.hpp"
#include "accursed/looks/looks.hpp"
#include "accursed/outfits/outfits.hpp"
#include "accursed/mainmenu/main_menu.hpp"
#include "accursed/project/project.hpp"
#include "accursed/project/skin.hpp"
#include "accursed/rigging/rigging.hpp"
#include "accursed/saves/saves.hpp"
#include "playing.hpp"

using namespace accursed;

namespace {

const std::string body = "[part torso]\nposition = 0, 1, 0\nsize = 0.5, 1, 0.3\ncolor = #3060A0\n[part head]\nposition = 0, 1.75, 0\nsize = 0.5, 0.5, 0.5\ncolor = #D8A47F\n";
const std::string hat = "[part head]\nposition = 0, 1.75, 0\nsize = 0.5, 0.5, 0.5\n[part hat]\nposition = 0, 2.1, 0\nsize = 0.6, 0.2, 0.6\ncolor = #20A020\nattached to = head\n";
const std::string rules = "start = field\n[looks]\ntitle = Who are you?\n[look skin]\nreplaces = #D8A47F\nusual = Tan\ncolors = Dark #503020, Pale #F8E0D0\n"
                          "[look hat]\nchoice 1 = None\nchoice 2 = Green: looks/hat\n";
const std::string field = "environment = 3D\nkeeps = no\n[object floor]\nposition = 0, -1, 0\nsize = 20, 1, 20\nbody = still\n[object hero]\ncontrols = player\nmodel = hero\nposition = 0, 2, 0\n";

struct Game {
    TestFolder folder;
    Game(const std::string& more = "") {
        folder.write("game.txt", rules + more).write("scenes/field.txt", field).write("models/hero.txt", body).write("models/looks/hat.txt", hat);
    }
};
const Rig& rigOfPlayer(Playing& game) { return *game.kernel.get<Rigging>().rig(game.project().currentScene(), game.project().player()); }
bool redder(const Color& color, const Color& than) { return color.red > than.red; }

} // namespace

int main() {
    test("creatures with the body of the player each have looks of their own", [] {
        Game game;
        const std::string figure = "controls = npc\nmodel = hero\n";
        game.folder.write("scenes/field.txt", field + "[object ghoul]\nlooks = skin: Dark, Pale; hat\nposition = 3, 2, 0\nstarts = no\n" + figure + "[object plain]\nposition = -3, 2, 0\n" + figure);
        Playing playing(game.folder.folder);
        std::set<std::string> seen;
        const auto& outfits = playing.kernel.get<Outfits>();
        for (int i = 0; i < 12; ++i) {
            const Vec3 at{static_cast<double>(i), 1, 4};
            const ObjectId id = playing.project().make("ghoul", &at);
            const std::string looks = outfits.of(id);
            CHECK(looks == outfits.of(id) && looks.find("Tan") == std::string::npos);
            seen.insert(looks);
            playing.run(0.05);
            const Rig& rig = *playing.kernel.get<Rigging>().rig("field", id);
            const bool hatted = rig.pieces.size() > playing.kernel.get<Rigging>().rig("field", playing.project().find("plain")->id)->pieces.size();
            CHECK(hatted == (looks.find("Green") != std::string::npos));
        }
        CHECK(seen.size() == 4);
        CHECK(outfits.of(playing.project().find("plain")->id).empty());
        game.folder.write("scenes/field.txt", field + "[object ghoul]\nlooks = skin: Purple\nposition = 3, 2, 0\n" + figure);
        bool failed = false;
        try {
            Playing wrong(game.folder.folder);
        } catch (const std::exception& problem) {
            failed = std::string(problem.what()).find("Purple") != std::string::npos;
        }
        CHECK(failed);
    });
    test("what somebody wears shows on them, on creatures and on the player, instead of some looks", [] {
        const std::string figure = "controls = npc\nmodel = hero\nstarts = no\n", helmet = "[part head]\nposition = 0, 1.75, 0\nsize = 0.5, 0.5, 0.5\n[part plate]\nposition = 0, 2, 0\nsize = 0.6, 0.3, 0.6\ncolor = #808080\nattached to = head\n";
        const std::string more = "[value life]\nstart = 10\n[item helmet]\n[item crown]\n[item stick]\n[slot head]\n[gear helmet]\nslot = head\n[gear crown]\nslot = head\n[worn helmet]\nmodel = worn/helmet\ninstead of = hat\n[worn crown]\nmodel = worn/helmet\ncolors = #808080 is #FF0000\n[held stick]\nmodel = looks/hat\n";
        Game game(more);
        const auto scene = [&](const std::string& equips) { game.folder.write("scenes/field.txt", field + "[object ghoul]\nlooks = hat: Green\nequips = " + equips + "\nposition = 3, 2, 0\n" + figure); };
        game.folder.write("models/worn/helmet.txt", helmet);
        scene("head: helmet, crown, nothing; main hand: stick, nothing");
        Playing playing(game.folder.folder);
        const auto& outfits = playing.kernel.get<Outfits>();
        const auto pieces = [&](ObjectId id) { return playing.kernel.get<Rigging>().rig("field", id)->pieces.size(); };
        const std::size_t bare = pieces(playing.project().player());
        std::set<std::string> seen;
        for (int i = 0; i < 24; ++i) {
            const Vec3 at{static_cast<double>(i), 1, 4};
            const ObjectId id = playing.project().make("ghoul", &at);
            playing.run(0.05);
            const auto has = outfits.equipmentOf(id);
            const auto wears = [&](const std::string& thing) { return std::find(has.begin(), has.end(), thing) != has.end(); };
            for (const auto& thing : has) seen.insert(thing);
            // A helmet is instead of the hat, and a crown goes with it.
            CHECK(pieces(id) == bare + (wears("crown") ? 2 : 1));
            CHECK(playing.kernel.get<Holding>().armed(id) == wears("stick"));
            const int before = playing.kernel.get<Gameplay>().count("stick");
            CHECK(playing.kernel.get<Commands>().run("loot worn 0", {"field", playing.project().player(), id}));
            CHECK(playing.kernel.get<Gameplay>().count("stick") == before);
            CHECK(playing.kernel.get<Commands>().run("loot worn 1", {"field", playing.project().player(), id}));
            CHECK(playing.kernel.get<Gameplay>().count("stick") == before + (wears("stick") ? 1 : 0));
        }
        CHECK(seen.size() == 3);
        CHECK(playing.kernel.get<Gameplay>().count("helmet") > 0);
        auto& looks = playing.kernel.get<Looks>();
        looks.choose("hat=Green");
        playing.kernel.get<Equipment>().wear("helmet");
        playing.run(0.05);
        CHECK(pieces(playing.project().player()) == bare + 1);
        CHECK(looks.shown() == "hat=Green;worn=helmet" && looks.chosen() == "hat=Green");
        playing.kernel.get<Equipment>().wear("crown");
        playing.run(0.05);
        CHECK(pieces(playing.project().player()) == bare + 2);
        playing.kernel.get<Equipment>().takeOff("head");
        playing.run(0.05);
        CHECK(looks.shown() == "hat=Green");
        CHECK(playing.failed.empty());
        for (const auto& [equips, problem] : std::vector<std::pair<std::string, std::string>>{{"head: cap", "There is no [worn cap]"}, {"main hand: helmet", "There is no [held helmet]"}, {"head", "has places and things"}}) {
            scene(equips);
            bool failed = false;
            try {
                Playing wrong(game.folder.folder);
            } catch (const std::exception& error) {
                failed = std::string(error.what()).find(problem) != std::string::npos;
            }
            CHECK(failed);
        }
    });
    test("a body gets other colors and things to wear", [] {
        const Model model = parseModel(body, "hero");
        const auto cap = std::make_shared<const Model>(parseModel(hat, "hat"));
        const Recolor skin{{0xD8 / 255.0f, 0xA4 / 255.0f, 0x7F / 255.0f}, {0.2f, 0.1f, 0.1f}, {}};
        const Model now = dressed(model, {cap, cap}, {skin});
        CHECK(now.parts.size() == 4); // two hats with names of their own
        CHECK(now.parts[0].color.blue == model.parts[0].color.blue);
        CHECK(std::abs(now.parts[1].color.red - 0.2f) < 0.01f);
        CHECK(now.parts[2].attachedTo == "head" && now.parts[2].name != now.parts[3].name);
        CHECK(std::abs(now.parts[1].position.y - 1.75) < 1e-9 && std::abs(now.parts[1].size.x - 0.5) < 1e-9);
        // Only on the parts it is for.
        Recolor other = skin;
        other.parts = {"torso"};
        CHECK(dressed(model, {}, {other}).parts[1].color.red == model.parts[1].color.red);
    });
    test("paint goes over the skin of the body", [] {
        ModelPart part{.name = "head"};
        Image under = clearSkin(part, 16), over = clearSkin(part, 32);
        for (std::size_t i = 0; i < under.pixels.size(); ++i) under.pixels[i] = i % 4 == 3 ? 255 : 100;
        for (std::size_t i = 0; i < 4; ++i) over.pixels[i] = i == 0 || i == 3 ? 255 : 0;
        part.skin = std::make_shared<const Image>(under);
        ModelPart paint{.name = "head"};
        paint.skin = std::make_shared<const Image>(over);
        const Model now = dressed({"", {part}}, {std::make_shared<const Model>(Model{"", {paint}})}, {});
        CHECK(now.parts.size() == 1 && now.parts[0].skin->width == over.width);
        CHECK(now.parts[0].skin->pixels[0] == 255 && now.parts[0].skin->pixels[1] == 0 && now.parts[0].skin->pixels[4] == 100);
    });
    test("clothes go over a shape of the body, and keep their pattern there", [] {
        // Left of the middle the shirt is red, right of it green, and at the bottom there is a hole with bare skin.
        const Color skin{0.8f, 0.6f, 0.5f}, cloth{0.1f, 0.2f, 0.9f};
        ModelPart torso{.name = "torso", .position = {0, 1, 0}, .size = {1, 1, 0.5}, .color = cloth};
        Image shirt = clearSkin(torso, 32);
        for (int y = 0; y < 32; ++y) {
            for (int x = 0; x < 32; ++x) {
                const auto at = static_cast<std::size_t>(y * shirt.width + x) * 4;
                const std::array<int, 3> color = y >= 24 ? std::array{204, 153, 128} : x < 16 ? std::array{250, 0, 0} : std::array{0, 250, 0};
                for (std::size_t i = 0; i < 3; ++i) shirt.pixels[at + i] = static_cast<std::uint8_t>(color.at(i));
                shirt.pixels[at + 3] = 255;
            }
        }
        torso.skin = std::make_shared<const Image>(shirt);
        ModelPart sheet{.name = "front", .position = {0, 1, -0.3}, .size = {0.8, 0.96, 0.1}, .color = cloth};
        sheet.mesh = std::make_shared<const Mesh>(Mesh{{{-0.5, -0.5, 0}, {-0.5, 0.5, 0}, {0.5, 0.5, 0}, {0.5, -0.5, 0}}, {{0, 1, 2, 3}}});
        sheet.attachedTo = "torso";
        const std::vector shape{std::make_shared<const Model>(Model{"", {sheet}})};
        const auto seen = [&](const Model& model, double x, double y) {
            const ModelPart& part = model.parts.back();
            const auto spots = spotsOf(part, part.skin->width);
            std::size_t best = 0;
            double least = 9;
            for (std::size_t i = 0; i < spots.size(); ++i) {
                const double away = std::hypot(spots[i].point.x - x, spots[i].point.y - y);
                if (spots[i].used && away < least) least = away, best = i;
            }
            const auto& pixels = part.skin->pixels;
            return pixels[best * 4 + 3] < 128 ? std::string("own") : pixels[best * 4] > 200 && pixels[best * 4 + 1] < 60 ? "red" : pixels[best * 4 + 1] > 200 ? "green" : pixels[best * 4] > 180 ? "skin" : "other";
        };
        const Model plain{"", {torso}};
        const Model now = dressed(plain, {}, {}, 1, shape, skin);
        CHECK(now.parts.size() == 2 && now.parts[1].attachedTo == "torso");
        CHECK(seen(now, -0.2, 1.2) == "red" && seen(now, 0.2, 1.2) == "green" && seen(now, 0.2, 0.6) == "own");
        CHECK(seen(dressed(plain, {}, {}, 1, shape), 0.2, 0.6) == "skin");
        // An apron on the right half, and later armor on the left one that is painted, with nothing on the right.
        ModelPart apron{.name = "apron", .position = {0.25, 1, -0.27}, .size = {0.5, 1, 0.02}, .color = {0.95f, 0.1f, 0.1f}};
        apron.attachedTo = "torso";
        const Model aproned = dressed(plain, {std::make_shared<const Model>(Model{"", {apron}})}, {}, 1, shape, skin);
        CHECK(seen(aproned, 0.2, 1.2) == "red" && seen(aproned, 0.2, 0.6) == "red" && seen(aproned, -0.2, 0.6) == "own");
        ModelPart armor{.name = "torso", .position = {0, 1, 0}, .size = {1, 1, 0.5}};
        Image plate = clearSkin(armor, 32);
        for (int y = 0; y < 32; ++y) {
            for (int x = 0; x < 16; ++x) {
                const auto at = static_cast<std::size_t>(y * plate.width + x) * 4;
                plate.pixels[at + 1] = plate.pixels[at + 3] = 255;
            }
        }
        armor.skin = std::make_shared<const Image>(plate);
        const Model armored = dressed(aproned, {std::make_shared<const Model>(Model{"", {armor}})}, {});
        CHECK(seen(armored, -0.2, 1.2) == "green" && seen(armored, -0.2, 0.6) == "green" && seen(armored, 0.2, 1.2) == "red");
    });
    test("a look can be there only with a choice of another one", [] {
        Game files("[look gender]\nplayers only = yes\nchoice 1 = Man\nchoice 2 = Woman\n[look size]\nonly with = gender: Woman\nusual = Medium\nchoice 1 = Small: looks/hat\nchoice 2 = Medium: looks/hat, looks/hat\nchoice 3 = Large: looks/hat, looks/hat, looks/hat\n");
        Playing game(files.folder.folder);
        game.run(0.2);
        auto& looks = game.kernel.get<Looks>();
        auto& menus = game.kernel.get<Interface>();
        const auto line = [&](const std::string& title) {
            const auto& all = menus.menu()->choices;
            const auto found = std::find_if(all.begin(), all.end(), [&](const MenuChoice& one) { return one.text == title; });
            return found == all.end() ? nullptr : &*found;
        };
        CHECK(menus.menu() && line("Gender") && !line("Size"));
        const auto turn = [&](const std::string& title, int by) {
            const auto turned = line(title)->turned;
            turned(by);
            game.run(0.3);
        };
        turn("Gender", 1);
        CHECK(line("Size") && line("Size")->value() == "Medium" && looks.chosen() == "gender=Woman");
        turn("Size", 1);
        CHECK(looks.chosen() == "gender=Woman;size=Large");
        turn("Gender", 1);
        CHECK(!line("Size") && line("Gender")->value() == "Man");
        menus.close();
        game.run(0.2);
        const std::size_t man = rigOfPlayer(game).pieces.size();
        CHECK(game.say("wear gender: Woman") && rigOfPlayer(game).pieces.size() == man + 3);
        CHECK(game.say("wear size: Medium") && rigOfPlayer(game).pieces.size() == man + 2 && looks.chosen() == "gender=Woman");
        // Somebody else keeps it, whatever happens in the menu.
        std::string made;
        looks.edit(game.project().player(), "Ada", "gender=Woman;size=Small;hat=Green", [&](const std::string& now) { made = now; }, {"hat"});
        game.run(0.3);
        CHECK(menus.menu() && !line("Gender") && !line("Hat") && line("Size") && line("Size")->value() == "Small");
        const auto over = line("Start over")->chosen;
        over();
        menus.close();
        game.run(0.2);
        CHECK(made == "gender=Woman");
    });
    test("a new game asks, and the player sees each change", [] {
        Game files;
        Playing game(files.folder.folder);
        game.run(0.1);
        auto& looks = game.kernel.get<Looks>();
        auto& menus = game.kernel.get<Interface>();
        CHECK(looks.isOpen() && menus.menu() && menus.menu()->title == "Who are you?" && game.project().paused());
        CHECK(menus.menu()->choices.at(0).value() == "Tan");
        const std::size_t before = rigOfPlayer(game).pieces.size();
        menus.choose();
        CHECK(menus.menu()->choices.at(0).value() == "Dark");
        menus.move(1);
        menus.choose();
        CHECK(looks.chosen() == "skin=Dark;hat=Green");
        const Rig* shown = game.kernel.get<Rigging>().rig("looks room", 1);
        CHECK(shown && shown->pieces.size() == before + 1);
        menus.close();
        game.run(0.1);
        CHECK(!looks.isOpen() && !game.project().paused() && !game.kernel.get<World>().findScene("looks room"));
        CHECK(rigOfPlayer(game).pieces.size() == before + 1 && game.value("look skin") == "Dark");
        game.run(0.5);
        CHECK(!looks.isOpen()); // only once
        CHECK(game.say("looks"));
        CHECK(looks.isOpen());
    });
    test("the body stands where it stood, with or without a hat", [] {
        Game files;
        Playing game(files.folder.folder);
        const Vec3 head = rigOfPlayer(game).pieces.at(1).look.position;
        CHECK(game.say("wear hat: Green"));
        CHECK(std::abs(rigOfPlayer(game).pieces.at(1).look.position.y - head.y) < 1e-9);
        CHECK(!game.say("wear hat: Blue") || !game.failed.empty());
    });
    test("players mix colors of their own, and have another size", [] {
        Game files;
        files.folder.write("game.txt", "start = field\n[looks]\nown colors = yes\n[look skin]\npage = Head\nreplaces = #D8A47F\ncolors = Dark #503020\n[look build]\npage = Body\nsizes = Broad 1.5 1 1.2, Very small 0.8 0.5 0.8\n");
        Playing game(files.folder.folder);
        game.run(0.1);
        auto& looks = game.kernel.get<Looks>();
        auto& menus = game.kernel.get<Interface>();
        CHECK(menus.menu() && menus.menu()->tabs == std::vector<std::string>({"Head", "Body", "Own colors"}));
        const auto page = [&](std::size_t tab) {
            MenuData data = *menus.menu();
            data.tab = tab;
            data.refill(data);
            return data.choices;
        };
        CHECK(page(0)[0].value() == "Usual" && page(1)[0].text == "Build" && page(2)[0].value() == "Skin" && page(2)[1].value() == "216");
        page(2)[1].turned(1);
        CHECK(looks.chosen() == "skin=#E0A47F" && page(0)[0].value() == "#E0A47F");
        page(2)[3].turned(-1);
        CHECK(looks.chosen() == "skin=#E0A478" && game.value("look skin") == "#E0A478");
        page(1)[0].turned(1);
        menus.close();
        game.run(0.1);
        const Rig& rig = rigOfPlayer(game);
        CHECK(std::abs(rig.pieces.at(0).look.size.x - 0.75) < 1e-6 && std::abs(rig.pieces.at(0).look.size.y - 1) < 1e-6 && std::abs(rig.pieces.at(1).look.color.red - 224.0f / 255) < 0.02f);
        const std::string all = looks.chosen();
        looks.choose("");
        looks.choose(all + ";skin=#12;build=#FFFFFF");
        CHECK(looks.chosen() == all && all == "skin=#E0A478;build=Broad");
        // Feet stay where they were.
        looks.choose("build=Very small");
        CHECK(std::abs(rigOfPlayer(game).pieces.at(0).look.size.y - 0.5) < 1e-6);
    });
    test("looks are saved, and nonsense is left out", [] {
        Game files;
        Playing game(files.folder.folder);
        auto& looks = game.kernel.get<Looks>();
        looks.choose("skin=Pale;hat=Crown;wings=Yes;;=;hat");
        CHECK(looks.chosen() == "skin=Pale");
        const SaveData saved = game.project().save();
        looks.choose("");
        CHECK(looks.chosen().empty());
        game.project().restore(saved);
        game.run(0.1);
        CHECK(looks.chosen() == "skin=Pale" && !looks.isOpen());
        CHECK(redder(rigOfPlayer(game).pieces.at(1).look.color, {0.9f, 0, 0}));
    });
    test("each new world begins with it, but not the main menu", [] {
        Game files("[main menu]\n");
        Playing game(files.folder.folder);
        auto& looks = game.kernel.get<Looks>();
        auto& menu = game.kernel.get<MainMenu>();
        game.run(0.3);
        CHECK(menu.isOpen() && !looks.isOpen());
        menu.make({.name = "One", .type = "", .seed = "", .choices = {}});
        game.run(0.3);
        CHECK(!menu.isOpen() && looks.isOpen());
        CHECK(game.say("wear skin: Dark"));
        game.kernel.get<Interface>().closeAll();
        game.run(0.1);
        menu.open();
        game.run(0.3);
        CHECK(menu.isOpen() && !looks.isOpen());
        menu.play("One");
        game.run(0.3);
        CHECK(!menu.isOpen() && !looks.isOpen() && looks.chosen() == "skin=Dark");
    });
    test("a form is another body for a while", [] {
        const std::string more = "[value speedy]\n[form wolf]\nmodel = forms/wolf\nwhen starts = add 5 speedy\nwhen ends = add -5 speedy\n[form bat]\nmodel = forms/wolf\nflies = 6\n";
        Game files(more);
        files.folder.write("models/forms/wolf.txt", "[part torso]\nposition = 0, 1, 0\nsize = 0.7, 0.7, 1\ncolor = #303030\n[part head]\nposition = 0, 1.6, -0.3\nsize = 0.4, 0.4, 0.6\ncolor = #303030\n[part tail]\nposition = 0, 1, 0.8\nsize = 0.1, 0.1, 0.6\ncolor = #303030\nattached to = torso\n[part tip]\nposition = 0, 1, 1.2\nsize = 0.1, 0.1, 0.2\ncolor = #303030\nattached to = tail\n");
        Playing game(files.folder.folder);
        game.run(0.5);
        game.kernel.get<Interface>().closeAll();
        game.run(0.5);
        auto& looks = game.kernel.get<Looks>();
        const auto value = [&](const char* name) { return game.kernel.get<Commands>().read(name, {}).value_or("?"); };
        CHECK(game.say("wear hat: Green") && value("form") == "myself");
        const std::size_t own = rigOfPlayer(game).joints.size();
        CHECK(game.say("become wolf") && value("form") == "wolf" && value("speedy") == "5" && rigOfPlayer(game).joints.size() != own);
        CHECK(looks.chosen() == "hat=Green" && looks.shown() == "hat=Green;form=wolf");
        CHECK(game.say("become wolf") && value("speedy") == "5" && !game.say("become dragon"));
        // Saved, without starting again.
        const SaveData saved = game.project().save();
        CHECK(game.say("become myself") && value("speedy") == "0" && rigOfPlayer(game).joints.size() == own);
        game.project().restore(saved);
        game.run(0.2);
        CHECK(value("form") == "wolf" && value("speedy") == "5" && looks.chosen() == "hat=Green");
        // One form after the other ends the first.
        CHECK(game.say("become bat") && value("speedy") == "0");
        game.run(1);
        const double low = game.at("hero").y;
        game.key("space", true);
        game.run(1);
        const double high = game.at("hero").y;
        game.key("space", false);
        game.run(0.5);
        CHECK(high > low + 5 && game.at("hero").y > high - 1.6);
        CHECK(game.say("become myself"));
        game.run(1.5);
        CHECK(game.at("hero").y < low + 0.1);
    });
    test("mistakes in the files are named", [] {
        for (const std::string more : {"[look eyes]\n", "[look eyes]\nreplaces = #FFFFFF\n", "[look eyes]\nreplaces = #FFFFFF\ncolors = Red\n", "[look eyes]\nchoice 1 = A: looks/nothing\n", "[look hat]\nchoice 1 = A\n", "[look form]\nchoice 1 = A\n", "[look chest]\nunder clothes = yes\nnever shows = hat\nchoice 1 = A\n", "[look chest]\nnever shows = skin\nchoice 1 = A\n", "[look chest]\nonly with = hat: Blue\nchoice 1 = A\n", "[look chest]\nonly with = hat\nchoice 1 = A\n", "[look chest]\nusual = B\nchoice 1 = A\n", "[look eyes]\nchoice 1 = A\nchoice 2 = A\n", "[form wolf]\n", "[form wolf]\nmodel = hero\nflies = -1\n", "[form wolf]\nmodel = hero\nwhen ends = dance\n"}) {
            Game files(more);
            bool said = false;
            try {
                Playing game(files.folder.folder);
                said = !game.project().problem().empty();
            } catch (const std::exception&) {
                said = true;
            }
            CHECK(said);
        }
    });
    return failures == 0 ? 0 : 1;
}
