// Made by AI
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <map>
#include <random>
#include <set>
#include <sstream>
#include <vector>

#include "accursed/assembly/assembly.hpp"
#include "accursed/commands/commands.hpp"
#include "accursed/equipment/equipment.hpp"
#include "accursed/gameplay/gameplay.hpp"
#include "accursed/holding/holding.hpp"
#include "accursed/kernel/kernel.hpp"
#include "accursed/looks/looks.hpp"
#include "accursed/network/network.hpp"
#include "accursed/people/people.hpp"
#include "accursed/outfits/outfits.hpp"
#include "accursed/project/game_part.hpp"
#include "accursed/project/project.hpp"
#include "accursed/project/text_file.hpp"

namespace accursed {

namespace {

using Pools = std::vector<std::pair<std::string, std::vector<std::string>>>;
struct Outfit {
    Pools looks;  // the name of a [look], and what it can be. Without any it is all of them
    bool races = false; // each has one of the races of people, with the marks of it
    Pools equips; // the same with places and what is there, such as a [worn], a [held] for a hand, or nothing
    std::string file;
    int line = 0;
};

std::vector<std::string> parts(const std::string& text, char between) {
    std::vector<std::string> all;
    std::istringstream words(text);
    for (std::string one; std::getline(words, one, between);) {
        if (one = trimmed(one); !one.empty()) all.push_back(one);
    }
    return all;
}

bool isHand(const std::string& place) { return place == "main hand" || place == "off hand"; }
Pools poolsIn(const std::string& text) {
    Pools all;
    for (const auto& one : parts(text, ';')) {
        const auto colon = one.find(':');
        all.push_back({trimmed(one.substr(0, colon)), colon == std::string::npos ? std::vector<std::string>{} : parts(one.substr(colon + 1), ',')});
    }
    return all;
}
// The same luck each time for the same name.
class NameLuck {
public:
    explicit NameLuck(const std::string& name) {
        for (const char c : name) now_ = (now_ ^ static_cast<unsigned char>(c)) * 16777619u;
    }
    std::size_t below(std::size_t count) {
        now_ = (now_ ^ (now_ >> 15)) * 2246822519u + 2654435769u;
        return static_cast<std::size_t>(now_ ^ (now_ >> 13)) % count;
    }

private:
    std::uint32_t now_ = 2166136261u;
};

class OutfitsModule final : public Module, public Outfits, public GamePart {
public:
    ModuleInfo info() const override {
        return {"AI_accursed-outfits", {0, 1}, {{"outfits", {1, 0}}}, {{"commands", {1, 0}}, {"assembly", {1, 1}}, {"equipment", {1, 0}}, {"gameplay", {1, 0}}, {"holding", {1, 0}}, {"looks", {1, 3}}, {"people", {1, 8}}, {"network", {1, 3}}, {"game parts", {1, 2}}}};
    }
    void start(Kernel& kernel) override {
        looks_ = &kernel.get<Looks>();
        network_ = &kernel.get<Network>();
        commands_ = &kernel.get<Commands>();
        equipment_ = &kernel.get<Equipment>();
        assembly_ = &kernel.get<Assembly>();
        gameplay_ = &kernel.get<Gameplay>();
        holding_ = &kernel.get<Holding>();
        people_ = &kernel.get<People>();
        parts_ = &kernel.get<GameParts>();
        parts_->add(*this);
        const auto chance = [](const std::string& text) {
            const auto number = numberIn(text);
            if (!number || *number < 0 || *number > 1) throw CommandError("This needs a chance from 0 to 1, such as: loot worn 0.1");
            return *number;
        };
        commands_->add({"loot worn", "loot worn <chance>: the player gets each thing that this object wears or holds with that chance, such as: loot worn 0.1", [this, chance](const std::string& text, const Doer& doer) {
            const double least = chance(text);
            for (const auto& thing : equipmentOf(doer.object)) {
                if (gameplay_->knowsItem(thing) && std::uniform_real_distribution<double>(0, 1)(random_) < least) (void)gameplay_->give(thing, 1);
            }
        }, [chance](const std::string& text) { (void)chance(text); }});
        kernel.provide<Outfits>(*this);
    }
    void stop() noexcept override {
        parts_->remove(*this);
        project_ = nullptr;
    }

    std::string of(ObjectId object) const override {
        const auto [outfit, name] = find(object);
        return outfit ? chosen(*outfit, name) : "";
    }
    std::vector<std::string> equipmentOf(ObjectId object) const override {
        const auto [outfit, name] = find(object);
        std::vector<std::string> all;
        if (!outfit) return all;
        for (auto& [place, thing] : equipped(*outfit, name)) all.push_back(std::move(thing));
        return all;
    }

    // ---- As a part of the game ----

    std::vector<std::string> objectSettings() const override { return {"looks", "equips", "races"}; }
    void load(const GameData& game) override {
        std::map<std::pair<std::string, std::string>, Outfit> outfits;
        for (const auto& [name, scene] : game.scenes) {
            for (const auto& object : scene.objects) {
                const Section section = othersOf(object);
                Fields fields(section);
                const bool races = fields.yes("races", false);
                if (!fields.find("looks") && !fields.find("equips") && !races) continue;
                outfits[{name, object.name}] = {.looks = poolsIn(fields.text("looks", "")), .races = races, .equips = poolsIn(fields.text("equips", "")), .file = section.file, .line = section.line};
            }
        }
        outfits_ = std::move(outfits);
    }
    void check(const GameData& /*game*/) override {
        for (const auto& component : assembly_->components()) {
            if (const std::string worn = assembly_->wornOf(component); !worn.empty() && !looks_->knowsWorn(worn)) throw ProjectError("game.txt", 1, "[component " + component + "] is worn as '" + worn + "', but there is no [worn " + worn + "]");
        }
        races_ = people_->races();
        std::erase_if(races_, [](const RaceKind& one) { return one.layer || one.share <= 0; });
        for (const auto& race : races_) {
            for (const auto& [value, number] : race.creatures) {
                if (!gameplay_->values().contains(value)) throw ProjectError(race.file, race.line, "There is no [value " + value + "]");
            }
        }
        if (outfits_.empty()) return;
        const auto all = looks_->choices();
        for (const auto& [name, outfit] : outfits_) {
            for (const auto& [place, things] : outfit.equips) {
                if (things.empty()) throw ProjectError(outfit.file, outfit.line, "'equips' has places and things, such as: head: helmet, nothing; main hand: sword");
                for (const auto& thing : things) {
                    if (thing != "nothing" && !(isHand(place) ? holding_->knows(thing) : looks_->knowsWorn(thing))) throw ProjectError(outfit.file, outfit.line, std::string("There is no ") + (isHand(place) ? "[held " : "[worn ") + thing + "]");
                }
            }
            for (const auto& [look, titles] : outfit.looks) {
                const auto found = std::find_if(all.begin(), all.end(), [&wanted = look](const auto& one) { return one.first == wanted; });
                if (found == all.end()) throw ProjectError(outfit.file, outfit.line, "There is no [look " + look + "]");
                for (const auto& title : titles) {
                    if (std::find(found->second.begin(), found->second.end(), title) == found->second.end()) throw ProjectError(outfit.file, outfit.line, "'" + look + "' has no choice named '" + title + "'");
                }
            }
        }
    }
    void enter(Project& project, const RunningScene& scene) override {
        project_ = &project;
        scene_ = scene.name;
        dressed_.clear();
        raced_.clear();
    }
    void leave() override {
        project_ = nullptr;
        dressed_.clear();
    }
    void removed(const PlacedObject& object) override { raced_.erase(object.name); }
    // Their values are saved with what the race adds, which is only once.
    void save(SaveData& to) const override {
        for (const auto& name : raced_) to["raced"][name] = "yes";
    }
    void restore(const SaveData& from) override {
        raced_.clear();
        if (const auto found = from.find("raced"); found != from.end()) {
            for (const auto& [name, yes] : found->second) raced_.insert(name);
        }
    }
    void tick(double /*seconds*/) override {
        if (!project_) return;
        showWorn();
        if (outfits_.empty()) return;
        std::set<ObjectId> there;
        for (const auto& one : project_->objects()) {
            if (!one.data) continue;
            const auto found = outfits_.find({scene_, one.data->name});
            if (found == outfits_.end()) continue;
            there.insert(one.id);
            if (dressed_.contains(one.id)) continue;
            looks_->dress(one.id, chosen(found->second, one.name));
            if (const RaceKind* race = raceOf(found->second, one.name); race && network_->role() != NetworkRole::guest && raced_.insert(one.name).second) {
                for (const auto& [value, number] : race->creatures) gameplay_->setValue(value, gameplay_->value(value, one.name) + number, one.name);
            }
            std::string held;
            for (const auto& [place, thing] : equipped(found->second, one.name)) {
                if (isHand(place)) held += (held.empty() ? "" : ";") + place + "=" + thing;
            }
            if (!held.empty()) holding_->show(one.id, held);
        }
        dressed_ = std::move(there);
    }

private:
    [[nodiscard]] std::pair<const Outfit*, std::string> find(ObjectId object) const {
        if (!project_) return {nullptr, ""};
        for (const auto& one : project_->objects()) {
            if (one.id != object || !one.data) continue;
            const auto found = outfits_.find({scene_, one.data->name});
            return {found == outfits_.end() ? nullptr : &found->second, one.name};
        }
        return {nullptr, ""};
    }
    // What the player of this computer wears.
    void showWorn() {
        std::string all;
        for (const auto& place : equipment_->places()) {
            for (const std::string& thing : wornLooks(equipment_->worn(place))) {
                if (looks_->knowsWorn(thing)) all += (all.empty() ? "" : "/") + thing;
            }
        }
        if (all == shown_) return;
        shown_ = all;
        looks_->setWorn(all);
    }
    // Something made of parts looks like all of them, each in the color of its material.
    [[nodiscard]] std::vector<std::string> wornLooks(const std::string& item) const {
        const auto made = item.empty() ? std::nullopt : assembly_->thing(item);
        std::vector<std::string> all;
        if (made) {
            for (const auto& part : made->parts) {
                const std::string worn = assembly_->wornOf(part.component);
                if (worn.empty()) continue;
                const Color color = assembly_->colorOf(part);
                std::string text = worn + "+";
                for (const float one : {color.red, color.green, color.blue}) {
                    const int number = std::clamp(static_cast<int>(std::lround(one * 255)), 0, 255);
                    for (const int digit : {number / 16, number % 16}) text += "0123456789ABCDEF"[digit];
                }
                all.push_back(std::move(text));
            }
        }
        if (all.empty()) all.push_back(itemBase(item));
        return all;
    }
    // By the name that it has at the host, so that everybody sees the same.
    [[nodiscard]] std::string chosen(const Outfit& outfit, const std::string& name) const {
        NameLuck luck(nameAtHost(name));
        const auto all = looks_->choices();
        std::string line;
        // The marks of a race stay, such as horns, also on the undead.
        const RaceKind* race = raceOf(outfit, name);
        NameLuck own("marks " + nameAtHost(name));
        if (race) {
            for (const auto& [look, titles] : race->looks) line += (line.empty() ? "" : ";") + look + "=" + titles[own.below(titles.size())];
        }
        for (const auto& [look, titles] : outfit.looks) {
            if (race && race->looks.contains(look)) continue;
            const auto found = std::find_if(all.begin(), all.end(), [&wanted = look](const auto& one) { return one.first == wanted; });
            if (found == all.end() || found->second.empty()) continue;
            const auto& from = titles.empty() ? found->second : titles;
            line += (line.empty() ? "" : ";") + look + "=" + from[luck.below(from.size())];
        }
        std::string worn;
        for (const auto& [place, thing] : equipped(outfit, name)) {
            if (!isHand(place)) worn += (worn.empty() ? "" : "/") + thing;
        }
        if (!worn.empty()) line += (line.empty() ? "" : ";") + ("worn=" + worn);
        return line;
    }
    [[nodiscard]] const RaceKind* raceOf(const Outfit& outfit, const std::string& name) const {
        if (!outfit.races || races_.empty()) return nullptr;
        double sum = 0;
        for (const auto& one : races_) sum += one.share;
        NameLuck luck("race " + nameAtHost(name));
        double left = static_cast<double>(luck.below(10000)) / 10000 * sum;
        for (const auto& one : races_) {
            if ((left -= one.share) < 0) return &one;
        }
        return &races_.back();
    }
    // Places and what is there, without those where nothing is.
    [[nodiscard]] std::vector<std::pair<std::string, std::string>> equipped(const Outfit& outfit, const std::string& name) const {
        NameLuck luck("worn " + nameAtHost(name));
        std::vector<std::pair<std::string, std::string>> all;
        for (const auto& [place, things] : outfit.equips) {
            const std::string& thing = things.at(luck.below(things.size()));
            if (thing != "nothing") all.push_back({place, thing});
        }
        return all;
    }
    [[nodiscard]] std::string nameAtHost(const std::string& name) const { return network_->role() == NetworkRole::guest ? network_->nameThere(name) : name; }

    std::map<std::pair<std::string, std::string>, Outfit> outfits_; // by scene and object
    std::set<ObjectId> dressed_;
    std::vector<RaceKind> races_;
    std::set<std::string> raced_; // objects whose values have what their race adds
    std::string scene_, shown_;
    std::mt19937 random_{std::random_device{}()};
    Commands* commands_ = nullptr;
    Equipment* equipment_ = nullptr;
    Assembly* assembly_ = nullptr;
    Gameplay* gameplay_ = nullptr;
    Holding* holding_ = nullptr;
    Looks* looks_ = nullptr;
    Network* network_ = nullptr;
    People* people_ = nullptr;
    GameParts* parts_ = nullptr;
    Project* project_ = nullptr;
};

} // namespace

std::unique_ptr<Module> makeOutfits() { return std::make_unique<OutfitsModule>(); }

} // namespace accursed
