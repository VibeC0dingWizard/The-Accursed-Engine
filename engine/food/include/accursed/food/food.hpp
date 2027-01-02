// Made by AI
#pragma once

#include <map>
#include <memory>
#include <string>
#include <vector>

#include "accursed/kernel/module.hpp"

namespace accursed {

// What an item does when it is eaten. One [food].
struct FoodKind {
    std::string item;
    double fills = 0, heals = 0;      // 0 of both is an ingredient, which nobody eats
    std::vector<std::string> gives;   // names of [meal bonus]
    int complexity = 1;               // 1 is raw, and each step and each ingredient makes it more
    std::vector<std::string> skilled; // values that make this kind of food better, such as baking
    std::string whenEaten;            // commands
};
// How good a dish came out. One [quality]. Without a title it is the usual one.
struct QualityKind {
    std::string name, title;
    double from = 0;  // the least score for it
    double times = 1; // how much more it does than the usual one
};
// Something that a meal gives for a while. One [meal bonus].
struct MealBonusKind {
    std::string title, value; // of the game, that is changed for as long as it lasts
    double each = 1;          // for each step of complexity
    double seconds = 60;      // the same
};

// The "food" contract: dishes that come out good or bad, and meals that give bonuses for a while.
// A bonus is bigger and lasts longer for a complex dish, and for a good one.
class Food {
public:
    virtual ~Food() = default;
    [[nodiscard]] virtual const std::map<std::string, FoodKind>& foods() const = 0;
    // From the worst to the best.
    [[nodiscard]] virtual const std::vector<QualityKind>& qualities() const = 0;
    // The item for a dish of this quality. The usual quality is the item itself.
    [[nodiscard]] virtual std::string itemOf(const std::string& food, const std::string& quality) const = 0;
    // How good this will be, before luck: what the player is good at, less for a complex dish.
    [[nodiscard]] virtual double score(const std::string& food) const = 0;
    // Does all that eating one does, without taking one away.
    virtual void eat(const std::string& item) = 0;
    // The bonuses that last now, and how many seconds each has left.
    [[nodiscard]] virtual std::map<std::string, double> meals() const = 0;
    virtual void endMeals() = 0;
};

[[nodiscard]] std::unique_ptr<Module> makeFood();

} // namespace accursed
