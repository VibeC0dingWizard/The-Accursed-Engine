// Made by AI
#include "accursed/alchemy/alchemy.hpp"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <map>
#include <random>
#include <set>
#include <sstream>
#include <utility>

#include "accursed/commands/commands.hpp"
#include "accursed/equipment/equipment.hpp"
#include "accursed/food/food.hpp"
#include "accursed/gameplay/gameplay.hpp"
#include "accursed/interface/interface.hpp"
#include "accursed/kernel/kernel.hpp"
#include "accursed/project/project.hpp"
#include "accursed/stations/stations.hpp"

namespace accursed {

namespace {

// ---- Numbers worth changing ----
constexpr int greatestStrength = 9999, greatestSeconds = 9999;
constexpr std::size_t mostHidden = 4;      // effects of one ingredient
constexpr std::size_t mostIn = 3;          // ingredients in one potion
constexpr std::size_t mostNamed = 2;       // effects in the title of a potion
constexpr std::size_t mostRemembered = 40; // mixes in the menu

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
std::string within(std::string text) { // without a capital letter at the start
    if (text.size() > 1 && std::islower(static_cast<unsigned char>(text[1]))) text[0] = static_cast<char>(std::tolower(static_cast<unsigned char>(text[0])));
    return text;
}

} // namespace

std::string nameOf(const Brew& brew) {
    std::string name = brew.base + workedMark + brew.quality;
    for (const auto& one : brew.parts) name += workedMark + one.name + ":" + std::to_string(one.strength) + (one.seconds > 0 ? ":" + std::to_string(one.seconds) : "");
    return name;
}
std::optional<Brew> brewOf(const std::string& item) {
    Brew brew{.base = itemBase(item), .quality = "", .parts = {}};
    if (brew.base == item) return std::nullopt;
    const std::vector<std::string> pieces = piecesOf(item.substr(brew.base.size() + 1), workedMark);
    if (pieces.size() < 2) return std::nullopt;
    brew.quality = pieces.front();
    for (std::size_t i = 1; i < pieces.size(); ++i) {
        const std::vector<std::string> own = piecesOf(pieces[i], ':');
        const auto strength = own.size() < 2 || own.size() > 3 ? std::nullopt : wholeIn(own[1], 1, greatestStrength);
        const auto seconds = own.size() < 3 ? std::optional(0) : wholeIn(own[2], 1, greatestSeconds);
        if (!strength || !seconds) return std::nullopt;
        brew.parts.push_back({own[0], *strength, *seconds});
    }
    // Only one name for the same thing.
    return nameOf(brew) == item ? std::optional(brew) : std::nullopt;
}

namespace {

// The [alchemy] of a game.
struct AlchemyKind {
    std::string station, quality, power, potion, poison; // power is a value, and the last two are items
    std::string hits, makes, tastes;                     // sums
    std::string whenMixed, whenFailed, whenTasted, file; // commands
    int line = 0;
    double luck = 10; // how far a quality can be off, both ways
    std::vector<Amount> needs; // for one mix, besides the ingredients
};
struct Active {
    double strength = 0, left = 0;
};

class AlchemyModule final : public Module, public Alchemy, public GamePart {
public:
    ModuleInfo info() const override {
        return {"AI_accursed-alchemy", {0, 1}, {{"alchemy", {1, 0}}},
                {{"commands", {1, 0}}, {"game parts", {1, 0}}, {"interface", {1, 4}}, {"gameplay", {1, 8}}, {"equipment", {1, 2}}, {"food", {1, 1}}, {"stations", {1, 0}}}};
    }

    void start(Kernel& kernel) override {
        interface_ = &kernel.get<Interface>();
        commands_ = &kernel.get<Commands>();
        gameplay_ = &kernel.get<Gameplay>();
        equipment_ = &kernel.get<Equipment>();
        food_ = &kernel.get<Food>();
        stations_ = &kernel.get<Stations>();
        parts_ = &kernel.get<GameParts>();
        parts_->add(*this);
        addCommands();
        commands_->addReader([this](const std::string& name, const Doer&) { return read(name); });
        kernel.provide<Alchemy>(*this);
    }
    void stop() noexcept override {
        parts_->remove(*this);
        forgetItems();
        project_ = nullptr;
        kinds_.clear();
        ingredients_.clear();
        alchemy_.reset();
        clearPlayer();
    }

    // ---- The contract ----

    std::optional<Brew> brew(const std::string& item) const override {
        if (!alchemy_) return std::nullopt;
        const auto made = brewOf(item);
        if (!made || (made->base != alchemy_->potion && made->base != alchemy_->poison) || !qualityNamed(made->quality)) return std::nullopt;
        std::set<std::string> once;
        for (const auto& one : made->parts) {
            const BrewKind* about = kind(one.name);
            if (!about || about->poison() != (made->base == alchemy_->poison) || !once.insert(one.name).second) return std::nullopt;
        }
        return made;
    }
    const BrewKind* kind(const std::string& brew) const override {
        const auto found = kinds_.find(brew);
        return found == kinds_.end() ? nullptr : &found->second;
    }
    std::vector<std::string> effectsOf(const std::string& ingredient) const override {
        const auto found = ingredients_.find(ingredient);
        return found == ingredients_.end() ? std::vector<std::string>{} : found->second;
    }
    bool knows(const std::string& ingredient, const std::string& brew) const override { return known_.contains({ingredient, brew}); }
    double active(const std::string& brew) const override {
        const auto found = active_.find(brew);
        return found == active_.end() ? 0 : found->second.strength;
    }
    int hits() const override { return alchemy_ ? std::max(static_cast<int>(sumOf(alchemy_->hits, 3)), 1) : 0; }

    void taste(const std::string& ingredient) override {
        const std::vector<std::string> effects = effectsOf(ingredient);
        if (effects.empty()) throw CommandError(say("There is nothing in it for a potion"));
        if (gameplay_->count(ingredient) < 1) throw CommandError(say("You do not have it"));
        (void)gameplay_->give(ingredient, -1);
        const auto shows = std::min(effects.size(), static_cast<std::size_t>(std::max(sumOf(alchemy_->tastes, 1), 1.0)));
        std::string found;
        for (std::size_t i = 0; i < shows; ++i) {
            if (known_.insert({ingredient, effects[i]}).second) found += (found.empty() ? "" : ", ") + say(kinds_.at(effects[i]).title);
        }
        interface_->say(titleOf(ingredient) + ": " + (found.empty() ? say("nothing new") : found));
        if (!found.empty()) run(alchemy_->whenTasted);
    }

    std::string mix(const std::vector<std::string>& ingredients) override {
        if (const std::string why = whyNotMix(ingredients); !why.empty()) throw CommandError(why);
        const AlchemyKind about = *alchemy_; // a copy, because commands can change everything
        const auto parts = partsOf(ingredients, luckyQuality());
        for (const auto& one : ingredients) (void)gameplay_->give(one, -1);
        for (const auto& one : about.needs) (void)gameplay_->take(one.item, one.count);
        if (parts.second.parts.empty()) {
            interface_->say(say("These do not go together"));
            run(about.whenFailed);
            return "";
        }
        for (const auto& name : shared(ingredients)) {
            for (const auto& one : ingredients) {
                const auto effects = effectsOf(one);
                if (std::find(effects.begin(), effects.end(), name) != effects.end()) known_.insert({one, name});
            }
        }
        const std::string made = nameOf(parts.second);
        const int count = std::max(static_cast<int>(sumOf(about.makes, 1)), 1);
        (void)gameplay_->give(made, count);
        std::vector<std::string> mixed = ingredients;
        std::sort(mixed.begin(), mixed.end());
        std::erase(mixes_, mixed);
        mixes_.insert(mixes_.begin(), std::move(mixed));
        if (mixes_.size() > mostRemembered) mixes_.pop_back();
        interface_->say((count > 1 ? std::to_string(count) + " " : "") + titleOf(made));
        run(about.whenMixed);
        return made;
    }

    void drink(const std::string& potion) override {
        const auto made = brew(potion);
        if (!made || made->base != alchemy_->potion) throw CommandError(say("Nobody drinks this"));
        for (const auto& one : made->parts) start(one.name, one.strength, one.seconds);
    }
    void coat(const std::string& poison) override {
        const auto made = brew(poison);
        if (!made || made->base != alchemy_->poison) throw CommandError(say("This is no poison"));
        const std::string weapon = equipment_->worn(mainHand());
        const GearKind* gear = weapon.empty() ? nullptr : equipment_->gear(weapon);
        if (!gear || gear->hits <= 0) throw CommandError(say("Take a weapon in your main hand first"));
        coated_ = poison;
        weapon_ = weapon;
        hitsLeft_ = hits();
        interface_->say(titleOf(weapon) + ": " + titleOf(poison) + ", " + std::to_string(hitsLeft_) + " " + say("hits"));
    }

    // ---- As a part of the game ----

    std::vector<std::string> sections() const override { return {"alchemy", "brew", "ingredient"}; }

    void load(const GameData& game) override {
        std::map<std::string, BrewKind> kinds;
        std::map<std::string, std::vector<std::string>> ingredients;
        std::optional<AlchemyKind> alchemy;
        for (const std::string wanted : {"brew", "alchemy", "ingredient"}) {
            for (const auto& [scene, section] : game.others) {
                if (section.kind != wanted) continue;
                const auto wrong = [&section = section](const std::string& problem) { throw ProjectError(section.file, section.line, problem); };
                Fields fields(section);
                const auto number = [&](const std::string& key, double usual, double least, double most) {
                    const double value = fields.number(key, usual);
                    if (!(value >= least && value <= most)) wrong("'" + key + "' should be from " + textOf(least) + " to " + textOf(most));
                    return value;
                };
                const auto value = [&](const std::string& key) {
                    const std::string name = fields.text(key, "");
                    if (!name.empty() && !gameplay_->values().contains(name)) wrong("There is no [value " + name + "]");
                    return name;
                };
                if (wanted == "brew") {
                    if (section.name.empty() || section.name.find_first_of("~:|;,") != std::string::npos) wrong("This needs a name without ~ : | ; or a comma in it, such as [brew healing]");
                    BrewKind made{.name = section.name, .title = fields.text("title", section.name), .text = fields.text("text", ""), .file = section.file, .line = section.line, .gives = value("gives"), .adds = value("adds"), .does = fields.text("does", ""), .whenHit = fields.text("when hit", ""), .stronger = value("stronger"),
                                  .strength = number("strength", 10, 1, greatestStrength), .seconds = number("seconds", 0, 0, greatestSeconds), .most = number("most", 0, 0, 1e6)};
                    if (made.gives.empty() && made.adds.empty() && made.does.empty() && made.whenHit.empty()) wrong("Say what it does, with 'gives', 'adds', 'does' or 'when hit'");
                    if (!made.gives.empty() && made.seconds <= 0) wrong("Say for how long, such as: seconds = 60");
                    if (made.poison() && !(made.gives.empty() && made.adds.empty() && made.does.empty())) wrong("A poison only has 'when hit', because it is for what gets hit");
                    if (!kinds.emplace(section.name, std::move(made)).second) wrong("There are two of these named '" + section.name + "'");
                } else if (wanted == "ingredient") {
                    if (!gameplay_->items().contains(section.name)) wrong("There is no [item " + section.name + "]");
                    const std::vector<std::string> brews = piecesOf(fields.text("brews", ""), ',');
                    if (brews.empty() || brews.size() > mostHidden) wrong("'brews' should have one to " + std::to_string(mostHidden) + " names of a [brew], the first one is what tasting shows");
                    for (const auto& one : brews) {
                        if (!kinds.contains(one)) wrong("There is no [brew " + one + "]");
                    }
                    if (std::set<std::string>(brews.begin(), brews.end()).size() != brews.size()) wrong("The same [brew] is there twice");
                    if (!ingredients.emplace(section.name, brews).second) wrong("There are two of these named '" + section.name + "'");
                } else {
                    if (alchemy) wrong("There can only be one [alchemy]");
                    AlchemyKind made{.station = fields.text("station", ""), .quality = fields.text("quality", ""), .power = value("power"), .potion = fields.text("potion", ""), .poison = fields.text("poison", ""), .hits = fields.text("hits", ""), .makes = fields.text("makes", ""), .tastes = fields.text("tastes", ""),
                                     .whenMixed = fields.text("when mixed", ""), .whenFailed = fields.text("when failed", ""), .whenTasted = fields.text("when tasted", ""), .file = section.file, .line = section.line, .luck = number("luck", 10, 0, 1000)};
                    for (const auto* item : {&made.potion, &made.poison}) {
                        if (!gameplay_->items().contains(*item)) wrong("'potion' and 'poison' should each be an [item], which the mixed ones are kinds of");
                    }
                    if (made.potion == made.poison) wrong("'potion' and 'poison' should not be the same [item]");
                    for (const auto& piece : piecesOf(fields.text("needs", ""), ',')) {
                        const auto [first, rest] = firstWord(piece);
                        const auto count = wholeIn(first, 1, 999);
                        if (!count || !gameplay_->items().contains(rest)) wrong("'" + piece + "' should be a number and an [item], such as 1 bottle");
                        made.needs.push_back({rest, *count});
                    }
                    alchemy = std::move(made);
                }
                fields.finish();
            }
        }
        if (!ingredients.empty() && !alchemy) throw ProjectError("game.txt", 1, "An [ingredient] needs an [alchemy] section, which says what potions are");
        forgetItems();
        kinds_ = std::move(kinds);
        ingredients_ = std::move(ingredients);
        alchemy_ = std::move(alchemy);
        std::erase_if(active_, [&](const auto& one) { return !kinds_.contains(one.first); });
        if (!alchemy_) return;
        for (const auto& base : {alchemy_->potion, alchemy_->poison}) gameplay_->useWorkerOf(base, [this](ItemKind& item) { return finish(item); });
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
        for (const auto& [name, one] : kinds_) line(one.does, one.file, one.line), line(one.whenHit, one.file, one.line);
        if (!alchemy_) return;
        for (const auto* text : {&alchemy_->whenMixed, &alchemy_->whenFailed, &alchemy_->whenTasted}) line(*text, alchemy_->file, alchemy_->line);
        for (const auto* text : {&alchemy_->quality, &alchemy_->hits, &alchemy_->makes, &alchemy_->tastes}) {
            if (!text->empty() && !gameplay_->sum(*text)) throw ProjectError(alchemy_->file, alchemy_->line, "'" + *text + "' should be a sum of numbers, values and skills, such as alchemy*0.5");
        }
        if (!alchemy_->station.empty() && !stations_->kinds().contains(alchemy_->station)) throw ProjectError(alchemy_->file, alchemy_->line, "There is no [station " + alchemy_->station + "]");
        if (food_->qualities().empty()) throw ProjectError(alchemy_->file, alchemy_->line, "Potions come out as good as a [quality] says, such as [quality fine]. There is none");
    }

    void enter(Project& project, const RunningScene&) override { project_ = &project; }
    void leave() override { project_ = nullptr; }
    void tick(double seconds) override {
        if (!project_ || project_->paused()) return;
        std::vector<std::string> over;
        for (auto& [name, one] : active_) {
            if ((one.left -= seconds) <= 0) over.push_back(name);
        }
        for (const auto& name : over) {
            const std::string title = say(kinds_.at(name).title);
            end(name);
            interface_->say(title + ": " + say("it is over"));
        }
        // It is on that weapon, and gone when the player has it no more.
        if (hitsLeft_ > 0 && (!gameplay_->knowsItem(weapon_) || gameplay_->count(weapon_) < 1)) hitsLeft_ = 0;
    }

    // The values are saved with what the potions added to them.
    void save(SaveData& to) const override {
        for (const auto& [name, one] : active_) to["potions"][name] = textOf(one.strength) + "|" + textOf(one.left);
        for (const auto& [ingredient, name] : known_) {
            auto& all = to["known effects"][ingredient];
            all += (all.empty() ? "" : ",") + name;
        }
        for (std::size_t i = 0; i < mixes_.size(); ++i) {
            std::string all;
            for (const auto& one : mixes_[i]) all += (all.empty() ? "" : ",") + one;
            to["mixes"][std::to_string(100 + i)] = all; // in this order
        }
        if (hitsLeft_ > 0) to["poisoned weapon"] = {{"weapon", weapon_}, {"poison", coated_}, {"hits", std::to_string(hitsLeft_)}};
    }
    void restore(const SaveData& from) override {
        clearPlayer();
        const auto each = [&](const std::string& group, const auto& what) {
            if (const auto found = from.find(group); found != from.end()) {
                for (const auto& [name, text] : found->second) what(name, text);
            }
        };
        each("potions", [&](const std::string& name, const std::string& text) {
            const auto line = text.find('|');
            if (line == std::string::npos || !kinds_.contains(name)) return;
            active_[name] = {numberIn(text.substr(0, line)).value_or(0), numberIn(text.substr(line + 1)).value_or(0)};
        });
        each("known effects", [&](const std::string& ingredient, const std::string& text) {
            for (const auto& one : piecesOf(text, ',')) known_.insert({ingredient, one});
        });
        each("mixes", [&](const std::string&, const std::string& text) {
            if (auto all = piecesOf(text, ','); all.size() > 1 && all.size() <= mostIn && mixes_.size() < mostRemembered) mixes_.push_back(std::move(all));
        });
        each("poisoned weapon", [&](const std::string& name, const std::string& text) {
            if (name == "weapon") weapon_ = text;
            else if (name == "poison") coated_ = text;
            else if (name == "hits") hitsLeft_ = wholeIn(text, 0, greatestStrength).value_or(0);
        });
        if (!brew(coated_)) hitsLeft_ = 0;
    }

private:
    [[nodiscard]] std::string say(const std::string& text) const { return interface_->translate(text); }
    [[nodiscard]] Doer doer() const { return {project_ ? project_->currentScene() : "", project_ ? project_->player() : 0, 0}; }
    void run(const std::string& line) const {
        if (!line.empty()) (void)commands_->run(std::string(line), doer());
    }
    [[nodiscard]] double sumOf(const std::string& text, double usual) const { return text.empty() ? usual : gameplay_->sum(text).value_or(usual); }
    [[nodiscard]] std::string titleOf(const std::string& item) const { return gameplay_->knowsItem(item) ? say(gameplay_->items().at(item).title) : item; }
    void clearPlayer() {
        active_.clear();
        known_.clear();
        mixes_.clear();
        coated_.clear();
        weapon_.clear();
        hitsLeft_ = 0;
    }
    void forgetItems() {
        if (!alchemy_) return;
        gameplay_->useWorkerOf(alchemy_->potion, nullptr);
        gameplay_->useWorkerOf(alchemy_->poison, nullptr);
    }
    // The place of the first slot that attacks with the left mouse button.
    [[nodiscard]] std::string mainHand() const {
        for (const auto& slot : equipment_->slots()) {
            if (slot.attack == "left") return slot.places > 1 ? slot.name + " 1" : slot.name;
        }
        throw CommandError(say("Take a weapon in your main hand first"));
    }
    [[nodiscard]] const QualityKind* qualityNamed(const std::string& name) const {
        const auto& all = food_->qualities();
        const auto found = std::find_if(all.begin(), all.end(), [&](const QualityKind& one) { return one.name == name; });
        return found == all.end() ? nullptr : &*found;
    }
    [[nodiscard]] const QualityKind& qualityFor(double score) const {
        const auto& all = food_->qualities();
        const QualityKind* best = &all.front();
        for (const auto& one : all) {
            if (one.from <= score) best = &one;
        }
        return *best;
    }
    [[nodiscard]] double score() const { return sumOf(alchemy_->quality, 0); }
    [[nodiscard]] const QualityKind& luckyQuality() { return qualityFor(score() + std::uniform_real_distribution<double>(-1, 1)(random_) * alchemy_->luck); }

    // ---- What comes out ----

    // What at least two of them have, in the order of the names.
    [[nodiscard]] std::vector<std::string> shared(const std::vector<std::string>& ingredients) const {
        std::map<std::string, int> counts;
        for (const auto& one : ingredients) {
            for (const auto& name : effectsOf(one)) ++counts[name];
        }
        std::vector<std::string> all;
        for (const auto& [name, count] : counts) {
            if (count > 1) all.push_back(name);
        }
        return all;
    }
    [[nodiscard]] std::optional<Brew::Part> partOf(const std::string& name, double times) const {
        const BrewKind& about = kinds_.at(name);
        const double more = about.stronger.empty() ? 0 : gameplay_->value(about.stronger);
        double strength = std::round(about.strength * times * std::max(1 + more / 100, 0.1));
        if (about.most > 0) strength = std::min(strength, about.most);
        // A better one lasts longer too, but only half as much of that. In steps, so that they are easier to carry.
        const double seconds = about.seconds <= 0 ? 0 : std::max(std::round(about.seconds * (1 + (times - 1) / 2) / 5) * 5, 5.0);
        return Brew::Part{name, static_cast<int>(std::clamp(strength, 1.0, static_cast<double>(greatestStrength))), static_cast<int>(std::min(seconds, static_cast<double>(greatestSeconds)))};
    }
    // The names that count, and the potion. When they share good and bad effects, only the kind that they share more of stays.
    [[nodiscard]] std::pair<std::vector<std::string>, Brew> partsOf(const std::vector<std::string>& ingredients, const QualityKind& quality) const {
        std::vector<std::string> good, bad;
        for (const auto& name : shared(ingredients)) (kinds_.at(name).poison() ? bad : good).push_back(name);
        const bool poison = bad.size() > good.size();
        Brew made{.base = poison ? alchemy_->poison : alchemy_->potion, .quality = quality.name, .parts = {}};
        const std::vector<std::string>& all = poison ? bad : good;
        for (const auto& name : all) made.parts.push_back(*partOf(name, quality.times));
        return {all, made};
    }
    [[nodiscard]] std::string whyNotMix(const std::vector<std::string>& ingredients) const {
        if (!alchemy_) return "This game has no [alchemy]";
        if (ingredients.size() < 2 || ingredients.size() > mostIn) return say("Choose two or three ingredients");
        if (std::set<std::string>(ingredients.begin(), ingredients.end()).size() != ingredients.size()) return say("Each has to be another one");
        for (const auto& one : ingredients) {
            if (effectsOf(one).empty()) return titleOf(one) + ": " + say("There is nothing in it for a potion");
            if (gameplay_->count(one) < 1) return say("You do not have it") + ": " + titleOf(one);
        }
        for (const auto& one : alchemy_->needs) {
            if (gameplay_->countOf(one.item) < one.count) return say("Needs") + ": " + std::to_string(one.count) + " " + titleOf(one.item);
        }
        return whyNotHere();
    }
    [[nodiscard]] std::string whyNotHere() const {
        if (alchemy_->station.empty()) return "";
        const auto all = stations_->within();
        const bool near = std::any_of(all.begin(), all.end(), [&](const auto& one) { return stations_->makes(one.first, alchemy_->station); });
        return near ? "" : say("Needs") + ": " + say(stations_->kinds().at(alchemy_->station).title);
    }

    // ---- What it does ----

    void withPower(double strength, const std::string& line, const Doer& who) const {
        const std::string power = alchemy_->power;
        if (!power.empty()) gameplay_->setValue(power, strength);
        (void)commands_->run(std::string(line), who);
        if (!power.empty()) gameplay_->setValue(power, 0);
    }
    // The same effect never counts twice: the stronger one stays, and lasts as long as the longer one.
    void start(const std::string& name, double strength, double seconds) {
        const BrewKind about = kinds_.at(name); // a copy, because commands can change everything
        if (about.poison()) return;
        if (about.most > 0) strength = std::min(strength, about.most);
        if (!about.adds.empty()) gameplay_->setValue(about.adds, gameplay_->value(about.adds) + strength);
        if (!about.gives.empty()) {
            const auto before = active_.find(name);
            const Active old = before == active_.end() ? Active{} : before->second, now{std::max(strength, old.strength), std::max(seconds, old.left)};
            active_[name] = now;
            gameplay_->setValue(about.gives, gameplay_->value(about.gives) + now.strength - old.strength);
        }
        if (!about.does.empty()) withPower(strength, about.does, doer());
    }
    void end(const std::string& name) {
        const auto found = active_.find(name);
        if (found == active_.end()) return;
        const double strength = found->second.strength;
        active_.erase(found);
        const std::string value = kinds_.at(name).gives;
        gameplay_->setValue(value, gameplay_->value(value) - strength);
    }
    // For the weapon that hits something right now.
    void strike(const Doer& who) {
        if (hitsLeft_ <= 0 || !project_ || equipment_->attacking() != weapon_) return;
        const auto made = brew(coated_);
        if (!made) return;
        for (const auto& one : made->parts) {
            const auto& all = project_->objects();
            if (std::none_of(all.begin(), all.end(), [&](const PlacedObject& other) { return other.id == who.object; })) break; // the blow itself was enough
            withPower(one.strength, kinds_.at(one.name).whenHit, who);
            if (!project_) return;
        }
        if (--hitsLeft_ == 0) interface_->say(say("The poison on your weapon is used up"));
    }

    // ---- What players read ----

    [[nodiscard]] std::string describe(const Brew::Part& part) const {
        const BrewKind& about = kinds_.at(part.name);
        std::string text = say(about.text.empty() ? about.title + " {}" : about.text);
        for (std::size_t at = text.find("{}"); at != std::string::npos; at = text.find("{}", at)) text.replace(at, 2, std::to_string(part.strength));
        return text + (part.seconds > 0 ? " " + say("for") + " " + timeText(part.seconds) : "");
    }
    [[nodiscard]] std::string timeText(double seconds) const {
        const int all = static_cast<int>(std::ceil(seconds));
        return all < 60 ? std::to_string(all) + " s" : std::to_string(all / 60) + ":" + (all % 60 < 10 ? "0" : "") + std::to_string(all % 60);
    }
    bool finish(ItemKind& item) const {
        const auto made = brew(item.name);
        if (!made) return false;
        const std::string quality = qualityNamed(made->quality)->title;
        std::string title = say(item.title), text;
        if (!quality.empty()) title = say(quality) + " " + within(title);
        for (std::size_t i = 0; i < made->parts.size(); ++i) {
            if (i < mostNamed) title += (i == 0 ? " " + say("of") + " " : " " + say("and") + " ") + within(say(kinds_.at(made->parts[i].name).title));
            text += (text.empty() ? "" : ". ") + describe(made->parts[i]);
        }
        if (made->parts.size() > mostNamed) title += " " + say("and more");
        const bool poison = made->base == alchemy_->poison;
        item.title = title;
        item.text = text + (poison ? ". " + say("Use it to put it on the weapon in your main hand") : "");
        item.whenUsed = (poison ? "coat " : "drink ") + item.name;
        return true;
    }

    // ---- Menus ----

    struct Pot {
        std::vector<std::string> in = std::vector<std::string>(mostIn);
        [[nodiscard]] std::vector<std::string> all() const {
            std::vector<std::string> some;
            for (const auto& one : in) {
                if (!one.empty()) some.push_back(one);
            }
            return some;
        }
    };
    [[nodiscard]] std::vector<std::string> having() const {
        std::vector<std::string> all;
        for (const auto& [name, brews] : ingredients_) {
            if (gameplay_->count(name) > 0) all.push_back(name);
        }
        std::stable_sort(all.begin(), all.end(), [&](const auto& a, const auto& b) { return titleOf(a) < titleOf(b); });
        return all;
    }
    // The effects that the player knows, and a ? for each other one.
    [[nodiscard]] std::vector<MenuDetail> aboutIngredient(const std::string& name) const {
        std::vector<MenuDetail> all{{MenuDetail::Look::title, titleOf(name)}};
        for (const auto& one : effectsOf(name)) {
            const bool known = knows(name, one);
            all.push_back({!known ? MenuDetail::Look::usual : kinds_.at(one).poison() ? MenuDetail::Look::bad : MenuDetail::Look::good, known ? say(kinds_.at(one).title) : "?"});
        }
        return all;
    }
    [[nodiscard]] std::string shortly(const std::string& name) const {
        std::string all;
        for (const auto& one : effectsOf(name)) all += (all.empty() ? "" : ", ") + (knows(name, one) ? within(say(kinds_.at(one).title)) : std::string("?"));
        return all;
    }
    // Only what players know themselves, so that there is something to find out.
    [[nodiscard]] std::string expected(const std::vector<std::string>& ingredients) const {
        if (ingredients.size() < 2) return say("Choose two or three ingredients. What two of them share goes into the bottle");
        const QualityKind& quality = qualityFor(score());
        const auto parts = partsOf(ingredients, quality);
        std::string all;
        for (const auto& part : parts.second.parts) {
            const auto count = std::count_if(ingredients.begin(), ingredients.end(), [&](const std::string& one) { return knows(one, part.name); });
            if (count > 1) all += (all.empty() ? "" : ". ") + describe(part);
        }
        if (all.empty()) return say("You do not know yet what comes of this");
        return say(quality.title.empty() ? "Plain" : quality.title) + ": " + all;
    }
    void showAll() {
        if (!alchemy_) throw CommandError("This game has no [alchemy]");
        if (const std::string why = whyNotHere(); !why.empty()) throw CommandError(why);
        const auto pot = std::make_shared<Pot>();
        MenuData menu{.title = say("Alchemy")};
        menu.tabs = {say("Mix"), say("Mix again"), say("Taste"), say("What you know")};
        menu.refill = [this, pot](MenuData& data) {
            data.choices.clear();
            data.text.clear();
            if (data.tab == 0) fillMixing(data, pot);
            else if (data.tab == 1) fillAgain(data);
            else if (data.tab == 2) fillTasting(data);
            else fillKnown(data);
        };
        interface_->open(std::move(menu));
    }
    void fillMixing(MenuData& data, const std::shared_ptr<Pot>& pot) {
        for (auto& one : pot->in) {
            if (!one.empty() && gameplay_->count(one) < 1) one.clear();
        }
        const std::vector<std::string> all = pot->all();
        data.text = expected(all);
        for (std::size_t i = 0; i < mostIn; ++i) {
            MenuChoice line{say("Ingredient") + " " + std::to_string(i + 1) + (i > 1 ? " (" + say("if you like") + ")" : ""), [this, pot, i] { showChoosing(pot, i); }, false};
            line.value = [this, pot, i] { return pot->in[i].empty() ? say("nothing") : titleOf(pot->in[i]) + " (" + std::to_string(gameplay_->count(pot->in[i])) + ")"; };
            if (!pot->in[i].empty()) line.details = [this, name = pot->in[i]] { return aboutIngredient(name); };
            data.choices.push_back(std::move(line));
        }
        const std::string why = whyNotMix(all);
        std::string needs;
        for (const auto& one : alchemy_->needs) needs += (needs.empty() ? "" : ", ") + std::to_string(one.count) + " " + titleOf(one.item);
        MenuChoice mixing{say("Mix it") + (why.empty() ? needs.empty() ? "" : "   " + needs : "   " + why), [this, all] { (void)mix(all); }, false};
        mixing.dim = !why.empty();
        data.choices.push_back(std::move(mixing));
        data.choices.push_back({say("Other recipes"), [this] { (void)commands_->run("crafting " + alchemy_->station, doer()); }});
    }
    void showChoosing(const std::shared_ptr<Pot>& pot, std::size_t place) {
        MenuData menu{.title = say("Ingredient") + " " + std::to_string(place + 1)};
        std::vector<MenuChoice> others;
        std::vector<std::string> rest = pot->all();
        std::erase(rest, pot->in[place]);
        for (const auto& name : having()) {
            if (std::find(rest.begin(), rest.end(), name) != rest.end()) continue;
            // What goes with the others, as far as the player knows, comes first.
            const auto effects = effectsOf(name);
            const bool goes = std::any_of(effects.begin(), effects.end(), [&](const std::string& one) { return knows(name, one) && std::any_of(rest.begin(), rest.end(), [&](const std::string& other) { return knows(other, one); }); });
            MenuChoice line{titleOf(name) + " (" + std::to_string(gameplay_->count(name)) + ")" + (goes ? " *" : "") + "   " + shortly(name), [pot, place, name] { pot->in[place] = name; }};
            line.details = [this, name] { return aboutIngredient(name); };
            (goes ? menu.choices : others).push_back(std::move(line));
        }
        for (auto& one : others) menu.choices.push_back(std::move(one));
        if (menu.choices.empty()) menu.text = say("You carry nothing for a potion. Look for plants, mushrooms and what creatures leave");
        else menu.choices.push_back({say("nothing"), [pot, place] { pot->in[place].clear(); }});
        interface_->open(std::move(menu));
    }
    void fillAgain(MenuData& data) {
        for (const auto& mixed : mixes_) {
            std::string names;
            for (const auto& one : mixed) names += (names.empty() ? "" : " + ") + titleOf(one);
            const std::string why = whyNotMix(mixed);
            MenuChoice line{names + (why.empty() ? "" : "   " + why), [this, mixed] { (void)mix(mixed); }, false};
            line.dim = !why.empty();
            line.details = [this, mixed, names] { return std::vector<MenuDetail>{{MenuDetail::Look::title, names}, {MenuDetail::Look::good, expected(mixed)}}; };
            data.choices.push_back(std::move(line));
        }
        if (data.choices.empty()) data.text = say("What you mixed once is here, so that you can do it again");
    }
    void fillTasting(MenuData& data) {
        data.text = say("Tasting uses one up, and shows what it does first");
        for (const auto& name : having()) {
            MenuChoice line{titleOf(name) + " (" + std::to_string(gameplay_->count(name)) + ")   " + shortly(name), [this, name] { taste(name); }, false};
            const auto effects = effectsOf(name);
            const auto shows = std::min(effects.size(), static_cast<std::size_t>(std::max(sumOf(alchemy_->tastes, 1), 1.0)));
            line.dim = std::all_of(effects.begin(), effects.begin() + static_cast<std::ptrdiff_t>(shows), [&](const std::string& one) { return knows(name, one); });
            line.details = [this, name] { return aboutIngredient(name); };
            data.choices.push_back(std::move(line));
        }
        if (data.choices.empty()) data.text = say("You carry nothing for a potion. Look for plants, mushrooms and what creatures leave");
    }
    void fillKnown(MenuData& data) {
        for (const auto& [name, about] : kinds_) {
            std::string from;
            for (const auto& [ingredient, brews] : ingredients_) {
                if (knows(ingredient, name)) from += (from.empty() ? "" : ", ") + titleOf(ingredient);
            }
            if (from.empty()) continue;
            MenuChoice line{say(about.title), {}, false};
            line.details = [this, name = name, from] {
                const BrewKind& one = kinds_.at(name);
                return std::vector<MenuDetail>{{MenuDetail::Look::title, say(one.title)}, {one.poison() ? MenuDetail::Look::bad : MenuDetail::Look::good, describe(*partOf(name, qualityFor(score()).times))}, {MenuDetail::Look::usual, say("In") + ": " + from}};
            };
            data.choices.push_back(std::move(line));
        }
        data.text = std::to_string(data.choices.size()) + " / " + std::to_string(kinds_.size()) + " " + say("effects");
    }

    // ---- Commands ----

    void addCommands() {
        const auto isBrew = [this](const std::string& rest) {
            const std::string name = firstWord(rest).first;
            if (!kind(name) || kind(name)->poison()) throw CommandError("There is no [brew " + name + "] to drink");
            std::istringstream words(rest);
            std::string text;
            words >> text;
            double strength = 0, seconds = 0;
            if (!(words >> strength) || strength <= 0) throw CommandError("This needs a [brew], how strong it is, and for how many seconds, such as: brew strength 20 60");
            if (!(words >> seconds) && !kind(name)->gives.empty()) seconds = kind(name)->seconds;
            return std::pair{strength, seconds};
        };
        commands_->add({"brew", "brew <brew> <strength> <seconds>: does what a potion with only this does, such as: brew strength 20 60", [this, isBrew](const std::string& rest, const Doer&) {
            const auto [strength, seconds] = isBrew(rest);
            start(firstWord(rest).first, strength, seconds);
        }, [isBrew](const std::string& rest) { (void)isBrew(rest); }});
        commands_->add({"alchemy", "alchemy: opens the menu for mixing potions", [this](const std::string&, const Doer&) { showAll(); }, [this](const std::string&) {
            if (!alchemy_) throw CommandError("This game has no [alchemy]");
        }});
        commands_->add({"drink", "drink <potion>: does what a mixed potion does, without taking one away", [this](const std::string& rest, const Doer&) { drink(rest); }, {}});
        commands_->add({"coat", "coat <poison>: puts it on the weapon in the main hand, without taking one away", [this](const std::string& rest, const Doer&) { coat(rest); }, {}});
        commands_->add({"taste", "taste <ingredient>: uses one up and shows what it does first", [this](const std::string& rest, const Doer&) { taste(rest); }, [this](const std::string& rest) {
            if (!ingredients_.contains(rest)) throw CommandError("There is no [ingredient " + rest + "]");
        }});
        commands_->add({"mix", "mix <ingredient>, <ingredient>, <ingredient>: makes a potion of two or three", [this](const std::string& rest, const Doer&) { (void)mix(piecesOf(rest, ',')); }, {}});
        commands_->add({"weapon poison", "weapon poison: does what the poison on the weapon that hits this does. For 'when hit'", [this](const std::string&, const Doer& who) { strike(who); }, {}});
        commands_->add({"end brews", "end brews: all potions stop now", [this](const std::string&, const Doer&) {
            while (!active_.empty()) end(std::string(active_.begin()->first));
        }, {}});
    }
    // "brews" is what works now, or none. "brew strength" is how much of one, and "poison hits" how many are left.
    [[nodiscard]] std::optional<std::string> read(const std::string& name) const {
        if (!alchemy_) return std::nullopt;
        if (name == "poison hits") return std::to_string(hitsLeft_);
        if (name == "weapon poison") return hitsLeft_ > 0 ? titleOf(coated_) + " (" + std::to_string(hitsLeft_) + ")" : "none";
        if (name.starts_with("brew ") && kinds_.contains(name.substr(5))) return textOf(active(name.substr(5)));
        if (name != "brews") return std::nullopt;
        std::string all;
        for (const auto& [one, now] : active_) all += (all.empty() ? "" : ", ") + say(kinds_.at(one).title) + " " + textOf(now.strength) + " (" + timeText(now.left) + ")";
        return all.empty() ? "none" : all;
    }

    std::map<std::string, BrewKind> kinds_;
    std::map<std::string, std::vector<std::string>> ingredients_;
    std::optional<AlchemyKind> alchemy_;
    std::map<std::string, Active> active_;                 // by [brew]
    std::set<std::pair<std::string, std::string>> known_;  // an ingredient and a [brew]
    std::vector<std::vector<std::string>> mixes_;          // that worked, the last one first
    std::string coated_, weapon_;                          // a poison, and what it is on
    int hitsLeft_ = 0;
    std::mt19937 random_{std::random_device{}()};
    Interface* interface_ = nullptr;
    Commands* commands_ = nullptr;
    Gameplay* gameplay_ = nullptr;
    Equipment* equipment_ = nullptr;
    Food* food_ = nullptr;
    Stations* stations_ = nullptr;
    GameParts* parts_ = nullptr;
    Project* project_ = nullptr;
};

} // namespace

std::unique_ptr<Module> makeAlchemy() { return std::make_unique<AlchemyModule>(); }

} // namespace accursed
