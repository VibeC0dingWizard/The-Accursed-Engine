// Made by AI
#include "accursed/food/food.hpp"

#include <algorithm>
#include <cmath>
#include <functional>
#include <optional>
#include <random>
#include <set>
#include <sstream>
#include <utility>

#include "accursed/commands/commands.hpp"
#include "accursed/gameplay/gameplay.hpp"
#include "accursed/interface/interface.hpp"
#include "accursed/kernel/kernel.hpp"
#include "accursed/project/project.hpp"

namespace accursed {

namespace {

constexpr int mostComplexity = 30;

// How eating works. One [eating].
struct EatingKind {
    std::string fills, heals;         // names of values
    std::vector<std::string> quality; // values that together are how well the player cooks
    std::string power;                // a value that makes bonuses bigger, in percent
    double harder = 4;                // how much worse each step of complexity makes the outcome
    double luck = 10;                 // how far it can be off, both ways
    int most = 3;                     // bonuses at a time
};
struct Meal {
    double amount = 0, left = 0;
};

std::vector<std::string> listIn(const std::string& text) {
    std::vector<std::string> all;
    std::istringstream pieces(text);
    for (std::string piece; std::getline(pieces, piece, ',');) {
        if (!trimmed(piece).empty()) all.push_back(trimmed(piece));
    }
    return all;
}

double rounded(double number) { return std::round(number * 10) / 10; }

class FoodModule final : public Module, public Food, public GamePart {
public:
    ModuleInfo info() const override {
        return {"AI_accursed-food", {0, 1}, {{"food", {1, 1}}}, {{"commands", {1, 0}}, {"game parts", {1, 0}}, {"interface", {1, 0}}, {"gameplay", {1, 5}}}};
    }

    void start(Kernel& kernel) override {
        interface_ = &kernel.get<Interface>();
        commands_ = &kernel.get<Commands>();
        gameplay_ = &kernel.get<Gameplay>();
        parts_ = &kernel.get<GameParts>();
        parts_->add(*this);
        gameplay_->useMaker([this](const std::string& item) { return cooked(item); });
        commands_->add({"eat", "eat <food>: does what eating it does, without taking one away", [this](const std::string& rest, const Doer&) { eat(rest); }, [this](const std::string& rest) {
            if (!what_.contains(rest)) throw CommandError("There is no [food " + rest + "]");
        }});
        commands_->add({"end meals", "end meals: the bonuses from food stop now", [this](const std::string&, const Doer&) { endMeals(); }, {}});
        commands_->addReader([this](const std::string& name, const Doer&) -> std::optional<std::string> {
            if (name == "meals") return list();
            if (name.starts_with("complexity of ") && foods_.contains(name.substr(14))) return std::to_string(foods_.at(name.substr(14)).complexity);
            return std::nullopt;
        });
        kernel.provide<Food>(*this);
    }
    void stop() noexcept override {
        gameplay_->useMaker({});
        parts_->remove(*this);
        project_ = nullptr;
        foods_.clear();
        what_.clear();
        meals_.clear();
        qualities_.clear();
        bonuses_.clear();
    }

    // ---- The contract ----

    const std::map<std::string, FoodKind>& foods() const override { return foods_; }
    const std::vector<QualityKind>& qualities() const override { return qualities_; }

    std::string itemOf(const std::string& food, const std::string& quality) const override {
        const auto kind = std::find_if(qualities_.begin(), qualities_.end(), [&](const QualityKind& one) { return one.name == quality; });
        if (!foods_.contains(food) || kind == qualities_.end() || (!kind->title.empty() && !cookable(foods_.at(food)))) throw CommandError("There is no food '" + food + "' with the quality '" + quality + "'");
        return variant(food, *kind);
    }

    double score(const std::string& food) const override {
        const auto found = foods_.find(food);
        if (found == foods_.end()) throw CommandError("There is no [food " + food + "]");
        double all = -eating_.harder * (found->second.complexity - 1);
        for (const auto* values : {&eating_.quality, &found->second.skilled}) {
            for (const auto& value : *values) all += gameplay_->value(value);
        }
        return all;
    }

    void eat(const std::string& item) override {
        const auto found = what_.find(item);
        if (found == what_.end()) throw CommandError("There is no [food " + item + "]");
        const FoodKind food = foods_.at(found->second.first); // copies, because commands can change everything
        const double times = found->second.second;
        if (!eating_.fills.empty() && food.fills != 0) gameplay_->setValue(eating_.fills, gameplay_->value(eating_.fills) + rounded(food.fills * times));
        if (!eating_.heals.empty() && food.heals != 0) gameplay_->setValue(eating_.heals, gameplay_->value(eating_.heals) + rounded(food.heals * times));
        for (const auto& name : food.gives) {
            const MealBonusKind& bonus = bonuses_.at(name);
            const double amount = amountOf(bonus, food, times), left = secondsOf(bonus, food, times);
            const auto now = meals_.find(name);
            // A snack does not spoil what a feast gave.
            if (now != meals_.end() && now->second.amount > amount) continue;
            if (now != meals_.end()) end(name);
            else if (static_cast<int>(meals_.size()) >= eating_.most) {
                end(std::min_element(meals_.begin(), meals_.end(), [](const auto& a, const auto& b) { return a.second.left < b.second.left; })->first);
            }
            meals_[name] = {amount, left};
            gameplay_->setValue(bonus.value, gameplay_->value(bonus.value) + amount);
        }
        if (!food.whenEaten.empty()) (void)commands_->run(food.whenEaten, doer());
    }

    std::map<std::string, double> meals() const override {
        std::map<std::string, double> all;
        for (const auto& [name, meal] : meals_) all[name] = meal.left;
        return all;
    }
    void endMeals() override {
        while (!meals_.empty()) end(std::string(meals_.begin()->first));
    }

    // ---- As a part of the game ----

    std::vector<std::string> sections() const override { return {"food", "quality", "meal", "eating"}; }

    void load(const GameData& game) override {
        std::map<std::string, FoodKind> foods;
        std::vector<QualityKind> qualities;
        std::map<std::string, MealBonusKind> bonuses;
        EatingKind eating;
        std::map<std::string, std::pair<std::string, int>> lines;
        std::set<std::string> own; // with a complexity from the files
        bool any = false;
        for (const auto& [scene, section] : game.others) {
            const auto wrong = [&section = section](const std::string& what) { throw ProjectError(section.file, section.line, what); };
            const auto value = [&](const std::string& name) {
                if (!gameplay_->values().contains(name)) wrong("There is no [value " + name + "]");
                return name;
            };
            if (section.kind == "eating") {
                if (any) wrong("There can only be one [eating]");
                any = true;
                Fields fields(section);
                if (const auto name = fields.text("fills", ""); !name.empty()) eating.fills = value(name);
                if (const auto name = fields.text("heals", ""); !name.empty()) eating.heals = value(name);
                if (const auto name = fields.text("power", ""); !name.empty()) eating.power = value(name);
                for (const auto& name : listIn(fields.text("quality", ""))) eating.quality.push_back(value(name));
                eating.harder = fields.number("harder", eating.harder);
                eating.luck = fields.number("luck", eating.luck);
                eating.most = static_cast<int>(fields.number("most bonuses", eating.most));
                fields.finish();
                if (eating.luck < 0 || eating.most < 1) wrong("'luck' should be at least 0, and 'most bonuses' at least 1");
            } else if (section.kind == "quality") {
                if (section.name.empty()) wrong("This needs a name, such as [quality fine]");
                Fields fields(section);
                QualityKind made{.name = section.name, .title = fields.text("title", "")};
                made.from = fields.number("from", made.from);
                made.times = fields.number("times", made.times);
                fields.finish();
                if (made.times <= 0) wrong("'times' should be more than 0");
                if (std::any_of(qualities.begin(), qualities.end(), [&](const QualityKind& one) { return one.name == made.name || (one.title.empty() && made.title.empty()); })) wrong("Each quality needs a name of its own, and only one can be without a 'title'");
                qualities.push_back(made);
            } else if (section.kind == "meal") {
                // [meal bonus strength]
                if (!section.name.starts_with("bonus ")) wrong("This should be [meal bonus <name>], such as [meal bonus strength]");
                const std::string name = trimmed(section.name.substr(6));
                Fields fields(section);
                MealBonusKind made{.title = fields.text("title", name), .value = value(fields.text("value", name))};
                made.each = fields.number("each", made.each);
                made.seconds = fields.number("seconds", made.seconds);
                fields.finish();
                if (made.seconds <= 0) wrong("'seconds' should be more than 0");
                bonuses[name] = made;
            } else if (section.kind == "food") {
                Fields fields(section);
                FoodKind made{.item = section.name, .whenEaten = fields.text("when eaten", "")};
                const auto item = gameplay_->items().find(section.name);
                if (item == gameplay_->items().end()) wrong("There is no [item " + section.name + "]");
                if (!item->second.whenUsed.empty()) wrong("An item with a [food] cannot have 'when used'. Use 'when eaten' in the [food]");
                made.fills = fields.number("fills", 0);
                made.heals = fields.number("heals", 0);
                made.gives = listIn(fields.text("gives", ""));
                for (const auto& name : listIn(fields.text("skilled", ""))) made.skilled.push_back(value(name));
                if (fields.find("complexity")) own.insert(section.name);
                made.complexity = static_cast<int>(fields.number("complexity", 1));
                fields.finish();
                if (made.complexity < 1 || made.complexity > mostComplexity) wrong("'complexity' should be from 1 to " + std::to_string(mostComplexity));
                if (!foods.emplace(section.name, made).second) wrong("There are two of these named '" + section.name + "'");
                lines[section.name] = {section.file, section.line};
            }
        }
        std::sort(qualities.begin(), qualities.end(), [](const QualityKind& a, const QualityKind& b) { return a.from < b.from; });
        for (const auto& [name, food] : foods) {
            for (const auto& bonus : food.gives) {
                if (!bonuses.contains(bonus)) throw ProjectError(lines.at(name).first, lines.at(name).second, "There is no [meal bonus " + bonus + "]");
            }
        }
        foods_ = std::move(foods);
        bonuses_ = std::move(bonuses);
        qualities_ = std::move(qualities);
        eating_ = std::move(eating);
        lines_ = std::move(lines);
        workOutComplexity(own);
        addItems();
        std::erase_if(meals_, [&](const auto& meal) { return !bonuses_.contains(meal.first); });
    }
    void check(const GameData&) override {
        for (const auto& [name, food] : foods_) {
            if (food.whenEaten.empty()) continue;
            try {
                commands_->check(food.whenEaten);
            } catch (const std::exception& error) {
                throw ProjectError(lines_.at(name).first, lines_.at(name).second, error.what());
            }
        }
    }

    void enter(Project& project, const RunningScene& scene) override {
        project_ = &project;
        scene_ = scene.name;
    }
    void leave() override { scene_.clear(); }

    void tick(double seconds) override {
        if (!project_ || project_->paused()) return;
        std::vector<std::string> over;
        for (auto& [name, meal] : meals_) {
            if ((meal.left -= seconds) <= 0) over.push_back(name);
        }
        for (const auto& name : over) end(name);
    }

    // The values are saved with what the meals added to them.
    void save(SaveData& to) const override {
        for (const auto& [name, meal] : meals_) to["meals"][name] = textOf(meal.amount) + "|" + textOf(meal.left);
    }
    void restore(const SaveData& from) override {
        meals_.clear();
        const auto found = from.find("meals");
        if (found == from.end()) return;
        for (const auto& [name, text] : found->second) {
            const auto line = text.find('|');
            if (line == std::string::npos || !bonuses_.contains(name)) continue;
            meals_[name] = {numberIn(text.substr(0, line)).value_or(0), numberIn(text.substr(line + 1)).value_or(0)};
        }
    }

private:
    [[nodiscard]] Doer doer() const { return {scene_, project_ ? project_->player() : 0, 0}; }
    [[nodiscard]] std::string say(const std::string& text) const { return interface_->translate(text); }

    [[nodiscard]] double amountOf(const MealBonusKind& bonus, const FoodKind& food, double times) const {
        const double power = eating_.power.empty() ? 0 : gameplay_->value(eating_.power);
        return rounded(bonus.each * food.complexity * times * std::max(1 + power / 100, 0.0));
    }
    [[nodiscard]] static double secondsOf(const MealBonusKind& bonus, const FoodKind& food, double times) { return std::round(bonus.seconds * food.complexity * times); }

    void end(const std::string& name) {
        const auto found = meals_.find(name);
        if (found == meals_.end()) return;
        const double amount = found->second.amount;
        meals_.erase(found);
        const std::string& value = bonuses_.at(name).value;
        gameplay_->setValue(value, gameplay_->value(value) - amount);
    }

    [[nodiscard]] static std::string variant(const std::string& food, const QualityKind& quality) { return quality.title.empty() ? food : food + " (" + quality.name + ")"; }

    // What comes out when somebody cooks this.
    [[nodiscard]] std::string cooked(const std::string& item) {
        const auto found = foods_.find(item);
        if (found == foods_.end() || qualities_.empty() || !cookable(found->second)) return item;
        const double now = score(item) + std::uniform_real_distribution<double>(-1, 1)(random_) * eating_.luck;
        const QualityKind* best = &qualities_.front();
        for (const auto& quality : qualities_) {
            if (quality.from <= now) best = &quality;
        }
        return variant(item, *best);
    }
    // Nobody cooked what comes from a field, so that is always the usual quality.
    [[nodiscard]] static bool cookable(const FoodKind& food) { return eaten(food) && food.complexity > 1; }
    [[nodiscard]] static bool eaten(const FoodKind& food) { return food.fills != 0 || food.heals != 0 || !food.gives.empty() || !food.whenEaten.empty(); }

    // Raw food is 1. A dish has one more for each kind of ingredient, on top of its most complex one.
    void workOutComplexity(const std::set<std::string>& own) {
        std::map<std::string, std::vector<const RecipeKind*>> from;
        for (const auto& [name, recipe] : gameplay_->recipes()) {
            for (const auto& made : recipe.makes) {
                if (foods_.contains(made.item) && !own.contains(made.item)) from[made.item].push_back(&recipe);
            }
        }
        std::set<std::string> busy, done = own;
        const std::function<int(const std::string&)> of = [&](const std::string& item) {
            const auto food = foods_.find(item);
            if (food == foods_.end()) {
                // One of a group is as simple as the simplest food in it.
                int least = 0;
                for (const auto& one : gameplay_->knowsItem(item) && gameplay_->items().at(item).group ? gameplay_->fitting(item) : std::vector<std::string>{}) {
                    if (const auto known = foods_.find(one); known != foods_.end() && (least == 0 || !busy.contains(one))) {
                        const int now = of(one);
                        least = least == 0 ? now : std::min(least, now);
                    }
                }
                return least;
            }
            if (done.contains(item) || !busy.insert(item).second) return food->second.complexity;
            int least = 0;
            for (const RecipeKind* recipe : from[item]) {
                int most = 0, kinds = 0;
                for (const auto& need : recipe->needs) {
                    const int its = need.item == item ? 0 : of(need.item);
                    most = std::max(most, its);
                    kinds += its > 0 ? 1 : 0;
                }
                if (kinds > 0) least = least == 0 ? most + kinds : std::min(least, most + kinds);
            }
            food->second.complexity = std::clamp(least, 1, mostComplexity);
            busy.erase(item);
            done.insert(item);
            return food->second.complexity;
        };
        for (const auto& [name, food] : foods_) (void)of(name);
    }

    // Each quality of a food is an item of its own, which recipes can use like the food itself.
    void addItems() {
        what_.clear();
        for (const auto& [name, food] : foods_) {
            if (!eaten(food)) continue;
            const ItemKind base = gameplay_->items().at(name);
            const std::vector<QualityKind> usual{{}};
            for (const auto& quality : cookable(food) && !qualities_.empty() ? qualities_ : usual) {
                ItemKind item = base;
                item.name = variant(name, quality);
                item.rank = quality.times;
                item.whenUsed = "eat " + item.name;
                if (!quality.title.empty()) {
                    item.title = say(base.title) + " (" + say(quality.title) + ")";
                    item.counts.push_back(name);
                }
                item.text = about(base.text, food, quality.times);
                what_[item.name] = {name, quality.times};
                gameplay_->addItem(std::move(item));
            }
        }
    }
    [[nodiscard]] std::string about(const std::string& text, const FoodKind& food, double times) const {
        std::string all = text.empty() ? "" : say(text);
        const auto add = [&](const std::string& line) { all += (all.empty() ? "" : ". ") + line; };
        if (food.fills != 0) add(say("Fills") + " " + textOf(rounded(food.fills * times)));
        if (food.heals != 0) add(say("Heals") + " " + textOf(rounded(food.heals * times)));
        for (const auto& name : food.gives) {
            const MealBonusKind& bonus = bonuses_.at(name);
            const double amount = rounded(bonus.each * food.complexity * times);
            add(say(bonus.title) + " " + (amount > 0 ? "+" : "") + textOf(amount) + " " + say("for") + " " + clock(secondsOf(bonus, food, times)));
        }
        return all;
    }
    [[nodiscard]] static std::string clock(double seconds) {
        const int all = static_cast<int>(std::ceil(seconds));
        return std::to_string(all / 60) + ":" + (all % 60 < 10 ? "0" : "") + std::to_string(all % 60);
    }
    [[nodiscard]] std::string list() const {
        std::string all;
        for (const auto& [name, meal] : meals_) all += (all.empty() ? "" : ", ") + say(bonuses_.at(name).title) + " " + (meal.amount > 0 ? "+" : "") + textOf(meal.amount) + " " + clock(meal.left);
        return all;
    }

    std::map<std::string, FoodKind> foods_;
    std::map<std::string, std::pair<std::string, double>> what_; // the food of each item, and how good it is
    std::vector<QualityKind> qualities_;                         // the worst first
    std::map<std::string, MealBonusKind> bonuses_;
    std::map<std::string, std::pair<std::string, int>> lines_;   // where each food is written
    EatingKind eating_;
    std::map<std::string, Meal> meals_;                          // the bonuses that last now
    std::mt19937 random_{std::random_device{}()};
    std::string scene_;
    Interface* interface_ = nullptr;
    Commands* commands_ = nullptr;
    Gameplay* gameplay_ = nullptr;
    GameParts* parts_ = nullptr;
    Project* project_ = nullptr;
};

} // namespace

std::unique_ptr<Module> makeFood() { return std::make_unique<FoodModule>(); }

} // namespace accursed
