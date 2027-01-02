// Made by AI
#include "people_files.hpp"

#include <algorithm>
#include <cmath>
#include <sstream>

#include "accursed/commands/commands.hpp"

namespace accursed {

namespace {

std::vector<std::string> parts(const std::string& text, char between) {
    std::vector<std::string> all;
    std::istringstream words(text);
    for (std::string one; std::getline(words, one, between);) {
        if (one = trimmed(one); !one.empty()) all.push_back(one);
    }
    return all;
}

// Reads the settings of one section, and says where a mistake is.
class Reading {
public:
    explicit Reading(const Section& section) : section_(section), fields_(section) {}

    [[noreturn]] void wrong(const std::string& what) const { throw ProjectError(section_.file, section_.line, what); }
    std::string text(const std::string& key, const std::string& usual = "") { return fields_.text(key, usual); }
    std::vector<std::string> list(const std::string& key) { return parts(fields_.text(key, ""), ','); }
    // Things to say or do can have a comma in them.
    std::vector<std::string> lines(const std::string& key) { return parts(fields_.text(key, ""), '|'); }
    double number(const std::string& key, double usual, double least, double most) {
        const double value = fields_.number(key, usual);
        if (value < least || value > most) wrong("'" + key + "' should be from " + textOf(least) + " to " + textOf(most));
        return value;
    }
    bool yes(const std::string& key, bool usual) { return fields_.yes(key, usual); }
    // "hat: Cap, Wide hat; beard"
    LookPools looks(const std::string& key) {
        LookPools all;
        for (const auto& one : parts(fields_.text(key, ""), ';')) {
            const auto colon = one.find(':');
            all[trimmed(one.substr(0, colon))] = colon == std::string::npos ? std::vector<std::string>{} : parts(one.substr(colon + 1), ',');
        }
        return all;
    }
    // "AI_crypt: a crypt, AI_tower: a tower"
    std::map<std::string, std::string> pairs(const std::string& key) {
        std::map<std::string, std::string> all;
        for (const auto& one : list(key)) {
            const auto colon = one.find(':');
            if (colon == std::string::npos) wrong("'" + key + "' has pairs such as: crypt: an old crypt");
            all[trimmed(one.substr(0, colon))] = trimmed(one.substr(colon + 1));
        }
        return all;
    }
    // "friendly 0.2, crabby -0.3"
    std::map<std::string, double> amounts(const std::string& key) {
        std::map<std::string, double> all;
        for (const auto& one : list(key)) {
            const auto space = one.rfind(' ');
            const auto value = space == std::string::npos ? std::nullopt : numberIn(trimmed(one.substr(space + 1)));
            if (!value) wrong("'" + key + "' has names with a number, such as: friendly 0.2, crabby -0.3");
            all[trimmed(one.substr(0, space))] = *value;
        }
        return all;
    }
    // "3 armor, -10 most mana"
    std::vector<std::pair<std::string, double>> gifts(const std::string& key) {
        std::vector<std::pair<std::string, double>> all;
        for (const auto& one : list(key)) {
            const auto space = one.find(' ');
            const auto value = numberIn(one.substr(0, space));
            if (!value || space == std::string::npos) wrong("'" + key + "' has numbers with a name, such as: 3 armor, -10 most mana");
            all.emplace_back(trimmed(one.substr(space + 1)), *value);
        }
        return all;
    }
    void finish() { fields_.finish(); }

private:
    const Section& section_;
    Fields fields_;
};

Hiring hiringOf(Reading& from) {
    Hiring made;
    made.title = from.text("hire title", made.title);
    made.needs = from.text("hire needs");
    made.pays = from.text("hire pays");
    made.lasts = from.number("hire lasts", made.lasts, 1, 1000000);
    return made;
}

PeopleKind readEverybody(const Section& section) {
    Reading from(section);
    PeopleKind made{.file = section.file, .line = section.line};
    made.objects = from.list("objects");
    if (made.objects.empty() || made.objects.size() > 3) from.wrong("Say which object they are, and then perhaps those for children and babies, such as: objects = villager, child, baby");
    for (std::string one : from.list("live in")) {
        // "town 14" has at least 14.
        if (const auto space = one.rfind(' '); space != std::string::npos) {
            if (const auto number = numberIn(one.substr(space + 1)); number && *number >= 0 && *number <= 100) {
                one = trimmed(one.substr(0, space));
                made.leastIn[one] = static_cast<int>(*number);
            }
        }
        made.livesIn.push_back(one);
    }
    if (made.livesIn.empty()) from.wrong("Say where they live, such as: live in = village");
    made.beds = from.list("beds");
    made.perBed = from.number("for each bed", made.perBed, 0, 10);
    made.least = static_cast<int>(from.number("least", made.least, 0, 100));
    made.most = static_cast<int>(from.number("most", std::max(made.most, made.least), 1, 100));
    for (const auto& [place, least] : made.leastIn) made.most = std::max(made.most, least);
    if (made.most < made.least) from.wrong("'most' should not be less than 'least'");
    made.women = from.list("women");
    made.men = from.list("men");
    made.families = from.list("families");
    if (made.women.empty() || made.men.empty()) from.wrong("They need names, such as: women = Ada, Mara and men = Tom, Bran");
    made.never = from.looks("never");
    made.womenNever = from.looks("women never");
    made.menNever = from.looks("men never");
    made.childrenNever = from.looks("children never");
    made.womenWear = from.looks("women wear");
    made.menWear = from.looks("men wear");
    made.old = from.looks("old");
    made.later = from.looks("later");
    made.laterSince = static_cast<int>(from.number("later since version", 0, 0, 1000000));
    made.styles = from.number("style from", made.styles, 0, 200);
    made.together = from.number("same race", made.together, 0, 1);
    made.usually = from.amounts("usually");
    made.children = from.number("children", made.children, 0, 1);
    made.traits = from.number("traits", made.traits, 0, 1);
    made.friends = from.number("friends from", made.friends, -100, 200);
    made.follows = from.number("follow from", made.follows, -100, 200);
    made.reach = from.number("reach", made.reach, 16, 200);
    made.greets = from.lines("greets");
    made.agrees = from.lines("agrees");
    made.refuses = from.lines("refuses");
    made.thanks = from.lines("thanks");
    made.declines = from.lines("declines");
    made.knows = from.pairs("knows");
    made.gives = from.lines("gives");
    made.givesEvery = from.number("gives every", made.givesEvery, 1, 1000000);
    made.punishes = from.text("punishes");
    made.angryFor = from.number("angry for", made.angryFor, 0, 100000);
    made.offense = from.number("offense", made.offense, 0, 200);
    made.hurt = from.lines("hurt");
    made.hiring = hiringOf(from);
    from.finish();
    return made;
}

PersonalKind readPersonal(const Section& section) {
    Reading from(section);
    PersonalKind made{.name = section.name, .file = section.file, .line = section.line};
    if (made.name.empty()) from.wrong("This needs a name, such as [" + section.kind + " " + (section.kind == "job" ? "farmer" : section.kind == "race" ? "elf" : section.kind == "age" ? "60" : section.kind == "mood" ? "happy" : "friendly") + "]");
    made.title = from.text("title", made.name);
    made.text = from.text("text");
    made.says = from.lines("says");
    if (section.kind != "mood") {
        made.share = from.number("share", made.share, 0, 1000);
        made.likes = from.list("likes");
        made.dislikes = from.list("dislikes");
        made.pace = from.number("pace", made.pace, 0.1, 5);
        made.wears = from.looks("wears");
    }
    if (section.kind == "mood") made.mood = from.number("from", -100, -100, 100);
    else {
        made.mood = from.number("mood", 0, -100, 100);
        made.wins = from.number("wins", made.wins, 0, 10);
        made.loses = from.number("loses", made.loses, 0, 10);
    }
    if (section.kind == "race") {
        if (made.name.find_first_of(";=^|~") != std::string::npos) from.wrong("The name of a race can not have ; = ^ | or ~ in it");
        made.object = from.text("object");
        made.shown = from.yes("shown", true);
        made.nights = from.yes("nights", false);
        made.layer = from.yes("layer", false);
        made.layerSince = static_cast<int>(from.number("layer since version", 0, 0, 1000000));
        if (made.layer && !made.object.empty()) from.wrong("With layer = yes, their object is that of the race below");
        made.marks = from.list("marks");
        for (const auto& look : made.marks) {
            if (const auto found = made.wears.find(look); found == made.wears.end() || found->second.empty()) from.wrong("'" + look + "' is one of the 'marks', so 'wears' needs choices for it");
        }
        made.playersWhen = from.text("players when");
        made.forPlayers = from.yes("players", !made.playersWhen.empty());
        if (made.forPlayers && made.layer == made.playersWhen.empty()) from.wrong(made.layer ? "Say when a player is one, such as: players when = vampire >= 1" : "Players choose a race, so 'players when' is only for one with layer = yes");
        made.playersWear = from.looks("players wear");
        made.whenChosen = from.text("when chosen");
        made.creatures = from.gifts("creatures");
        made.whenLeft = from.text("when left");
        made.villages = from.number("villages", 0, 0, 1);
        made.since = static_cast<int>(from.number("since version", 0, 0, 1000000));
    }
    if (section.kind == "race" || section.kind == "blend") made.gives = from.gifts("gives");
    if (section.kind == "age") {
        const auto years = numberIn(made.name);
        if (!years || *years < 0 || *years > 200) from.wrong("The name is the years at which it begins, such as [age 60]");
        made.from = static_cast<int>(*years);
        made.stops = from.number("stops working", 0, 0, 1);
        made.stopsAs = from.text("works as");
        if (made.stops > 0 && made.stopsAs.empty()) from.wrong("'stops working' needs 'works as', the name of the [job] that they have then");
        made.mainHand = from.text("holds main hand");
    }
    if (section.kind == "job") {
        made.places = from.list("places");
        made.most = static_cast<int>(from.number("most", 0, 0, 100));
        made.least = static_cast<int>(from.number("least", 0, 0, 100));
        made.leastSince = static_cast<int>(from.number("least since version", 0, 0, 1000000));
        made.trade = from.text("trade");
        made.tradeTitle = from.text("trade title", made.tradeTitle);
        made.hiring = hiringOf(from);
        made.mainHand = from.text("holds main hand");
        made.offHand = from.text("holds off hand");
        made.equips = from.looks("equips");
        made.races = from.list("races");
        made.notRaces = from.list("not for");
        made.since = static_cast<int>(from.number("since version", 0, 0, 1000000));
        made.ray = from.text("fights ray");
        made.nights = from.yes("up at night", false);
        made.fights = from.text("fights");
        made.fightsEvery = from.number("fights every", made.fightsEvery, 0.1, 1000);
        made.fightsReach = from.number("fights reach", made.fightsReach, 0.5, 60);
        made.sees = from.number("sees", made.sees, 1, 100);
    }
    from.finish();
    return made;
}

WayKind readWay(const Section& section) {
    Reading from(section);
    WayKind made{.name = section.name, .file = section.file, .line = section.line};
    if (made.name.empty()) from.wrong("This needs a name, such as [way joke]");
    made.title = from.text("title", made.name);
    made.chance = from.number("chance", made.chance, 0, 1);
    made.needs = from.number("needs", made.needs, -100, 200);
    made.hearts = from.number("hearts", made.hearts, 0, 100);
    made.fails = from.number("fails", made.fails, 0, 100);
    made.mood = from.number("mood", made.mood, 0, 100);
    made.fits = from.amounts("fits");
    made.good = from.lines("good");
    made.bad = from.lines("bad");
    made.tells = from.yes("tells of places", false);
    made.grownUps = from.yes("only grown ups", false);
    made.children = from.yes("only children", false);
    made.when = from.text("when");
    if (made.good.empty() || made.bad.empty()) from.wrong("Say what they answer, with 'good' and 'bad'. More than one have a | between them");
    from.finish();
    return made;
}

} // namespace

PeopleFiles readPeople(const GameData& game) {
    PeopleFiles made;
    for (const auto& [scene, section] : game.others) {
        const auto add = [&, &section = section](auto& all, auto one) {
            if (std::any_of(all.begin(), all.end(), [&](const auto& other) { return other.name == one.name; })) throw ProjectError(section.file, section.line, "There already is a [" + section.kind + " " + one.name + "]");
            all.push_back(std::move(one));
        };
        if (section.kind == "people") {
            if (made.there) throw ProjectError(section.file, section.line, "There can only be one [people]");
            made.there = true;
            made.people = readEverybody(section);
        } else if (section.kind == "job") add(made.jobs, readPersonal(section));
        else if (section.kind == "personality") add(made.personalities, readPersonal(section));
        else if (section.kind == "trait") add(made.traits, readPersonal(section));
        else if (section.kind == "race") add(made.races, readPersonal(section));
        else if (section.kind == "blend") add(made.blends, readPersonal(section));
        else if (section.kind == "age") add(made.ages, readPersonal(section));
        else if (section.kind == "mood") add(made.moods, readPersonal(section));
        else if (section.kind == "way") add(made.ways, readWay(section));
    }
    std::stable_sort(made.moods.begin(), made.moods.end(), [](const PersonalKind& a, const PersonalKind& b) { return a.mood < b.mood; });
    std::stable_sort(made.ages.begin(), made.ages.end(), [](const PersonalKind& a, const PersonalKind& b) { return a.from < b.from; });
    for (auto& blend : made.blends) {
        for (const auto& race : made.races) {
            for (const auto& layer : made.races) {
                if (!race.layer && layer.layer && blend.name == race.name + " " + layer.name) blend.blendRace = race.name, blend.blendLayer = layer.name;
            }
        }
        if (blend.blendRace.empty()) throw ProjectError(blend.file, blend.line, "[blend " + blend.name + "] needs the name of a [race] and then of one with layer = yes, such as [blend elf vampire]");
    }
    if (!made.there) return made;
    for (const auto& one : made.ages) {
        if (!one.stopsAs.empty() && std::none_of(made.jobs.begin(), made.jobs.end(), [&](const PersonalKind& job) { return job.name == one.stopsAs; })) throw ProjectError(one.file, one.line, "There is no [job " + one.stopsAs + "]");
    }
    std::vector<std::string> objects = made.people.objects;
    for (const auto& race : made.races) {
        if (!race.object.empty()) objects.push_back(race.object);
    }
    for (const auto& object : objects) {
        for (const auto& [name, scene] : game.scenes) {
            const auto found = std::find_if(scene.objects.begin(), scene.objects.end(), [&](const ObjectData& one) { return one.name == object; });
            if (scene.landscape && found != scene.objects.end() && (!found->npc || found->starts)) throw ProjectError(found->file, found->line, "'" + object + "' is one of the people, so it needs 'controls = npc' and 'starts = no'");
        }
        if (std::none_of(game.scenes.begin(), game.scenes.end(), [&](const auto& scene) { return std::any_of(scene.second.objects.begin(), scene.second.objects.end(), [&](const ObjectData& one) { return one.name == object; }); })) throw ProjectError(made.people.file, made.people.line, "There is no [object " + object + "]");
    }
    for (const auto& way : made.ways) {
        for (const auto& [name, unused] : way.fits) {
            const auto is = [&wanted = name](const auto& all) { return std::any_of(all.begin(), all.end(), [&](const auto& one) { return one.name == wanted; }); };
            if (!is(made.personalities) && !is(made.traits) && !is(made.races) && !is(made.moods)) throw ProjectError(way.file, way.line, "There is no [personality], [trait], [race] or [mood] named '" + name + "'");
        }
    }
    return made;
}

} // namespace accursed
