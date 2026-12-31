// Made by AI
#include "accursed/gameplay/gameplay.hpp"

#include <algorithm>
#include <cmath>
#include <functional>
#include <set>
#include <sstream>
#include <utility>

#include "accursed/commands/commands.hpp"
#include "accursed/input/input.hpp"
#include "accursed/interface/interface.hpp"
#include "accursed/kernel/kernel.hpp"
#include "accursed/project/project.hpp"
#include "accursed/world/geometry.hpp"
#include "accursed/world/world_module.hpp"

namespace accursed {

namespace {

constexpr double nearestReach = 3; // meters from the player to what "nearest" means

// One [talk]: somebody says something, and the player answers.
struct TalkKind {
    struct Answer {
        std::string text, commands, file;
        int line = 0;
    };
    std::string name, who, text, then;
    std::vector<Answer> answers;
};

// One [ability]: something the player can do with a key.
struct AbilityKind {
    std::string name, title, commands, needs;
    std::vector<std::string> keys;
    std::vector<Amount> costs;
    double wait = 0; // seconds until it can be done again
};

std::string titleOf(Fields& fields, const Section& section) {
    std::string usual = section.name;
    if (!usual.empty() && usual[0] >= 'a' && usual[0] <= 'z') usual[0] = static_cast<char>(usual[0] - 'a' + 'A');
    return fields.text("title", usual);
}

class GameplayModule final : public Module, public Gameplay, public GamePart {
public:
    ModuleInfo info() const override {
        return {"AI_accursed-gameplay", {0, 1}, {{"gameplay", {1, 1}}}, {{"world", {1, 0}}, {"input", {1, 0}}, {"commands", {1, 0}}, {"game parts", {1, 0}}, {"interface", {1, 0}}}};
    }

    void start(Kernel& kernel) override {
        world_ = &kernel.get<World>();
        input_ = &kernel.get<Input>();
        interface_ = &kernel.get<Interface>();
        commands_ = &kernel.get<Commands>();
        messages_ = &kernel.messages();
        parts_ = &kernel.get<GameParts>();
        parts_->add(*this);
        actions_ = kernel.messages().subscribe<ActionChanged>([this](const ActionChanged& change) {
            if (change.down && change.action.starts_with("ability ") && project_ && !project_->paused()) (void)commands_->run("use ability " + change.action.substr(8), doer());
        });
        addCommands();
        kernel.provide<Gameplay>(*this);
    }

    void stop() noexcept override {
        parts_->remove(*this);
        actions_.reset();
        project_ = nullptr;
        kinds_ = {};
        values_.clear();
        own_.clear();
        counts_.clear();
        quests_.clear();
        ready_.clear();
    }

    // ---- The contract ----

    double value(const std::string& name, const std::string& object) const override {
        const ValueKind& kind = valueKind(name);
        if (object.empty()) return values_.contains(name) ? values_.at(name) : kind.start;
        const auto found = own_.find({object, name});
        return found == own_.end() ? kind.start : found->second;
    }

    void putValue(const std::string& name, double number, const std::string& object) override { (void)change(valueKind(name), name, number, object); }
    void setValue(const std::string& name, double number, const std::string& object) override {
        const ValueKind kind = valueKind(name); // a copy, because commands can change everything
        if (!change(kind, name, number, object)) return;
        number = value(name, object);
        const PlacedObject* owner = object.empty() || !project_ ? nullptr : project_->find(object);
        const Doer who{scene_, project_ ? project_->player() : 0, owner ? owner->id : 0};
        if (!kind.whenChanged.empty()) (void)commands_->run(kind.whenChanged, who);
        if (kind.least && number == *kind.least && !kind.whenLeast.empty()) (void)commands_->run(kind.whenLeast, who);
        if (kind.most && number == *kind.most && !kind.whenMost.empty()) (void)commands_->run(kind.whenMost, who);
    }
    const std::map<std::string, ValueKind>& values() const override { return kinds_.values; }

    int count(const std::string& item) const override {
        (void)itemKind(item);
        const auto found = counts_.find(item);
        return found == counts_.end() ? 0 : found->second;
    }
    int give(const std::string& item, int count) override {
        const int before = this->count(item), now = before + count;
        if (now < 0) return 0;
        const int kept = std::min(now, std::max(itemKind(item).most, before));
        if (kept == before) return 0;
        counts_[item] = kept;
        messages_->publish(ValueChanged{item, "", static_cast<double>(before), static_cast<double>(kept)});
        return kept - before;
    }
    const std::map<std::string, ItemKind>& items() const override { return kinds_.items; }

    bool canCraft(const std::string& recipe) const override {
        const RecipeKind& kind = named(kinds_.recipes, recipe, "recipe");
        return std::all_of(kind.needs.begin(), kind.needs.end(), [&](const Amount& need) { return count(need.item) >= need.count; });
    }
    // Whether every result still fits after the ingredients are taken. Otherwise crafting would use them up and lose the result.
    [[nodiscard]] bool resultsFit(const RecipeKind& kind) const {
        std::map<std::string, int> after = counts_;
        const auto countIn = [&](const std::string& item) {
            const auto found = after.find(item);
            return found == after.end() ? 0 : found->second;
        };
        for (const auto& need : kind.needs) after[need.item] -= need.count;
        for (const auto& made : kind.makes) {
            const int before = countIn(made.item), now = before + made.count;
            const int kept = std::min(now, std::max(itemKind(made.item).most, before));
            if (kept < now) return false;
            after[made.item] = kept;
        }
        return true;
    }
    bool craft(const std::string& recipe) override {
        if (!canCraft(recipe)) return false;
        const RecipeKind kind = named(kinds_.recipes, recipe, "recipe");
        if (!resultsFit(kind)) return false;
        for (const auto& need : kind.needs) (void)give(need.item, -need.count);
        for (const auto& made : kind.makes) (void)give(made.item, made.count);
        return true;
    }

    QuestState quest(const std::string& name) const override {
        const QuestKind& kind = named(kinds_.quests, name, "quest");
        const auto found = quests_.find(name);
        return found != quests_.end() ? found->second : kind.starts ? QuestState::open : QuestState::hidden;
    }
    void setQuest(const std::string& name, QuestState state) override {
        if (quest(name) == state) return;
        quests_[name] = state;
        messages_->publish(QuestChanged{name, state});
        const std::string line = named(kinds_.quests, name, "quest").whenDone;
        if (state == QuestState::done && !line.empty()) (void)commands_->run(line, doer());
    }

    // ---- As a part of the game ----

    std::vector<std::string> sections() const override { return {"value", "item", "recipe", "quest", "talk", "ability"}; }

    void load(const GameData& game) override {
        Kinds all;
        std::set<std::string> names;
        for (const auto& [scene, section] : game.others) {
            const std::string& kind = section.kind;
            const std::vector<std::string> mine = sections();
            if (std::find(mine.begin(), mine.end(), kind) == mine.end()) continue;
            const auto wrong = [&section = section](const std::string& what) { throw ProjectError(section.file, section.line, what); };
            if (section.name.empty()) wrong("This needs a name, such as [" + kind + " gold]");
            // Values and items are both used by their name alone, so they cannot share one.
            if (!names.insert((kind == "item" ? "value" : kind) + " " + section.name).second) wrong("There are two of these named '" + section.name + "'");
            Fields fields(section);
            if (kind == "value") {
                ValueKind made{.name = section.name, .title = titleOf(fields, section)};
                made.start = fields.number("start", 0);
                if (fields.find("least")) made.least = fields.number("least", 0);
                if (fields.find("most")) made.most = fields.number("most", 0);
                made.eachSecond = fields.number("each second", 0);
                made.resets = fields.yes("resets", false);
                made.whenLeast = fields.text("when least", "");
                made.whenMost = fields.text("when most", "");
                made.whenChanged = fields.text("when changed", "");
                if (!made.whenLeast.empty() && !made.least) wrong("'when least' needs a 'least' as well");
                if (!made.whenMost.empty() && !made.most) wrong("'when most' needs a 'most' as well");
                all.lines.push_back({made.whenLeast, section});
                all.lines.push_back({made.whenMost, section});
                all.lines.push_back({made.whenChanged, section});
                all.values[section.name] = made;
            } else if (kind == "item") {
                ItemKind made{.name = section.name, .title = titleOf(fields, section)};
                made.text = fields.text("text", "");
                const double most = fields.number("most", made.most);
                if (most < 1 || most > 1e6) wrong("'most' should be from 1 to 1000000");
                made.most = static_cast<int>(most);
                made.whenUsed = fields.text("when used", "");
                made.usedUp = fields.yes("used up", true);
                all.lines.push_back({made.whenUsed, section});
                all.items[section.name] = made;
            } else if (kind == "recipe") {
                RecipeKind made{.name = section.name, .title = titleOf(fields, section)};
                made.needs = amounts(fields.text("needs", ""), section);
                made.makes = amounts(fields.text("makes", section.name), section);
                all.recipes[section.name] = made;
            } else if (kind == "quest") {
                QuestKind made{.name = section.name, .title = titleOf(fields, section)};
                made.text = fields.text("text", "");
                made.doneWhen = fields.text("done when", "");
                made.whenDone = fields.text("when done", "");
                made.starts = fields.yes("starts", true);
                all.lines.push_back({made.whenDone, section});
                if (!made.doneWhen.empty()) all.lines.push_back({"if " + made.doneWhen + ": close", section});
                all.quests[section.name] = made;
            } else if (kind == "talk") {
                TalkKind made{.name = section.name};
                made.who = fields.text("who", "");
                made.text = fields.text("text", "");
                made.then = fields.text("then", "");
                if (made.text.empty()) wrong("A talk needs a 'text'");
                all.lines.push_back({made.then, section});
                for (int number = 1; number <= 9; ++number) {
                    const Setting* setting = fields.find("answer " + std::to_string(number));
                    if (!setting) continue;
                    // The words, and what happens then: "Yes: talk yes"
                    const auto colon = setting->value.find(": ");
                    TalkKind::Answer answer{trimmed(setting->value.substr(0, colon)), colon == std::string::npos ? "" : trimmed(setting->value.substr(colon + 2)), setting->file, setting->line};
                    Section at = section;
                    at.line = setting->line;
                    all.lines.push_back({answer.commands, at});
                    made.answers.push_back(answer);
                }
                all.talks[section.name] = made;
            } else {
                AbilityKind made{.name = section.name, .title = titleOf(fields, section)};
                try {
                    made.keys = parseKeys(lowercase(fields.text("key", "none")));
                } catch (const InputError& error) {
                    wrong(error.what());
                }
                made.commands = fields.text("do", "");
                made.needs = fields.text("needs", "");
                made.costs = amounts(fields.text("costs", ""), section);
                made.wait = fields.number("wait", 0);
                if (made.commands.empty()) wrong("An ability needs 'do', with the commands it is for");
                all.lines.push_back({made.commands, section});
                if (!made.needs.empty()) all.lines.push_back({"if " + made.needs + ": close", section});
                all.abilities[section.name] = made;
            }
            fields.finish();
        }
        for (const auto& [name, recipe] : all.recipes) {
            for (const auto* list : {&recipe.needs, &recipe.makes}) {
                for (const auto& amount : *list) {
                    if (!all.items.contains(amount.item)) throw ProjectError("[recipe " + name + "]: There is no [item " + amount.item + "]");
                }
            }
        }
        for (const auto& [name, ability] : all.abilities) {
            for (const auto& cost : ability.costs) {
                if (!all.items.contains(cost.item) && !all.values.contains(cost.item)) throw ProjectError("[ability " + name + "]: There is no value or item named '" + cost.item + "'");
            }
        }
        kinds_ = std::move(all);
        for (const auto& [name, ability] : kinds_.abilities) input_->setAction({"ability " + name, ability.title, ability.keys});
    }

    void check(const GameData&) override {
        for (const auto& [line, section] : kinds_.lines) {
            if (line.empty()) continue;
            try {
                commands_->check(line);
            } catch (const std::exception& error) {
                throw ProjectError(section.file, section.line, error.what());
            }
        }
    }

    void enter(Project& project, const RunningScene& scene) override {
        project_ = &project;
        scene_ = scene.name;
        own_.clear();
        for (const auto& [name, kind] : kinds_.values) {
            if (kind.resets) values_.erase(name);
        }
    }
    void leave() override { scene_.clear(); }

    void save(SaveData& to) const override {
        for (const auto& [name, number] : values_) to["values"][name] = textOf(number);
        for (const auto& [name, count] : counts_) to["items"][name] = std::to_string(count);
        for (const auto& [name, state] : quests_) to["quests"][name] = state == QuestState::done ? "done" : state == QuestState::open ? "open" : "hidden";
        for (const auto& [key, number] : own_) to["values of objects"][key.first + "|" + key.second] = textOf(number);
    }
    void restore(const SaveData& from) override {
        const auto each = [&](const std::string& group, const auto& take) {
            const auto found = from.find(group);
            if (found == from.end()) return;
            for (const auto& [name, text] : found->second) take(name, text);
        };
        values_.clear();
        counts_.clear();
        quests_.clear();
        own_.clear();
        each("values", [&](const std::string& name, const std::string& text) {
            if (kinds_.values.contains(name)) values_[name] = numberIn(text).value_or(0);
        });
        each("items", [&](const std::string& name, const std::string& text) {
            if (const auto kind = kinds_.items.find(name); kind != kinds_.items.end()) counts_[name] = static_cast<int>(std::clamp(numberIn(text).value_or(0), 0.0, 1e6));
        });
        each("quests", [&](const std::string& name, const std::string& text) {
            if (kinds_.quests.contains(name)) quests_[name] = text == "done" ? QuestState::done : text == "open" ? QuestState::open : QuestState::hidden;
        });
        each("values of objects", [&](const std::string& key, const std::string& text) {
            const auto line = key.find('|');
            if (line != std::string::npos && kinds_.values.contains(key.substr(line + 1))) own_[{key.substr(0, line), key.substr(line + 1)}] = numberIn(text).value_or(0);
        });
    }

    void tick(double seconds) override {
        if (!project_ || project_->paused()) return;
        for (auto& [name, left] : ready_) left -= seconds;
        std::erase_if(ready_, [](const auto& entry) { return entry.second <= 0; });
        // Copies, because what happens can change everything.
        for (const auto& [name, kind] : std::map(kinds_.values)) {
            if (kind.eachSecond == 0) continue;
            setValue(name, value(name, "") + kind.eachSecond * seconds, "");
            for (const auto& [key, number] : std::map(own_)) {
                if (key.second == name && project_->find(key.first)) setValue(name, number + kind.eachSecond * seconds, key.first);
            }
        }
        for (const auto& [name, kind] : std::map(kinds_.quests)) {
            if (kind.doneWhen.empty() || quest(name) != QuestState::open) continue;
            try {
                if (commands_->isSo(kind.doneWhen, doer())) setQuest(name, QuestState::done);
            } catch (const std::exception&) {
                // Something it is about is not there now.
            }
        }
    }

private:
    // Whether it is another number now.
    bool change(const ValueKind& kind, const std::string& name, double number, const std::string& object) {
        if (kind.least) number = std::max(number, *kind.least);
        if (kind.most) number = std::min(number, *kind.most);
        const double before = value(name, object);
        if (object.empty()) values_[name] = number;
        else own_[{object, name}] = number;
        if (number == before) return false;
        messages_->publish(ValueChanged{name, object, before, number});
        return true;
    }

    struct Kinds {
        std::map<std::string, ValueKind> values;
        std::map<std::string, ItemKind> items;
        std::map<std::string, RecipeKind> recipes;
        std::map<std::string, QuestKind> quests;
        std::map<std::string, TalkKind> talks;
        std::map<std::string, AbilityKind> abilities;
        std::vector<std::pair<std::string, Section>> lines; // of commands, to check
    };

    template <typename Kind>
    static const Kind& named(const std::map<std::string, Kind>& all, const std::string& name, const std::string& what) {
        const auto found = all.find(name);
        if (found == all.end()) throw CommandError("There is no [" + what + " " + name + "]");
        return found->second;
    }
    [[nodiscard]] const ValueKind& valueKind(const std::string& name) const { return named(kinds_.values, name, "value"); }
    [[nodiscard]] const ItemKind& itemKind(const std::string& name) const { return named(kinds_.items, name, "item"); }

    [[nodiscard]] Doer doer() const { return {scene_, project_ ? project_->player() : 0, 0}; }

    // "2 wood, iron" is two of the first and one of the second.
    static std::vector<Amount> amounts(const std::string& text, const Section& section) {
        std::vector<Amount> all;
        std::istringstream pieces(text);
        for (std::string piece; std::getline(pieces, piece, ',');) {
            const auto [first, rest] = firstWord(piece);
            const auto number = numberIn(first);
            if (first.empty() || (number && (rest.empty() || *number < 1 || *number > 1e6 || *number != std::floor(*number)))) throw ProjectError(section.file, section.line, "'" + trimmed(text) + "' should be a list such as 2 wood, 1 iron");
            all.push_back(number ? Amount{rest, static_cast<int>(*number)} : Amount{trimmed(piece), 1});
        }
        return all;
    }

    // "3 coins to wolf" is a number, a name, and the object it is about, or "" for the game's own.
    struct Change {
        double number = 1;
        std::string name, object;
    };
    static Change changeIn(const std::string& rest, const std::string& example) {
        const auto [first, after] = firstWord(rest);
        const auto number = numberIn(first);
        if (!number || after.empty()) throw CommandError("This needs a number and a name, such as '" + example + "'");
        Change change{*number, after, ""};
        if (const auto to = after.find(" to "); to != std::string::npos) {
            change.name = trimmed(after.substr(0, to));
            change.object = trimmed(after.substr(to + 4));
        }
        return change;
    }

    // The name of the object that "this", "player", "nearest" or its own name stands for.
    [[nodiscard]] std::string objectNamed(const std::string& text, const Doer& doer) const {
        if (text.empty() || !project_) return "";
        ObjectId id = text == "this" ? doer.object : text == "player" ? doer.player : 0;
        if (text == "nearest") {
            const Scene& scene = *world_->findScene(scene_);
            double nearest = nearestReach;
            for (const auto& object : project_->objects()) {
                if (!object.data->npc || object.id == doer.object || !scene.has(object.id) || !scene.has(doer.player)) continue;
                const Vec3 way = geometry::minus(scene.placement(object.id).position, scene.placement(doer.player).position);
                const double distance = std::sqrt(geometry::dot(way, way));
                if (distance >= nearest) continue;
                nearest = distance;
                id = object.id;
            }
            if (id == 0) return "";
        }
        for (const auto& object : project_->objects()) {
            if (id != 0 ? object.id == id : object.name == text) return object.name;
        }
        throw CommandError("There is no object named '" + text + "' here");
    }

    void addCommands() {
        const auto checkValue = [this](const std::string& rest) { (void)valueKind(changeIn(rest, "add 1 coins").name); };
        commands_->add({"add", "add <number> <value>: changes a value. Add 'to <object>' for one object's own. That can also be this, player or nearest", [this](const std::string& rest, const Doer& who) {
            const Change change = changeIn(rest, "add 1 coins");
            const std::string object = objectNamed(change.object, who);
            if (object.empty() && change.object == "nearest") return; // nobody is near enough
            setValue(change.name, value(change.name, object) + change.number, object);
        }, checkValue});
        commands_->add({"set", "set <value> to <number>: changes a value", [this](const std::string& rest, const Doer& who) {
            const auto [name, number] = nameAndNumber(rest);
            const auto of = name.find(" of ");
            setValue(name.substr(0, of), number, of == std::string::npos ? "" : objectNamed(name.substr(of + 4), who));
        }, [this](const std::string& rest) {
            const std::string name = nameAndNumber(rest).first;
            (void)valueKind(name.substr(0, name.find(" of ")));
        }});
        const auto checkItem = [this](const std::string& rest) { (void)itemKind(changeIn(rest, "give 1 key").name); };
        commands_->add({"give", "give <number> <item>: the player gets it", [this](const std::string& rest, const Doer&) {
            const Change change = changeIn(rest, "give 1 key");
            (void)give(change.name, static_cast<int>(std::clamp(change.number, 0.0, 1e6)));
        }, checkItem});
        commands_->add({"take", "take <number> <item>: the player loses it, or as many as there are", [this](const std::string& rest, const Doer&) {
            const Change change = changeIn(rest, "take 1 key");
            (void)give(change.name, -std::min(static_cast<int>(std::clamp(change.number, 0.0, 1e6)), count(change.name)));
        }, checkItem});
        commands_->add({"use item", "use item <item>: does what the item is for", [this](const std::string& rest, const Doer& who) {
            const ItemKind kind = itemKind(rest);
            if (count(rest) < 1) throw CommandError("The player has no " + kind.title);
            if (kind.whenUsed.empty()) return;
            if (kind.usedUp) (void)give(rest, -1);
            (void)commands_->run(kind.whenUsed, who);
        }, [this](const std::string& rest) { (void)itemKind(rest); }});
        commands_->add({"craft", "craft <recipe>: makes something from items", [this](const std::string& rest, const Doer&) {
            if (!craft(rest)) interface_->say(interface_->translate("You do not have everything for that"));
        }, [this](const std::string& rest) { (void)named(kinds_.recipes, rest, "recipe"); }});
        commands_->add({"start quest", "start quest <quest>: shows a quest that was hidden", [this](const std::string& rest, const Doer&) {
            if (quest(rest) == QuestState::hidden) setQuest(rest, QuestState::open);
        }, [this](const std::string& rest) { (void)named(kinds_.quests, rest, "quest"); }});
        commands_->add({"finish quest", "finish quest <quest>: this quest is done", [this](const std::string& rest, const Doer&) { setQuest(rest, QuestState::done); }, [this](const std::string& rest) { (void)named(kinds_.quests, rest, "quest"); }});
        commands_->add({"talk", "talk <talk>: starts a conversation", [this](const std::string& rest, const Doer& who) { talk(rest, who); }, [this](const std::string& rest) { (void)named(kinds_.talks, rest, "talk"); }});
        commands_->add({"use ability", "use ability <ability>: the same as its key", [this](const std::string& rest, const Doer& who) { useAbility(rest, who); }, [this](const std::string& rest) { (void)named(kinds_.abilities, rest, "ability"); }});
        commands_->add({"inventory", "inventory: shows what the player carries", [this](const std::string&, const Doer& who) { showItems(who); }, {}});
        commands_->add({"crafting", "crafting: shows what the player can make", [this](const std::string&, const Doer&) { showRecipes(); }, {}});
        commands_->add({"quests", "quests: shows the quests that are open and done", [this](const std::string&, const Doer&) { showQuests(); }, {}});
        commands_->addReader([this](const std::string& name, const Doer& who) -> std::optional<std::string> {
            if (kinds_.values.contains(name)) return textOf(value(name, ""));
            if (kinds_.items.contains(name)) return std::to_string(count(name));
            if (name.starts_with("quest ") && kinds_.quests.contains(name.substr(6))) {
                const QuestState state = quest(name.substr(6));
                return state == QuestState::done ? "done" : state == QuestState::open ? "open" : "hidden";
            }
            if (name.starts_with("wait of ") && kinds_.abilities.contains(name.substr(8))) return textOf(ready_.contains(name.substr(8)) ? ready_.at(name.substr(8)) : 0);
            const auto of = name.find(" of ");
            if (of == std::string::npos || !kinds_.values.contains(name.substr(0, of))) return std::nullopt;
            try {
                return textOf(value(name.substr(0, of), objectNamed(name.substr(of + 4), who)));
            } catch (const CommandError&) {
                return std::nullopt;
            }
        });
    }

    static std::pair<std::string, double> nameAndNumber(const std::string& rest) {
        const auto to = rest.rfind(" to ");
        const auto number = numberIn(to == std::string::npos ? "" : trimmed(rest.substr(to + 4)));
        if (!number) throw CommandError("This needs a value and a number, such as 'set coins to 3'");
        return {trimmed(rest.substr(0, to)), *number};
    }

    void talk(const std::string& name, const Doer& who) {
        const TalkKind kind = named(kinds_.talks, name, "talk");
        MenuData menu{.title = kind.who, .text = kind.text, .choices = {}, .pauses = true, .canClose = false, .atBottom = true};
        const auto run = [this, who](const std::string& line) {
            if (!line.empty()) (void)commands_->run(line, who);
        };
        for (const auto& answer : kind.answers) menu.choices.push_back({answer.text, [run, line = answer.commands] { run(line); }});
        if (kind.answers.empty()) menu.choices.push_back({interface_->translate("Go on"), [run, line = kind.then] { run(line); }});
        interface_->open(std::move(menu));
    }

    void useAbility(const std::string& name, const Doer& who) {
        const AbilityKind kind = named(kinds_.abilities, name, "ability");
        if (ready_.contains(name) || (!kind.needs.empty() && !commands_->isSo(kind.needs, who))) return;
        const auto has = [&](const Amount& cost) { return kinds_.items.contains(cost.item) ? count(cost.item) : value(cost.item, ""); };
        if (std::any_of(kind.costs.begin(), kind.costs.end(), [&](const Amount& cost) { return has(cost) < cost.count; })) return;
        for (const auto& cost : kind.costs) {
            if (kinds_.items.contains(cost.item)) (void)give(cost.item, -cost.count);
            else setValue(cost.item, value(cost.item, "") - cost.count, "");
        }
        if (kind.wait > 0) ready_[name] = kind.wait;
        (void)commands_->run(kind.commands, who);
    }

    void showItems(const Doer& who) {
        MenuData menu{.title = interface_->translate("Inventory"), .text = "", .choices = {}};
        for (const auto& [name, kind] : kinds_.items) {
            if (count(name) < 1) continue;
            const std::string title = interface_->translate(kind.title), text = interface_->translate(kind.text);
            menu.choices.push_back({title + "   x" + std::to_string(count(name)) + (text.empty() ? "" : "   " + text), [this, name, who, usable = !kind.whenUsed.empty()] {
                if (usable) (void)commands_->run("use item " + name, who);
            }, !kind.whenUsed.empty()});
        }
        if (menu.choices.empty()) menu.text = interface_->translate("You carry nothing");
        interface_->open(std::move(menu));
    }

    void showRecipes() {
        MenuData menu{.title = interface_->translate("Crafting"), .text = "", .choices = {}};
        for (const auto& [name, kind] : kinds_.recipes) {
            std::string needs;
            for (const auto& need : kind.needs) needs += (needs.empty() ? "" : ", ") + std::to_string(count(need.item)) + "/" + std::to_string(need.count) + " " + interface_->translate(itemKind(need.item).title);
            menu.choices.push_back({interface_->translate(kind.title) + (needs.empty() ? "" : "   " + needs), [this, name] {
                (void)commands_->run("craft " + name, doer());
                showRecipes();
            }});
        }
        if (menu.choices.empty()) menu.text = interface_->translate("There is nothing to make");
        interface_->open(std::move(menu));
    }

    void showQuests() {
        MenuData menu{.title = interface_->translate("Quests"), .text = "", .choices = {}};
        for (const QuestState wanted : {QuestState::open, QuestState::done}) {
            for (const auto& [name, kind] : kinds_.quests) {
                if (quest(name) != wanted) continue;
                menu.text += (menu.text.empty() ? "" : "\n") + std::string(wanted == QuestState::done ? "\xE2\x9C\x93 " : "\xE2\x80\xA2 ") + interface_->translate(kind.title) + (kind.text.empty() ? "" : ": " + interface_->translate(kind.text));
            }
        }
        if (menu.text.empty()) menu.text = interface_->translate("There are no quests now");
        interface_->open(std::move(menu));
    }

    Kinds kinds_;
    std::map<std::string, double> values_;                            // those that were changed
    std::map<std::pair<std::string, std::string>, double> own_;       // of objects, by object and value
    std::map<std::string, int> counts_;
    std::map<std::string, QuestState> quests_;
    std::map<std::string, double> ready_; // seconds until an ability can be used again
    std::string scene_;
    World* world_ = nullptr;
    Input* input_ = nullptr;
    Interface* interface_ = nullptr;
    Commands* commands_ = nullptr;
    MessageBus* messages_ = nullptr;
    GameParts* parts_ = nullptr;
    Project* project_ = nullptr;
    Subscription actions_;
};

} // namespace

std::unique_ptr<Module> makeGameplay() { return std::make_unique<GameplayModule>(); }

} // namespace accursed
