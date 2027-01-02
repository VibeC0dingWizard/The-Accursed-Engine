// Made by AI
#include "accursed/assembly/assembly.hpp"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <map>
#include <set>
#include <sstream>
#include <utility>

#include "accursed/commands/commands.hpp"
#include "accursed/equipment/equipment.hpp"
#include "accursed/holding/holding.hpp"
#include "accursed/interface/interface.hpp"
#include "accursed/kernel/kernel.hpp"
#include "accursed/project/assets.hpp"
#include "accursed/project/project.hpp"
#include "accursed/stations/stations.hpp"
#include "accursed/tools/tools.hpp"

namespace accursed {

namespace {

// ---- Numbers worth changing ----
constexpr int bestQuality = 99, mostHones = 99, greatestStrength = 9999;
constexpr std::size_t mostParts = 12;
constexpr std::size_t mostMixed = 2;       // materials in one part
constexpr double wornToMend = 0.05;        // how much of a tool has to be used up before mending does anything
constexpr double wornToTakeApart = 0.25;   // and more than this has to be mended before it is taken apart
constexpr std::size_t titlesNamed = 2;     // enchantments in a title

constexpr std::size_t longestShape = 380; // letters. What is longer shows without its ornaments, because it goes over the network
constexpr char between = '.', mixed = '+', holds = '@'; // see nameOf

std::vector<std::string> piecesOf(const std::string& text, char sign) {
    std::vector<std::string> all;
    std::istringstream pieces(text);
    for (std::string piece; std::getline(pieces, piece, sign);) all.push_back(piece);
    return all;
}
std::vector<std::string> listOf(const std::string& text) {
    std::vector<std::string> all;
    for (const auto& piece : piecesOf(text, ',')) {
        if (!trimmed(piece).empty()) all.push_back(trimmed(piece));
    }
    return all;
}
std::optional<int> wholeIn(const std::string& text, int least, int most) {
    if (text.empty() || text.size() > 5 || !std::all_of(text.begin(), text.end(), [](unsigned char sign) { return std::isdigit(sign) != 0; })) return std::nullopt;
    const int number = std::stoi(text);
    return number < least || number > most ? std::nullopt : std::optional(number);
}
std::string joined(const std::vector<std::string>& all, const std::string& sign) {
    std::string text;
    for (const auto& one : all) text += (text.empty() ? "" : sign) + one;
    return text;
}
std::string started(std::string text) { // with a capital letter
    if (!text.empty()) text[0] = static_cast<char>(std::toupper(static_cast<unsigned char>(text[0])));
    return text;
}
std::string within(std::string text) { // without one
    if (text.size() > 1 && std::islower(static_cast<unsigned char>(text[1]))) text[0] = static_cast<char>(std::tolower(static_cast<unsigned char>(text[0])));
    return text;
}
double rounded(double number) { return std::round(number * 10) / 10; }

// Everything about a part but its component, such as "steel+silver.3.h1-0-0.flames:12.x90".
std::string restOf(const MadePart& part) {
    std::string text = joined(part.materials, std::string(1, mixed)) + between + std::to_string(part.quality);
    if (part.hones != std::array<int, 3>{}) text += std::string(1, between) + "h" + std::to_string(part.hones[0]) + "-" + std::to_string(part.hones[1]) + "-" + std::to_string(part.hones[2]);
    for (const auto& one : part.ornaments) text += between + one.name + holds + one.material;
    for (const auto& one : part.enchantments) text += between + one.name + ":" + std::to_string(one.strength);
    if (part.charge > 0) text += std::string(1, between) + "x" + std::to_string(part.charge);
    return text;
}
std::optional<MadePart> partIn(const std::string& component, const std::string& rest) {
    const std::vector<std::string> all = piecesOf(rest, between);
    const auto quality = all.size() < 2 ? std::nullopt : wholeIn(all[1], 0, bestQuality);
    if (!quality) return std::nullopt;
    MadePart part{.component = component, .materials = piecesOf(all[0], mixed), .quality = *quality};
    for (std::size_t i = 2; i < all.size(); ++i) {
        const auto line = all[i].rfind(':'), sign = all[i].find(holds);
        if (line != std::string::npos) {
            const auto strength = wholeIn(all[i].substr(line + 1), 1, greatestStrength);
            if (!strength) return std::nullopt;
            part.enchantments.push_back({all[i].substr(0, line), *strength});
        } else if (sign != std::string::npos) part.ornaments.push_back({all[i].substr(0, sign), all[i].substr(sign + 1)});
        else if (all[i].starts_with("h")) {
            const std::vector<std::string> hones = piecesOf(all[i].substr(1), '-');
            if (hones.size() != 3) return std::nullopt;
            for (std::size_t k = 0; k < 3; ++k) {
                const auto times = wholeIn(hones[k], 0, mostHones);
                if (!times) return std::nullopt;
                part.hones[k] = *times;
            }
        } else if (all[i].starts_with("x")) {
            const auto charge = wholeIn(all[i].substr(1), 1, greatestStrength);
            if (!charge) return std::nullopt;
            part.charge = *charge;
        } else return std::nullopt;
    }
    // Only one name for the same thing.
    return restOf(part) == rest ? std::optional(part) : std::nullopt;
}

// One [stuff].
struct MaterialKind {
    // What is different in one place.
    struct Use {
        double good = 1; // how many times its numbers and its bonus
        std::optional<double> hits, guards;
        std::string whenHit, text;
        double strength = 0;
    };
    std::string item, title, kind, text, station;
    Color color{1, 1, 1};
    double skill = 0;                            // the least one needs
    std::string whenMade;                        // commands for each part of it that somebody makes or makes better
    double guards = 0;                           // of the main part of armor
    double hits = 0;                             // of a blade or a head of it
    int level = 0;                               // the same for digging
    double times = 1, lasts = 0;
    double bonus = 1;                            // how many times as much its other parts help
    double weight = 1;                           // of each
    std::vector<Amount> gives;                   // in any part
    std::map<std::string, std::vector<Amount>> givesAs; // more, by the place of the part
    std::map<std::string, Use> uses;                    // the same
    [[nodiscard]] double goodAs(const std::string& place) const {
        const auto use = uses.find(place);
        return use == uses.end() ? 1 : use->second.good;
    }
    [[nodiscard]] double hitsAs(const std::string& place) const {
        const auto use = uses.find(place);
        return (use != uses.end() && use->second.hits ? *use->second.hits : hits) * goodAs(place);
    }
    [[nodiscard]] double guardsAs(const std::string& place) const {
        const auto use = uses.find(place);
        return (use != uses.end() && use->second.guards ? *use->second.guards : guards) * goodAs(place);
    }
    std::string whenHit;                         // with a blade or a head of it
    double strength = 0;                         // what the value of [assembling] is meanwhile
};
// One [component].
struct ComponentKind {
    std::string name, place, text, makes, with, whenHit, at;
    std::vector<std::string> kinds, digs;        // kinds of material, and what it digs
    int needs = 1;
    bool head = false;                           // it hits, digs or protects, and the numbers of its material count for that
    double guards = 0, guardsBy = 0;             // how many times those of its material, and percent more of all others
    double takes = 1;                            // how much of what its material gives in any part
    double weighs = 1;                           // how many times its material
    std::string worn;                            // what it looks like on somebody: the name of a [worn]
    double hits = 0, times = 0, lasts = 0;       // of a head, how many times those of its material
    double hitsBy = 0, digsBy = 0, lastsBy = 0;  // percent, of anything else
    double quicker = 0, reaches = 0;
    double strength = 0, magic = 1;
    std::vector<Amount> gives;
    std::vector<LookPart> parts;
    std::optional<double> top, bottom;           // of a handle: where other parts go
    Vec3 ornamentsAt;                            // in its model
    int room = 2;                                // for ornaments
};
// One [ornament], which goes on parts. It is no item of its own: it is made of its material right there.
struct OrnamentKind {
    std::string name, title, text, station, whenHit, effect;
    std::vector<std::string> on, kinds; // places of parts, and kinds of material
    int needs = 1;
    double skill = 0, strength = 0;
    double hitsBy = 0, digsBy = 0, lastsBy = 0, quicker = 0;
    std::vector<Amount> gives;
    std::vector<LookPart> parts;
};
// One [assembly].
struct AssemblyKind {
    std::string name, station, text, group; // the group is where its parts are in the list of parts
    std::vector<std::string> places;
    std::set<std::string> mayMiss;
    int makes = 1; // of it at once, such as arrows
    Turn turn;
};
// The [assembling] of a game.
struct AssemblingKind {
    struct Level {
        std::string title;
        double skill = 0;
    };
    std::string skill, power, guards, whenMade, whenJoined, whenReworked, whenHoned, mending, file; // guards is the value for armor
    int line = 0;
    std::vector<Level> levels;
    double guardsOfHits = 0; // what a [stuff] without 'protects' protects, for each of its 'hits'
    double beyond = 0, hits = 10, by = 10, again = 0.5;
    double honedAfter = 0, hone = 5; // hits or blocks, and percent
    int hones = 5;
};

struct Effect {
    std::string line;
    double strength = 0;
    std::string text;
};
// What parts are together.
struct Numbers {
    double hits = 0, quicker = 0, reaches = 0, times = 0, lasts = 0, weight = 0;
    double hitsBy = 0, digsBy = 0, lastsBy = 0, guards = 0, guardsBy = 0;
    int level = 0;
    std::vector<std::string> digs;
    std::vector<Amount> gives;
    std::vector<Effect> effects;
};

class AssemblyModule final : public Module, public Assembly, public GamePart, public MadeTools {
public:
    ModuleInfo info() const override {
        return {"AI_accursed-assembly", {0, 1}, {{"assembly", {1, 1}}},
                {{"commands", {1, 0}}, {"game parts", {1, 0}}, {"interface", {1, 4}}, {"gameplay", {1, 7}}, {"equipment", {1, 2}}, {"stations", {1, 0}}, {"tools", {1, 1}}, {"holding", {1, 2}}, {"assets", {1, 0}}}};
    }

    void start(Kernel& kernel) override {
        interface_ = &kernel.get<Interface>();
        commands_ = &kernel.get<Commands>();
        gameplay_ = &kernel.get<Gameplay>();
        equipment_ = &kernel.get<Equipment>();
        stations_ = &kernel.get<Stations>();
        tools_ = &kernel.get<Tools>();
        holding_ = &kernel.get<Holding>();
        assets_ = &kernel.get<Assets>();
        messages_ = &kernel.messages();
        parts_ = &kernel.get<GameParts>();
        parts_->add(*this);
        addCommands();
        kernel.provide<Assembly>(*this);
    }
    void stop() noexcept override {
        parts_->remove(*this);
        tools_->useMade(nullptr);
        holding_->useMade(nullptr, nullptr);
        project_ = nullptr;
        materials_.clear();
        components_.clear();
        assemblies_.clear();
        ornaments_.clear();
        assembling_.reset();
        uses_.clear();
        whyNotApart_ = nullptr;
    }

    // ---- The contract: what things are ----

    std::optional<MadePart> part(const std::string& item) const override {
        const auto sign = item.find(workedMark);
        if (sign == std::string::npos || !components_.contains(item.substr(0, sign))) return std::nullopt;
        const auto made = partIn(item.substr(0, sign), item.substr(sign + 1));
        return made && right(*made) ? made : std::nullopt;
    }
    std::optional<MadeThing> thing(const std::string& item) const override {
        const auto sign = item.find(workedMark);
        if (sign == std::string::npos || !assemblies_.contains(item.substr(0, sign))) return std::nullopt;
        MadeThing made{.base = item.substr(0, sign), .parts = {}};
        for (const auto& text : piecesOf(item.substr(sign + 1), workedMark)) {
            const auto end = text.find(between);
            const auto one = end == std::string::npos ? std::nullopt : partIn(text.substr(0, end), text.substr(end + 1));
            if (!one || !right(*one)) return std::nullopt;
            made.parts.push_back(*one);
        }
        return whyNotJoined(assemblies_.at(made.base), made.parts).empty() && inOrder(made) == item ? std::optional(made) : std::nullopt;
    }
    std::vector<std::string> components() const override {
        std::vector<std::string> all;
        for (const auto& [name, kind] : components_) all.push_back(name);
        return all;
    }
    std::vector<std::string> assemblies() const override { return bases(); }
    std::vector<std::string> slotsOf(const std::string& component) const override {
        std::vector<std::string> all;
        const auto kind = components_.find(component);
        if (kind == components_.end()) return all;
        for (const auto& [name, one] : assemblies_) {
            if (std::find(one.places.begin(), one.places.end(), kind->second.place) == one.places.end()) continue;
            for (const auto& slot : equipment_->allGear().at(name).slots) {
                if (std::find(all.begin(), all.end(), slot) == all.end()) all.push_back(slot);
            }
        }
        return all;
    }
    bool strikes(const std::string& component) const override {
        const auto kind = components_.find(component);
        if (kind == components_.end()) return false;
        return std::any_of(assemblies_.begin(), assemblies_.end(), [&](const auto& one) {
            const auto& places = one.second.places;
            return std::find(places.begin(), places.end(), kind->second.place) != places.end() && std::any_of(components_.begin(), components_.end(), [&](const auto& other) { return other.second.place == places.front() && (other.second.hits > 0 || !other.second.digs.empty()); });
        });
    }
    std::string wornOf(const std::string& component) const override {
        const auto kind = components_.find(component);
        return kind == components_.end() ? "" : kind->second.worn;
    }
    Color colorOf(const MadePart& part) const override {
        const auto found = part.materials.empty() ? materials_.end() : materials_.find(part.materials.front());
        return found == materials_.end() ? Color{1, 1, 1} : found->second.color;
    }
    std::vector<Amount> costOf(const MadePart& part) const override {
        std::vector<Amount> all;
        const auto kind = components_.find(part.component);
        if (kind == components_.end()) return all;
        for (const auto& [item, count] : amountsFor(kind->second, part.materials)) all.push_back({item, count});
        for (const auto& one : part.ornaments) all.push_back({materials_.at(one.material).item, ornaments_.at(one.name).needs});
        return all;
    }
    double magicOf(const std::string& component) const override {
        const auto kind = components_.find(component);
        return kind == components_.end() ? 0 : kind->second.magic;
    }
    std::vector<MadePart::Enchantment> together(const MadeThing& thing) const override {
        std::vector<std::pair<std::string, std::vector<int>>> all;
        for (const auto& part : thing.parts) {
            for (const auto& one : part.enchantments) {
                auto found = std::find_if(all.begin(), all.end(), [&](const auto& other) { return other.first == one.name; });
                if (found == all.end()) found = all.insert(all.end(), {one.name, {}});
                found->second.push_back(one.strength);
            }
        }
        std::vector<MadePart::Enchantment> made;
        for (auto& [name, strengths] : all) {
            std::sort(strengths.rbegin(), strengths.rend());
            double sum = 0, share = 1;
            for (const int one : strengths) {
                sum += one * share;
                share *= assembling_ ? assembling_->again : 1;
            }
            made.push_back({name, std::clamp(static_cast<int>(std::lround(sum)), 1, greatestStrength)});
        }
        return made;
    }

    std::vector<LookPart> look(const std::string& item) const override {
        const auto made = madeLook(item);
        return made ? made->parts : std::vector<LookPart>{};
    }

    void finish(GearKind& gear) const override {
        const auto made = thing(gear.item);
        if (!made) return;
        const Numbers numbers = numbersOf(made->parts);
        gear.hits += numbers.hits;
        gear.quicker += numbers.quicker;
        gear.reaches += numbers.reaches;
        for (const auto& one : numbers.gives) gear.gives.push_back(one);
    }
    void finish(ItemKind& item) const override {
        if (const auto one = part(item.name)) {
            item.title = titleOf(*one);
            item.text = describe(*one);
            item.weight = weightOf(*one);
            return;
        }
        const auto made = thing(item.name);
        if (!made) return;
        item.title = titleOf(*made);
        item.weight += numbersOf(made->parts).weight / assemblies_.at(made->base).makes;
        std::string text = describe(numbersOf(made->parts));
        for (const auto& one : made->parts) text += (text.empty() ? "" : ". ") + placeTitle(components_.at(one.component).place) + ": " + within(titleOf(one)) + (one.ornaments.empty() ? "" : ", " + within(ornamentsText(one)));
        item.text = text;
        item.usedUp = false;
        item.whenUsed = "equip " + item.name;
    }
    void askBefore(std::function<std::string(const std::string&)> whyNot) override { whyNotApart_ = std::move(whyNot); }

    // ---- The contract: what players do ----

    int reachable() const override {
        if (!assembling_) return 0;
        const double skill = skillNow();
        int best = 0;
        for (const auto& level : assembling_->levels) best += skill >= level.skill ? 1 : 0;
        if (best > 0 && best == static_cast<int>(assembling_->levels.size()) && assembling_->beyond > 0) best += static_cast<int>((skill - assembling_->levels.back().skill) / assembling_->beyond);
        return std::min(best, bestQuality);
    }

    std::string make(const std::string& component, const std::vector<std::string>& materials) override {
        if (const std::string why = whyNotMade(component, materials); !why.empty()) throw CommandError(why);
        const ComponentKind& kind = components_.at(component);
        for (const auto& [item, count] : amountsFor(kind, materials)) (void)gameplay_->take(item, count);
        const std::string made = nameOf(MadePart{.component = component, .materials = sorted(materials), .quality = reachable()});
        (void)gameplay_->give(made, 1);
        interface_->say(itemTitle(made));
        run(assembling_->whenMade);
        for (const auto& name : sorted(materials)) runFor(name);
        return made;
    }
    std::string join(const std::string& assembly, const std::vector<std::string>& items) override {
        const auto kind = assemblies_.find(assembly);
        if (kind == assemblies_.end()) throw CommandError("There is no [assembly " + assembly + "]");
        MadeThing made{.base = assembly, .parts = {}};
        std::map<std::string, int> counts;
        for (const auto& item : items) {
            const auto one = part(item);
            if (!one) throw CommandError("'" + item + "' is no part");
            if (gameplay_->count(item) < ++counts[item]) throw CommandError(say("You do not have it"));
            made.parts.push_back(*one);
        }
        if (const std::string why = whyNotJoined(kind->second, made.parts); !why.empty()) throw CommandError(why);
        needsStation(kind->second.station);
        const std::string name = inOrder(made);
        if (!gameplay_->knowsItem(name) || gameplay_->give(name, kind->second.makes) < 1) throw CommandError(say("You cannot have another one of these"));
        for (const auto& item : items) (void)gameplay_->give(item, -1);
        tools_->mend(name);
        uses_.erase(name);
        interface_->say(itemTitle(name));
        run(assembling_->whenJoined);
        return name;
    }
    void takeApart(const std::string& item) override {
        if (const std::string why = whyNotTakenApart(item); !why.empty()) throw CommandError(why);
        const MadeThing made = *thing(item);
        for (const auto& one : made.parts) (void)gameplay_->give(nameOf(one), 1);
        (void)gameplay_->give(item, -assemblies_.at(made.base).makes);
    }
    std::string decorate(const std::string& item, const std::string& ornament, const std::string& material) override {
        if (const std::string why = whyNotDecorated(item, ornament, material); !why.empty()) throw CommandError(why);
        (void)gameplay_->take(materials_.at(material).item, ornaments_.at(ornament).needs);
        const std::string better = decorated(*part(item), ornament, material);
        become(item, better);
        interface_->say(itemTitle(better));
        run(assembling_->whenMade);
        return better;
    }
    std::string strip(const std::string& item) override {
        auto made = part(item);
        if (!made || made->ornaments.empty()) throw CommandError(say("It has no ornaments"));
        if (gameplay_->count(item) < 1) throw CommandError(say("You do not have it"));
        needsStation(ornaments_.at(made->ornaments.front().name).station);
        const auto all = std::exchange(made->ornaments, {});
        become(item, nameOf(*made));
        for (const auto& one : all) (void)gameplay_->give(materials_.at(one.material).item, ornaments_.at(one.name).needs);
        return nameOf(*made);
    }
    std::string rework(const std::string& item) override {
        if (const std::string why = whyNotReworked(item); !why.empty()) throw CommandError(why);
        std::vector<std::string> used;
        for (const auto& one : partsOf(item)) {
            if (one.quality < reachable()) used.push_back(one.materials.front());
        }
        for (const auto& [material, count] : costOf(item)) (void)gameplay_->take(material, count);
        const std::string better = reworked(item);
        become(item, better);
        interface_->say(itemTitle(better));
        run(assembling_->whenReworked);
        for (const auto& name : used) runFor(name);
        return better;
    }
    void mend(const std::string& item) override {
        if (const std::string why = whyNotMended(item); !why.empty()) throw CommandError(why);
        (void)gameplay_->take(materials_.at(headOf(*thing(item)).materials.front()).item, 1);
        tools_->mend(item);
        interface_->say(itemTitle(item) + " " + say("is as good as new"));
    }
    bool canHone(const std::string& item) const override {
        const auto made = thing(item);
        if (!made || !assembling_ || assembling_->honedAfter <= 0 || !wears(*made)) return false;
        const auto used = uses_.find(item);
        return honesOf(*made) < assembling_->hones && used != uses_.end() && used->second >= neededFor(*made);
    }
    std::string hone(const std::string& item, int which) override {
        if (which < 0 || which > 2) throw CommandError("This is 0, 1 or 2");
        if (gameplay_->count(item) < 1) throw CommandError(say("You do not have it"));
        if (!canHone(item)) throw CommandError(say("Use it for longer first"));
        needsStation(assembling_->mending);
        MadeThing made = *thing(item);
        ++made.parts.front().hones[static_cast<std::size_t>(which)];
        const std::string better = inOrder(made);
        uses_.erase(item);
        become(item, better);
        interface_->say(itemTitle(better));
        run(assembling_->whenHoned);
        return better;
    }

    // ---- For the tools ----

    std::vector<std::string> bases() const override {
        std::vector<std::string> all;
        for (const auto& [name, kind] : assemblies_) all.push_back(name);
        return all;
    }
    std::optional<ToolKind> tool(const std::string& item) const override {
        const auto made = thing(item);
        if (!made) return std::nullopt;
        const Numbers numbers = numbersOf(made->parts);
        if (numbers.digs.empty()) return std::nullopt;
        return ToolKind{.item = item, .digs = numbers.digs, .level = numbers.level, .times = numbers.times, .lasts = numbers.lasts};
    }
    void used(const std::string& item) override { count(item); }

    // ---- As a part of the game ----

    std::vector<std::string> sections() const override { return {"assembling", "stuff", "component", "assembly", "ornament"}; }

    void load(const GameData& game) override {
        std::map<std::string, MaterialKind> materials;
        std::map<std::string, ComponentKind> components;
        std::map<std::string, AssemblyKind> assemblies;
        std::map<std::string, OrnamentKind> ornaments;
        std::optional<AssemblingKind> assembling;
        std::vector<Line> lines;
        // What goes together has to be known before the parts, so that they can say where they belong.
        for (const std::string wanted : {"assembling", "assembly", "ornament", "stuff", "component"}) {
            for (const auto& [scene, section] : game.others) {
                if (section.kind != wanted) continue;
                const auto wrong = [&section = section](const std::string& problem) { throw ProjectError(section.file, section.line, problem); };
                Fields fields(section);
                const auto number = [&](const std::string& key, double usual, double least, double most) {
                    const double value = fields.number(key, usual);
                    if (!(value >= least && value <= most)) wrong("'" + key + "' should be from " + textOf(least) + " to " + textOf(most));
                    return value;
                };
                const auto line = [&](const std::string& key) {
                    const std::string text = fields.text(key, "");
                    if (!text.empty()) lines.push_back({text, section.file, section.line});
                    return text;
                };
                const auto gives = [&](const std::string& key) {
                    std::vector<Amount> all;
                    for (const auto& piece : listOf(fields.text(key, ""))) {
                        const auto [first, rest] = firstWord(piece);
                        const auto count = numberIn(first);
                        if (!count || *count != std::floor(*count) || std::abs(*count) > 1e6 || !gameplay_->values().contains(rest)) wrong("'" + piece + "' should be a whole number and a [value], such as 3 armor");
                        all.push_back({rest, static_cast<int>(*count)});
                    }
                    return all;
                };
                if (wanted != "assembling") {
                    if (section.name.empty()) wrong("This needs a name, such as [" + wanted + (wanted == "stuff" ? " steel]" : wanted == "component" ? " long blade]" : " sword]"));
                    if (section.name.find_first_of("~.+:|;,=") != std::string::npos) wrong("The name cannot have ~ . + : | ; = or a comma in it");
                }
                if (wanted != "assembling" && wanted != "stuff" && wanted != "ornament" && !gameplay_->items().contains(section.name)) wrong("There is no [item " + section.name + "]");
                bool isNew = true;
                if (wanted == "assembling") {
                    if (assembling) wrong("There can only be one [assembling]");
                    AssemblingKind made{.skill = fields.text("skill", ""), .power = fields.text("power", ""), .guards = fields.text("protects", ""), .whenMade = line("when made"), .whenJoined = line("when joined"), .whenReworked = line("when reworked"), .whenHoned = line("when honed"),
                                        .mending = fields.text("mending station", ""), .file = section.file, .line = section.line};
                    if (!made.power.empty() && !gameplay_->values().contains(made.power)) wrong("There is no [value " + made.power + "]");
                    if (!made.guards.empty() && !gameplay_->values().contains(made.guards)) wrong("There is no [value " + made.guards + "]");
                    for (const auto& piece : listOf(fields.text("levels", ""))) {
                        const auto space = piece.rfind(' ');
                        const auto skill = space == std::string::npos ? std::nullopt : numberIn(piece.substr(space + 1));
                        if (!skill || (!made.levels.empty() && *skill <= made.levels.back().skill)) wrong("'levels' should be names and the skill they need, each higher than the one before, such as: Fine 14, Superior 22");
                        made.levels.push_back({trimmed(piece.substr(0, space)), *skill});
                    }
                    made.guardsOfHits = number("protects by hits", 0, 0, 100);
                    made.beyond = number("beyond", 0, 0, 1000);
                    made.hits = number("hits", made.hits, 0, 1000);
                    made.by = number("by", made.by, 0, 1000);
                    made.again = number("again", made.again, 0, 1);
                    made.honedAfter = number("honed after", 0, 0, 1e6);
                    made.hone = number("hone", made.hone, 0, 100);
                    made.hones = static_cast<int>(number("hones", made.hones, 0, mostHones));
                    assembling = std::move(made);
                } else if (wanted == "assembly") {
                    if (!equipment_->allGear().contains(section.name)) wrong("There is no [gear " + section.name + "], which says where it is worn");
                    AssemblyKind made{.name = section.name, .station = fields.text("station", ""), .text = fields.text("text", ""), .places = listOf(fields.text("parts", ""))};
                    if (made.places.empty() || made.places.size() > mostParts) wrong("Say what it is made of, with the blade or the head first, such as: parts = blade, guard, grip, pommel");
                    for (const auto& place : listOf(fields.text("may miss", ""))) {
                        if (std::find(made.places.begin(), made.places.end(), place) == made.places.end() || place == made.places.front()) wrong("'may miss' is about some of the 'parts', and not the first one");
                        made.mayMiss.insert(place);
                    }
                    made.makes = static_cast<int>(number("makes", 1, 1, 99));
                    made.group = fields.text("group", "");
                    const Vec3 turn = fields.vector("turn", {});
                    made.turn = {turn.x, turn.y, turn.z};
                    isNew = assemblies.emplace(section.name, std::move(made)).second;
                } else if (wanted == "ornament") {
                    OrnamentKind made{.name = section.name, .title = fields.text("title", section.name), .text = fields.text("text", ""), .station = fields.text("station", ""), .whenHit = line("when hit"), .effect = fields.text("effect", ""), .on = listOf(fields.text("on", "")), .kinds = listOf(fields.text("kinds", "")), .needs = static_cast<int>(number("needs", 1, 1, 99))};
                    const auto places = placesOf(assemblies);
                    if (made.on.empty()) wrong("Say which parts it goes on, such as: on = blade, grip, pommel");
                    for (const auto& place : made.on) {
                        if (!places.contains(place)) wrong("No [assembly] has a part for the place '" + place + "'");
                    }
                    if (made.kinds.empty()) wrong("Say which kinds of material it can be made of, such as: kinds = gem");
                    if (places.contains(section.name)) wrong("There is a part with the name of this");
                    made.skill = number("skill", 0, 0, 1000);
                    made.strength = number("strength", 0, 0, greatestStrength);
                    made.hitsBy = number("hits by", 0, -90, 1000);
                    made.digsBy = number("digs by", 0, -90, 1000);
                    made.lastsBy = number("lasts by", 0, -90, 1000);
                    made.quicker = number("quicker", 0, -90, 1000);
                    made.gives = gives("gives");
                    if (const std::string model = fields.text("model", ""); !model.empty()) {
                        try {
                            made.parts = lookOf(*assets_->model(model), {}).parts;
                        } catch (const std::exception& error) {
                            wrong(error.what());
                        }
                    }
                    isNew = ornaments.emplace(section.name, std::move(made)).second;
                } else if (wanted == "stuff") {
                    MaterialKind made{.item = fields.text("item", section.name)};
                    if (!gameplay_->items().contains(made.item)) wrong("There is no [item " + made.item + "]");
                    const std::string title = gameplay_->items().at(made.item).title;
                    made.title = fields.text("title", title.empty() ? section.name : title);
                    made.kind = fields.text("kind", "");
                    if (made.kind.empty()) wrong("Say what kind of material it is, such as: kind = metal");
                    made.text = fields.text("text", "");
                    made.station = fields.text("station", "");
                    made.color = fields.color("color", made.color);
                    made.skill = number("skill", 0, 0, 1000);
                    made.hits = number("hits", 0, 0, 1e6);
                    made.guards = number("protects", assembling ? made.hits * assembling->guardsOfHits : 0, 0, 1e6);
                    made.whenMade = line("when made");
                    made.level = static_cast<int>(number("level", 0, 0, 1000));
                    made.times = number("times", 1, 0.01, 1000);
                    made.lasts = number("lasts", 0, 0, 1e6);
                    made.bonus = number("bonus", 1, 0, 100);
                    made.weight = number("weight", 1, 0, 1000);
                    made.gives = gives("gives");
                    std::set<std::string> uses = placesOf(assemblies);
                    for (const auto& [name, one] : ornaments) uses.insert(name);
                    for (const auto& place : uses) {
                        const std::string key = lowercase(place); // the names of settings have no capital letters
                        if (auto more = gives("gives as " + key); !more.empty()) made.givesAs[place] = std::move(more);
                        MaterialKind::Use use{.good = number("good as " + key, 100, 1, 1000) / 100};
                        if (fields.find("hits as " + key)) use.hits = number("hits as " + key, 0, 0, 1e6);
                        use.whenHit = line("when hit as " + key);
                        use.text = fields.text("text as " + key, "");
                        use.strength = number("strength as " + key, 0, 0, greatestStrength);
                        if (fields.find("protects as " + key)) use.guards = number("protects as " + key, 0, 0, 1e6);
                        if (use.good != 1 || use.hits || use.guards || !use.whenHit.empty()) made.uses[place] = std::move(use);
                    }
                    made.whenHit = line("when hit");
                    made.strength = number("strength", 0, 0, greatestStrength);
                    isNew = materials.emplace(section.name, std::move(made)).second;
                } else {
                    ComponentKind made{.name = section.name, .place = fields.text("place", ""), .text = fields.text("text", ""), .makes = fields.text("makes", ""), .with = fields.text("with", ""), .whenHit = line("when hit"), .at = fields.text("at", "top"), .kinds = listOf(fields.text("kinds", "")),
                                       .digs = listOf(fields.text("digs", "")), .needs = static_cast<int>(number("needs", 1, 1, 99))};
                    if (std::none_of(assemblies.begin(), assemblies.end(), [&](const auto& one) { return std::find(one.second.places.begin(), one.second.places.end(), made.place) != one.second.places.end(); })) wrong("No [assembly] has a part for the place '" + made.place + "'");
                    if (made.kinds.empty()) wrong("Say which kinds of material it can be made of, such as: kinds = metal, stone");
                    if (made.at != "top" && made.at != "middle" && made.at != "bottom" && made.at != "between") wrong("'at' should be top, middle, bottom or between, of the handle");
                    made.hits = number("hits", 0, 0, 100);
                    made.times = number("times", 1, 0.01, 100);
                    made.lasts = number("lasts", 1, 0, 100);
                    made.guards = number("protects", 0, 0, 100);
                    made.guardsBy = number("protects by", 0, -90, 1000);
                    if ((made.guards > 0 || made.guardsBy != 0) && assembling && assembling->guards.empty()) wrong("[assembling] has to say which value is for armor, such as: protects = armor");
                    made.takes = number("of its material", 1, 0, 10);
                    made.weighs = number("weighs", 1, 0, 100);
                    made.worn = fields.text("worn", "");
                    made.head = made.hits > 0 || !made.digs.empty() || made.guards > 0;
                    made.hitsBy = number("hits by", 0, -90, 1000);
                    made.digsBy = number("digs by", 0, -90, 1000);
                    made.lastsBy = number("lasts by", 0, -90, 1000);
                    made.quicker = number("quicker", 0, -90, 1000);
                    made.reaches = number("reaches", 0, -3, 10);
                    made.strength = number("strength", 0, 0, greatestStrength);
                    made.magic = number("takes magic", 1, 0, 10);
                    made.gives = gives("gives");
                    made.ornamentsAt = fields.vector("ornaments at", {});
                    made.room = static_cast<int>(number("ornaments", 2, 0, 9));
                    if (fields.find("top")) made.top = fields.number("top", 0);
                    if (fields.find("bottom")) made.bottom = fields.number("bottom", 0);
                    if (const std::string model = fields.text("model", ""); !model.empty()) {
                        try {
                            made.parts = lookOf(*assets_->model(model), {}).parts;
                        } catch (const std::exception& error) {
                            wrong(error.what());
                        }
                    }
                    isNew = components.emplace(section.name, std::move(made)).second;
                }
                if (!isNew) wrong("There are two of these named '" + section.name + "'");
                fields.finish();
            }
        }
        if (!assemblies.empty() && !assembling) throw ProjectError("game.txt", 1, "An [assembly] needs an [assembling] section, which says how good parts get");
        for (const auto& [name, one] : assemblies) {
            for (const auto& place : one.places) {
                if (one.mayMiss.contains(place)) continue;
                if (std::none_of(components.begin(), components.end(), [&](const auto& other) { return other.second.place == place; })) throw ProjectError("game.txt", 1, "[assembly " + name + "] needs a '" + place + "', but no [component] is one");
            }
        }
        materials_ = std::move(materials);
        components_ = std::move(components);
        assemblies_ = std::move(assemblies);
        ornaments_ = std::move(ornaments);
        assembling_ = std::move(assembling);
        lines_ = std::move(lines);
        tools_->useMade(assemblies_.empty() ? nullptr : this);
        if (assemblies_.empty()) holding_->useMade(nullptr, nullptr);
        else holding_->useMade([this](const std::string& item) { return shapeOf(item); }, [this](const std::string& shape) { return madeLook(shape); });
        // Without a module that knows about enchantments, this one says what things are.
        gameplay_->useWorker([this](ItemKind& item) {
            if (!part(item.name) && !thing(item.name)) return false;
            finish(item);
            return true;
        });
        equipment_->useWorker([this](GearKind& gear) { finish(gear); });
    }
    void check(const GameData&) override {
        for (const auto& [text, file, line] : lines_) {
            try {
                commands_->check(text);
            } catch (const std::exception& error) {
                throw ProjectError(file, line, error.what());
            }
        }
        const auto station = [&](const std::string& name) {
            if (!name.empty() && !stations_->kinds().contains(name)) throw ProjectError("game.txt", 1, "There is no [station " + name + "], which parts are made at");
        };
        for (const auto& [name, one] : materials_) station(one.station);
        for (const auto& [name, one] : assemblies_) station(one.station);
        for (const auto& [name, one] : ornaments_) station(one.station);
        if (!assembling_) return;
        station(assembling_->mending);
        if (!assembling_->skill.empty() && !gameplay_->sum(assembling_->skill)) throw ProjectError(assembling_->file, assembling_->line, "'" + assembling_->skill + "' should be a sum of numbers, values and skills, such as smithing*1.5");
    }

    void enter(Project& project, const RunningScene&) override { project_ = &project; }
    void leave() override { project_ = nullptr; }
    void tick(double) override {
        std::erase_if(uses_, [&](const auto& one) { return !gameplay_->knowsItem(one.first) || gameplay_->count(one.first) < 1; });
    }
    void save(SaveData& to) const override {
        for (const auto& [item, uses] : uses_) to["honing"][item] = std::to_string(uses);
    }
    void restore(const SaveData& from) override {
        uses_.clear();
        const auto all = from.find("honing");
        if (all == from.end()) return;
        for (const auto& [item, uses] : all->second) {
            if (thing(item)) uses_[item] = static_cast<int>(std::clamp(numberIn(uses).value_or(0), 0.0, 1e6));
        }
    }

private:
    struct Line {
        std::string text, file;
        int line = 0;
    };
    // What is chosen in the menu for putting things together.
    struct Plan {
        std::string assembly;
        std::map<std::string, std::string> items; // by place
    };

    [[nodiscard]] std::string say(const std::string& text) const { return interface_->translate(text); }
    [[nodiscard]] Doer doer() const { return {project_ ? project_->currentScene() : "", project_ ? project_->player() : 0, 0}; }
    void run(const std::string& line) const {
        if (!line.empty()) (void)commands_->run(std::string(line), doer()); // a copy, because commands can change everything
    }
    // What working with a material does, on top of what all of them do.
    void runFor(const std::string& material) const {
        if (const auto kind = materials_.find(material); kind != materials_.end()) run(kind->second.whenMade);
    }
    // Whether it is for hitting or digging, and not only for wearing.
    [[nodiscard]] bool wears(const MadeThing& made) const {
        const ComponentKind& head = components_.at(made.parts.front().component);
        return head.hits > 0 || !head.digs.empty();
    }
    [[nodiscard]] double skillNow() const { return !assembling_ || assembling_->skill.empty() ? 100 : gameplay_->sum(assembling_->skill).value_or(0); }
    [[nodiscard]] std::string itemTitle(const std::string& item) const { return gameplay_->knowsItem(item) ? say(gameplay_->items().at(item).title) : item; }
    [[nodiscard]] std::string valueTitle(const std::string& value) const {
        const std::string& title = gameplay_->values().at(value).title;
        std::string text = say(title.empty() ? value : title);
        std::replace(text.begin(), text.end(), '_', ' ');
        return text;
    }
    [[nodiscard]] std::string placeTitle(const std::string& place) const { return started(say(place)); }
    [[nodiscard]] bool near(const std::string& station) const {
        if (station.empty()) return true;
        const auto all = stations_->within();
        return std::any_of(all.begin(), all.end(), [&](const auto& one) { return stations_->makes(one.first, station); });
    }
    [[nodiscard]] std::string stationMissing(const std::string& station) const { return near(station) ? "" : say("Needs") + ": " + say(stations_->kinds().at(station).title); }
    void needsStation(const std::string& station) const {
        if (const std::string why = stationMissing(station); !why.empty()) throw CommandError(why);
    }
    [[nodiscard]] static std::set<std::string> placesOf(const std::map<std::string, AssemblyKind>& assemblies) {
        std::set<std::string> all;
        for (const auto& [name, one] : assemblies) all.insert(one.places.begin(), one.places.end());
        return all;
    }
    [[nodiscard]] static std::vector<std::string> sorted(std::vector<std::string> all) {
        std::sort(all.begin(), all.end());
        all.erase(std::unique(all.begin(), all.end()), all.end());
        return all;
    }

    // Whether this game has such a part.
    [[nodiscard]] bool right(const MadePart& part) const {
        const auto kind = components_.find(part.component);
        if (kind == components_.end() || !whyNotOf(kind->second, part.materials).empty() || sorted(part.materials) != part.materials) return false;
        if (static_cast<int>(part.ornaments.size()) > kind->second.room) return false;
        std::string before;
        for (const auto& one : part.ornaments) {
            const auto found = ornaments_.find(one.name);
            if (one.name <= before || found == ornaments_.end() || !fits(found->second, kind->second, one.material)) return false;
            before = one.name;
        }
        return part.quality <= bestQuality;
    }
    [[nodiscard]] bool fits(const OrnamentKind& ornament, const ComponentKind& on, const std::string& material) const {
        const auto one = materials_.find(material);
        const auto among = [](const std::vector<std::string>& all, const std::string& what) { return std::find(all.begin(), all.end(), what) != all.end(); };
        return one != materials_.end() && among(ornament.kinds, one->second.kind) && among(ornament.on, on.place);
    }
    [[nodiscard]] std::string whyNotOf(const ComponentKind& kind, const std::vector<std::string>& materials) const {
        if (materials.empty() || materials.size() > mostMixed || static_cast<int>(materials.size()) > kind.needs) return say("It cannot be made of so many materials");
        for (const auto& name : materials) {
            const auto one = materials_.find(name);
            if (one == materials_.end() || std::find(kind.kinds.begin(), kind.kinds.end(), one->second.kind) == kind.kinds.end()) return say("It cannot be made of this");
            // Nothing cuts with something that has no edge.
            if (kind.hits > 0 && one->second.hitsAs(kind.place) <= 0) return say("It cannot be made of this");
            if (!kind.digs.empty() && one->second.level <= 0) return say("It cannot be made of this");
            if (kind.guards > 0 && one->second.guardsAs(kind.place) <= 0) return say("It cannot be made of this");
        }
        return "";
    }
    // Whether anything that has such a part is put together near here.
    [[nodiscard]] bool nearAny(const std::string& component) const {
        const std::string& place = components_.at(component).place;
        return std::any_of(assemblies_.begin(), assemblies_.end(), [&](const auto& one) { return std::find(one.second.places.begin(), one.second.places.end(), place) != one.second.places.end() && near(one.second.station); });
    }
    // The parts in the order of the places, so that there is only one name.
    [[nodiscard]] std::string inOrder(MadeThing made) const {
        const auto& places = assemblies_.at(made.base).places;
        const auto at = [&](const MadePart& one) { return std::find(places.begin(), places.end(), components_.at(one.component).place) - places.begin(); };
        std::stable_sort(made.parts.begin(), made.parts.end(), [&](const MadePart& a, const MadePart& b) { return at(a) < at(b); });
        return nameOf(made);
    }
    [[nodiscard]] std::string whyNotJoined(const AssemblyKind& kind, const std::vector<MadePart>& parts) const {
        std::set<std::string> there;
        for (const auto& one : parts) {
            const ComponentKind& component = components_.at(one.component);
            if (std::find(kind.places.begin(), kind.places.end(), component.place) == kind.places.end()) return say("It does not go on this");
            if (!there.insert(component.place).second) return say("There is only room for one") + " " + say(component.place);
        }
        for (const auto& place : kind.places) {
            if (!kind.mayMiss.contains(place) && !there.contains(place)) return say("It still needs a") + " " + say(place);
        }
        for (const auto& one : parts) {
            const std::string& with = components_.at(one.component).with;
            if (!with.empty() && !there.contains(with)) return say("It still needs a") + " " + say(with);
        }
        return "";
    }

    // ---- What parts do ----

    [[nodiscard]] double average(const MadePart& part, double MaterialKind::* what) const {
        double all = 0;
        for (const auto& name : part.materials) all += materials_.at(name).*what;
        return all / static_cast<double>(part.materials.size());
    }
    // The same, times how good each is for this place.
    [[nodiscard]] double fitting(const MadePart& part, double MaterialKind::* what) const {
        const std::string& place = components_.at(part.component).place;
        double all = 0;
        for (const auto& name : part.materials) all += materials_.at(name).*what * materials_.at(name).goodAs(place);
        return all / static_cast<double>(part.materials.size());
    }
    [[nodiscard]] double weightOf(const MadePart& part) const { return rounded(average(part, &MaterialKind::weight) * components_.at(part.component).needs * components_.at(part.component).weighs); }
    static void add(std::vector<Amount>& all, const std::string& value, double count) {
        if (count == 0) return;
        const int whole = count < 0 ? std::min(static_cast<int>(std::lround(count)), -1) : std::max(static_cast<int>(std::lround(count)), 1);
        const auto found = std::find_if(all.begin(), all.end(), [&](const Amount& one) { return one.item == value; });
        if (found == all.end()) all.push_back({value, whole});
        else found->count += whole;
    }
    // An ornament is a little of its own, and what its material does as such a one. Better work brings out more of it.
    void addOrnaments(Numbers& all, const MadePart& part) const {
        const double quality = 1 + part.quality * assembling_->by / 100;
        for (const auto& one : part.ornaments) {
            const OrnamentKind& ornament = ornaments_.at(one.name);
            const MaterialKind& material = materials_.at(one.material);
            const double good = quality * material.goodAs(one.name);
            all.quicker += ornament.quicker * good;
            all.hitsBy += ornament.hitsBy * good;
            all.digsBy += ornament.digsBy * good;
            all.lastsBy += ornament.lastsBy * good;
            for (const auto& given : ornament.gives) add(all.gives, given.item, given.count * good);
            if (!ornament.whenHit.empty()) all.effects.push_back({ornament.whenHit, ornament.strength * good, ornament.effect});
            if (const auto more = material.givesAs.find(one.name); more != material.givesAs.end()) {
                for (const auto& given : more->second) add(all.gives, given.item, given.count * quality);
            }
            if (const auto use = material.uses.find(one.name); use != material.uses.end() && !use->second.whenHit.empty()) all.effects.push_back({use->second.whenHit, use->second.strength * quality, use->second.text});
        }
    }
    [[nodiscard]] Numbers ornamentNumbers(const MadePart& part) const {
        Numbers all;
        addOrnaments(all, part);
        return all;
    }
    [[nodiscard]] Numbers numbersOf(const std::vector<MadePart>& parts) const {
        Numbers all;
        const double honeBy = assembling_->hone / 100;
        for (const auto& part : parts) {
            const ComponentKind& kind = components_.at(part.component);
            const double quality = 1 + part.quality * assembling_->by / 100, bonus = kind.head ? 1 : fitting(part, &MaterialKind::bonus);
            const double share = 1.0 / static_cast<double>(part.materials.size());
            // What is bad about a part does not get worse with better work.
            const auto better = [&](double number) { return number > 0 ? number * bonus * quality : number; };
            all.weight += weightOf(part);
            all.quicker += better(kind.quicker) + part.hones[1] * assembling_->hone;
            all.reaches += kind.reaches;
            all.hitsBy += better(kind.hitsBy);
            all.digsBy += better(kind.digsBy) + part.hones[2] * assembling_->hone;
            all.lastsBy += better(kind.lastsBy) + part.hones[2] * assembling_->hone;
            double hits = 0;
            for (const auto& name : part.materials) hits += materials_.at(name).hitsAs(kind.place) * share;
            double guards = 0;
            for (const auto& name : part.materials) guards += materials_.at(name).guardsAs(kind.place) * share;
            all.guards += guards * kind.guards * quality;
            all.guardsBy += better(kind.guardsBy);
            all.hits += hits * kind.hits * (1 + part.quality * assembling_->hits / 100) * (1 + part.hones[0] * honeBy);
            if (!kind.digs.empty()) {
                double level = 0;
                for (const auto& name : part.materials) level += materials_.at(name).level * share;
                const int whole = static_cast<int>(std::floor(level + 1e-9));
                all.level = all.digs.empty() ? whole : std::min(all.level, whole);
                all.times = std::max(all.times, fitting(part, &MaterialKind::times) * kind.times * quality);
                all.lasts += fitting(part, &MaterialKind::lasts) * kind.lasts * quality;
                for (const auto& one : kind.digs) {
                    if (std::find(all.digs.begin(), all.digs.end(), one) == all.digs.end()) all.digs.push_back(one);
                }
            }
            addOrnaments(all, part);
            for (const auto& one : kind.gives) add(all.gives, one.item, better(one.count));
            if (!kind.whenHit.empty()) all.effects.push_back({kind.whenHit, kind.strength * bonus * quality, kind.text});
            for (const auto& name : part.materials) {
                const MaterialKind& material = materials_.at(name);
                for (const auto& one : material.gives) add(all.gives, one.item, one.count * share * kind.takes);
                if (const auto more = material.givesAs.find(kind.place); more != material.givesAs.end()) {
                    for (const auto& one : more->second) add(all.gives, one.item, one.count > 0 ? one.count * share * quality : one.count * share);
                }
                if (const auto use = material.uses.find(kind.place); use != material.uses.end() && !use->second.whenHit.empty()) all.effects.push_back({use->second.whenHit, use->second.strength * share * quality, use->second.text});
                else if ((kind.hits > 0 || !kind.digs.empty()) && !material.whenHit.empty()) all.effects.push_back({material.whenHit, material.strength * share * kind.hits * quality, material.text});
            }
        }
        if (all.guards > 0) add(all.gives, assembling_->guards, all.guards * std::max(1 + all.guardsBy / 100, 0.1));
        all.hits = rounded(all.hits * std::max(1 + all.hitsBy / 100, 0.1));
        all.times = rounded(all.times * std::max(1 + all.digsBy / 100, 0.1));
        all.lasts = std::round(all.lasts * std::max(1 + all.lastsBy / 100, 0.1));
        all.quicker = rounded(std::max(all.quicker, -90.0));
        all.reaches = rounded(all.reaches);
        std::erase_if(all.gives, [](const Amount& one) { return one.count == 0; });
        return all;
    }

    // ---- What players read ----

    [[nodiscard]] std::string qualityTitle(int quality) const {
        const int named = static_cast<int>(assembling_->levels.size());
        if (quality <= 0 || named == 0) return "";
        return say(assembling_->levels[static_cast<std::size_t>(std::min(quality, named) - 1)].title) + (quality > named ? " +" + std::to_string(quality - named) : "");
    }
    [[nodiscard]] std::string materialsTitle(const std::vector<std::string>& materials) const {
        std::string text;
        for (const auto& name : materials) text += text.empty() ? say(materials_.at(name).title) : " " + say("and") + " " + within(say(materials_.at(name).title));
        return text;
    }
    [[nodiscard]] std::string componentTitle(const std::string& component) const { return say(gameplay_->items().at(component).title); }
    [[nodiscard]] std::string titleOf(const MadePart& part) const {
        const std::string quality = qualityTitle(part.quality);
        return materialsTitle(part.materials) + " " + within(componentTitle(part.component)) + (quality.empty() ? "" : " (" + quality + ")");
    }
    [[nodiscard]] const MadePart& headOf(const MadeThing& made) const { return made.parts.front(); }
    [[nodiscard]] std::string titleOf(const MadeThing& made) const {
        const MadePart& head = headOf(made);
        const auto kindOf = [&](const MadePart& one) {
            const std::string& makes = components_.at(one.component).makes;
            return makes.empty() ? componentTitle(one.component) : say(makes);
        };
        std::string text = materialsTitle(head.materials) + " " + within(kindOf(head));
        for (std::size_t i = 1; i < made.parts.size(); ++i) {
            if (!components_.at(made.parts[i].component).digs.empty()) text += " " + say("and") + " " + within(kindOf(made.parts[i]));
        }
        const std::string quality = qualityTitle(head.quality);
        return text + (quality.empty() ? "" : " (" + quality + ")");
    }
    [[nodiscard]] static std::string withSign(double number) { return (number > 0 ? "+" : "") + textOf(rounded(number)); }
    // A {} in the text is the strength.
    [[nodiscard]] std::string effectText(const Effect& effect) const {
        std::string text = say(effect.text);
        const std::string number = std::to_string(std::lround(effect.strength));
        for (std::size_t at = text.find("{}"); at != std::string::npos; at = text.find("{}", at)) text.replace(at, 2, number);
        return text;
    }
    [[nodiscard]] std::string describe(const Numbers& numbers) const {
        std::string text;
        const auto add = [&](const std::string& more) { text += (text.empty() || more.empty() ? "" : ". ") + more; };
        if (numbers.hits > 0) add(say("Hits for") + " " + textOf(numbers.hits));
        else if (numbers.hitsBy != 0) add(withSign(numbers.hitsBy) + "% " + say("damage"));
        if (numbers.guards <= 0 && numbers.guardsBy != 0) add(withSign(numbers.guardsBy) + "% " + valueTitle(assembling_->guards));
        if (numbers.quicker != 0) add(textOf(std::abs(numbers.quicker)) + "% " + say(numbers.quicker > 0 ? "quicker" : "slower"));
        if (numbers.reaches != 0) add(withSign(numbers.reaches) + " m " + say("reach"));
        if (!numbers.digs.empty()) {
            std::vector<std::string> digs;
            for (const auto& one : numbers.digs) digs.push_back(say(one));
            add(say("Digs as") + " " + joined(digs, ", ") + ", " + textOf(numbers.times) + " " + say("times as fast") + ", " + say("level") + " " + std::to_string(numbers.level));
            if (numbers.lasts > 0) add(say("Lasts for") + " " + textOf(numbers.lasts) + " " + say("blocks"));
        } else {
            if (numbers.digsBy != 0) add(withSign(numbers.digsBy) + "% " + say("digging"));
            if (numbers.lastsBy != 0) add(say("Tools last") + " " + withSign(numbers.lastsBy) + "%");
        }
        for (const auto& one : numbers.gives) add((one.count > 0 ? "+" : "") + std::to_string(one.count) + " " + valueTitle(one.item));
        for (const auto& one : numbers.effects) {
            if (!one.text.empty()) add(effectText(one));
        }
        return text;
    }
    [[nodiscard]] std::string ornamentsText(const MadePart& part) const {
        std::string all;
        for (const auto& one : part.ornaments) all += (all.empty() ? "" : ", ") + say(ornaments_.at(one.name).title) + " (" + within(say(materials_.at(one.material).title)) + ")";
        return all;
    }
    [[nodiscard]] std::string describe(const MadePart& part) const {
        const std::string ornaments = ornamentsText(part);
        return describe(numbersOf({part})) + (ornaments.empty() ? "" : ". " + ornaments);
    }

    // ---- Whether something is possible now. Empty when it is ----

    [[nodiscard]] std::vector<std::pair<std::string, int>> amountsFor(const ComponentKind& kind, const std::vector<std::string>& materials) const {
        const std::vector<std::string> all = sorted(materials);
        std::vector<std::pair<std::string, int>> amounts;
        int left = kind.needs;
        for (std::size_t i = 0; i < all.size(); ++i) {
            const int now = left / static_cast<int>(all.size() - i);
            amounts.emplace_back(materials_.at(all[i]).item, now);
            left -= now;
        }
        return amounts;
    }
    [[nodiscard]] std::string lacking(const std::vector<std::pair<std::string, int>>& amounts) const {
        for (const auto& [item, count] : amounts) {
            if (gameplay_->countOf(item) < count) return say("Needs") + ": " + amountsText(amounts);
        }
        return "";
    }
    [[nodiscard]] std::string amountsText(const std::vector<std::pair<std::string, int>>& amounts) const {
        std::string all;
        for (const auto& [item, count] : amounts) all += (all.empty() ? "" : ", ") + std::to_string(count) + " " + itemTitle(item);
        return all;
    }
    [[nodiscard]] std::string whyNotMade(const std::string& component, const std::vector<std::string>& materials) const {
        const auto kind = components_.find(component);
        if (kind == components_.end()) return "There is no [component " + component + "]";
        if (const std::string why = whyNotOf(kind->second, sorted(materials)); !why.empty()) return why;
        for (const auto& name : materials) {
            const MaterialKind& one = materials_.at(name);
            if (skillNow() < one.skill) return say("Needs more skill") + ": " + textOf(one.skill);
            if (const std::string why = stationMissing(one.station); !why.empty()) return why;
        }
        return lacking(amountsFor(kind->second, materials));
    }
    [[nodiscard]] static std::string decorated(MadePart made, const std::string& ornament, const std::string& material) {
        made.ornaments.push_back({ornament, material});
        std::sort(made.ornaments.begin(), made.ornaments.end(), [](const auto& a, const auto& b) { return a.name < b.name; });
        return nameOf(made);
    }
    [[nodiscard]] std::string whyNotDecorated(const std::string& item, const std::string& ornament, const std::string& material) const {
        const auto kind = ornaments_.find(ornament);
        const auto made = part(item);
        if (kind == ornaments_.end()) return "There is no [ornament " + ornament + "]";
        if (!made) return say(thing(item) ? "Take it apart first" : "It has no parts");
        const ComponentKind& on = components_.at(made->component);
        if (!materials_.contains(material) || !fits(kind->second, on, material)) return say("It does not go on this");
        if (std::any_of(made->ornaments.begin(), made->ornaments.end(), [&](const auto& one) { return one.name == ornament; })) return say("It has one already");
        if (static_cast<int>(made->ornaments.size()) >= on.room) return say("There is no room for more");
        if (gameplay_->count(item) < 1) return say("You do not have it");
        if (skillNow() < kind->second.skill) return say("Needs more skill") + ": " + textOf(kind->second.skill);
        if (const std::string why = stationMissing(kind->second.station); !why.empty()) return why;
        return lacking({{materials_.at(material).item, kind->second.needs}});
    }
    [[nodiscard]] std::string whyNotTakenApart(const std::string& item) const {
        const auto made = thing(item);
        if (!made) return say("It has no parts");
        const int makes = assemblies_.at(made->base).makes;
        if (gameplay_->count(item) < makes) return makes > 1 ? say("Needs") + ": " + std::to_string(makes) : say("You do not have it");
        if (const std::string why = stationMissing(assemblies_.at(made->base).station); !why.empty()) return why;
        if (tools_->worn(item) > wornToTakeApart) return say("Mend it first");
        return whyNotApart_ ? whyNotApart_(item) : "";
    }
    // One of its own material for each part that gets better.
    [[nodiscard]] std::vector<std::pair<std::string, int>> costOf(const std::string& item) const {
        std::vector<std::pair<std::string, int>> all;
        const int best = reachable();
        for (const auto& one : partsOf(item)) {
            if (one.quality >= best) continue;
            const std::string& material = materials_.at(one.materials.front()).item;
            const auto found = std::find_if(all.begin(), all.end(), [&](const auto& other) { return other.first == material; });
            if (found == all.end()) all.emplace_back(material, 1);
            else ++found->second;
        }
        return all;
    }
    [[nodiscard]] std::vector<MadePart> partsOf(const std::string& item) const {
        if (const auto one = part(item)) return {*one};
        const auto made = thing(item);
        return made ? made->parts : std::vector<MadePart>{};
    }
    [[nodiscard]] std::string reworked(const std::string& item) const {
        const int best = reachable();
        if (auto one = part(item)) {
            one->quality = std::max(one->quality, best);
            return nameOf(*one);
        }
        MadeThing made = *thing(item);
        for (auto& one : made.parts) one.quality = std::max(one.quality, best);
        return inOrder(made);
    }
    [[nodiscard]] std::string whyNotReworked(const std::string& item) const {
        if (partsOf(item).empty()) return say("It has no parts");
        if (assemblies_.contains(itemBase(item)) && assemblies_.at(itemBase(item)).makes > 1) return say("Take it apart first");
        if (gameplay_->count(item) < 1) return say("You do not have it");
        // Also where such things are put together.
        const auto own = assemblies_.find(itemBase(item));
        if (const std::string why = stationMissing(assembling_->mending); !why.empty() && !(own != assemblies_.end() && near(own->second.station)) && !(own == assemblies_.end() && nearAny(itemBase(item)))) return why;
        const auto cost = costOf(item);
        return cost.empty() ? say("You cannot make it any better yet") : lacking(cost);
    }
    [[nodiscard]] std::string whyNotMended(const std::string& item) const {
        const auto made = thing(item);
        if (!made || tools_->worn(item) < wornToMend) return say("It needs no mending");
        if (gameplay_->count(item) < 1) return say("You do not have it");
        if (const std::string why = stationMissing(assembling_->mending); !why.empty()) return why;
        return lacking({{materials_.at(headOf(*made).materials.front()).item, 1}});
    }

    // ---- Using it ----

    [[nodiscard]] static int honesOf(const MadeThing& made) {
        const auto& hones = made.parts.front().hones;
        return hones[0] + hones[1] + hones[2];
    }
    [[nodiscard]] double neededFor(const MadeThing& made) const { return assembling_->honedAfter * (honesOf(made) + 1); }
    void count(const std::string& item) {
        const auto made = thing(item);
        if (!made || assemblies_.at(made->base).makes > 1 || assembling_->honedAfter <= 0 || honesOf(*made) >= assembling_->hones) return;
        int& uses = uses_[item];
        const double needed = neededFor(*made);
        if (uses >= needed) return;
        if (++uses >= needed) interface_->say(itemTitle(item) + ": " + say("you know it so well now that you can hone it"));
    }
    // For what hits something right now.
    void strike(const Doer& who) {
        const std::string item = equipment_->attacking(), shot = equipment_->shot();
        std::vector<Effect> effects;
        for (const auto& name : {item, shot}) {
            const auto made = name.empty() ? std::nullopt : thing(name);
            if (!made) continue;
            for (const auto& one : numbersOf(made->parts).effects) effects.push_back(one);
        }
        if (!item.empty()) count(item);
        const std::string power = assembling_->power;
        for (const auto& one : effects) {
            if (!project_) return;
            const auto& all = project_->objects();
            if (std::none_of(all.begin(), all.end(), [&](const PlacedObject& other) { return other.id == who.object; })) return;
            if (!power.empty()) gameplay_->setValue(power, std::round(one.strength));
            (void)commands_->run(one.line, who);
            if (!power.empty()) gameplay_->setValue(power, 0);
        }
    }
    void become(const std::string& item, const std::string& other) {
        if (item == other) return;
        if (part(item)) {
            if (gameplay_->give(other, 1) > 0) (void)gameplay_->give(item, -1);
            return;
        }
        const auto uses = uses_.find(item);
        const int before = uses == uses_.end() ? 0 : uses->second;
        equipment_->become(item, other);
        tools_->become(item, other);
        uses_.erase(item);
        if (before > 0) uses_[other] = before;
        messages_->publish(MadeChanged{item, other});
    }

    // ---- What it looks like ----

    // Only what one sees: no quality and no enchantments, so that it is short.
    [[nodiscard]] std::string shapeOf(const std::string& item) const {
        auto made = thing(item);
        if (!made) return "";
        for (auto& one : made->parts) {
            one.quality = one.charge = 0;
            one.hones = {};
            one.enchantments.clear();
        }
        std::string shape = nameOf(*made);
        if (shape.size() > longestShape) {
            for (auto& one : made->parts) one.ornaments.clear();
            shape = nameOf(*made);
        }
        return shape;
    }
    [[nodiscard]] std::optional<MadeLook> madeLook(const std::string& shape) const {
        const auto made = thing(shape);
        if (!made) return std::nullopt;
        MadeLook look{.parts = {}, .turn = assemblies_.at(made->base).turn};
        double top = 0, bottom = 0;
        for (const auto& one : made->parts) {
            const ComponentKind& kind = components_.at(one.component);
            // A bow has two such parts: its limbs, and the grip between them. The longer one counts.
            top = std::max(top, kind.top.value_or(top));
            bottom = std::min(bottom, kind.bottom.value_or(bottom));
        }
        for (const auto& one : made->parts) {
            const ComponentKind& kind = components_.at(one.component);
            const double height = kind.top || kind.bottom || kind.at == "middle" ? 0 : kind.at == "between" ? (top + bottom) / 2 : kind.at == "bottom" ? bottom : top;
            std::size_t number = 0;
            for (LookPart part : kind.parts) {
                // Such as a string, whose model is one meter long.
                if (kind.at == "between") {
                    part.position.y *= top - bottom;
                    part.size.y *= top - bottom;
                }
                part.position.y += height;
                // Gray becomes the material, as bright as the gray is. Mixed ones take turns.
                const Color& own = part.color;
                if (own.red == own.green && own.green == own.blue) {
                    const Color& material = materials_.at(one.materials[number++ % one.materials.size()]).color;
                    part.color = {material.red * own.red, material.green * own.red, material.blue * own.red};
                }
                look.parts.push_back(std::move(part));
            }
            for (const auto& ornament : one.ornaments) {
                const Color& material = materials_.at(ornament.material).color;
                for (LookPart part : ornaments_.at(ornament.name).parts) {
                    part.position = {part.position.x + kind.ornamentsAt.x * (part.position.x < 0 ? -1 : 1), part.position.y + kind.ornamentsAt.y + height, part.position.z + kind.ornamentsAt.z};
                    if (part.color.red == part.color.green && part.color.green == part.color.blue) part.color = {material.red * part.color.red, material.green * part.color.red, material.blue * part.color.red};
                    look.parts.push_back(std::move(part));
                }
            }
        }
        return look;
    }

    // ---- Menus ----

    // Everything the player has that is one of these, what is worn first.
    [[nodiscard]] std::vector<std::string> having(const std::vector<std::string>& bases) const {
        std::vector<std::string> all;
        for (const auto& base : bases) {
            for (const auto& item : gameplay_->carriedOf(base)) all.push_back(item);
        }
        const auto places = equipment_->places();
        std::stable_partition(all.begin(), all.end(), [&](const std::string& item) { return std::any_of(places.begin(), places.end(), [&](const std::string& place) { return equipment_->worn(place) == item; }); });
        return all;
    }
    // Whether a station is good for what is made at another one.
    [[nodiscard]] bool serves(const std::string& station, const std::string& wanted) const { return station.empty() || wanted.empty() || station == wanted || stations_->makes(station, wanted); }

    void showAll(const std::string& station) {
        if (!assembling_) throw CommandError("This game has no [assembling]");
        MenuData menu{.title = station.empty() ? say("Things made of parts") : say(stations_->kinds().at(station).title), .text = say("Your best work now") + ": " + (reachable() > 0 ? qualityTitle(reachable()) : say("plain"))};
        if (!station.empty()) menu.choices.push_back({say("Other recipes"), [this, station] { (void)commands_->run("crafting " + station, doer()); }});
        if (std::any_of(materials_.begin(), materials_.end(), [&](const auto& one) { return serves(station, one.second.station); })) menu.choices.push_back({say("Make a part"), [this, station] { showComponents(station); }, false});
        if (std::any_of(assemblies_.begin(), assemblies_.end(), [&](const auto& one) { return serves(station, one.second.station); })) {
            for (const auto& [name, kind] : assemblies_) {
                if (serves(station, kind.station)) menu.choices.push_back({say("Put together") + ": " + say(gameplay_->items().at(name).title), [this, name = name] { showJoining(name); }, false});
            }
            menu.choices.push_back({say("Take something apart"), [this] { showTakingApart(); }, false});
        }
        if (std::any_of(ornaments_.begin(), ornaments_.end(), [&](const auto& one) { return serves(station, one.second.station); })) menu.choices.push_back({say("Decorate a part"), [this, station] { showDecorating(station); }, false});
        const bool mends = serves(station, assembling_->mending);
        if (mends || std::any_of(assemblies_.begin(), assemblies_.end(), [&](const auto& one) { return serves(station, one.second.station); })) menu.choices.push_back({say("Work parts over"), [this] { showReworking(); }, false});
        if (mends) {
            menu.choices.push_back({say("Mend a tool"), [this] { showMending(); }, false});
            if (assembling_->honedAfter > 0) menu.choices.push_back({say("Hone what you have used a lot"), [this] { showHoning(); }, false});
        }
        interface_->open(std::move(menu));
    }

    void showComponents(const std::string& station) {
        MenuData menu{.title = say("Make a part")};
        menu.refill = [this, station](MenuData& data) {
            data.choices.clear();
            for (const auto& [name, kind] : components_) {
                const bool here = std::any_of(materials_.begin(), materials_.end(), [&, &kind = kind](const auto& one) { return serves(station, one.second.station) && whyNotOf(kind, {one.first}).empty(); });
                if (!here) continue;
                MenuChoice choice{componentTitle(name), [this, station, name = name] { showMaterials(station, name, ""); }, false};
                choice.path = {placeTitle(kind.place)};
                const auto whole = std::find_if(assemblies_.begin(), assemblies_.end(), [&, &kind = kind](const auto& one) { return !one.second.group.empty() && std::find(one.second.places.begin(), one.second.places.end(), kind.place) != one.second.places.end(); });
                if (whole != assemblies_.end()) choice.path.insert(choice.path.begin(), say(whole->second.group));
                choice.details = [this, name = name] { return aboutComponent(name); };
                data.choices.push_back(std::move(choice));
            }
        };
        interface_->open(std::move(menu));
    }
    [[nodiscard]] std::vector<MenuDetail> aboutComponent(const std::string& name) const {
        const ComponentKind& kind = components_.at(name);
        std::vector<MenuDetail> all{{MenuDetail::Look::title, componentTitle(name)}};
        if (!gameplay_->items().at(name).text.empty()) all.push_back({MenuDetail::Look::usual, say(gameplay_->items().at(name).text)});
        std::vector<std::string> kinds;
        for (const auto& one : kind.kinds) kinds.push_back(say(one));
        all.push_back({MenuDetail::Look::usual, say("Made of") + " " + std::to_string(kind.needs) + ": " + joined(kinds, ", ")});
        Numbers numbers{.quicker = kind.quicker, .reaches = kind.reaches, .hitsBy = kind.hitsBy, .digsBy = kind.digsBy, .lastsBy = kind.lastsBy, .guardsBy = kind.guardsBy, .gives = kind.gives};
        if (kind.guards > 0) all.push_back({MenuDetail::Look::usual, textOf(kind.guards * 100) + "% " + say("of the protection of its material")});
        if (kind.head && kind.hits > 0) all.push_back({MenuDetail::Look::usual, textOf(kind.hits * 100) + "% " + say("of the damage of its material")});
        if (!kind.whenHit.empty()) numbers.effects.push_back({kind.whenHit, kind.strength, kind.text});
        if (const std::string text = describe(numbers); !text.empty()) all.push_back({MenuDetail::Look::good, text});
        all.push_back({MenuDetail::Look::usual, say("Takes") + " " + textOf(kind.magic * 100) + "% " + say("of an enchantment")});
        return all;
    }
    // With a first one, it is about what to mix with that.
    void showMaterials(const std::string& station, const std::string& component, const std::string& first) {
        MenuData menu{.title = componentTitle(component) + (first.empty() ? "" : ": " + materialsTitle({first}) + " " + say("and") + "...")};
        menu.refill = [this, station, component, first](MenuData& data) {
            data.choices.clear();
            const ComponentKind& kind = components_.at(component);
            const int best = reachable();
            std::vector<std::pair<bool, MenuChoice>> cannot; // and whether the player has some
            for (const auto& [name, material] : materials_) {
                if (name == first || !whyNotOf(kind, {name}).empty() || !serves(station, material.station)) continue;
                const std::vector<std::string> materials = first.empty() ? std::vector<std::string>{name} : sorted({first, name});
                const MadePart made{.component = component, .materials = materials, .quality = best};
                const std::string why = whyNotMade(component, materials);
                // A mix only needs a part of it.
                const bool mixes = first.empty() && kind.needs > 1 && gameplay_->countOf(material.item) > 0;
                MenuChoice choice{materialsTitle({name}) + " (" + std::to_string(gameplay_->countOf(material.item)) + ")" + (why.empty() ? "" : "   " + why), [this, component, materials] { (void)make(component, materials); }, false};
                choice.details = [this, made, component, materials] {
                    std::vector<MenuDetail> all{{MenuDetail::Look::title, titleOf(made)}, {MenuDetail::Look::good, describe(made)}};
                    for (const auto& name : materials) {
                        const double good = materials_.at(name).goodAs(components_.at(component).place);
                        if (good != 1) all.push_back({good > 1 ? MenuDetail::Look::good : MenuDetail::Look::bad, materialsTitle({name}) + ": " + say(good > 1 ? "good for this" : "not the best for this") + ", " + textOf(std::round(good * 100)) + "%"});
                    }
                    all.push_back({MenuDetail::Look::usual, say("Needs") + ": " + amountsText(amountsFor(components_.at(component), materials))});
                    return all;
                };
                choice.dim = !why.empty();
                if (why.empty()) data.choices.push_back(std::move(choice));
                else cannot.emplace_back(gameplay_->countOf(material.item) > 0, std::move(choice));
                if (!mixes) continue;
                MenuChoice mix{materialsTitle({name}) + ", " + say("mixed with something else"), [this, station, component, name = name] { showMaterials(station, component, name); }, false};
                mixed_.push_back(std::move(mix));
            }
            for (auto& one : std::exchange(mixed_, {})) data.choices.push_back(std::move(one));
            // First what the player has too little of or cannot work with yet, then what they do not have at all.
            for (const bool has : {true, false}) {
                for (auto& [some, one] : cannot) {
                    if (some == has) data.choices.push_back(std::move(one));
                }
            }
            data.text = say("Your best work now") + ": " + (best > 0 ? qualityTitle(best) : say("plain"));
        };
        interface_->open(std::move(menu));
    }

    void showJoining(const std::string& assembly) {
        auto plan = std::make_shared<Plan>();
        plan->assembly = assembly;
        MenuData menu{.title = say("Put together") + ": " + say(gameplay_->items().at(assembly).title)};
        menu.refill = [this, plan](MenuData& data) {
            data.choices.clear();
            const AssemblyKind& kind = assemblies_.at(plan->assembly);
            std::vector<std::string> items;
            std::vector<MadePart> parts;
            for (const auto& place : kind.places) {
                const std::string chosen = plan->items[place];
                if (const auto one = part(chosen); one && gameplay_->count(chosen) > 0) {
                    items.push_back(chosen);
                    parts.push_back(*one);
                } else plan->items[place].clear();
                MenuChoice choice{placeTitle(place) + (kind.mayMiss.contains(place) ? " (" + say("if you like") + ")" : ""), [this, plan, place] { showParts(plan, place); }, false};
                choice.value = [this, plan, place] { return plan->items[place].empty() ? say("nothing") : itemTitle(plan->items[place]); };
                data.choices.push_back(std::move(choice));
            }
            const std::string why = whyNotJoined(kind, parts);
            data.text = parts.empty() ? say("Choose the parts that you made") : describe(numbersOf(parts));
            MenuChoice done{say("Put it together") + (why.empty() ? "" : "   " + why), [this, plan, items] { (void)join(plan->assembly, items); }};
            done.dim = !why.empty();
            data.choices.push_back(std::move(done));
        };
        interface_->open(std::move(menu));
    }
    void showParts(const std::shared_ptr<Plan>& plan, const std::string& place) {
        std::vector<std::string> components;
        for (const auto& [name, kind] : components_) {
            if (kind.place == place) components.push_back(name);
        }
        MenuData menu{.title = placeTitle(place)};
        for (const auto& item : having(components)) {
            if (!part(item)) continue; // one from the files, of no material
            MenuChoice choice{itemTitle(item), [plan, place, item] { plan->items[place] = item; }};
            choice.details = [this, item] { return std::vector<MenuDetail>{{MenuDetail::Look::title, itemTitle(item)}, {MenuDetail::Look::usual, gameplay_->items().at(item).text}}; };
            menu.choices.push_back(std::move(choice));
        }
        if (menu.choices.empty()) menu.text = say("You have none. Make one first");
        else menu.choices.push_back({say("nothing"), [plan, place] { plan->items[place].clear(); }});
        interface_->open(std::move(menu));
    }

    // A list of what the player has. Those that cannot be chosen tell why.
    void showList(const std::string& title, const std::string& nothing, const std::vector<std::string>& bases, const std::function<bool(const std::string&)>& shown, const std::function<std::string(const std::string&)>& whyNot,
                  const std::function<std::string(const std::string&)>& more, const std::function<void(const std::string&)>& chosen) {
        MenuData menu{.title = title};
        menu.refill = [this, nothing, bases, shown, whyNot, more, chosen](MenuData& data) {
            data.choices.clear();
            for (const auto& item : having(bases)) {
                if (partsOf(item).empty() || !shown(item)) continue;
                const std::string why = whyNot(item);
                MenuChoice choice{itemTitle(item) + "   " + (why.empty() ? more(item) : why), [item, chosen] { chosen(item); }, false};
                choice.details = [this, item] { return std::vector<MenuDetail>{{MenuDetail::Look::title, itemTitle(item)}, {MenuDetail::Look::usual, gameplay_->knowsItem(item) ? gameplay_->items().at(item).text : ""}}; };
                choice.dim = !why.empty();
                data.choices.push_back(std::move(choice));
            }
            data.text = data.choices.empty() ? nothing : "";
        };
        interface_->open(std::move(menu));
    }
    void showTakingApart() {
        showList(say("Take something apart"), say("You carry nothing that is made of parts"), bases(), [](const std::string&) { return true; }, [this](const std::string& item) { return whyNotTakenApart(item); }, [](const std::string&) { return std::string(); }, [this](const std::string& item) { takeApart(item); });
    }
    void showDecorating(const std::string& station) {
        showList(say("Decorate a part"), say("You carry no parts. Take something apart, or make one"), components(), [this](const std::string& item) { return components_.at(itemBase(item)).room > 0; }, [](const std::string&) { return std::string(); },
                 [this](const std::string& item) { return ornamentsText(*part(item)); }, [this, station](const std::string& item) { showOrnaments(station, item); });
    }
    void showOrnaments(const std::string& station, const std::string& item) {
        const auto chosen = std::make_shared<std::string>(item); // it becomes another one with each ornament
        MenuData menu{.title = itemTitle(item)};
        menu.refill = [this, station, chosen](MenuData& data) {
            data.choices.clear();
            const auto made = part(*chosen);
            if (!made) return;
            data.title = itemTitle(*chosen);
            data.text = ornamentsText(*made);
            for (const auto& [name, kind] : ornaments_) {
                if (!serves(station, kind.station)) continue;
                for (const auto& [material, about] : materials_) {
                    if (!fits(kind, components_.at(made->component), material) || gameplay_->countOf(about.item) < 1) continue;
                    const std::string why = whyNotDecorated(*chosen, name, material);
                    MenuChoice choice{materialsTitle({material}) + (why.empty() ? "" : "   " + why), [this, chosen, name = name, material = material] { *chosen = decorate(*chosen, name, material); }, false};
                    choice.path = {say(kind.title)};
                    choice.dim = !why.empty();
                    choice.details = [this, name = name, material = material, quality = made->quality] {
                        const OrnamentKind& one = ornaments_.at(name);
                        // What it adds is what the same part has more with it.
                        MadePart with{.component = components_.begin()->first, .materials = {materials_.begin()->first}, .quality = quality, .ornaments = {{name, material}}};
                        return std::vector<MenuDetail>{{MenuDetail::Look::title, say(one.title) + ": " + within(materialsTitle({material}))}, {MenuDetail::Look::usual, say(one.text)}, {MenuDetail::Look::good, describe(ornamentNumbers(with))}, {MenuDetail::Look::usual, say("Needs") + ": " + amountsText({{materials_.at(material).item, one.needs}})}};
                    };
                    data.choices.push_back(std::move(choice));
                }
            }
            if (data.choices.empty()) data.text += (data.text.empty() ? "" : ". ") + say("You have nothing that goes on this");
            if (!made->ornaments.empty()) data.choices.push_back({say("Take all ornaments off"), [this, chosen] { *chosen = strip(*chosen); }, false});
        };
        interface_->open(std::move(menu));
    }
    void showReworking() {
        std::vector<std::string> all = bases();
        for (const auto& name : components()) all.push_back(name);
        showList(say("Work parts over"), say("You carry nothing that is made of parts"), all, [](const std::string&) { return true; }, [this](const std::string& item) { return whyNotReworked(item); }, [this](const std::string& item) { return say("Needs") + ": " + amountsText(costOf(item)); }, [this](const std::string& item) { (void)rework(item); });
    }
    void showMending() {
        showList(say("Mend a tool"), say("None of your tools is worn"), bases(), [this](const std::string& item) { return tools_->worn(item) >= wornToMend; }, [this](const std::string& item) { return whyNotMended(item); },
                 [this](const std::string& item) { return std::to_string(std::lround(tools_->worn(item) * 100)) + "% " + say("worn") + "   " + say("Needs") + ": 1 " + itemTitle(materials_.at(headOf(*thing(item)).materials.front()).item); }, [this](const std::string& item) { mend(item); });
    }
    void showHoning() {
        showList(say("Hone what you have used a lot"), say("You carry nothing that is made of parts"), bases(), [this](const std::string& item) { return wears(*thing(item)); }, [this](const std::string& item) {
            const auto made = thing(item);
            if (honesOf(*made) >= assembling_->hones) return say("It cannot get any better");
            const auto uses = uses_.find(item);
            return canHone(item) ? std::string() : std::to_string(uses == uses_.end() ? 0 : uses->second) + " / " + textOf(neededFor(*made)) + " " + say("uses");
        }, [this](const std::string&) { return say("Ready"); }, [this](const std::string& item) { showHones(item); });
    }
    void showHones(const std::string& item) {
        MenuData menu{.title = itemTitle(item)};
        const std::string by = "+" + textOf(assembling_->hone) + "% ";
        const bool digs = tool(item).has_value();
        const std::array<std::string, 3> lines{say("Sharper") + "   " + by + say("damage"), say("Quicker") + "   " + by + say("attacks"), say("Handier") + "   " + by + say("digging, and it lasts longer")};
        for (int i = 0; i < (digs ? 3 : 2); ++i) menu.choices.push_back({lines[static_cast<std::size_t>(i)], [this, item, i] { (void)hone(item, i); }});
        interface_->open(std::move(menu));
    }

    void addCommands() {
        // For goals, rules and conditions: how many of these the player carries, whatever they are made of.
        commands_->addReader([this](const std::string& name, const Doer&) -> std::optional<std::string> {
            if (!name.starts_with("made ")) return std::nullopt;
            const std::string base = name.substr(5);
            if (!assemblies_.contains(base) && !components_.contains(base)) return std::nullopt;
            int all = 0;
            for (const auto& item : gameplay_->carriedOf(base)) all += gameplay_->count(item);
            return std::to_string(all);
        });
        commands_->add({"assembling", "assembling <station>: opens the menu for things made of parts, with what can be done there. Without a name it has everything", [this](const std::string& rest, const Doer&) { showAll(rest); }, [this](const std::string& rest) {
            if (!assembling_) throw CommandError("This game has no [assembling]");
            if (!rest.empty() && !stations_->kinds().contains(rest)) throw CommandError("There is no [station " + rest + "]");
        }});
        commands_->add({"weapon parts", "weapon parts: does what the parts of the weapon that hits this do. For 'when hit'", [this](const std::string&, const Doer& who) { strike(who); }, {}});
    }

    std::map<std::string, MaterialKind> materials_;
    std::map<std::string, ComponentKind> components_;
    std::map<std::string, AssemblyKind> assemblies_;
    std::map<std::string, OrnamentKind> ornaments_;
    std::optional<AssemblingKind> assembling_;
    std::vector<Line> lines_;
    std::map<std::string, int> uses_; // hits and blocks since it was honed
    std::vector<MenuChoice> mixed_;   // while a menu is made
    std::function<std::string(const std::string&)> whyNotApart_;
    Interface* interface_ = nullptr;
    Commands* commands_ = nullptr;
    Gameplay* gameplay_ = nullptr;
    Equipment* equipment_ = nullptr;
    Stations* stations_ = nullptr;
    Tools* tools_ = nullptr;
    Holding* holding_ = nullptr;
    Assets* assets_ = nullptr;
    MessageBus* messages_ = nullptr;
    GameParts* parts_ = nullptr;
    Project* project_ = nullptr;
};

} // namespace

std::string nameOf(const MadePart& part) { return part.component + workedMark + restOf(part); }
std::string nameOf(const MadeThing& thing) {
    std::string name = thing.base;
    for (const auto& part : thing.parts) name += workedMark + part.component + between + restOf(part);
    return name;
}

std::unique_ptr<Module> makeAssembly() { return std::make_unique<AssemblyModule>(); }

} // namespace accursed
