// Made by AI
#include "accursed/gameplay/gameplay.hpp"
#include "accursed/gameplay/stations.hpp"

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

constexpr std::size_t longestName = 700; // letters of a worked item
constexpr int mostWorked = 5000;          // different ones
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

// "Weapons / Swords" is swords, in weapons.
std::vector<std::string> pathOf(const std::string& text, char between = '/') {
    std::vector<std::string> path;
    std::istringstream pieces(text);
    for (std::string piece; std::getline(pieces, piece, between);) {
        if (!trimmed(piece).empty()) path.push_back(trimmed(piece));
    }
    return path;
}

class GameplayModule final : public Module, public Gameplay, public GamePart {
public:
    ModuleInfo info() const override {
        return {"AI_accursed-gameplay", {0, 1}, {{"gameplay", {1, 8}}}, {{"world", {1, 0}}, {"input", {1, 0}}, {"commands", {1, 0}}, {"game parts", {1, 0}}, {"interface", {1, 4}}}};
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
        gained_.clear();
    }

    // ---- The contract ----

    double value(const std::string& name, const std::string& object) const override {
        const ValueKind& kind = valueKind(name);
        if (object.empty()) return values_.contains(name) ? values_.at(name) : kind.start;
        const auto found = own_.find({object, name});
        if (found != own_.end()) return found->second;
        const PlacedObject* owner = starts_.empty() || !project_ ? nullptr : project_->find(object);
        if (!owner) return kind.start;
        const auto start = starts_.find({scene_, owner->data->name, name});
        return start == starts_.end() ? kind.start : start->second;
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

    bool knowsItem(const std::string& item) const override {
        if (kinds_.items.contains(item)) return true;
        const auto base = kinds_.items.find(itemBase(item));
        if (base == kinds_.items.end() || base->first == item || item.size() > longestName || workedKinds_ >= mostWorked) return false;
        ItemKind made = base->second;
        made.name = item;
        made.counts.clear(); // no recipe takes it by accident
        if (const auto own = ownWorkers_.find(base->first); own != ownWorkers_.end()) {
            if (!own->second(made)) return false;
        } else if (worker_ && !worker_(made)) return false;
        ++workedKinds_;
        kinds_.items.emplace(item, std::move(made));
        return true;
    }
    void useWorker(std::function<bool(ItemKind& item)> worker) override {
        worker_ = std::move(worker);
        forgetWorked();
    }
    void useWorkerOf(const std::string& base, std::function<bool(ItemKind& item)> worker) override {
        if (worker) ownWorkers_[base] = std::move(worker);
        else ownWorkers_.erase(base);
        forgetWorked();
    }
    void forgetWorked() {
        workedKinds_ = 0;
        std::erase_if(kinds_.items, [](const auto& one) { return one.first.find(workedMark) != std::string::npos; });
    }
    std::vector<std::string> carriedOf(const std::string& item) const override {
        std::vector<std::string> all;
        for (auto one = counts_.lower_bound(item); one != counts_.end() && one->first.starts_with(item); ++one) {
            if (one->second > 0 && itemBase(one->first) == item) all.push_back(one->first);
        }
        return all;
    }
    std::optional<double> sum(const std::string& text) const override { return amountIn(text); }

    int count(const std::string& item) const override {
        (void)itemKind(item);
        const auto found = counts_.find(item);
        return found == counts_.end() ? 0 : found->second;
    }
    int give(const std::string& item, int count) override {
        const int before = this->count(item), now = before + count;
        if (now < 0 || (count > 0 && !itemKind(item).carried)) return 0;
        const int kept = std::min(now, std::max(itemKind(item).most, before));
        if (kept == before) return 0;
        counts_[item] = kept;
        if (kept > before) noteGained(item, kept - before);
        messages_->publish(ValueChanged{item, "", static_cast<double>(before), static_cast<double>(kept)});
        return kept - before;
    }
    const std::map<std::string, ItemKind>& items() const override { return kinds_.items; }

    std::vector<std::string> fitting(const std::string& item) const override {
        (void)itemKind(item);
        const auto found = kinds_.fits.find(item);
        return found == kinds_.fits.end() ? std::vector<std::string>{item} : found->second;
    }
    int countOf(const std::string& item) const override {
        int all = 0;
        for (const auto& one : fitting(item)) all += count(one);
        return all;
    }
    int take(const std::string& item, int count) override {
        std::vector<std::string> all = fitting(item);
        // The worst ones first, and then what there is most of.
        std::stable_sort(all.begin(), all.end(), [&](const std::string& a, const std::string& b) {
            const double one = itemKind(a).rank, two = itemKind(b).rank;
            return one != two ? one < two : this->count(a) > this->count(b);
        });
        int taken = 0;
        for (const auto& one : all) taken -= give(one, -std::min(count - taken, this->count(one)));
        return taken;
    }
    void addItem(ItemKind item) override {
        for (const auto& group : item.counts) kinds_.fit(group, item.name);
        const std::string name = item.name;
        kinds_.items[name] = std::move(item);
    }
    void useMaker(std::function<std::string(const std::string& item)> maker) override { maker_ = std::move(maker); }
    std::string made(const std::string& item) const override { return maker_ ? maker_(item) : item; }

    bool canCraft(const std::string& recipe) const override {
        const RecipeKind& kind = named(kinds_.recipes, recipe, "recipe");
        if (!allowed(kind)) return false;
        if (kind.seconds > 0 && work_) return work_->can(recipe, std::nullopt);
        return std::all_of(kind.needs.begin(), kind.needs.end(), [&](const Amount& need) { return countFor(kind, need.item) >= need.count; });
    }
    [[nodiscard]] int countFor(const RecipeKind& kind, const std::string& item) const { return kind.exactly ? count(item) : countOf(item); }
    // Whether every result still fits after the ingredients are taken. Otherwise crafting would use them up and lose the result.
    [[nodiscard]] bool resultsFit(const RecipeKind& kind) const {
        std::map<std::string, int> after = counts_;
        const auto countIn = [&](const std::string& item) {
            const auto found = after.find(item);
            return found == after.end() ? 0 : found->second;
        };
        for (const auto& need : kind.needs) {
            if (kind.exactly) {
                after[need.item] -= need.count;
                continue;
            }
            std::vector<std::string> all = fitting(need.item);
            std::stable_sort(all.begin(), all.end(), [&](const std::string& a, const std::string& b) {
                const double one = itemKind(a).rank, two = itemKind(b).rank;
                return one != two ? one < two : countIn(a) > countIn(b);
            });
            int taken = 0;
            for (const auto& one : all) {
                const int n = std::min(need.count - taken, countIn(one));
                after[one] -= n;
                taken += n;
            }
        }
        for (const auto& one : kind.makes) {
            const std::string item = made(one.item);
            const int before = countIn(item);
            if (one.count > 0 && !itemKind(item).carried) return false;
            const int now = before + one.count;
            const int kept = std::min(now, std::max(itemKind(item).most, before));
            if (kept < now) return false;
            after[item] = kept;
        }
        return true;
    }
    bool craft(const std::string& recipe) override {
        if (!canCraft(recipe)) return false;
        const RecipeKind kind = named(kinds_.recipes, recipe, "recipe");
        if (kind.seconds > 0 && work_) return work_->order(recipe, std::nullopt);
        if (!resultsFit(kind)) return false;
        for (const auto& need : kind.needs) (void)(kind.exactly ? give(need.item, -need.count) : take(need.item, need.count));
        for (const auto& one : kind.makes) (void)give(made(one.item), one.count);
        if (!kind.whenMade.empty()) (void)commands_->run(kind.whenMade, doer());
        return true;
    }

    const std::map<std::string, RecipeKind>& recipes() const override { return kinds_.recipes; }
    void useStations(CraftingStations* stations) override { stations_ = stations; }
    void useWork(WorkingStations* work) override { work_ = work; }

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

    std::vector<std::string> sections() const override { return {"value", "item", "group", "recipe", "quest", "talk", "ability", "carrying", "crafting"}; }

    void load(const GameData& game) override {
        Kinds all;
        std::set<std::string> names;
        // Categories come in the order of [crafting], and then in the order of the files.
        std::vector<std::vector<std::string>> categories;
        bool crafting = false;
        for (const auto& [scene, section] : game.others) {
            const std::string& kind = section.kind;
            const std::vector<std::string> mine = sections();
            if (std::find(mine.begin(), mine.end(), kind) == mine.end()) continue;
            const auto wrong = [&section = section](const std::string& what) { throw ProjectError(section.file, section.line, what); };
            if (kind == "carrying") {
                if (all.carrying) wrong("There can only be one [carrying]");
                Fields fields(section);
                CarryingKind made;
                const std::string most = fields.text("most", "100");
                if (const auto number = numberIn(most)) made.most = *number;
                else made.mostValue = most;
                made.crawl = fields.number("crawl", made.crawl);
                made.whenCarried = fields.text("when carried", "");
                made.every = fields.number("every", made.every);
                made.from = fields.number("from", made.from);
                fields.finish();
                if (made.every < 1) wrong("'every' should be at least 1 meter");
                if (made.from < 0 || made.from > 2) wrong("'from' should be from 0 to 2: half of what can be carried is 0.5");
                all.lines.push_back({made.whenCarried, section});
                if (made.most <= 0) wrong("'most' should be more than 0");
                if (made.crawl < 0 || made.crawl > 1) wrong("'crawl' should be from 0 to 1");
                all.carrying = made;
                continue;
            }
            if (kind == "crafting") {
                if (crafting) wrong("There can only be one [crafting]");
                crafting = true;
                Fields fields(section);
                std::vector<std::vector<std::string>> first;
                for (const auto& name : pathOf(fields.text("categories", ""), ',')) first.push_back(pathOf(name));
                fields.finish();
                categories.insert(categories.begin(), first.begin(), first.end());
                continue;
            }
            if (section.name.empty()) wrong("This needs a name, such as [" + kind + " gold]");
            // Values and items are both used by their name alone, so they cannot share one.
            if (!names.insert((kind == "item" || kind == "group" ? "value" : kind) + " " + section.name).second) wrong("There are two of these named '" + section.name + "'");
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
                made.weight = fields.number("weight", 0);
                if (made.weight < 0 || made.weight > 1e6) wrong("'weight' should be from 0 to 1000000");
                made.whenUsed = fields.text("when used", "");
                made.usedUp = fields.yes("used up", true);
                made.carried = fields.yes("carried", true);
                made.category = pathOf(fields.text("category", ""));
                categories.push_back(made.category);
                all.lines.push_back({made.whenUsed, section});
                std::istringstream counts(fields.text("counts as", ""));
                for (std::string group; std::getline(counts, group, ',');) made.counts.push_back(trimmed(group));
                all.items[section.name] = made;
            } else if (kind == "group") {
                all.items[section.name] = {.name = section.name, .title = titleOf(fields, section), .text = fields.text("text", ""), .most = 1, .whenUsed = {}, .carried = false, .category = {}, .counts = {}, .group = true};
            } else if (kind == "recipe") {
                RecipeKind made{.name = section.name, .title = titleOf(fields, section)};
                made.needs = amounts(fields.text("needs", ""), section);
                if (const std::string makes = fields.text("makes", section.name); makes != "nothing") made.makes = amounts(makes, section);
                made.stations = pathOf(fields.text("station", ""), ',');
                made.category = pathOf(fields.text("category", ""));
                categories.push_back(made.category);
                made.when = fields.text("when", "");
                made.whenMade = fields.text("when made", "");
                made.seconds = fields.number("seconds", 0);
                made.family = fields.text("family", "");
                made.exactly = fields.yes("exactly", false);
                if (made.exactly && made.seconds > 0) wrong("'exactly' does not work with 'seconds'");
                if (made.seconds < 0 || made.seconds > 86400) wrong("'seconds' should be from 0 to 86400");
                all.lines.push_back({made.whenMade, section});
                if (!made.when.empty()) all.lines.push_back({"if " + made.when + ": close", section});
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
        for (const auto& [name, item] : all.items) {
            for (const auto& group : item.counts) {
                if (!all.items.contains(group)) throw ProjectError("[item " + name + "]: There is no [group " + group + "]");
                all.fit(group, name);
            }
        }
        for (const auto& category : categories) {
            for (std::size_t depth = 1; depth <= category.size(); ++depth) all.ranks.emplace(std::vector<std::string>(category.begin(), category.begin() + static_cast<std::ptrdiff_t>(depth)), all.ranks.size());
        }
        for (auto& [name, recipe] : all.recipes) {
            if (recipe.category.empty() && !recipe.makes.empty() && all.items.contains(itemBase(recipe.makes.front().item))) recipe.category = all.items.at(itemBase(recipe.makes.front().item)).category;
            for (const auto* list : {&recipe.needs, &recipe.makes}) {
                for (const auto& amount : *list) {
                    if (!all.items.contains(itemBase(amount.item))) throw ProjectError("[recipe " + name + "]: There is no [item " + amount.item + "]");
                    if (list == &recipe.makes && all.items.at(itemBase(amount.item)).group) throw ProjectError("[recipe " + name + "]: '" + amount.item + "' is a group, and nobody can make one of it");
                }
            }
        }
        for (const auto& [name, ability] : all.abilities) {
            for (const auto& cost : ability.costs) {
                if (!all.items.contains(cost.item) && !all.values.contains(cost.item)) throw ProjectError("[ability " + name + "]: There is no value or item named '" + cost.item + "'");
            }
        }
        std::map<std::tuple<std::string, std::string, std::string>, double> starts;
        for (const auto& [name, scene] : game.scenes) {
            for (const auto& object : scene.objects) {
                const Section section = othersOf(object);
                Fields fields(section);
                for (const auto& amount : amounts(fields.text("values", ""), section)) {
                    if (!all.values.contains(amount.item)) throw ProjectError(section.file, section.line, "There is no [value " + amount.item + "]");
                    starts[{name, object.name, amount.item}] = amount.count;
                }
            }
        }
        std::map<std::pair<std::string, std::string>, std::vector<Amount>> drops;
        for (const auto& [name, scene] : game.scenes) {
            for (const auto& object : scene.objects) {
                const Section section = othersOf(object);
                Fields fields(section);
                const auto list = amounts(fields.text("drops", ""), section);
                for (const auto& amount : list) {
                    if (!all.items.contains(itemBase(amount.item))) throw ProjectError(section.file, section.line, "There is no [item " + amount.item + "]");
                }
                if (!list.empty()) drops[{name, object.name}] = list;
            }
        }
        drops_ = std::move(drops);
        starts_ = std::move(starts);
        kinds_ = std::move(all);
        workedKinds_ = 0;
        for (const auto& [name, ability] : kinds_.abilities) input_->setAction({"ability " + name, ability.keys.empty() ? "" : ability.title, ability.keys});
    }

    void check(const GameData&) override {
        if (kinds_.carrying && !kinds_.carrying->mostValue.empty() && !amountIn(kinds_.carrying->mostValue)) throw ProjectError("[carrying]: There is no [value " + kinds_.carrying->mostValue + "], and it is no sum of numbers, values and skills either");
        // Only now everybody knows which worked items there can be.
        for (const auto& [name, recipe] : kinds_.recipes) {
            for (const auto* list : {&recipe.needs, &recipe.makes}) {
                for (const auto& amount : *list) {
                    if (!knowsItem(amount.item)) throw ProjectError("[recipe " + name + "]: There is no [item " + amount.item + "]");
                }
            }
        }
        for (const auto& [where, list] : drops_) {
            for (const auto& amount : list) {
                if (!knowsItem(amount.item)) throw ProjectError("'drops' of [object " + where.second + "]: There is no [item " + amount.item + "]");
            }
        }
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
    // Its name can be used again after the game was saved and opened.
    void removed(const PlacedObject& object) override {
        std::erase_if(own_, [&](const auto& one) { return one.first.first == object.name; });
    }
    std::vector<std::string> objectSettings() const override { return {"values", "drops"}; }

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
            if (knowsItem(name)) counts_[name] = static_cast<int>(std::clamp(numberIn(text).value_or(0), 0.0, 1e6));
        });
        each("quests", [&](const std::string& name, const std::string& text) {
            if (kinds_.quests.contains(name)) quests_[name] = text == "done" ? QuestState::done : text == "open" ? QuestState::open : QuestState::hidden;
        });
        each("values of objects", [&](const std::string& key, const std::string& text) {
            const auto line = key.find('|');
            if (line != std::string::npos && kinds_.values.contains(key.substr(line + 1))) own_[{key.substr(0, line), key.substr(line + 1)}] = numberIn(text).value_or(0);
        });
    }

    [[nodiscard]] double weight() const override {
        double all = 0;
        for (const auto& [name, count] : counts_) {
            if (knowsItem(name)) all += kinds_.items.at(name).weight * count;
        }
        return all;
    }
    [[nodiscard]] double mostWeight() const {
        if (!kinds_.carrying) return 0;
        return kinds_.carrying->mostValue.empty() ? kinds_.carrying->most : amountIn(kinds_.carrying->mostValue).value_or(0);
    }

    // Counts the meters that the player walks with a heavy load. A jump to another place is not walking.
    void walk(bool heavy) {
        const ObjectId player = project_->player();
        const Scene* scene = world_ ? world_->findScene(scene_) : nullptr;
        if (player == 0 || !scene || !scene->has(player)) return;
        const Vec3 now = scene->placement(player).position;
        const double meters = walked_ ? std::hypot(now.x - walked_->x, now.z - walked_->z) : 0;
        walked_ = now;
        if (!heavy || meters > 2) return;
        loaded_ += meters;
        if (loaded_ < kinds_.carrying->every) return;
        loaded_ -= kinds_.carrying->every;
        (void)commands_->run(std::string(kinds_.carrying->whenCarried), doer());
    }

    void tick(double seconds) override {
        if (!project_ || project_->paused()) return;
        const double carried = weight(), most = mostWeight();
        const bool crawls = kinds_.carrying && carried > most && carried >= 2 * most;
        project_->setPace(crawls ? kinds_.carrying->crawl : 1, !kinds_.carrying || carried <= most);
        if (kinds_.carrying && !kinds_.carrying->whenCarried.empty()) walk(carried >= most * kinds_.carrying->from);
        for (auto& one : gained_) one.left -= seconds;
        std::erase_if(gained_, [](const Gained& one) { return one.left <= 0; });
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
    // What the player got in the last seconds, for a text on the screen.
    struct Gained {
        std::string item;
        int count = 0;
        double left = 0;
    };
    void noteGained(const std::string& item, int count) {
        constexpr double seconds = 4;
        constexpr std::size_t most = 5;
        const auto known = std::find_if(gained_.begin(), gained_.end(), [&](const Gained& one) { return one.item == item; });
        if (known != gained_.end()) {
            known->count += count;
            known->left = seconds;
            return;
        }
        if (gained_.size() >= most) gained_.erase(gained_.begin());
        gained_.push_back({item, count, seconds});
    }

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
        std::map<std::string, std::vector<std::string>> fits; // what counts as it, for those that have any
        void fit(const std::string& group, const std::string& item) {
            auto& list = fits[group];
            if (list.empty() && !items.at(group).group) list.push_back(group);
            if (std::find(list.begin(), list.end(), item) == list.end()) list.push_back(item);
        }
        std::map<std::string, RecipeKind> recipes;
        std::map<std::string, QuestKind> quests;
        std::map<std::string, TalkKind> talks;
        std::map<std::string, AbilityKind> abilities;
        std::map<std::vector<std::string>, std::size_t> ranks; // of categories
        std::optional<CarryingKind> carrying;
        std::vector<std::pair<std::string, Section>> lines; // of commands, to check
    };

    template <typename Kind>
    static const Kind& named(const std::map<std::string, Kind>& all, const std::string& name, const std::string& what) {
        const auto found = all.find(name);
        if (found == all.end()) throw CommandError("There is no [" + what + " " + name + "]");
        return found->second;
    }
    [[nodiscard]] const ValueKind& valueKind(const std::string& name) const { return named(kinds_.values, name, "value"); }
    [[nodiscard]] const ItemKind& itemKind(const std::string& name) const { return (void)knowsItem(name), named(kinds_.items, name, "item"); }

    std::map<std::pair<std::string, std::string>, std::vector<Amount>> drops_;   // by scene and object
    std::map<std::tuple<std::string, std::string, std::string>, double> starts_; // by scene, object and value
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
    [[nodiscard]] bool allowed(const RecipeKind& kind) const { return kind.when.empty() || isSo(kind.when); }
    [[nodiscard]] bool isSo(const std::string& when) const {
        try {
            return commands_->isSo(when, doer());
        } catch (const std::exception&) {
            return false; // something it is about is not there now
        }
    }

    // Such as "5", "damage", "-damage", "-damage-might" or "0.25*hunger_rate/100".
    [[nodiscard]] std::optional<double> amountIn(const std::string& text) const {
        if (const auto number = numberIn(text)) return number;
        const std::function<std::optional<double>(const std::string&)> one = [&](const std::string& name) -> std::optional<double> {
            if (kinds_.values.contains(name)) return value(name, "");
            if (const auto number = numberIn(name)) return number;
            const auto sign = name.find_last_of("*/");
            if (sign == std::string::npos) {
                const auto shown = commands_->read(name, doer()); // such as a skill
                return shown ? numberIn(*shown) : std::nullopt;
            }
            const auto left = one(name.substr(0, sign)), right = one(name.substr(sign + 1));
            if (!left || !right) return std::nullopt;
            return name[sign] == '*' ? *left * *right : *right == 0 ? 0 : *left / *right;
        };
        double all = 0;
        for (std::size_t from = 0; from < text.size();) {
            const double sign = text[from] == '-' ? -1 : 1;
            if (text[from] == '-' || text[from] == '+') ++from;
            // The longest name that fits, because a name can have a - in it.
            std::size_t to = text.size();
            std::optional<double> number;
            while (to > from && !(number = one(text.substr(from, to - from)))) {
                to = text.find_last_of("+-", to - 1);
                if (to == std::string::npos) return std::nullopt;
            }
            if (!number) return std::nullopt;
            all += sign * *number;
            from = to;
        }
        return text.empty() ? std::nullopt : std::optional(all);
    }
    // The number can also be made of values of the game.
    [[nodiscard]] Change changeIn(const std::string& rest, const std::string& example) const {
        const auto [first, after] = firstWord(rest);
        const auto number = amountIn(first);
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
        commands_->add({"set", "set <value> to <number>: changes a value. The number can also be another value, such as 'life of this'", [this](const std::string& rest, const Doer& who) {
            const auto [name, wanted] = nameAndNumber(rest);
            const auto of = name.find(" of ");
            const auto number = numberIn(commands_->read(wanted, who).value_or(wanted));
            if (!number) throw CommandError("'" + wanted + "' is no number here");
            setValue(name.substr(0, of), *number, of == std::string::npos ? "" : objectNamed(name.substr(of + 4), who));
        }, [this](const std::string& rest) {
            const auto [name, wanted] = nameAndNumber(rest);
            (void)valueKind(name.substr(0, name.find(" of ")));
            if (!numberIn(wanted) && !commands_->read(wanted, {})) (void)valueKind(wanted.substr(0, wanted.find(" of ")));
        }});
        const auto checkItem = [this](const std::string& rest) { (void)itemKind(changeIn(rest, "give 1 key").name); };
        commands_->add({"give", "give <number> <item>: the player gets it", [this](const std::string& rest, const Doer&) {
            const Change change = changeIn(rest, "give 1 key");
            (void)give(change.name, static_cast<int>(std::clamp(change.number, 0.0, 1e6)));
        }, checkItem});
        commands_->add({"take", "take <number> <item>: the player loses it, or as many as there are", [this](const std::string& rest, const Doer&) {
            const Change change = changeIn(rest, "take 1 key");
            (void)take(change.name, static_cast<int>(std::clamp(change.number, 0.0, 1e6)));
        }, checkItem});
        commands_->add({"loot", "loot: the player gets what this object 'drops'", [this](const std::string&, const Doer& who) {
            if (!project_) return;
            for (const auto& object : project_->objects()) {
                if (object.id != who.object || who.object == 0) continue;
                const auto found = drops_.find({scene_, object.data->name});
                if (found == drops_.end()) return;
                for (const auto& amount : std::vector<Amount>(found->second)) (void)give(amount.item, amount.count);
                return;
            }
        }, {}});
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
        commands_->add({"inventory", "inventory: shows what the player carries, with a tab for crafting", [this](const std::string&, const Doer& who) { showBag(0, who); }, {}});
        commands_->add({"crafting", "crafting: shows what the player can make. 'crafting anvil' shows the recipes with 'station = anvil'", [this](const std::string& rest, const Doer& who) {
            if (rest.empty()) showBag(1, who);
            else if (!stations_ || !stations_->has(rest) || stations_->ready(rest, who)) showStation(rest, who.at || !stations_ ? who.at : stations_->nearest(rest));
        }, [this](const std::string& rest) {
            if (rest.empty() || (stations_ && stations_->has(rest))) return;
            if (std::none_of(kinds_.recipes.begin(), kinds_.recipes.end(), [&](const auto& one) { return madeAt(one.second, rest); })) throw CommandError("There is no recipe with 'station = " + rest + "'");
        }});
        commands_->add({"quests", "quests: shows the quests that are open and done", [this](const std::string&, const Doer&) { showQuests(); }, {}});
        commands_->addReader([this](const std::string& name, const Doer& who) -> std::optional<std::string> {
            if (kinds_.values.contains(name)) return textOf(value(name, ""));
            if (kinds_.items.contains(name)) return std::to_string(countOf(name));
            if (name.starts_with("title of ")) {
                const auto kind = kinds_.items.find(name.substr(9));
                return kind != kinds_.items.end() ? std::optional(interface_->translate(kind->second.title)) : std::nullopt;
            }
            if (name == "next block title") {
                const auto item = commands_->read("next block item", who);
                if (!item) return std::nullopt;
                const auto kind = kinds_.items.find(*item);
                return kind != kinds_.items.end() ? interface_->translate(kind->second.title) : commands_->read("next block", who);
            }
            if (name == "pointed title") {
                const auto title = commands_->read("pointed block", who), item = commands_->read("pointed block item", who);
                if (!title || !item) return std::nullopt;
                if (!title->empty()) return interface_->translate(*title);
                const auto kind = kinds_.items.find(*item);
                return kind != kinds_.items.end() ? interface_->translate(kind->second.title) : "";
            }
            if (name == "gained") {
                std::string all;
                for (const auto& one : gained_) {
                    if (const auto kind = kinds_.items.find(one.item); kind != kinds_.items.end()) all += (all.empty() ? "+" : ", +") + std::to_string(one.count) + " " + interface_->translate(kind->second.title);
                }
                return all;
            }
            if (name == "weight") return textOf(std::round(weight() * 10) / 10);
            if (name == "most weight" && kinds_.carrying) return textOf(std::round(mostWeight() * 10) / 10);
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

    static std::pair<std::string, std::string> nameAndNumber(const std::string& rest) {
        const auto to = rest.rfind(" to ");
        const std::string number = to == std::string::npos ? "" : trimmed(rest.substr(to + 4));
        if (number.empty()) throw CommandError("This needs a value and a number, such as 'set coins to 3'");
        return {trimmed(rest.substr(0, to)), number};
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
        const auto has = [&](const Amount& cost) { return kinds_.items.contains(cost.item) ? countOf(cost.item) : value(cost.item, ""); };
        if (std::any_of(kind.costs.begin(), kind.costs.end(), [&](const Amount& cost) { return has(cost) < cost.count; })) return;
        for (const auto& cost : kind.costs) {
            if (kinds_.items.contains(cost.item)) (void)take(cost.item, cost.count);
            else setValue(cost.item, value(cost.item, "") - cost.count, "");
        }
        if (kind.wait > 0) ready_[name] = kind.wait;
        (void)commands_->run(kind.commands, who);
    }

    static std::string kilos(double weight) { return textOf(std::round(weight * 10) / 10); }

    // Those of one category stay together. Without any categories nothing changes, and otherwise
    // what has none is at the end.
    void arrange(std::vector<MenuChoice>& choices) const {
        if (std::all_of(choices.begin(), choices.end(), [](const MenuChoice& one) { return one.path.empty(); })) return;
        const auto rank = [&](const MenuChoice& choice) {
            std::vector<std::size_t> ranks;
            for (std::size_t depth = 1; depth <= choice.path.size(); ++depth) {
                const auto found = kinds_.ranks.find({choice.path.begin(), choice.path.begin() + static_cast<std::ptrdiff_t>(depth)});
                ranks.push_back(found == kinds_.ranks.end() ? kinds_.ranks.size() : found->second);
            }
            return ranks;
        };
        for (auto& choice : choices) {
            if (choice.path.empty()) choice.path = {"Other"};
        }
        std::stable_sort(choices.begin(), choices.end(), [&](const MenuChoice& a, const MenuChoice& b) { return rank(a) < rank(b); });
    }

    // The bag, with a tab for crafting when there is anything to make.
    void showBag(std::size_t tab, const Doer& who) {
        MenuData menu{.title = interface_->translate(tab == 0 ? "Inventory" : "Crafting")};
        if (!kinds_.recipes.empty()) menu.tabs = {"Inventory", "Crafting"};
        menu.tab = tab;
        menu.refill = [this, who](MenuData& data) {
            data.choices.clear();
            data.text = kinds_.carrying ? interface_->translate("Weight") + " " + kilos(weight()) + " / " + kilos(mostWeight()) : "";
            if (data.tab == 0) addItems(data, who);
            else addRecipes(data, "", std::nullopt);
            if (data.choices.empty()) data.text += (data.text.empty() ? "" : "\n") + interface_->translate(data.tab == 0 ? "You carry nothing" : "There is nothing to make");
        };
        interface_->open(std::move(menu));
    }

    // A category that everything is in only costs a key press.
    static void openShared(std::vector<MenuChoice>& choices) {
        while (!choices.empty() && !choices.front().path.empty()) {
            const std::string first = choices.front().path.front();
            if (!std::all_of(choices.begin(), choices.end(), [&](const MenuChoice& one) { return !one.path.empty() && one.path.front() == first; })) return;
            for (auto& one : choices) one.path.erase(one.path.begin());
        }
    }

    void showStation(const std::string& station, const std::optional<Vec3>& at) {
        if (work_ && at && work_->open(station, *at)) return;
        MenuData menu{.title = interface_->translate(stations_ ? stations_->title(station) : "Crafting")};
        menu.refill = [this, station, at](MenuData& data) {
            data.choices.clear();
            addRecipes(data, station, at);
            openShared(data.choices);
            data.text = data.choices.empty() ? interface_->translate("There is nothing to make") : "";
            if (work_ && at) work_->fill(data, station, *at);
        };
        interface_->open(std::move(menu));
    }

    // One line that is turned left and right, and one that does it.
    void askHowMany(const std::string& name, const Doer& who) const {
        const ItemKind& kind = kinds_.items.at(name);
        const auto many = std::make_shared<int>(1);
        MenuData menu{.title = interface_->translate(kind.title), .text = interface_->translate(kind.text)};
        MenuChoice line{interface_->translate("How many"), {}, false};
        line.value = [this, many, name] { return std::to_string(*many) + " / " + std::to_string(count(name)); };
        line.turned = [this, many, name](int by) {
            const int most = std::max(count(name), 1);
            *many = (*many - 1 + by + most) % most + 1; // from the first one back to all of them
        };
        menu.choices.push_back(std::move(line));
        menu.choices.push_back({interface_->translate("Use them"), [this, many, name, who] {
            for (int i = 0; i < *many && count(name) > 0; ++i) (void)commands_->run("use item " + name, who);
        }});
        menu.choices.push_back({interface_->translate("Back"), [] {}});
        interface_->open(std::move(menu));
    }

    void addItems(MenuData& menu, const Doer& who) const {
        for (const auto& [name, count] : counts_) (void)knowsItem(name);
        for (const auto& [name, kind] : kinds_.items) {
            if (count(name) < 1) continue;
            MenuChoice line{interface_->translate(kind.title) + "   x" + std::to_string(count(name)), [this, name, who, usable = !kind.whenUsed.empty()] {
                if (!usable) return;
                if (kinds_.items.at(name).usedUp && count(name) > 1) return askHowMany(name, who);
                (void)commands_->run("use item " + name, who);
            }, false, kind.category}; // the inventory stays open, for more than one thing
            line.details = [this, name] { return about(name); };
            menu.choices.push_back(std::move(line));
        }
        arrange(menu.choices);
    }

    [[nodiscard]] std::vector<MenuDetail> about(const std::string& item) const {
        using Look = MenuDetail::Look;
        const auto found = kinds_.items.find(item);
        if (found == kinds_.items.end()) return {};
        const ItemKind& kind = found->second;
        std::vector<MenuDetail> all{{Look::title, interface_->translate(kind.title)}};
        if (!kind.text.empty()) all.push_back({Look::usual, interface_->translate(kind.text)});
        all.push_back({});
        all.push_back({Look::usual, interface_->translate("You have") + " " + std::to_string(count(item))});
        if (kind.weight > 0) all.push_back({Look::usual, interface_->translate("Weight") + " " + kilos(kind.weight) + (count(item) > 1 ? ", " + interface_->translate("together") + " " + kilos(kind.weight * count(item)) : "")});
        return all;
    }

    // Whether a station makes this. "" is a player without one.
    [[nodiscard]] bool madeAt(const RecipeKind& kind, const std::string& station) const {
        if (kind.stations.empty()) return station.empty();
        return std::any_of(kind.stations.begin(), kind.stations.end(), [&](const std::string& wanted) { return wanted == station || (stations_ && !station.empty() && stations_->makes(station, wanted)); });
    }

    // What one station makes. For "" that is everything, and what no station within reach can make is dim.
    void addRecipes(MenuData& menu, const std::string& station, const std::optional<Vec3>& at, const std::string& one = "") const {
        std::vector<std::string> near{station};
        if (station.empty() && stations_) {
            for (const auto& each : stations_->near()) near.push_back(each);
        }
        // Those of one family are one line, such as bricks of any rock.
        struct Family {
            const RecipeKind* first = nullptr;
            bool dim = true;
        };
        std::map<std::pair<std::vector<std::string>, std::string>, Family> families;
        for (const auto& [name, kind] : kinds_.recipes) {
            if (!one.empty() && kind.family != one) continue;
            const bool here = std::any_of(near.begin(), near.end(), [&](const std::string& each) { return madeAt(kind, each); });
            if (!here && (!station.empty() || !stations_ || std::none_of(kind.stations.begin(), kind.stations.end(), [&](const std::string& each) { return stations_->has(each); }))) continue;
            if (one.empty() && !kind.family.empty()) {
                Family& family = families[{kind.category, kind.family}];
                if (!family.first) family.first = &kind;
                family.dim = family.dim && !(here && canCraft(name));
                continue;
            }
            // Only what there is something of, because there can be a hundred others.
            if (!one.empty() && std::none_of(kind.needs.begin(), kind.needs.end(), [&](const Amount& need) { return countFor(kind, need.item) > 0; })) continue;
            const int each = kind.makes.empty() ? 1 : kind.makes.front().count;
            MenuChoice line{interface_->translate(kind.title) + (each > 1 ? "   x" + std::to_string(each) : ""), [this, name = name, at, slow = work_ && kind.seconds > 0 && at] {
                if (slow) (void)work_->order(name, at);
                else (void)commands_->run("craft " + name, doer());
            }, false, kind.category};
            line.dim = !here || !(work_ && kind.seconds > 0 && at ? allowed(kind) && work_->can(name, at) : canCraft(name));
            line.details = [this, name = name, here, at] { return aboutRecipe(name, here, at); };
            menu.choices.push_back(std::move(line));
        }
        for (const auto& [key, family] : families) {
            const std::string name = key.second;
            MenuChoice line{interface_->translate(name) + " ...", [this, name, station, at] { showFamily(name, station, at); }, false, key.first};
            line.dim = family.dim;
            line.details = [this, name, needs = family.first->needs.empty() ? 0 : family.first->needs.front().count, makes = family.first->makes.empty() ? 1 : family.first->makes.front().count, stations = family.first->stations] {
                using Look = MenuDetail::Look;
                std::vector<MenuDetail> all{{Look::title, interface_->translate(name)}, {Look::usual, interface_->translate("Choose what to make it of. It gets the look of that")}, {}};
                all.push_back({Look::usual, std::to_string(needs) + " " + interface_->translate("of it makes") + " " + std::to_string(makes)});
                std::string where;
                for (const auto& each : stations) where += (where.empty() ? "" : ", ") + interface_->translate(stations_ ? stations_->title(each) : each);
                if (!where.empty()) all.push_back({Look::usual, interface_->translate("Made at") + ": " + where});
                return all;
            };
            menu.choices.push_back(std::move(line));
        }
        arrange(menu.choices);
    }

    // Everything one style can be made of.
    void showFamily(const std::string& family, const std::string& station, const std::optional<Vec3>& at) const {
        MenuData menu{.title = interface_->translate(family)};
        menu.refill = [this, family, station, at](MenuData& data) {
            data.choices.clear();
            addRecipes(data, station, at, family);
            for (auto& line : data.choices) line.path.clear();
            data.text = data.choices.empty() ? interface_->translate("You have nothing to make this of") : "";
        };
        interface_->open(std::move(menu));
    }

    [[nodiscard]] std::vector<MenuDetail> aboutRecipe(const std::string& name, bool here, const std::optional<Vec3>& at) const {
        using Look = MenuDetail::Look;
        const auto found = kinds_.recipes.find(name);
        if (found == kinds_.recipes.end()) return {};
        const RecipeKind& kind = found->second;
        const auto say = [this](const std::string& text) { return interface_->translate(text); };
        std::vector<MenuDetail> all{{Look::title, say(kind.title)}};
        if (!kind.makes.empty() && !itemKind(kind.makes.front().item).text.empty()) all.push_back({Look::usual, say(itemKind(kind.makes.front().item).text)});
        if (kind.makes.size() > 1 || (!kind.makes.empty() && kind.makes.front().count > 1)) {
            std::string makes;
            for (const auto& made : kind.makes) makes += (makes.empty() ? "" : ", ") + std::to_string(made.count) + " " + say(itemKind(made.item).title);
            all.push_back({Look::usual, say("Makes") + " " + makes});
        }
        all.push_back({});
        for (const auto& need : kind.needs) {
            const int have = countFor(kind, need.item) + (work_ && here && kind.seconds > 0 ? work_->within(need.item, name, at) : 0);
            all.push_back({have >= need.count ? Look::good : Look::bad, say(itemKind(need.item).title) + "   " + std::to_string(have) + " / " + std::to_string(need.count)});
        }
        if (!kind.stations.empty()) {
            std::string where;
            for (const auto& station : kind.stations) where += (where.empty() ? "" : ", ") + say(stations_ ? stations_->title(station) : station);
            all.push_back({});
            all.push_back({here ? Look::good : Look::bad, say("Made at") + ": " + where});
        }
        if (kind.seconds > 0 && work_) all.push_back({Look::usual, say("Takes") + " " + textOf(kind.seconds) + " " + say("seconds")});
        // One line for each part of the condition, with the titles of items instead of their names.
        for (std::string left = kind.when; !left.empty();) {
            const auto more = left.find(" and ");
            std::string when = left.substr(0, more);
            left = more == std::string::npos ? "" : left.substr(more + 5);
            const bool now = isSo(when);
            if (const auto from = when.find(" >= "); from != std::string::npos) {
                std::string what = when.substr(0, from);
                const auto space = what.rfind(' ');
                const auto item = items().find(what.substr(space == std::string::npos ? 0 : space + 1));
                if (item != items().end()) what = what.substr(0, space == std::string::npos ? 0 : space + 1) + say(itemKind(item->first).title);
                when = what + " " + say("at least") + " " + when.substr(from + 4);
            }
            all.push_back({now ? Look::good : Look::bad, say("Needs") + " " + when});
        }
        if (!kind.makes.empty()) {
            all.push_back({});
            all.push_back({Look::usual, say("You have") + " " + std::to_string(countOf(kind.makes.front().item))});
        }
        return all;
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

    CraftingStations* stations_ = nullptr;
    WorkingStations* work_ = nullptr;
    mutable Kinds kinds_; // worked items are added when somebody asks for them
    mutable int workedKinds_ = 0;
    std::function<bool(ItemKind& item)> worker_;
    std::map<std::string, std::function<bool(ItemKind& item)>> ownWorkers_; // by the base
    std::map<std::string, double> values_;                            // those that were changed
    std::map<std::pair<std::string, std::string>, double> own_;       // of objects, by object and value
    std::map<std::string, int> counts_;
    std::function<std::string(const std::string& item)> maker_;
    std::map<std::string, QuestState> quests_;
    std::vector<Gained> gained_;
    std::optional<Vec3> walked_; // where the player was
    double loaded_ = 0;          // meters with a heavy load since the last time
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
