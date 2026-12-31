// Made by AI
#include "town_files.hpp"

#include <algorithm>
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
[[noreturn]] void wrong(const Section& section, const std::string& what) { throw ProjectError(section.file, section.line, what); }

double within(const Section& section, Fields& fields, const std::string& key, double usual, double least, double most) {
    const double value = fields.number(key, usual);
    if (!(value >= least && value <= most)) wrong(section, "'" + key + "' should be from " + textOf(least) + " to " + textOf(most));
    return value;
}

TownSettings readSettings(const Section& section) {
    Fields fields(section);
    TownSettings made{.file = section.file, .line = section.line};
    made.doors = parts(fields.text("doors", ""), ',');
    made.beds = parts(fields.text("beds", ""), ',');
    for (const auto& one : parts(fields.text("groups", ""), ',')) {
        const auto colon = one.find(':');
        if (colon == std::string::npos) wrong(section, "'groups' has names with blocks, such as: seats: chair/bench, light: lamp/torch");
        made.groups[trimmed(one.substr(0, colon))] = parts(one.substr(colon + 1), '/');
    }
    made.reach = within(section, fields, "reach", made.reach, 16, 400);
    made.dayLength = within(section, fields, "day length", made.dayLength, 10, 1000000);
    made.outlaw = fields.text("outlaw", "");
    made.outlawBelow = within(section, fields, "outlaw below", made.outlawBelow, -100000, 0);
    made.takes = fields.text("treasury for", "");
    made.storage = fields.text("treasury needs", "");
    made.gives = fields.text("treasury gives", "");
    made.visitors = parts(fields.text("visitors", ""), ',');
    made.visitorsNeed = fields.text("visitors need", "");
    if (!made.visitors.empty() && made.visitorsNeed.empty()) wrong(section, "Visitors need a kind of building to sleep in, such as: visitors need = inn");
    made.visitorChance = within(section, fields, "visitor chance", made.visitorChance, 0, 1);
    made.visitorStays = static_cast<int>(within(section, fields, "visitor stays", made.visitorStays, 1, 1000));
    fields.finish();
    return made;
}

HousingKind readHousing(const Section& section) {
    Fields fields(section);
    HousingKind made{.name = section.name, .file = section.file, .line = section.line};
    if (made.name.empty()) wrong(section, "This needs a name, such as [housing inn]");
    made.title = fields.text("title", made.name);
    made.text = fields.text("text", "");
    for (const auto& one : parts(fields.text("needs", ""), ',')) {
        const auto space = one.find(' ');
        const auto count = numberIn(one.substr(0, space));
        if (space == std::string::npos || !count || *count < 1 || *count > 1000) wrong(section, "'needs' has numbers and blocks, such as: needs = 4 bed, 1 oven");
        made.needs.push_back({trimmed(one.substr(space + 1)), static_cast<int>(*count)});
    }
    if (made.needs.empty()) wrong(section, "Say what stands in it, such as: needs = 4 bed, 1 oven");
    made.mood = within(section, fields, "mood", 0, -100, 100);
    made.coins = within(section, fields, "coins", 0, -100000, 100000);
    made.most = static_cast<int>(within(section, fields, "most", 0, 0, 1000));
    fields.finish();
    return made;
}

RankKind readRank(const Section& section) {
    Fields fields(section);
    RankKind made{.name = section.name, .file = section.file, .line = section.line};
    if (made.name.empty()) wrong(section, "This needs a name, such as [rank noble]");
    made.title = fields.text("title", made.name);
    made.text = fields.text("text", "");
    made.hearts = within(section, fields, "hearts", 0, 0, 1000000);
    made.people = static_cast<int>(within(section, fields, "people", 0, 0, 1000));
    made.buildings = static_cast<int>(within(section, fields, "buildings", 0, 0, 1000));
    made.needs = parts(fields.text("needs", ""), ',');
    made.when = fields.text("when", "");
    made.reached = fields.text("when reached", "");
    fields.finish();
    return made;
}

LawKind readLaw(const Section& section) {
    Fields fields(section);
    LawKind made{.name = section.name, .file = section.file, .line = section.line};
    if (made.name.empty()) wrong(section, "This needs a name, such as [law taxes]");
    made.title = fields.text("title", made.name);
    made.text = fields.text("text", "");
    made.rank = fields.text("rank", "");
    for (int i = 1;; ++i) {
        const std::string line = fields.text("choice " + std::to_string(i), "");
        if (line.empty()) break;
        const auto colon = line.find(':');
        LawKind::Choice choice{.title = trimmed(line.substr(0, colon))};
        for (const auto& one : parts(colon == std::string::npos ? "" : line.substr(colon + 1), ',')) {
            const auto space = one.rfind(' ');
            const std::optional<double> parsed = space == std::string::npos ? std::nullopt : numberIn(trimmed(one.substr(space + 1)));
            const bool value = parsed.has_value();
            const double amount = parsed.value_or(0.0);
            const std::string what = trimmed(one.substr(0, space));
            const bool rate = what == "newcomers" || what == "weddings" || what == "births";
            if (!value || (what != "coins" && what != "mood" && !rate)) wrong(section, "A choice has a title, and then coins, mood, newcomers, weddings or births, such as: choice 1 = High: coins 3, mood -6");
            (what == "coins" ? choice.coins : what == "mood" ? choice.mood : choice.rates[what]) = amount;
        }
        made.choices.push_back(std::move(choice));
    }
    if (made.choices.size() < 2) wrong(section, "This needs 'choice 1' and 'choice 2', such as: choice 1 = High: coins 3, mood -6");
    made.usual = static_cast<std::size_t>(within(section, fields, "usual", 1, 1, static_cast<double>(made.choices.size()))) - 1;
    fields.finish();
    return made;
}

} // namespace

TownFiles readTowns(const GameData& game) {
    TownFiles made;
    const Section* first = nullptr;
    const auto once = [](const auto& all, const Section& section) {
        if (std::any_of(all.begin(), all.end(), [&](const auto& one) { return one.name == section.name; })) wrong(section, "There are two [" + section.kind + " " + section.name + "]");
    };
    for (const auto& [scene, section] : game.others) {
        const bool own = section.kind == "towns";
        if (!own && section.kind != "housing" && section.kind != "rank" && section.kind != "law") continue;
        if (!scene.empty()) wrong(section, "This belongs in game.txt, because it is for all scenes");
        if (!first) first = &section;
        if (own) {
            if (made.there) wrong(section, "There can only be one [towns]");
            made.settings = readSettings(section);
            made.there = true;
        } else if (section.kind == "housing") {
            once(made.housing, section);
            made.housing.push_back(readHousing(section));
        } else if (section.kind == "rank") {
            once(made.ranks, section);
            made.ranks.push_back(readRank(section));
        } else {
            once(made.laws, section);
            made.laws.push_back(readLaw(section));
        }
    }
    if (!made.there) {
        if (first) wrong(*first, "This needs a [towns] in game.txt");
        return made;
    }
    const auto known = [&](const auto& all, const std::string& name, const std::string& kind, const std::string& file, int line) {
        if (!name.empty() && std::none_of(all.begin(), all.end(), [&](const auto& one) { return one.name == name; })) throw ProjectError(file, line, "There is no [" + kind + " " + name + "]");
    };
    known(made.ranks, made.settings.takes, "rank", made.settings.file, made.settings.line);
    known(made.housing, made.settings.storage, "housing", made.settings.file, made.settings.line);
    for (const auto& law : made.laws) known(made.ranks, law.rank, "rank", law.file, law.line);
    for (const auto& rank : made.ranks) {
        for (const auto& need : rank.needs) known(made.housing, need, "housing", rank.file, rank.line);
    }
    return made;
}

} // namespace accursed
