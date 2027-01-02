// Made by AI
#include "accursed/races/races.hpp"

#include <algorithm>
#include <cmath>
#include <map>
#include <optional>
#include <set>
#include <sstream>
#include <utility>

#include "accursed/attributes/attributes.hpp"
#include "accursed/commands/commands.hpp"
#include "accursed/gameplay/gameplay.hpp"
#include "accursed/interface/interface.hpp"
#include "accursed/kernel/kernel.hpp"
#include "accursed/looks/looks.hpp"
#include "accursed/people/people.hpp"
#include "accursed/project/project.hpp"

namespace accursed {

namespace {

// ---- Numbers worth changing ----
constexpr double looksEvery = 0.25;     // seconds between two looks at what is on top of the race
constexpr std::size_t longestLine = 46; // letters in the menu

const std::string pageName = "races";
using Gifts = std::map<std::string, double>;

std::map<std::string, std::string> looksIn(const std::string& text) {
    std::map<std::string, std::string> all;
    std::istringstream from(text);
    for (std::string one; std::getline(from, one, ';');) {
        if (const auto is = one.find('='); is != std::string::npos) all[one.substr(0, is)] = one.substr(is + 1);
    }
    return all;
}
std::string lineOf(const std::map<std::string, std::string>& looks) {
    std::string line;
    for (const auto& [look, title] : looks) line += (line.empty() ? "" : ";") + look + "=" + title;
    return line;
}
// In the middle of a line.
std::string small(std::string text) {
    if (!text.empty() && text[0] >= 'A' && text[0] <= 'Z') text[0] = static_cast<char>(text[0] - 'A' + 'a');
    return text;
}
std::string inLines(const std::string& text) {
    std::string all;
    std::size_t length = 0;
    std::istringstream words(text);
    for (std::string word; words >> word; length += word.size() + 1) {
        if (length > 0 && length + word.size() > longestLine) all += "\n", length = 0;
        all += (length == 0 ? "" : " ") + word;
    }
    return all;
}

class RacesModule final : public Module, public Races, public GamePart {
public:
    ModuleInfo info() const override {
        return {"AI_accursed-races", {0, 1}, {{"races", {1, 0}}},
                {{"commands", {1, 0}}, {"interface", {1, 5}}, {"gameplay", {1, 0}}, {"attributes", {1, 0}}, {"looks", {1, 6}}, {"people", {1, 8}}, {"game parts", {1, 2}}}};
    }

    void start(Kernel& kernel) override {
        commands_ = &kernel.get<Commands>();
        interface_ = &kernel.get<Interface>();
        gameplay_ = &kernel.get<Gameplay>();
        attributes_ = &kernel.get<Attributes>();
        looks_ = &kernel.get<Looks>();
        people_ = &kernel.get<People>();
        parts_ = &kernel.get<GameParts>();
        parts_->add(*this);
        commands_->add({"choose race", "choose race <race>: the player has another race from now on, such as: choose race elf", [this](const std::string& name, const Doer&) { choose(name); }, [this](const std::string& name) {
            if (!forPlayers(name)) throw CommandError("There is no [race " + name + "] that players can choose");
        }});
        commands_->addReader([this](const std::string& name, const Doer&) -> std::optional<std::string> {
            if (races_.empty()) return std::nullopt;
            if (name == "race") return race_;
            if (name == "race title") return title();
            if (!name.starts_with("layer ")) return std::nullopt;
            return on_.contains(name.substr(6)) ? "yes" : "no";
        });
        kernel.provide<Races>(*this);
    }
    void stop() noexcept override {
        looks_->removePage(pageName);
        parts_->remove(*this);
        races_.clear();
        blends_.clear();
        project_ = nullptr;
    }

    // ---- The contract ----

    std::string race() const override { return race_; }
    void choose(const std::string& name) override {
        const RaceKind* next = forPlayers(name);
        if (!next) throw CommandError("There is no [race " + name + "] that players can choose");
        if (name == race_) return;
        auto now = looksIn(looks_->chosen());
        // What came with the race before goes with it, unless the player wanted something else there.
        if (const RaceKind* before = forPlayers(race_)) {
            for (const auto& [look, title] : before->looks) {
                if (const auto found = now.find(look); found != now.end() && found->second == title.front()) now.erase(found);
            }
        }
        race_ = name;
        for (const auto& [look, title] : next->looks) now[look] = title.front();
        looks_->choose(lineOf(now));
        left_ = 0;
    }
    std::vector<std::string> layers() const override { return {on_.begin(), on_.end()}; }
    std::string title() const override {
        const RaceKind* race = forPlayers(race_);
        if (!race) return "";
        if (on_.size() == 1) {
            if (const BlendKind* blend = blendOf(race_, *on_.begin()); blend && !blend->title.empty()) return say(blend->title);
        }
        std::string all = say(race->title);
        for (const auto& name : on_) all += ", " + say(named(name)->title);
        return all;
    }

    // ---- As a part of the game ----

    void check(const GameData&) override {
        races_ = people_->races();
        blends_ = people_->blends();
        std::erase_if(races_, [](const RaceKind& one) { return !one.forPlayers; });
        for (const auto& one : races_) {
            checkGifts(one.gives, one.file, one.line);
            for (const auto& line : {one.whenChosen, one.whenLeft, one.when.empty() ? std::string() : "if " + one.when + ": pause"}) try {
                if (!line.empty()) commands_->check(line);
            } catch (const std::exception& problem) {
                throw ProjectError(one.file, one.line, problem.what());
            }
        }
        for (const auto& one : blends_) checkGifts(one.gives, one.file, one.line);
        const auto first = std::find_if(races_.begin(), races_.end(), [](const RaceKind& one) { return !one.layer; });
        if (first == races_.end()) races_.clear();
        usual_ = first == races_.end() ? "" : first->name;
        if (!forPlayers(race_)) race_ = usual_;
        std::erase_if(on_, [this](const std::string& name) { return !named(name); });
        if (races_.empty()) looks_->removePage(pageName);
        else looks_->addPage(pageName, {"Race", [this](MenuData& menu) { fill(menu); }, [this] { again(); }});
    }

    void enter(Project& project, const RunningScene&) override {
        project_ = &project;
        left_ = looksEvery; // a new game may open the menu first
    }
    void leave() override { project_ = nullptr; }

    void save(SaveData& to) const override {
        if (races_.empty()) return;
        to["races"]["race"] = race_;
        to["races"]["settled"] = settled_;
        for (const auto& name : on_) to["races on"][name] = "yes";
        for (const auto& [value, number] : given_) to["races give"][value] = textOf(number);
    }
    void restore(const SaveData& from) override {
        const auto group = [&](const std::string& name) {
            const auto found = from.find(name);
            return found == from.end() ? SaveData::mapped_type{} : found->second;
        };
        const auto own = group("races");
        // A new world begins with the race that was chosen in the one before, as with looks.
        if (const auto found = own.find("race"); found != own.end()) race_ = forPlayers(found->second) ? found->second : usual_;
        else if (!from.empty() && from.contains("looks")) race_ = usual_;
        const auto settled = own.find("settled");
        settled_ = settled == own.end() ? "" : settled->second;
        on_.clear();
        for (const auto& [name, yes] : group("races on")) {
            if (named(name)) on_.insert(name);
        }
        // The values were saved with this in them, so only what the files changed since then is new.
        given_.clear();
        for (const auto& [value, number] : group("races give")) {
            if (gameplay_->values().contains(value)) given_[value] = numberIn(number).value_or(0);
        }
        shown_.reset();
        left_ = 0;
    }

    void tick(double seconds) override {
        // While somebody still chooses, nothing begins.
        if (!project_ || races_.empty() || looks_->isOpen() || interface_->menu()) return;
        if ((left_ -= seconds) > 0) return;
        left_ = looksEvery;
        const Doer doer{project_->currentScene(), project_->player(), 0};
        std::set<std::string> on;
        for (const auto& one : races_) {
            if (one.layer && commands_->isSo(one.when, doer)) on.insert(one.name);
        }
        const std::set<std::string> before = std::exchange(on_, on);
        settle();
        showLayers();
        const auto run = [&](const RaceKind* kind, bool begins) {
            const std::string line = !kind ? "" : begins ? kind->whenChosen : kind->whenLeft;
            if (!line.empty()) (void)commands_->run(line, doer);
        };
        if (settled_ != race_) {
            const std::string was = std::exchange(settled_, race_);
            run(named(was), false);
            run(named(race_), true);
        }
        for (const auto& name : before) if (!on.contains(name)) run(named(name), false);
        for (const auto& name : on) if (!before.contains(name)) run(named(name), true);
    }

private:
    [[nodiscard]] std::string say(const std::string& text) const { return interface_->translate(text); }
    [[nodiscard]] const RaceKind* named(const std::string& name) const {
        const auto found = std::find_if(races_.begin(), races_.end(), [&](const RaceKind& one) { return one.name == name; });
        return found == races_.end() ? nullptr : &*found;
    }
    [[nodiscard]] const RaceKind* forPlayers(const std::string& name) const {
        const RaceKind* one = named(name);
        return one && !one->layer ? one : nullptr;
    }
    [[nodiscard]] const BlendKind* blendOf(const std::string& race, const std::string& layer) const {
        const auto found = std::find_if(blends_.begin(), blends_.end(), [&](const BlendKind& one) { return one.race == race && one.layer == layer; });
        return found == blends_.end() ? nullptr : &*found;
    }
    void checkGifts(const std::vector<std::pair<std::string, double>>& gives, const std::string& file, int line) const {
        for (const auto& [value, number] : gives) {
            if (!gameplay_->values().contains(value)) throw ProjectError(file, line, "There is no [value " + value + "]");
        }
    }

    // Puts what the race gives into the values of the game, on top of what is there for other reasons.
    void settle() {
        Gifts now;
        const auto add = [&](const std::vector<std::pair<std::string, double>>& gives) {
            for (const auto& [value, number] : gives) now[value] += number;
        };
        if (const RaceKind* race = forPlayers(race_)) add(race->gives);
        for (const auto& name : on_) {
            add(named(name)->gives);
            if (const BlendKind* blend = blendOf(race_, name)) add(blend->gives);
        }
        if (now == given_) return;
        Gifts change = now;
        for (const auto& [value, number] : std::exchange(given_, now)) change[value] -= number;
        for (const auto& [value, by] : change) {
            if (by != 0 && gameplay_->values().contains(value)) gameplay_->setValue(value, gameplay_->value(value) + by);
        }
    }
    // Such as red eyes on a vampire. What the race always looks like stays.
    void showLayers() {
        std::map<std::string, std::string> over;
        const RaceKind* race = forPlayers(race_);
        for (const auto& name : on_) {
            for (const auto& [look, title] : named(name)->looks) {
                if (race && std::find(race->marks.begin(), race->marks.end(), look) == race->marks.end()) over[look] = title.front();
            }
        }
        const std::string line = lineOf(over);
        if (shown_ == line) return;
        shown_ = line;
        looks_->setOver(line);
    }

    // ---- The page of the menu ----

    [[nodiscard]] std::string giftsOf(const std::vector<std::pair<std::string, double>>& gives) const {
        std::string all;
        for (const auto& [value, number] : gives) {
            const auto& kinds = attributes_->all();
            const auto found = std::find_if(kinds.begin(), kinds.end(), [&name = value](const AttributeKind& one) { return one.name == name; });
            const auto own = gameplay_->values().find(value);
            const bool titled = own != gameplay_->values().end() && !own->second.title.empty() && own->second.title != value;
            if (found == kinds.end() && !titled) continue;
            all += (all.empty() ? "" : ", ") + std::string(number > 0 ? "+" : "") + textOf(number) + (found == kinds.end() ? "" : found->unit) + " " + (titled ? say(own->second.title) : small(say(found->title)));
            // Without a title for it, the text of the race should tell.
        }
        return all;
    }
    void fill(MenuData& menu) {
        const RaceKind* now = forPlayers(race_);
        if (!now) return;
        menu.text = inLines(say(now->text));
        if (const std::string gifts = giftsOf(now->gives); !gifts.empty()) menu.text += (menu.text.empty() ? "" : "\n\n") + inLines(gifts);
        for (const auto& name : on_) {
            const BlendKind* blend = blendOf(race_, name);
            if (blend && !blend->text.empty()) menu.text += "\n\n" + inLines(say(blend->title.empty() ? named(name)->title : blend->title) + ": " + say(blend->text));
        }
        MenuChoice line{"Race"};
        line.value = [this] { const RaceKind* kind = forPlayers(race_); return kind ? say(kind->title) : std::string(); };
        line.turned = [this](int by) {
            std::vector<std::string> names;
            for (const auto& one : races_) if (!one.layer) names.push_back(one.name);
            const auto count = static_cast<int>(names.size()), at = static_cast<int>(std::find(names.begin(), names.end(), race_) - names.begin());
            choose(names[static_cast<std::size_t>((at + by + count) % count)]);
        };
        menu.choices.push_back(std::move(line));
    }
    // Everything else about the character was changed at once.
    void again() {
        const RaceKind* now = forPlayers(race_);
        if (!now) return;
        auto looks = looksIn(looks_->chosen());
        for (const auto& [look, title] : now->looks) looks[look] = title.front();
        looks_->choose(lineOf(looks));
    }

    Commands* commands_ = nullptr;
    Interface* interface_ = nullptr;
    Gameplay* gameplay_ = nullptr;
    Attributes* attributes_ = nullptr;
    Looks* looks_ = nullptr;
    People* people_ = nullptr;
    GameParts* parts_ = nullptr;
    Project* project_ = nullptr;
    std::vector<RaceKind> races_; // for players only
    std::vector<BlendKind> blends_;
    std::string usual_, race_;
    std::string settled_;          // the race whose commands were done
    std::set<std::string> on_;     // layers
    Gifts given_;                  // is in the values now
    std::optional<std::string> shown_;
    double left_ = 0;
};

} // namespace

std::unique_ptr<Module> makeRaces() { return std::make_unique<RacesModule>(); }

} // namespace accursed
