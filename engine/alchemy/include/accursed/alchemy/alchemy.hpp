// Made by AI
#pragma once

// Potions and poisons that players mix themselves. Ingredients have hidden effects, and what two of them share goes into the bottle.

#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "accursed/kernel/module.hpp"

namespace accursed {

// What a potion can do. One [brew].
struct BrewKind {
    std::string name, title, text, file; // a {} in the text is the strength
    int line = 0;
    std::string gives;      // a value that is higher for a while
    std::string adds;       // a value that gets more of it right away
    std::string does;       // commands, while the value 'power' of [alchemy] is the strength
    std::string whenHit;    // of a poison: commands for each hit, about what was hit
    std::string stronger;   // a value: how many percent stronger the player makes this
    double strength = 10;   // of a usual one
    double seconds = 0;
    double most = 0;        // of all potions together, or 0 for no limit
    [[nodiscard]] bool poison() const { return !whenHit.empty(); }
};

// A mixed potion. It is all in the name of the item, such as "potion~fine~healing:35~might:8:60".
struct Brew {
    struct Part {
        std::string name; // of a [brew]
        int strength = 1, seconds = 0;
    };
    std::string base, quality; // an item, and a [quality]
    std::vector<Part> parts;
};
[[nodiscard]] std::string nameOf(const Brew& brew);
[[nodiscard]] std::optional<Brew> brewOf(const std::string& item); // empty for a name that nobody could have made

// The "alchemy" contract.
class Alchemy {
public:
    virtual ~Alchemy() = default;
    // What a mixed potion does, or empty when the item is none.
    [[nodiscard]] virtual std::optional<Brew> brew(const std::string& item) const = 0;
    [[nodiscard]] virtual const BrewKind* kind(const std::string& brew) const = 0; // or null
    // What an ingredient really does, and what of it the player knows already.
    [[nodiscard]] virtual std::vector<std::string> effectsOf(const std::string& ingredient) const = 0;
    [[nodiscard]] virtual bool knows(const std::string& ingredient, const std::string& brew) const = 0;
    // Throw a CommandError that tells why when it is not possible now. mix gives the name of what came out, or nothing when they do not go together.
    virtual void taste(const std::string& ingredient) = 0;
    virtual std::string mix(const std::vector<std::string>& ingredients) = 0;
    // Does what drinking it does, without taking one away.
    virtual void drink(const std::string& potion) = 0;
    // Puts a poison on the weapon in the main hand.
    virtual void coat(const std::string& poison) = 0;
    // How much of an effect the player has from potions now.
    [[nodiscard]] virtual double active(const std::string& brew) const = 0;
    // How many hits a poison lasts.
    [[nodiscard]] virtual int hits() const = 0;
};

[[nodiscard]] std::unique_ptr<Module> makeAlchemy();

} // namespace accursed
