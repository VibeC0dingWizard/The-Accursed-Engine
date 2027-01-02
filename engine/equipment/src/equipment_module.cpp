// Made by AI
#include "accursed/equipment/equipment.hpp"

#include <algorithm>
#include <cmath>
#include <optional>
#include <set>
#include <sstream>
#include <utility>

#include "accursed/commands/commands.hpp"
#include "accursed/interface/interface.hpp"
#include "accursed/kernel/kernel.hpp"
#include "accursed/project/project.hpp"
#include "accursed/stations/stations.hpp"

namespace accursed {

namespace {

// ---- Numbers worth changing ----
constexpr double usualWait = 0.35; // seconds between two attacks with the same hand
constexpr int mostPlaces = 10;     // of one slot

// One [fighting].
struct FightingKind {
    std::string damage; // the value that attacks use
    double wait = usualWait;
    std::string quicker; // the value with percent that attacks follow each other faster
    std::string whenFighting, whenBuilding; // commands for changing over
};

std::vector<std::string> listIn(const std::string& text) {
    std::vector<std::string> all;
    std::istringstream pieces(text);
    for (std::string piece; std::getline(pieces, piece, ',');) {
        if (!trimmed(piece).empty()) all.push_back(trimmed(piece));
    }
    return all;
}

class EquipmentModule final : public Module, public Equipment, public GamePart, public Fighter {
public:
    ModuleInfo info() const override {
        return {"AI_accursed-equipment", {0, 1}, {{"equipment", {1, 2}}},
                {{"commands", {1, 0}}, {"game parts", {1, 0}}, {"interface", {1, 2}}, {"gameplay", {1, 7}}, {"stations", {1, 0}}}};
    }

    void start(Kernel& kernel) override {
        interface_ = &kernel.get<Interface>();
        commands_ = &kernel.get<Commands>();
        gameplay_ = &kernel.get<Gameplay>();
        stations_ = &kernel.get<Stations>();
        messages_ = &kernel.messages();
        parts_ = &kernel.get<GameParts>();
        parts_->add(*this);
        addCommands();
        commands_->addReader([this](const std::string& name, const Doer&) { return read(name); });
        kernel.provide<Equipment>(*this);
    }
    void stop() noexcept override {
        parts_->remove(*this);
        project_ = nullptr;
        slots_.clear();
        gear_.clear();
        worked_.clear();
        runes_.clear();
        forget();
    }

    // ---- The contract ----

    const std::vector<SlotKind>& slots() const override { return slots_; }
    std::vector<std::string> places() const override {
        std::vector<std::string> all;
        for (const auto& slot : slots_) {
            for (int i = 1; i <= slot.places; ++i) all.push_back(placeOf(slot, i));
        }
        return all;
    }
    std::string worn(const std::string& place) const override {
        const auto found = worn_.find(place);
        return found == worn_.end() ? "" : found->second;
    }

    void wear(const std::string& item, const std::string& place) override {
        const GearKind& kind = gearOf(item);
        std::string to = place;
        const std::vector<std::string> fits = placesFor(kind);
        if (to.empty()) {
            // An empty one, or else the first.
            const auto free = std::find_if(fits.begin(), fits.end(), [&](const std::string& one) { return worn(one).empty(); });
            to = free == fits.end() ? fits.front() : *free;
        } else if (std::find(fits.begin(), fits.end(), to) == fits.end()) throw CommandError(titleOf(item) + " does not go there");
        if (worn(to) == item) return;
        if (gameplay_->count(item) < 1) throw CommandError("The player has no " + titleOf(item));
        // With only one of it, it goes from one hand to the other.
        if (gameplay_->count(item) <= wornCount(item)) {
            for (auto& [where, what] : std::map(worn_)) {
                if (what == item) {
                    worn_.erase(where);
                    break;
                }
            }
        }
        worn_[to] = item;
        settle();
    }
    void takeOff(const std::string& place) override {
        if (worn_.erase(place) > 0) settle();
    }

    bool fighting() const override { return fights_ && fighting_.has_value(); }
    void fight(bool on) override {
        if (!fighting_ || on == fights_) return;
        fights_ = on;
        const std::string& line = on ? fighting_->whenFighting : fighting_->whenBuilding;
        if (!line.empty()) (void)commands_->run(line, doer());
    }

    const std::map<std::string, RuneKind>& runes() const override { return runes_; }
    bool knows(const std::string& rune) const override { return known_.contains(rune) || (runes_.contains(rune) && runes_.at(rune).known); }
    void learn(const std::string& rune) override {
        const RuneKind& kind = runeOf(rune);
        if (knows(rune)) return;
        known_.insert(rune);
        interface_->say(say("You learned the rune") + " " + say(kind.title));
        messages_->publish(EquipmentChanged{});
    }
    int level(const std::string& item, const std::string& rune) const override {
        const auto found = carved_.find({item, rune});
        return found == carved_.end() ? 0 : found->second;
    }
    void carve(const std::string& item, const std::string& rune) override {
        const RuneKind kind = runeOf(rune);
        if (const std::string why = whyNot(item, kind); !why.empty()) throw CommandError(why);
        for (const auto& one : kind.needs) (void)gameplay_->take(one.item, one.count);
        ++carved_[{item, rune}];
        settle();
        if (!kind.whenCarved.empty()) (void)commands_->run(kind.whenCarved, doer());
    }

    const GearKind* gear(const std::string& item) const override {
        if (const auto found = gear_.find(item); found != gear_.end()) return &found->second;
        const std::string base = itemBase(item);
        const auto plain = base == item ? gear_.end() : gear_.find(base);
        if (plain == gear_.end()) return nullptr;
        if (const auto found = worked_.find(item); found != worked_.end()) return &found->second;
        if (!gameplay_->knowsItem(item)) return nullptr;
        GearKind made = plain->second;
        made.item = item;
        if (worker_) worker_(made);
        return &worked_.emplace(item, std::move(made)).first->second;
    }
    const std::map<std::string, GearKind>& allGear() const override { return gear_; }
    void useWorker(std::function<void(GearKind& gear)> worker) override {
        worker_ = std::move(worker);
        worked_.clear();
    }
    void become(const std::string& item, const std::string& other) override {
        if (item == other || !gear(other) || gameplay_->count(item) < 1 || gameplay_->give(other, 1) < 1) return;
        (void)gameplay_->give(item, -1);
        for (const auto& [what, level] : std::map(carved_)) {
            if (what.first == item) carved_[{other, what.second}] = std::max(level, carved_[{other, what.second}]);
        }
        // The one that is worn is the one that was worked on.
        for (auto& [place, worn] : worn_) {
            if (worn != item) continue;
            worn = other;
            break;
        }
        settle();
    }
    std::string attacking() const override { return attacking_; }
    std::string shot() const override { return shot_; }
    void useArcher(Archer* archer) override { archer_ = archer; }
    void strikeWith(const std::string& item, const std::string& shot, double damage, const std::function<void()>& what) override {
        if (!project_ || !fighting_) return;
        // The value is about this for as long as it takes. The rest of the time it is about the first hand.
        const std::string value = fighting_->damage;
        const double more = damage - hitsOf(firstHand());
        if (more != 0) gameplay_->setValue(value, gameplay_->value(value) + more);
        attacking_ = item;
        shot_ = shot;
        what();
        attacking_.clear();
        shot_.clear();
        if (more != 0) gameplay_->setValue(value, gameplay_->value(value) - more);
    }

    // ---- For the project, which knows the mouse buttons ----

    void attack(bool left) override {
        const std::string button = left ? "left" : "right";
        const auto slot = std::find_if(slots_.begin(), slots_.end(), [&](const SlotKind& one) { return one.attack == button; });
        if (slot == slots_.end() || !project_) return;
        double& rests = rests_[slot->name];
        if (rests > 0) return;
        const std::string item = worn(placeOf(*slot, 1));
        const GearKind* kind = gear(item);
        rests = fighting_->wait / std::max(1 + ((kind ? kind->quicker : 0) + (fighting_->quicker.empty() ? 0 : gameplay_->value(fighting_->quicker))) / 100, 0.1);
        reach_ = kind ? kind->reaches : 0;
        messages_->publish(Attacked{left, item, kind ? kind->animation : ""});
        if (kind && !kind->whenSwung.empty()) (void)commands_->run(std::string(kind->whenSwung), doer());
        if (!project_) return;
        if (archer_ && kind && archer_->shoots(item)) {
            (void)archer_->shoot(item, hitsOf(*slot));
            return;
        }
        // The value is about this hand for as long as the attack takes. The rest of the time it is about the first one.
        const std::string damage = fighting_->damage;
        const double more = hitsOf(*slot) - hitsOf(firstHand());
        if (more != 0) gameplay_->setValue(damage, gameplay_->value(damage) + more);
        attacking_ = item;
        (void)project_->strike();
        attacking_.clear();
        if (more != 0) gameplay_->setValue(damage, gameplay_->value(damage) - more);
    }

    // While nobody attacks, it is about the first hand.
    double reach() const override {
        if (!attacking_.empty()) return reach_;
        const GearKind* kind = !fighting_ || !firstHand() ? nullptr : gear(worn(placeOf(*firstHand(), 1)));
        return kind ? kind->reaches : 0;
    }

    // ---- As a part of the game ----

    std::vector<std::string> sections() const override { return {"slot", "gear", "carving", "fighting"}; }

    void load(const GameData& game) override {
        std::vector<SlotKind> slots;
        std::map<std::string, GearKind> gear;
        std::map<std::string, RuneKind> runes;
        std::optional<FightingKind> fighting;
        std::vector<std::pair<std::string, Section>> lines;
        const auto each = [&](const std::string& what, const auto& take) {
            for (const auto& [scene, section] : game.others) {
                if (section.kind != what) continue;
                if (what != "fighting" && section.name.empty()) throw ProjectError(section.file, section.line, "This needs a name, such as [" + what + " " + (what == "slot" ? "ring" : what == "gear" ? "iron sword" : "sharpness") + "]");
                Fields fields(section);
                take(section, fields, [&section = section](const std::string& problem) { throw ProjectError(section.file, section.line, problem); });
                fields.finish();
            }
        };
        const auto slotsIn = [&](const std::string& text, const auto& wrong) {
            std::vector<std::string> all = listIn(text);
            for (const auto& name : all) {
                if (std::none_of(slots.begin(), slots.end(), [&](const SlotKind& one) { return one.name == name; })) wrong("There is no [slot " + name + "]");
            }
            if (all.empty()) wrong("Say where it goes, such as: slot = " + (slots.empty() ? std::string("main hand") : slots.front().name));
            return all;
        };
        // Such as "2 armor, -5 speed".
        const auto numbersIn = [&](const std::string& text, bool items, const auto& wrong) {
            std::vector<Amount> all;
            for (const auto& piece : listIn(text)) {
                const auto [first, rest] = firstWord(piece);
                const auto number = numberIn(first);
                if (!number || rest.empty() || *number != std::floor(*number) || std::abs(*number) > 1e6) wrong("'" + piece + "' should be a whole number and a name, such as " + (items ? "2 iron" : "3 armor"));
                if (items ? !gameplay_->items().contains(rest) : !gameplay_->values().contains(rest)) wrong(std::string("There is no [") + (items ? "item " : "value ") + rest + "]");
                all.push_back({rest, static_cast<int>(*number)});
            }
            return all;
        };
        each("slot", [&](const Section& section, Fields& fields, const auto& wrong) {
            SlotKind made{.name = section.name, .title = fields.text("title", section.name), .text = fields.text("text", "")};
            const double places = fields.number("places", 1);
            if (places < 1 || places > mostPlaces || places != std::floor(places)) wrong("'places' should be a whole number from 1 to " + std::to_string(mostPlaces));
            made.places = static_cast<int>(places);
            made.attack = fields.text("attack", "");
            if (!made.attack.empty() && made.attack != "left" && made.attack != "right") wrong("'attack' should be left or right, for the mouse button");
            if (!made.attack.empty() && std::any_of(slots.begin(), slots.end(), [&](const SlotKind& one) { return one.attack == made.attack; })) wrong("Another [slot] already attacks with that button");
            made.empty = fields.text("empty", "Nothing");
            if (std::any_of(slots.begin(), slots.end(), [&](const SlotKind& one) { return one.name == made.name; })) wrong("There are two of these named '" + made.name + "'");
            slots.push_back(std::move(made));
        });
        each("gear", [&](const Section& section, Fields& fields, const auto& wrong) {
            if (!gameplay_->items().contains(section.name)) wrong("There is no [item " + section.name + "]");
            GearKind made{.item = section.name, .slots = slotsIn(fields.text("slot", ""), wrong), .gives = numbersIn(fields.text("gives", ""), false, wrong)};
            made.hits = fields.number("hits for", 0);
            made.runes = static_cast<int>(fields.number("runes", made.runes));
            made.whenSwung = fields.text("when swung", "");
            made.animation = fields.text("animation", "");
            made.quicker = fields.number("quicker", 0);
            made.reaches = fields.number("reaches", 0);
            if (made.quicker <= -100 || made.quicker > 1000) wrong("'quicker' is percent, such as 20 or -20");
            if (made.reaches < -3 || made.reaches > 10) wrong("'reaches' should be from -3 to 10 meters");
            lines.emplace_back(made.whenSwung, section);
            if (!gear.emplace(section.name, std::move(made)).second) wrong("There are two of these named '" + section.name + "'");
        });
        each("carving", [&](const Section& section, Fields& fields, const auto& wrong) {
            RuneKind made{.name = section.name, .title = fields.text("title", section.name), .text = fields.text("text", ""), .slots = slotsIn(fields.text("slot", ""), wrong),
                          .gives = numbersIn(fields.text("gives", ""), false, wrong)};
            made.hits = fields.number("hits for", 0);
            made.levels = static_cast<int>(fields.number("levels", made.levels));
            if (made.levels < 1) wrong("'levels' should be 1 or more");
            made.needs = numbersIn(fields.text("needs", ""), true, wrong);
            if (std::any_of(made.needs.begin(), made.needs.end(), [](const Amount& one) { return one.count < 1; })) wrong("'needs' should be a list such as 2 iron, 1 ruby");
            made.station = fields.text("station", "");
            made.whenCarved = fields.text("when carved", "");
            made.known = fields.yes("known", false);
            lines.emplace_back(made.whenCarved, section);
            if (!runes.emplace(section.name, std::move(made)).second) wrong("There are two of these named '" + section.name + "'");
        });
        each("fighting", [&](const Section& section, Fields& fields, const auto& wrong) {
            if (fighting) wrong("There can only be one [fighting]");
            FightingKind made{.damage = fields.text("damage", ""), .wait = fields.number("wait", usualWait), .quicker = fields.text("quicker", ""), .whenFighting = fields.text("when fighting", ""), .whenBuilding = fields.text("when building", "")};
            if (!gameplay_->values().contains(made.damage)) wrong("Say which [value] attacks use, such as: damage = damage");
            if (made.wait < 0) wrong("'wait' should be 0 or more");
            if (!made.quicker.empty() && !gameplay_->values().contains(made.quicker)) wrong("There is no [value " + made.quicker + "]");
            if (std::none_of(slots.begin(), slots.end(), [](const SlotKind& one) { return !one.attack.empty(); })) wrong("No [slot] has 'attack = left' or 'attack = right' yet");
            for (const auto& line : {made.whenFighting, made.whenBuilding}) lines.emplace_back(line, section);
            fighting = std::move(made);
        });
        for (const auto& [name, one] : gear) {
            if (one.hits != 0 && !fighting) throw ProjectError("game.txt", 1, "[gear " + name + "] has 'hits for', which needs a [fighting] section");
        }
        slots_ = std::move(slots);
        gear_ = std::move(gear);
        worked_.clear();
        runes_ = std::move(runes);
        fighting_ = std::move(fighting);
        lines_ = std::move(lines);
        // What the files no longer know cannot be worn.
        const std::vector<std::string> now = places();
        std::erase_if(worn_, [&](const auto& one) { return !gear_.contains(itemBase(one.second)) || std::find(now.begin(), now.end(), one.first) == now.end(); });
        std::erase_if(carved_, [&](const auto& one) { return !runes_.contains(one.first.second); });
    }
    void check(const GameData&) override {
        for (const auto& [line, section] : lines_) {
            if (line.empty()) continue;
            try {
                commands_->check(line);
            } catch (const std::exception& error) {
                throw ProjectError(section.file, section.line, error.what());
            }
        }
        for (const auto& [name, rune] : runes_) {
            if (!rune.station.empty() && !stations_->kinds().contains(rune.station)) throw ProjectError("game.txt", 1, "[carving " + name + "]: there is no [station " + rune.station + "]");
        }
    }

    void enter(Project& project, const RunningScene&) override {
        project_ = &project;
        project.useFighter(fighting_ ? this : nullptr);
        settle();
    }
    void leave() override {
        if (project_) project_->useFighter(nullptr);
        project_ = nullptr;
    }

    void tick(double seconds) override {
        if (!project_ || project_->paused()) return;
        for (auto& [name, left] : rests_) left = std::max(left - seconds, 0.0);
        // What was sold, broken or used up is not worn any more.
        bool changed = false;
        for (const auto& [place, item] : std::map(worn_)) {
            if (gameplay_->count(item) >= wornCount(item)) continue;
            worn_.erase(place);
            changed = true;
        }
        std::erase_if(carved_, [&](const auto& one) { return gameplay_->count(one.first.first) < 1; });
        if (changed) settle();
    }

    void save(SaveData& to) const override {
        for (const auto& [place, item] : worn_) to["worn"][place] = item;
        for (const auto& [value, number] : given_) to["worn gives"][value] = textOf(number);
        for (const auto& [what, level] : carved_) to["carved"][what.first + "|" + what.second] = std::to_string(level);
        for (const auto& rune : known_) to["runes"][rune] = "known";
        to["equipment"]["fighting"] = fights_ ? "yes" : "no";
    }
    void restore(const SaveData& from) override {
        forget();
        const auto each = [&](const std::string& group, const auto& take) {
            const auto found = from.find(group);
            if (found == from.end()) return;
            for (const auto& [name, text] : found->second) take(name, text);
        };
        const std::vector<std::string> now = places();
        each("worn", [&](const std::string& place, const std::string& item) {
            if (gear_.contains(itemBase(item)) && gameplay_->knowsItem(item) && std::find(now.begin(), now.end(), place) != now.end()) worn_[place] = item;
        });
        // The values were saved with this in them, so only what the files changed since then is new.
        each("worn gives", [&](const std::string& value, const std::string& number) {
            if (gameplay_->values().contains(value)) given_[value] = numberIn(number).value_or(0);
        });
        each("carved", [&](const std::string& what, const std::string& level) {
            const auto line = what.find('|');
            if (line != std::string::npos && runes_.contains(what.substr(line + 1))) carved_[{what.substr(0, line), what.substr(line + 1)}] = static_cast<int>(numberIn(level).value_or(1));
        });
        each("runes", [&](const std::string& rune, const std::string&) { known_.insert(rune); });
        const auto own = from.find("equipment");
        fights_ = own != from.end() && own->second.contains("fighting") && own->second.at("fighting") == "yes";
        // From before the game had hands. The damage was that of the last weapon, whatever became of it.
        if (own == from.end() && fighting_) gameplay_->putValue(fighting_->damage, gameplay_->values().at(fighting_->damage).start);
        settle();
    }

private:
    void forget() {
        worn_.clear();
        given_.clear();
        carved_.clear();
        known_.clear();
        rests_.clear();
        fights_ = false;
    }

    [[nodiscard]] std::string say(const std::string& text) const { return interface_->translate(text); }
    [[nodiscard]] Doer doer() const { return {project_ ? project_->currentScene() : "", project_ ? project_->player() : 0, 0}; }

    [[nodiscard]] static std::string placeOf(const SlotKind& slot, int number) { return slot.places == 1 ? slot.name : slot.name + " " + std::to_string(number); }
    [[nodiscard]] const GearKind& gearOf(const std::string& item) const {
        const GearKind* found = gear(item);
        if (!found) throw CommandError("There is no [gear " + item + "]");
        return *found;
    }
    [[nodiscard]] const RuneKind& runeOf(const std::string& rune) const {
        const auto found = runes_.find(rune);
        if (found == runes_.end()) throw CommandError("There is no [carving " + rune + "]");
        return found->second;
    }
    [[nodiscard]] std::vector<std::string> placesFor(const GearKind& kind) const {
        std::vector<std::string> all;
        for (const auto& name : kind.slots) {
            for (const auto& slot : slots_) {
                for (int i = 1; slot.name == name && i <= slot.places; ++i) all.push_back(placeOf(slot, i));
            }
        }
        return all;
    }
    [[nodiscard]] int wornCount(const std::string& item) const {
        return static_cast<int>(std::count_if(worn_.begin(), worn_.end(), [&](const auto& one) { return one.second == item; }));
    }
    [[nodiscard]] std::string titleOf(const std::string& item) const {
        (void)gameplay_->knowsItem(item);
        const auto found = gameplay_->items().find(item);
        return say(found == gameplay_->items().end() || found->second.title.empty() ? item : found->second.title);
    }
    // With what is carved into it.
    [[nodiscard]] std::string fullTitle(const std::string& item) const {
        std::string runes;
        for (const auto& [what, level] : carved_) {
            if (what.first == item) runes += (runes.empty() ? "" : ", ") + say(runes_.at(what.second).title) + " " + std::to_string(level);
        }
        return titleOf(item) + (runes.empty() ? "" : " (" + runes + ")");
    }

    // ---- What it all gives ----

    [[nodiscard]] const SlotKind* firstHand() const {
        const auto left = std::find_if(slots_.begin(), slots_.end(), [](const SlotKind& one) { return one.attack == "left"; });
        if (left != slots_.end()) return &*left;
        const auto any = std::find_if(slots_.begin(), slots_.end(), [](const SlotKind& one) { return !one.attack.empty(); });
        return any == slots_.end() ? nullptr : &*any;
    }
    [[nodiscard]] double hitsOf(const SlotKind* hand) const { return hand ? hitsOf(*hand) : 0; }
    // The damage of an attack with this hand. Bare hands have what the value starts with.
    [[nodiscard]] double hitsOf(const SlotKind& hand) const {
        const std::string item = worn(placeOf(hand, 1));
        const GearKind* kind = gear(item);
        double all = !kind || kind->hits == 0 ? gameplay_->values().at(fighting_->damage).start : kind->hits;
        for (const auto& [what, level] : carved_) {
            if (what.first == item) all += runes_.at(what.second).hits * level;
        }
        return all;
    }

    // Puts what is worn into the values of the game, on top of what is there for other reasons.
    void settle() {
        std::map<std::string, double> now;
        std::set<std::string> counted; // the runes of an item only count once
        for (const auto& [place, item] : worn_) {
            const GearKind* kind = gear(item);
            if (!kind) continue;
            for (const auto& one : kind->gives) now[one.item] += one.count;
            if (!counted.insert(item).second) continue;
            for (const auto& [what, level] : carved_) {
                if (what.first != item) continue;
                for (const auto& one : runes_.at(what.second).gives) now[one.item] += one.count * level;
            }
        }
        if (fighting_) now[fighting_->damage] += hitsOf(firstHand()) - gameplay_->values().at(fighting_->damage).start;
        for (const auto& [value, number] : std::exchange(given_, now)) now[value] -= number;
        for (const auto& [value, change] : now) {
            if (change != 0 && gameplay_->values().contains(value)) gameplay_->setValue(value, gameplay_->value(value) + change);
        }
        messages_->publish(EquipmentChanged{});
    }

    // Empty when a rune can be carved now.
    [[nodiscard]] std::string whyNot(const std::string& item, const RuneKind& rune) const {
        const GearKind* kind = gear(item);
        if (!kind || gameplay_->count(item) < 1) return say("You do not have it");
        if (!knows(rune.name)) return say("You do not know this rune yet");
        if (!fits(*kind, rune)) return say("It does not go on this");
        if (level(item, rune.name) >= rune.levels) return say("It cannot get any better");
        const auto others = std::count_if(carved_.begin(), carved_.end(), [&](const auto& one) { return one.first.first == item && one.first.second != rune.name; });
        if (others >= kind->runes) return say("There is no room for another rune");
        if (!rune.station.empty() && !near(rune.station)) return say("Needs") + ": " + say(stations_->kinds().at(rune.station).title);
        for (const auto& one : rune.needs) {
            if (gameplay_->countOf(one.item) < one.count) return say("Needs") + ": " + needsOf(rune);
        }
        return "";
    }
    [[nodiscard]] static bool fits(const GearKind& gear, const RuneKind& rune) {
        return std::any_of(gear.slots.begin(), gear.slots.end(), [&](const std::string& one) { return std::find(rune.slots.begin(), rune.slots.end(), one) != rune.slots.end(); });
    }
    [[nodiscard]] bool near(const std::string& station) const {
        const auto all = stations_->within();
        return std::any_of(all.begin(), all.end(), [&](const auto& one) { return stations_->makes(one.first, station); });
    }
    [[nodiscard]] std::string needsOf(const RuneKind& rune) const {
        std::string all;
        for (const auto& one : rune.needs) all += (all.empty() ? "" : ", ") + std::to_string(one.count) + " " + titleOf(one.item);
        return all;
    }

    // ---- What players see ----

    [[nodiscard]] std::string placeTitle(const SlotKind& slot, int number) const { return say(slot.title) + (slot.places == 1 ? "" : " " + std::to_string(number)); }

    // Such as "+3 armor, +14 damage".
    [[nodiscard]] std::string gives(const std::vector<Amount>& values, double hits) const {
        std::string all;
        const auto add = [&](double number, const std::string& name) { all += (all.empty() ? "" : ", ") + std::string(number < 0 ? "" : "+") + textOf(number) + " " + name; };
        if (hits != 0) add(hits, say("damage"));
        for (const auto& one : values) {
            const std::string& title = gameplay_->values().at(one.item).title;
            add(one.count, say(title.empty() ? one.item : title));
        }
        return all;
    }

    void show() {
        if (slots_.empty()) throw CommandError("This game has no [slot]");
        MenuData menu{.title = say("Equipment")};
        menu.refill = [this](MenuData& data) {
            data.choices.clear();
            for (const auto& slot : slots_) {
                for (int i = 1; i <= slot.places; ++i) {
                    const std::string place = placeOf(slot, i), item = worn(place);
                    MenuChoice line{placeTitle(slot, i), [this, slot, i] { showPlace(slot, i); }, false};
                    line.value = [this, text = item.empty() ? say(slot.empty) : fullTitle(item)] { return text; };
                    data.choices.push_back(std::move(line));
                }
            }
            if (fighting_) {
                MenuChoice line{say("The mouse buttons"), [this] { fight(!fights_); }, false};
                line.value = [this] { return say(fights_ ? "Fight" : "Mine and build"); };
                data.choices.push_back(std::move(line));
            }
            if (!runes_.empty()) data.choices.push_back({say("Runes that you know"), [this] { showRunes(); }, false});
        };
        menu.again = 0.25; // it can be another item when the menu in front of it closes
        interface_->open(std::move(menu));
    }

    // Everything that can be in one place.
    void showPlace(const SlotKind& slot, int number) {
        const std::string place = placeOf(slot, number), now = worn(place);
        MenuData menu{.title = placeTitle(slot, number), .text = say(slot.text)};
        if (!now.empty()) {
            menu.choices.push_back({say("Take off") + ": " + fullTitle(now), [this, place] { takeOff(place); }});
            if (!runes_.empty()) menu.choices.push_back({say("Carve a rune into it"), [this, now] { showCarving(now); }});
        }
        for (const auto& [base, plain] : gear_) {
            if (std::find(plain.slots.begin(), plain.slots.end(), slot.name) == plain.slots.end()) continue;
            for (const auto& item : gameplay_->carriedOf(base)) {
                const GearKind* kind = gear(item);
                if (item == now || !kind) continue;
                const std::string what = gives(kind->gives, kind->hits);
                menu.choices.push_back({fullTitle(item) + (what.empty() ? "" : "   " + what), [this, item, place] { wear(item, place); }});
            }
        }
        if (menu.choices.empty()) menu.text = say("You carry nothing that goes here");
        interface_->open(std::move(menu));
    }

    void showCarving(const std::string& item) {
        MenuData menu{.title = fullTitle(item)};
        for (const auto& [name, rune] : runes_) {
            if (!knows(name) || !fits(gearOf(item), rune)) continue;
            const std::string why = whyNot(item, rune);
            const int next = std::min(level(item, name) + 1, rune.levels);
            const std::string needs = why.empty() && !rune.needs.empty() ? say("Needs") + ": " + needsOf(rune) : why;
            MenuChoice line{say(rune.title) + " " + std::to_string(next) + "   " + gives(rune.gives, rune.hits) + (needs.empty() ? "" : "   " + needs), [this, item, name = name] {
                carve(item, name);
                interface_->say(fullTitle(item));
            }};
            line.dim = !why.empty();
            menu.choices.push_back(std::move(line));
        }
        if (menu.choices.empty()) menu.text = say("You know no rune that goes on this");
        interface_->open(std::move(menu));
    }

    void showRunes() {
        MenuData menu{.title = say("Runes")};
        int known = 0;
        for (const auto& [name, rune] : runes_) {
            if (!knows(name)) continue;
            ++known;
            menu.text += say(rune.title) + ": " + (rune.text.empty() ? gives(rune.gives, rune.hits) : say(rune.text)) + "\n";
        }
        menu.text += say("You know") + " " + std::to_string(known) + " / " + std::to_string(runes_.size());
        menu.choices.push_back({say("Back"), {}});
        interface_->open(std::move(menu));
    }

    void addCommands() {
        const auto checkItem = [this](const std::string& rest) { (void)gearOf(rest); };
        const auto checkRune = [this](const std::string& rest) { (void)runeOf(rest); };
        const auto nothing = [](const std::string& rest) {
            if (!rest.empty()) throw CommandError("This stands alone");
        };
        commands_->add({"equipment", "equipment: shows what the player holds and wears", [this](const std::string&, const Doer&) { show(); }, nothing});
        commands_->add({"equip", "equip <item>: the player holds or wears it, or takes it off again", [this](const std::string& rest, const Doer&) {
            for (const auto& [place, item] : worn_) {
                if (item != rest || gameplay_->count(rest) > wornCount(rest)) continue;
                const std::string at = place; // a copy, because it goes away
                takeOff(at);
                return interface_->say(say("You put away") + ": " + titleOf(rest));
            }
            wear(rest, "");
            interface_->say(say("You wear") + ": " + fullTitle(rest));
        }, checkItem});
        commands_->add({"take off", "take off <place>: such as 'take off main hand'", [this](const std::string& rest, const Doer&) { takeOff(rest); }, [this](const std::string& rest) {
            const auto all = places();
            if (std::find(all.begin(), all.end(), rest) == all.end()) throw CommandError("There is no place '" + rest + "'");
        }});
        commands_->add({"fight", "fight: the mouse buttons attack, or dig and build again", [this](const std::string&, const Doer&) {
            if (!fighting_) throw CommandError("This game has no [fighting]");
            fight(!fights_);
        }, nothing});
        commands_->add({"learn rune", "learn rune <rune>: the player can carve it from now on", [this](const std::string& rest, const Doer&) { learn(rest); }, checkRune});
        commands_->add({"carve", "carve <rune>: into what is in the first hand", [this](const std::string& rest, const Doer&) {
            const SlotKind* hand = firstHand();
            carve(hand ? worn(placeOf(*hand, 1)) : "", rest);
        }, checkRune});
    }

    // "fighting", "worn main hand", "item in main hand", "damage of off hand" and "knows rune sharpness".
    [[nodiscard]] std::optional<std::string> read(const std::string& name) const {
        if (name == "fighting" && fighting_) return fights_ ? "yes" : "no";
        for (const auto& slot : slots_) {
            for (int i = 1; name.starts_with("worn ") && i <= slot.places; ++i) {
                if (name.compare(5, std::string::npos, placeOf(slot, i)) != 0) continue;
                const std::string item = worn(placeOf(slot, i));
                return item.empty() ? say(slot.empty) : fullTitle(item);
            }
            for (int i = 1; name.starts_with("item in ") && i <= slot.places; ++i) {
                if (name.compare(8, std::string::npos, placeOf(slot, i)) == 0) return itemBase(worn(placeOf(slot, i))); // whatever was done to it
            }
            if (fighting_ && name == "damage of " + slot.name) return textOf(hitsOf(slot));
        }
        if (name.starts_with("knows rune ") && runes_.contains(name.substr(11))) return knows(name.substr(11)) ? "yes" : "no";
        return std::nullopt;
    }

    std::vector<SlotKind> slots_;
    std::map<std::string, GearKind> gear_;
    mutable std::map<std::string, GearKind> worked_; // those that somebody asked for
    std::function<void(GearKind& gear)> worker_;
    std::string attacking_, shot_;                   // see attacking() and shot()
    Archer* archer_ = nullptr;
    double reach_ = 0;                               // of the attack that goes on now
    std::map<std::string, RuneKind> runes_;
    std::optional<FightingKind> fighting_;
    std::vector<std::pair<std::string, Section>> lines_; // of commands, to check
    std::map<std::string, std::string> worn_;            // an item for each place that has one
    std::map<std::string, double> given_;                // what the values have now because of it
    std::map<std::pair<std::string, std::string>, int> carved_; // the level of each rune in each item
    std::set<std::string> known_;
    std::map<std::string, double> rests_; // seconds until each hand can attack again
    bool fights_ = false;
    Interface* interface_ = nullptr;
    Commands* commands_ = nullptr;
    Gameplay* gameplay_ = nullptr;
    Stations* stations_ = nullptr;
    MessageBus* messages_ = nullptr;
    GameParts* parts_ = nullptr;
    Project* project_ = nullptr;
};

} // namespace

std::unique_ptr<Module> makeEquipment() { return std::make_unique<EquipmentModule>(); }

} // namespace accursed
