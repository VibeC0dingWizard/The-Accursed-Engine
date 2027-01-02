// Made by AI
#include "accursed/workmanship/workmanship.hpp"

#include <algorithm>
#include <cmath>
#include <map>
#include <set>
#include <sstream>
#include <utility>

#include "accursed/assembly/assembly.hpp"
#include "accursed/commands/commands.hpp"
#include "accursed/equipment/equipment.hpp"
#include "accursed/gameplay/gameplay.hpp"
#include "accursed/interface/interface.hpp"
#include "accursed/kernel/kernel.hpp"
#include "accursed/project/project.hpp"
#include "accursed/stations/stations.hpp"

namespace accursed {

namespace {

// ---- Numbers worth changing ----
constexpr int bestQuality = 99;
constexpr int greatestStrength = 9999, greatestCharge = 9999;
constexpr int foundCharge = 60;       // uses of an enchanted weapon whose name does not say it
constexpr std::size_t mostNamed = 2;  // enchantments in the title of something that is made of parts
constexpr double unskilled = 0.35;    // how much of the strength of an enchantment one gets without any skill. All of it comes with a skill of 100

std::vector<std::string> piecesOf(const std::string& text, char sign) {
    std::vector<std::string> all;
    std::istringstream pieces(text);
    for (std::string piece; std::getline(pieces, piece, sign);) {
        if (!trimmed(piece).empty()) all.push_back(trimmed(piece));
    }
    return all;
}
std::optional<int> wholeIn(const std::string& text, int least, int most) {
    const auto number = text.empty() || text.size() > 5 ? std::nullopt : numberIn(text);
    if (!number || *number != std::floor(*number) || *number < least || *number > most) return std::nullopt;
    return static_cast<int>(*number);
}

} // namespace

std::string nameOf(const Workmanship& work) {
    std::string name = work.base;
    if (work.quality <= 0 && work.enchantments.empty()) return name;
    name += workedMark + std::to_string(std::max(work.quality, 0));
    for (const auto& one : work.enchantments) name += workedMark + one.name + ":" + std::to_string(one.strength);
    if (work.charge > 0) name += std::string(1, workedMark) + "x" + std::to_string(work.charge);
    return name;
}
std::optional<Workmanship> workOf(const std::string& item) {
    Workmanship work{.base = itemBase(item)};
    if (work.base == item) return work;
    const std::vector<std::string> parts = piecesOf(item.substr(work.base.size() + 1), workedMark);
    const auto quality = parts.empty() ? std::nullopt : wholeIn(parts.front(), 0, bestQuality);
    if (!quality) return std::nullopt;
    work.quality = *quality;
    for (std::size_t i = 1; i < parts.size(); ++i) {
        const auto line = parts[i].rfind(':');
        if (line == std::string::npos) {
            const auto charge = parts[i].front() == 'x' ? wholeIn(parts[i].substr(1), 1, greatestCharge) : std::nullopt;
            if (!charge || i + 1 != parts.size()) return std::nullopt;
            work.charge = *charge;
            continue;
        }
        const auto strength = wholeIn(parts[i].substr(line + 1), 1, greatestStrength);
        if (!strength || line == 0) return std::nullopt;
        work.enchantments.push_back({parts[i].substr(0, line), *strength});
    }
    // Only one name for the same thing.
    return nameOf(work) == item ? std::optional(work) : std::nullopt;
}

namespace {

// One [improving].
struct ImprovingKind {
    struct Level {
        std::string title;
        double skill = 0;
    };
    std::string name, title, file;
    int line = 0;
    std::vector<std::string> slots;
    std::string station, skill;
    std::vector<Level> levels;
    double beyond = 0;                // more skill for each level after the last one that has a name, or 0 for none
    double hits = 10, by = 15;        // percent more for each level
    std::vector<std::string> raises;  // the values that get higher
    std::vector<Amount> needs;        // for gear that does not say it
    std::string enchantedWhen, whenImproved;
};

// One [enchantment].
struct EnchantmentKind {
    std::string name, title, text, file;
    int line = 0;
    std::vector<std::string> slots;
    std::vector<std::string> gives;   // values, each by the strength
    double each = 1;                  // how much of them for one of strength
    std::string whenHit;              // commands. The strength is in the value of [enchanting] meanwhile
    double strength = 10;             // with the best gem and a skill of 100
    double uses = 1;                  // of the charge, for each hit
    bool known = false;
};

// One [enchanting].
struct EnchantingKind {
    struct Gem {
        std::string item;
        double share = 1; // of the strength
        int charge = 100;
    };
    std::string station, skill, power, twoWhen, whenEnchanted, whenUnmade, whenUnmadeKnown, whenRecharged, file; // known: when there was nothing new to learn from it
    int line = 0;
    std::vector<Gem> gems;
};

class WorkmanshipModule final : public Module, public Works, public GamePart {
public:
    ModuleInfo info() const override {
        return {"AI_accursed-workmanship", {0, 1}, {{"workmanship", {1, 0}}},
                {{"commands", {1, 0}}, {"game parts", {1, 0}}, {"interface", {1, 4}}, {"gameplay", {1, 7}}, {"equipment", {1, 2}}, {"stations", {1, 0}}, {"assembly", {1, 0}}}};
    }

    void start(Kernel& kernel) override {
        interface_ = &kernel.get<Interface>();
        commands_ = &kernel.get<Commands>();
        gameplay_ = &kernel.get<Gameplay>();
        equipment_ = &kernel.get<Equipment>();
        stations_ = &kernel.get<Stations>();
        assembly_ = &kernel.get<Assembly>();
        assembly_->askBefore([this](const std::string& item) { return charge(item) < full(item) / 2 ? say("Charge it first") : std::string(); });
        madeChanged_ = kernel.messages().subscribe<MadeChanged>([this](const MadeChanged& change) {
            const auto left = charges_.find(change.before);
            if (left != charges_.end()) charges_[change.now] = std::min(left->second, full(change.now));
        });
        parts_ = &kernel.get<GameParts>();
        parts_->add(*this);
        addCommands();
        commands_->addReader([this](const std::string& name, const Doer&) { return read(name); });
        kernel.provide<Works>(*this);
    }
    void stop() noexcept override {
        parts_->remove(*this);
        madeChanged_.reset();
        project_ = nullptr;
        gameplay_->useWorker(nullptr);
        equipment_->useWorker(nullptr);
        improving_.clear();
        enchantments_.clear();
        enchanting_.reset();
        materials_.clear();
        known_.clear();
        charges_.clear();
    }

    // ---- The contract ----

    int reachable(const std::string& item) const override {
        const ImprovingKind* kind = improvingFor(item);
        const auto work = workOf(item);
        if (!kind || !work || (!work->enchantments.empty() && !allowed(kind->enchantedWhen))) return 0;
        const double skill = skillOf(kind->skill);
        int best = 0;
        for (const auto& level : kind->levels) best += skill >= level.skill ? 1 : 0;
        if (best == static_cast<int>(kind->levels.size()) && kind->beyond > 0) best += static_cast<int>((skill - kind->levels.back().skill) / kind->beyond);
        return std::min(best, bestQuality);
    }
    std::string improve(const std::string& item) override {
        if (const std::string why = whyNotImprove(item); !why.empty()) throw CommandError(why);
        const ImprovingKind kind = *improvingFor(item);
        Workmanship work = *workOf(item);
        work.quality = reachable(item);
        for (const auto& one : needsOf(kind, work.base)) (void)gameplay_->take(one.item, one.count);
        const std::string better = nameOf(work);
        become(item, better);
        interface_->say(titleOf(better));
        run(kind.whenImproved);
        return better;
    }

    std::string enchant(const std::string& item, const std::vector<std::string>& enchantments, const std::string& gem) override {
        if (const std::string why = whyNotEnchant(item); !why.empty()) throw CommandError(why);
        const EnchantingKind::Gem* stone = gemOf(gem);
        if (!stone || gameplay_->count(gem) < 1) throw CommandError(say("Needs") + ": " + titleOf(enchanting_->gems.back().item));
        if (enchantments.empty()) throw CommandError("Say which [enchantment]");
        if (enchantments.size() > (allowedTwo() ? 2U : 1U)) throw CommandError(say("You cannot put this many on one thing"));
        Workmanship work = *aboutOf(item);
        const double share = stone->share * shareOf(item);
        double uses = 0;
        for (const auto& name : enchantments) {
            const EnchantmentKind& kind = kindOf(name);
            if (!knows(name)) throw CommandError(say("You do not know this enchantment yet"));
            if (!fits(kind, item)) throw CommandError(say("It does not go on this"));
            if (std::any_of(work.enchantments.begin(), work.enchantments.end(), [&](const auto& one) { return one.name == name; })) throw CommandError(say("You cannot put the same one on it twice"));
            work.enchantments.push_back({name, strengthOf(kind, share)});
            if (!kind.whenHit.empty()) uses += kind.uses;
        }
        if (uses > 0) work.charge = stone->charge;
        const std::string line = enchanting_->whenEnchanted;
        (void)gameplay_->give(gem, -1);
        const std::string made = nameFor(item, work);
        become(item, made);
        charges_.erase(made); // full
        interface_->say(titleOf(made));
        run(line);
        return made;
    }
    void unmake(const std::string& item) override {
        needsTable();
        if (assembly_->thing(item)) throw CommandError(say("Take it apart first"));
        const auto work = aboutOf(item);
        if (!work || work->enchantments.empty() || gameplay_->count(item) < 1) throw CommandError(say("There is no enchantment on it"));
        (void)gameplay_->give(item, -1);
        const bool isNew = teaches(*work);
        for (const auto& one : work->enchantments) {
            if (enchantments_.contains(one.name)) learn(one.name);
        }
        run(std::string(isNew || enchanting_->whenUnmadeKnown.empty() ? enchanting_->whenUnmade : enchanting_->whenUnmadeKnown));
    }
    void recharge(const std::string& item, const std::string& gem) override {
        const EnchantingKind::Gem* stone = enchanting_ ? gemOf(gem) : nullptr;
        if (!stone || gameplay_->count(gem) < 1) throw CommandError(say("You do not have it"));
        if (gameplay_->count(item) < 1 || full(item) <= 0) throw CommandError(say("It needs no charge"));
        if (charge(item) >= full(item)) throw CommandError(say("It is full"));
        (void)gameplay_->give(gem, -1);
        charges_[item] = std::min(charge(item) + stone->charge, full(item));
        run(std::string(enchanting_->whenRecharged));
    }

    bool knows(const std::string& enchantment) const override {
        const auto kind = enchantments_.find(enchantment);
        return kind != enchantments_.end() && (kind->second.known || known_.contains(enchantment));
    }
    void learn(const std::string& enchantment) override {
        const EnchantmentKind& kind = kindOf(enchantment);
        if (knows(enchantment)) return;
        known_.insert(enchantment);
        interface_->say(say("You learned the enchantment") + " " + say(kind.title));
    }
    double charge(const std::string& item) const override {
        const auto found = charges_.find(item);
        return found == charges_.end() ? full(item) : found->second;
    }

    // ---- As a part of the game ----

    std::vector<std::string> sections() const override { return {"improving", "enchanting", "enchantment", "improves"}; }

    void load(const GameData& game) override {
        std::vector<ImprovingKind> improving;
        std::map<std::string, EnchantmentKind> enchantments;
        std::optional<EnchantingKind> enchanting;
        std::map<std::string, std::vector<Amount>> materials;
        for (const auto& [scene, section] : game.others) {
            const auto wrong = [&section = section](const std::string& problem) { throw ProjectError(section.file, section.line, problem); };
            if (section.kind != "improving" && section.kind != "enchanting" && section.kind != "enchantment" && section.kind != "improves") continue;
            if (section.name.empty() && (section.kind == "enchantment" || section.kind == "improves")) wrong("This needs a name, such as [" + section.kind + (section.kind == "improves" ? " steel sword]" : " flames]"));
            Fields fields(section);
            const auto number = [&](const std::string& key, double usual, double least, double most) {
                const double value = fields.number(key, usual);
                if (!(value >= least && value <= most)) wrong("'" + key + "' should be from " + textOf(least) + " to " + textOf(most));
                return value;
            };
            const auto slots = [&] {
                std::vector<std::string> all = piecesOf(fields.text("slot", ""), ',');
                if (all.empty()) wrong("Say what it is for, such as: slot = main hand");
                for (const auto& name : all) {
                    if (std::none_of(equipment_->slots().begin(), equipment_->slots().end(), [&](const SlotKind& one) { return one.name == name; })) wrong("There is no [slot " + name + "]");
                }
                return all;
            };
            const auto values = [&](const std::string& key) {
                std::vector<std::string> all = piecesOf(fields.text(key, ""), ',');
                for (const auto& name : all) {
                    if (!gameplay_->values().contains(name)) wrong("There is no [value " + name + "]");
                }
                return all;
            };
            const auto amounts = [&](const std::string& key) {
                std::vector<Amount> all;
                for (const auto& piece : piecesOf(fields.text(key, ""), ',')) {
                    const auto [first, rest] = firstWord(piece);
                    const auto count = wholeIn(first, 1, 9999);
                    if (!count || !gameplay_->items().contains(rest)) wrong("'" + piece + "' should be a number and an [item], such as 1 iron");
                    all.push_back({rest, *count});
                }
                return all;
            };
            if (section.kind == "improves") {
                if (!equipment_->gear(section.name)) wrong("There is no [gear " + section.name + "]");
                materials[section.name] = amounts("needs");
            } else if (section.kind == "improving") {
                ImprovingKind made{.name = section.name, .title = fields.text("title", section.name.empty() ? "Improve" : section.name), .file = section.file, .line = section.line, .slots = slots(), .station = fields.text("station", ""), .skill = fields.text("skill", "")};
                for (const auto& piece : piecesOf(fields.text("levels", ""), ',')) {
                    const auto space = piece.rfind(' ');
                    const auto skill = space == std::string::npos ? std::nullopt : numberIn(piece.substr(space + 1));
                    if (!skill || (!made.levels.empty() && *skill <= made.levels.back().skill)) wrong("'levels' should be names and the skill they need, each higher than the one before, such as: Fine 14, Superior 22");
                    made.levels.push_back({trimmed(piece.substr(0, space)), *skill});
                }
                if (made.levels.empty()) wrong("Say how good things can get, such as: levels = Fine 14, Superior 22");
                made.beyond = number("beyond", 0, 0, 1000);
                made.hits = number("hits", made.hits, 0, 1000);
                made.by = number("by", made.by, 0, 1000);
                made.raises = values("raises");
                made.needs = amounts("needs");
                made.enchantedWhen = fields.text("enchanted when", "");
                made.whenImproved = fields.text("when improved", "");
                improving.push_back(std::move(made));
            } else if (section.kind == "enchantment") {
                if (section.name.find_first_of("~:.+|;,") != std::string::npos) wrong("The name of an [enchantment] cannot have ~ : . + | ; or a comma in it");
                EnchantmentKind made{.name = section.name, .title = fields.text("title", section.name), .text = fields.text("text", ""), .file = section.file, .line = section.line, .slots = slots(), .gives = values("gives"),
                                     .each = number("each", 1, -1000, 1000), .whenHit = fields.text("when hit", ""), .strength = number("strength", 10, 1, greatestStrength), .uses = number("uses", 1, 0, 1000), .known = fields.yes("known", false)};
                if (made.gives.empty() && made.whenHit.empty()) wrong("Say what it does, with 'gives' or 'when hit'");
                if (!enchantments.emplace(section.name, std::move(made)).second) wrong("There are two of these named '" + section.name + "'");
            } else {
                if (enchanting) wrong("There can only be one [enchanting]");
                EnchantingKind made{.station = fields.text("station", ""), .skill = fields.text("skill", ""), .power = fields.text("power", ""), .twoWhen = fields.text("two when", ""), .whenEnchanted = fields.text("when enchanted", ""),
                                    .whenUnmade = fields.text("when unmade", ""), .whenUnmadeKnown = fields.text("when unmade known", ""), .whenRecharged = fields.text("when recharged", ""), .file = section.file, .line = section.line};
                if (!made.power.empty() && !gameplay_->values().contains(made.power)) wrong("There is no [value " + made.power + "]");
                // Such as "small gem 0.3 40, gem 1 120".
                for (const auto& piece : piecesOf(fields.text("gems", ""), ',')) {
                    const auto last = piece.rfind(' '), before = last == std::string::npos || last == 0 ? last : piece.rfind(' ', last - 1);
                    const auto charge = last == std::string::npos ? std::nullopt : wholeIn(piece.substr(last + 1), 1, greatestCharge);
                    const auto share = before == std::string::npos || before >= last ? std::nullopt : numberIn(piece.substr(before + 1, last - before - 1));
                    if (!charge || !share || *share <= 0 || !gameplay_->items().contains(trimmed(piece.substr(0, before)))) wrong("'" + piece + "' should be an [item], how much of the strength it gives, and the uses of a weapon, such as: soul gem 1 120");
                    made.gems.push_back({trimmed(piece.substr(0, before)), *share, *charge});
                }
                if (made.gems.empty()) wrong("Say what it takes, such as: gems = soul gem 1 120");
                enchanting = std::move(made);
            }
            fields.finish();
        }
        if (!enchantments.empty() && !enchanting) throw ProjectError(enchantments.begin()->second.file, enchantments.begin()->second.line, "This needs an [enchanting] section, which says what enchanting takes");
        improving_ = std::move(improving);
        enchantments_ = std::move(enchantments);
        enchanting_ = std::move(enchanting);
        materials_ = std::move(materials);
        // From now on the names of worked items mean something.
        gameplay_->useWorker([this](ItemKind& item) { return finish(item); });
        equipment_->useWorker([this](GearKind& gear) { finish(gear); });
    }
    void check(const GameData&) override {
        const auto line = [&](const std::string& text, const std::string& file, int number) {
            if (text.empty()) return;
            try {
                commands_->check(text);
            } catch (const std::exception& error) {
                throw ProjectError(file, number, error.what());
            }
        };
        const auto rest = [&](const std::string& skill, const std::string& station, const std::string& when, const std::string& file, int number) {
            if (!skill.empty() && !gameplay_->sum(skill)) throw ProjectError(file, number, "'" + skill + "' should be a sum of numbers, values and skills, such as smithing*1.5");
            if (!station.empty() && !stations_->kinds().contains(station)) throw ProjectError(file, number, "There is no [station " + station + "]");
            if (!when.empty()) line("if " + when + ": pause", file, number);
        };
        for (const auto& one : improving_) {
            line(one.whenImproved, one.file, one.line);
            rest(one.skill, one.station, one.enchantedWhen, one.file, one.line);
        }
        for (const auto& [name, one] : enchantments_) line(one.whenHit, one.file, one.line);
        if (enchanting_) {
            for (const auto* text : {&enchanting_->whenEnchanted, &enchanting_->whenUnmade, &enchanting_->whenUnmadeKnown, &enchanting_->whenRecharged}) line(*text, enchanting_->file, enchanting_->line);
            rest(enchanting_->skill, enchanting_->station, enchanting_->twoWhen, enchanting_->file, enchanting_->line);
        }
    }

    void enter(Project& project, const RunningScene&) override { project_ = &project; }
    void leave() override { project_ = nullptr; }
    void tick(double) override {
        std::erase_if(charges_, [&](const auto& one) { return !gameplay_->knowsItem(one.first) || gameplay_->count(one.first) < 1; });
    }

    void save(SaveData& to) const override {
        for (const auto& name : known_) to["enchantments"][name] = "known";
        for (const auto& [item, left] : charges_) to["charges"][item] = textOf(left);
    }
    void restore(const SaveData& from) override {
        known_.clear();
        charges_.clear();
        if (const auto all = from.find("enchantments"); all != from.end()) {
            for (const auto& [name, text] : all->second) known_.insert(name);
        }
        if (const auto all = from.find("charges"); all != from.end()) {
            for (const auto& [item, text] : all->second) charges_[item] = std::max(numberIn(text).value_or(0), 0.0);
        }
    }

private:
    [[nodiscard]] std::string say(const std::string& text) const { return interface_->translate(text); }
    [[nodiscard]] Doer doer() const { return {project_ ? project_->currentScene() : "", project_ ? project_->player() : 0, 0}; }
    void run(const std::string& line) const {
        if (!line.empty()) (void)commands_->run(line, doer());
    }
    [[nodiscard]] bool allowed(const std::string& when) const {
        try {
            return when.empty() || commands_->isSo(when, doer());
        } catch (const std::exception&) {
            return false;
        }
    }
    [[nodiscard]] double skillOf(const std::string& text) const { return text.empty() ? 100 : gameplay_->sum(text).value_or(0); }
    [[nodiscard]] std::string titleOf(const std::string& item) const { return gameplay_->knowsItem(item) ? say(gameplay_->items().at(item).title) : item; }
    [[nodiscard]] const EnchantmentKind& kindOf(const std::string& name) const {
        const auto found = enchantments_.find(name);
        if (found == enchantments_.end()) throw CommandError("There is no [enchantment " + name + "]");
        return found->second;
    }
    [[nodiscard]] bool near(const std::string& station) const {
        if (station.empty()) return true;
        const auto all = stations_->within();
        return std::any_of(all.begin(), all.end(), [&](const auto& one) { return stations_->makes(one.first, station); });
    }
    [[nodiscard]] static bool shares(const std::vector<std::string>& some, const std::vector<std::string>& others) {
        return std::any_of(some.begin(), some.end(), [&](const std::string& one) { return std::find(others.begin(), others.end(), one) != others.end(); });
    }
    [[nodiscard]] std::string listOf(const std::vector<Amount>& amounts) const {
        std::string all;
        for (const auto& one : amounts) all += (all.empty() ? "" : ", ") + std::to_string(one.count) + " " + titleOf(one.item);
        return all;
    }
    // What was done to an item. For one that is made of parts, the enchantments of all of them.
    [[nodiscard]] std::optional<Workmanship> aboutOf(const std::string& item) const {
        std::vector<MadePart> parts;
        std::vector<MadePart::Enchantment> all;
        if (const auto part = assembly_->part(item)) {
            parts.push_back(*part);
            all = part->enchantments;
        } else if (const auto thing = assembly_->thing(item)) {
            parts = thing->parts;
            all = assembly_->together(*thing);
        } else return workOf(item);
        Workmanship work{.base = itemBase(item)};
        for (const auto& one : all) work.enchantments.push_back({one.name, one.strength});
        for (const auto& one : parts) work.charge += one.charge;
        return work;
    }
    [[nodiscard]] bool teaches(const Workmanship& work) const {
        return std::any_of(work.enchantments.begin(), work.enchantments.end(), [&](const auto& one) { return enchantments_.contains(one.name) && !knows(one.name); });
    }
    // The name of an item with these enchantments.
    [[nodiscard]] std::string nameFor(const std::string& item, const Workmanship& work) const {
        auto part = assembly_->part(item);
        if (!part) return nameOf(work);
        part->enchantments.clear();
        for (const auto& one : work.enchantments) part->enchantments.push_back({one.name, one.strength});
        part->charge = work.charge;
        return nameOf(*part);
    }
    // How much of an enchantment it takes. Small parts take less.
    [[nodiscard]] double shareOf(const std::string& item) const { return assembly_->part(item) ? assembly_->magicOf(itemBase(item)) : 1; }

    // The new one has the charge that the old one had.
    void become(const std::string& item, const std::string& other) {
        if (assembly_->part(item)) {
            if (gameplay_->give(other, 1) > 0) (void)gameplay_->give(item, -1);
            return;
        }
        const double before = charge(item), most = full(item);
        equipment_->become(item, other);
        if (most > 0 && before < most) charges_[other] = std::min(before, full(other));
    }
    // Everything that the player has and that could be worked on.
    template <typename Fits>
    [[nodiscard]] std::vector<std::string> having(const Fits& fits) const {
        std::vector<std::string> all;
        for (const auto& [base, gear] : equipment_->allGear()) {
            for (const auto& item : gameplay_->carriedOf(base)) {
                if (fits(item)) all.push_back(item);
            }
        }
        for (const auto& base : assembly_->components()) {
            for (const auto& item : gameplay_->carriedOf(base)) {
                if (fits(item)) all.push_back(item);
            }
        }
        std::stable_sort(all.begin(), all.end(), [&](const std::string& a, const std::string& b) { return isWorn(a) && !isWorn(b); });
        return all;
    }
    [[nodiscard]] bool isWorn(const std::string& item) const {
        const auto all = equipment_->places();
        return std::any_of(all.begin(), all.end(), [&](const std::string& place) { return equipment_->worn(place) == item; });
    }

    // ---- What worked items are ----

    [[nodiscard]] const ImprovingKind* improvingFor(const std::string& item) const {
        const auto gear = equipment_->allGear().find(itemBase(item));
        if (gear == equipment_->allGear().end()) return nullptr;
        for (const auto& kind : improving_) {
            const bool raised = std::any_of(gear->second.gives.begin(), gear->second.gives.end(), [&](const Amount& one) { return one.count > 0 && std::find(kind.raises.begin(), kind.raises.end(), one.item) != kind.raises.end(); });
            if (shares(kind.slots, gear->second.slots) && ((kind.hits > 0 && gear->second.hits > 0) || raised)) return &kind;
        }
        return nullptr;
    }
    [[nodiscard]] static std::string levelTitle(const ImprovingKind& kind, int quality) {
        const int named = static_cast<int>(kind.levels.size());
        return quality <= named ? kind.levels[static_cast<std::size_t>(quality - 1)].title : kind.levels.back().title + " +" + std::to_string(quality - named);
    }
    // At least one more for every two levels.
    [[nodiscard]] static int raised(int count, double percent, int quality) { return count + std::max(static_cast<int>(std::lround(count * percent * quality / 100)), (quality + 1) / 2); }

    void finish(GearKind& gear) const {
        assembly_->finish(gear);
        const auto work = aboutOf(gear.item);
        if (!work) return;
        if (const ImprovingKind* kind = improvingFor(gear.item); kind && work->quality > 0) {
            if (gear.hits > 0 && kind->hits > 0) gear.hits = raised(static_cast<int>(std::lround(gear.hits)), kind->hits, work->quality);
            for (auto& one : gear.gives) {
                if (one.count > 0 && std::find(kind->raises.begin(), kind->raises.end(), one.item) != kind->raises.end()) one.count = raised(one.count, kind->by, work->quality);
            }
        }
        for (const auto& one : work->enchantments) {
            const EnchantmentKind& kind = enchantments_.at(one.name);
            for (const auto& value : kind.gives) gear.gives.push_back({value, amountOf(kind, one.strength)});
        }
    }
    [[nodiscard]] static int amountOf(const EnchantmentKind& kind, int strength) {
        const double all = strength * kind.each;
        return static_cast<int>(all < 0 ? std::min(std::lround(all), -1L) : std::max(std::lround(all), 1L));
    }
    // False when nobody can have made this.
    bool finish(ItemKind& item) const {
        if (assembly_->part(item.name) || assembly_->thing(item.name)) return finishMade(item);
        const auto work = workOf(item.name);
        const auto gear = equipment_->allGear().find(itemBase(item.name));
        if (!work || gear == equipment_->allGear().end()) return false;
        const ImprovingKind* improving = improvingFor(item.name);
        if (work->quality > 0 && !improving) return false;
        std::string about, of;
        std::set<std::string> once;
        for (const auto& one : work->enchantments) {
            const auto kind = enchantments_.find(one.name);
            if (kind == enchantments_.end() || !once.insert(one.name).second) return false;
            of += (of.empty() ? " " + say("of") + " " : " " + say("and") + " ") + say(kind->second.title);
            about += (about.empty() ? "" : ". ") + describe(kind->second, one.strength);
        }
        GearKind better = gear->second;
        better.item = item.name;
        finish(better);
        item.title = say(item.title) + of + (work->quality > 0 ? " (" + say(levelTitle(*improving, work->quality)) + ")" : "");
        std::string text;
        const auto add = [&](const std::string& more) { text += (text.empty() ? "" : ". ") + more; };
        if (better.hits > 0) add(say("Use it to hit for") + " " + textOf(better.hits));
        for (std::size_t i = 0; i < gear->second.gives.size(); ++i) {
            const Amount& one = better.gives[i];
            const std::string& title = gameplay_->values().at(one.item).title;
            add((one.count > 0 ? "+" : "") + std::to_string(one.count) + " " + say(title.empty() ? one.item : title));
        }
        if (!about.empty()) add(about);
        item.text = text;
        // "equip steel sword" is about this one now.
        const std::string base = itemBase(item.name);
        for (std::size_t at = item.whenUsed.find("equip " + base); at != std::string::npos; at = item.whenUsed.find("equip " + base, at + item.name.size())) {
            const std::size_t end = at + 6 + base.size();
            if (end == item.whenUsed.size() || item.whenUsed[end] == ';' || item.whenUsed[end] == ' ') item.whenUsed.replace(at + 6, base.size(), item.name);
        }
        return true;
    }
    // Something made of parts, or one of them.
    bool finishMade(ItemKind& item) const {
        const Workmanship work = *aboutOf(item.name);
        assembly_->finish(item);
        std::string of;
        for (std::size_t i = 0; i < work.enchantments.size(); ++i) {
            const auto kind = enchantments_.find(work.enchantments[i].name);
            if (kind == enchantments_.end()) return false;
            if (i < mostNamed) of += (i == 0 ? " " + say("of") + " " : i + 1 == work.enchantments.size() ? " " + say("and") + " " : ", ") + say(kind->second.title);
            item.text += ". " + describe(kind->second, work.enchantments[i].strength);
        }
        if (work.enchantments.size() > mostNamed) of += " " + say("and more");
        // The quality stays at the end.
        const auto end = item.title.rfind(" (");
        item.title.insert(end == std::string::npos ? item.title.size() : end, of);
        return true;
    }
    // A {} in the text is the strength.
    [[nodiscard]] std::string describe(const EnchantmentKind& kind, int strength) const {
        std::string text = say(kind.text.empty() ? kind.title + " {}" : kind.text);
        const int number = kind.gives.empty() ? strength : std::abs(amountOf(kind, strength));
        for (std::size_t at = text.find("{}"); at != std::string::npos; at = text.find("{}", at)) text.replace(at, 2, std::to_string(number));
        return text;
    }

    // ---- Improving ----

    [[nodiscard]] std::vector<Amount> needsOf(const ImprovingKind& kind, const std::string& base) const {
        const auto own = materials_.find(base);
        return own == materials_.end() ? kind.needs : own->second;
    }
    [[nodiscard]] std::string whyNotImprove(const std::string& item) const {
        const ImprovingKind* kind = improvingFor(item);
        const auto work = workOf(item);
        if (!kind || !work) return say("Nobody can improve this");
        if (gameplay_->count(item) < 1) return say("You do not have it");
        if (!near(kind->station)) return say("Needs") + ": " + say(stations_->kinds().at(kind->station).title);
        if (!work->enchantments.empty() && !allowed(kind->enchantedWhen)) return say("You cannot improve enchanted things yet");
        if (reachable(item) <= work->quality) return say("You cannot make it any better yet");
        const std::vector<Amount> needs = needsOf(*kind, work->base);
        for (const auto& one : needs) {
            if (gameplay_->countOf(one.item) < one.count) return say("Needs") + ": " + listOf(needs);
        }
        return "";
    }
    // Such as "19 > 23".
    [[nodiscard]] std::string change(const std::string& item, const std::string& better) const {
        const GearKind *now = equipment_->gear(item), *then = equipment_->gear(better);
        if (!now || !then) return "";
        std::string all;
        const auto add = [&](double a, double b, const std::string& what) {
            if (a != b) all += (all.empty() ? "" : ", ") + textOf(a) + " > " + textOf(b) + " " + what;
        };
        add(now->hits, then->hits, say("damage"));
        for (std::size_t i = 0; i < std::min(now->gives.size(), then->gives.size()); ++i) {
            const std::string& title = gameplay_->values().at(now->gives[i].item).title;
            add(now->gives[i].count, then->gives[i].count, say(title.empty() ? now->gives[i].item : title));
        }
        return all;
    }
    // Everything at one station, or everywhere.
    void showImproving(const std::string& station) {
        MenuData menu{.title = say("Improve")};
        menu.refill = [this, station](MenuData& data) {
            data.choices.clear();
            const auto all = having([&](const std::string& item) {
                const ImprovingKind* kind = improvingFor(item);
                return kind && (station.empty() || kind->station.empty() || kind->station == station || stations_->makes(station, kind->station));
            });
            std::string skills;
            for (const auto& kind : improving_) {
                if (station.empty() || kind.station == station || stations_->makes(station, kind.station)) {
                    const int best = static_cast<int>(std::count_if(kind.levels.begin(), kind.levels.end(), [&](const auto& level) { return skillOf(kind.skill) >= level.skill; }));
                    if (skills.empty()) skills = best > 0 ? say("The best that you can do now") + ": " + say(levelTitle(kind, best)) : say("You need more skill first");
                }
            }
            data.text = all.empty() ? say("You carry nothing that can be improved here") : skills;
            for (const auto& item : all) {
                const std::string why = whyNotImprove(item);
                Workmanship work = *workOf(item);
                const int best = reachable(item);
                std::string line = titleOf(item);
                if (best > work.quality) {
                    work.quality = best;
                    line += "   " + say(levelTitle(*improvingFor(item), best)) + "   " + change(item, nameOf(work));
                }
                line += "   " + (why.empty() ? say("Needs") + ": " + listOf(needsOf(*improvingFor(item), work.base)) : why);
                MenuChoice choice{line, [this, item] { (void)improve(item); }, false};
                choice.dim = !why.empty();
                data.choices.push_back(std::move(choice));
            }
            addMaking(data, station);
        };
        menu.again = 0.3;
        interface_->open(std::move(menu));
    }
    // A station that also makes things shows those as well.
    void addMaking(MenuData& menu, const std::string& station) const {
        if (!station.empty() && !assembly_->assemblies().empty()) menu.choices.push_back({say("Things made of parts"), [this, station] { (void)commands_->run("assembling " + station, doer()); }});
        if (!station.empty()) menu.choices.push_back({say("Make something"), [this, station] { (void)commands_->run("crafting " + station, doer()); }});
    }

    // ---- Enchanting ----

    [[nodiscard]] const EnchantingKind::Gem* gemOf(const std::string& item) const {
        const auto found = std::find_if(enchanting_->gems.begin(), enchanting_->gems.end(), [&](const EnchantingKind::Gem& one) { return one.item == item; });
        return found == enchanting_->gems.end() ? nullptr : &*found;
    }
    [[nodiscard]] bool allowedTwo() const { return !enchanting_->twoWhen.empty() && allowed(enchanting_->twoWhen); }
    [[nodiscard]] int strengthOf(const EnchantmentKind& kind, double share) const {
        const double skill = std::max(skillOf(enchanting_->skill), 0.0);
        return static_cast<int>(std::clamp(std::lround(kind.strength * share * (unskilled + (1 - unskilled) * skill / 100)), 1L, static_cast<long>(greatestStrength)));
    }
    [[nodiscard]] bool fits(const EnchantmentKind& kind, const std::string& item) const {
        // What only works with a hit needs something to hit with.
        if (assembly_->part(item)) return shares(kind.slots, assembly_->slotsOf(itemBase(item))) && (kind.whenHit.empty() || assembly_->strikes(itemBase(item)));
        const GearKind* gear = equipment_->gear(item);
        return gear && shares(kind.slots, gear->slots) && (kind.whenHit.empty() || gear->hits > 0);
    }
    [[nodiscard]] bool canHave(const std::string& item) const {
        if (assembly_->part(item)) return true;
        const GearKind* gear = equipment_->gear(item);
        return gear && (gear->hits > 0 || !gear->gives.empty());
    }
    void needsTable() const {
        if (!enchanting_) throw CommandError("This game has no [enchanting]");
        if (!near(enchanting_->station)) throw CommandError(say("Needs") + ": " + say(stations_->kinds().at(enchanting_->station).title));
    }
    [[nodiscard]] std::string whyNotEnchant(const std::string& item) const {
        needsTable();
        if (assembly_->thing(item)) return say("Take it apart, and enchant its parts");
        const auto work = aboutOf(item);
        if (!work || !canHave(item)) return say("Nobody can enchant this");
        if (gameplay_->count(item) < 1) return say("You do not have it");
        if (!work->enchantments.empty()) return say("There is an enchantment on it already");
        return "";
    }
    [[nodiscard]] double full(const std::string& item) const {
        const auto work = item.find(workedMark) == std::string::npos ? std::nullopt : aboutOf(item);
        if (!work || std::none_of(work->enchantments.begin(), work->enchantments.end(), [&](const auto& one) { return enchantments_.contains(one.name) && !enchantments_.at(one.name).whenHit.empty(); })) return 0;
        return work->charge > 0 ? work->charge : foundCharge;
    }
    // For the weapon that hits something right now.
    void strike(const Doer& who) {
        const std::string shot = equipment_->shot();
        strikeWith(equipment_->attacking(), who);
        if (!shot.empty()) strikeWith(shot, who);
    }
    void strikeWith(const std::string& item, const Doer& who) {
        const auto isThere = [&] {
            const auto& all = project_->objects();
            return std::any_of(all.begin(), all.end(), [&](const PlacedObject& one) { return one.id == who.object; });
        };
        if (!project_ || item.empty() || !isThere()) return; // the blow itself was enough
        const auto work = item.empty() || !enchanting_ ? std::nullopt : aboutOf(item);
        if (!work || work->enchantments.empty()) return;
        const double skill = std::max(skillOf(enchanting_->skill), 0.0);
        for (const auto& one : work->enchantments) {
            const auto found = enchantments_.find(one.name);
            if (found == enchantments_.end() || found->second.whenHit.empty()) continue;
            if (!isThere()) return;
            const double left = charge(item), uses = found->second.uses * 100 / (100 + skill);
            if (left < uses) {
                if (left > 0) interface_->say(titleOf(item) + ": " + say("It needs a new charge"));
                charges_[item] = 0;
                return;
            }
            charges_[item] = left - uses;
            const std::string line = found->second.whenHit, power = enchanting_->power; // copies, because commands can change everything
            if (!power.empty()) gameplay_->setValue(power, one.strength);
            (void)commands_->run(line, who);
            if (!power.empty()) gameplay_->setValue(power, 0);
        }
    }

    void showEnchanting() {
        needsTable();
        MenuData menu{.title = say("Enchanting"), .text = say("You know") + " " + std::to_string(std::count_if(enchantments_.begin(), enchantments_.end(), [&](const auto& one) { return knows(one.first); })) + " / " + std::to_string(enchantments_.size())};
        menu.choices.push_back({say("Enchant something"), [this] { showItems(); }, false});
        menu.choices.push_back({say("Take something apart to learn its enchantment"), [this] { showUnmaking(); }, false});
        menu.choices.push_back({say("Charge a weapon"), [this] { showCharging(); }, false});
        menu.choices.push_back({say("Enchantments that you know"), [this] { showKnown(); }, false});
        if (!equipment_->runes().empty()) menu.choices.push_back({say("What you wear, to carve runes"), [this] { (void)commands_->run("equipment", doer()); }});
        addMaking(menu, enchanting_->station);
        interface_->open(std::move(menu));
    }
    void showItems() {
        MenuData menu{.title = say("Enchant something")};
        for (const auto& item : having([&](const std::string& one) { return whyNotEnchant(one).empty(); })) menu.choices.push_back({titleOf(item), [this, item] { showFitting(item, {}); }});
        if (menu.choices.empty()) menu.text = say("You carry nothing that can be enchanted");
        interface_->open(std::move(menu));
    }
    // Which enchantments, for one item. The strengths are those with the best gem that the player has.
    void showFitting(const std::string& item, const std::vector<std::string>& chosen) {
        MenuData menu{.title = titleOf(item)};
        double share = 0;
        for (const auto& gem : enchanting_->gems) {
            if (gameplay_->count(gem.item) > 0) share = std::max(share, gem.share);
        }
        if (share <= 0) {
            menu.text = say("Needs") + ": ";
            for (std::size_t i = 0; i < enchanting_->gems.size(); ++i) menu.text += (i == 0 ? "" : " " + say("or") + " ") + titleOf(enchanting_->gems[i].item);
            return interface_->open(std::move(menu));
        }
        if (!chosen.empty()) menu.choices.push_back({say("That is enough"), [this, item, chosen] { showGems(item, chosen); }});
        for (const auto& [name, kind] : enchantments_) {
            if (!knows(name) || !fits(kind, item) || std::find(chosen.begin(), chosen.end(), name) != chosen.end()) continue;
            menu.choices.push_back({say(kind.title) + "   " + describe(kind, strengthOf(kind, share * shareOf(item))), [this, item, chosen, name = name] {
                std::vector<std::string> all = chosen;
                all.push_back(name);
                if (all.size() < 2 && allowedTwo()) showFitting(item, all);
                else showGems(item, all);
            }});
        }
        if (menu.choices.empty()) menu.text = say("You know no enchantment that goes on this. Take enchanted things apart to learn some");
        interface_->open(std::move(menu));
    }
    void showGems(const std::string& item, const std::vector<std::string>& chosen) {
        MenuData menu{.title = titleOf(item), .text = say("The gem is gone after this")};
        for (const auto& gem : enchanting_->gems) {
            if (gameplay_->count(gem.item) < 1) continue;
            std::string line = titleOf(gem.item) + " (" + std::to_string(gameplay_->count(gem.item)) + ")";
            for (const auto& name : chosen) line += "   " + describe(kindOf(name), strengthOf(kindOf(name), gem.share * shareOf(item)));
            menu.choices.push_back({line, [this, item, chosen, gem = gem.item] { (void)enchant(item, chosen, gem); }});
        }
        interface_->open(std::move(menu));
    }
    void showUnmaking() {
        MenuData menu{.title = say("Take something apart to learn its enchantment"), .text = say("It is gone after this")};
        for (const auto& item : having([&](const std::string& one) { const auto work = aboutOf(one); return !assembly_->thing(one) && work && !work->enchantments.empty(); })) {
            const Workmanship work = *aboutOf(item);
            const bool isNew = teaches(work);
            MenuChoice line{titleOf(item) + (isNew ? "" : "   " + say("You know this already")), [this, item] { unmake(item); }};
            line.dim = !isNew && enchanting_->whenUnmadeKnown.empty();
            menu.choices.push_back(std::move(line));
        }
        if (menu.choices.empty()) menu.text = say("You carry nothing with an enchantment");
        interface_->open(std::move(menu));
    }
    void showCharging() {
        MenuData menu{.title = say("Charge a weapon")};
        for (const auto& item : having([&](const std::string& one) { return full(one) > 0 && charge(one) < full(one); })) {
            for (const auto& gem : enchanting_->gems) {
                if (gameplay_->count(gem.item) < 1) continue;
                menu.choices.push_back({titleOf(item) + "   " + std::to_string(static_cast<int>(charge(item))) + " / " + textOf(full(item)) + "   +" + std::to_string(gem.charge) + "   " + titleOf(gem.item), [this, item, gem = gem.item] { recharge(item, gem); }});
            }
        }
        if (menu.choices.empty()) menu.text = say("There is nothing to charge, or you have no gem");
        interface_->open(std::move(menu));
    }
    void showKnown() {
        MenuData menu{.title = say("Enchantments that you know")};
        for (const auto& [name, kind] : enchantments_) {
            if (knows(name)) menu.choices.push_back({say(kind.title) + "   " + describe(kind, strengthOf(kind, 1)), {}, false});
        }
        if (menu.choices.empty()) menu.text = say("None yet. Take enchanted things apart to learn some");
        interface_->open(std::move(menu));
    }

    void addCommands() {
        commands_->add({"improving", "improving <station>: shows what can be improved there, or everywhere without a name", [this](const std::string& rest, const Doer&) {
            if (improving_.empty()) throw CommandError("This game has no [improving]");
            showImproving(rest);
        }, [this](const std::string& rest) {
            if (!rest.empty() && !stations_->kinds().contains(rest)) throw CommandError("There is no [station " + rest + "]");
        }});
        commands_->add({"improve", "improve <item>: as well as the player can", [this](const std::string& rest, const Doer&) { (void)improve(rest); }, [this](const std::string& rest) {
            if (!improvingFor(rest)) throw CommandError("No [improving] is for '" + rest + "'");
        }});
        commands_->add({"enchanting", "enchanting: opens the menu of the enchanting table", [this](const std::string&, const Doer&) { showEnchanting(); }, [this](const std::string&) {
            if (!enchanting_) throw CommandError("This game has no [enchanting]");
        }});
        commands_->add({"weapon enchantments", "weapon enchantments: does what the weapon that hits this has on it. For 'when hit'", [this](const std::string&, const Doer& who) { strike(who); }, {}});
        commands_->add({"learn enchantment", "learn enchantment <enchantment>: the player knows it from now on", [this](const std::string& rest, const Doer&) { learn(rest); }, [this](const std::string& rest) { (void)kindOf(rest); }});
    }

    // "charge of main hand" and "knows enchantment flames".
    [[nodiscard]] std::optional<std::string> read(const std::string& name) const {
        if (name.starts_with("charge of ") && enchanting_) {
            const std::string item = equipment_->worn(name.substr(10));
            return textOf(std::floor(charge(item)));
        }
        if (name.starts_with("knows enchantment ") && enchantments_.contains(name.substr(18))) return knows(name.substr(18)) ? "yes" : "no";
        return std::nullopt;
    }

    std::vector<ImprovingKind> improving_;
    std::map<std::string, EnchantmentKind> enchantments_;
    std::optional<EnchantingKind> enchanting_;
    std::map<std::string, std::vector<Amount>> materials_; // of [improves]
    std::set<std::string> known_;
    std::map<std::string, double> charges_; // the uses that are left, of those that are not full
    Interface* interface_ = nullptr;
    Commands* commands_ = nullptr;
    Gameplay* gameplay_ = nullptr;
    Equipment* equipment_ = nullptr;
    Stations* stations_ = nullptr;
    Assembly* assembly_ = nullptr;
    Subscription madeChanged_;
    GameParts* parts_ = nullptr;
    Project* project_ = nullptr;
};

} // namespace

std::unique_ptr<Module> makeWorkmanship() { return std::make_unique<WorkmanshipModule>(); }

} // namespace accursed
