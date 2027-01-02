// Made by AI
#pragma once

// What things are worth: what they are made of, and how strong all of their effects are and for how long.

#include <memory>
#include <string>

#include "accursed/kernel/module.hpp"

namespace accursed {

// The "prices" contract. All of it is in the coins of the game.
class Prices {
public:
    virtual ~Prices() = default;
    [[nodiscard]] virtual double worth(const std::string& item) const = 0;
    // What traders ask and pay for one of it, before the player haggles. What they ask is always more.
    [[nodiscard]] virtual double asks(const std::string& item) const = 0;
    [[nodiscard]] virtual double pays(const std::string& item) const = 0;
    // What a price becomes for a player who haggles.
    [[nodiscard]] virtual int earned(double price) const = 0;
    [[nodiscard]] virtual int paid(double price) const = 0;
    // What traders still spend today on things that players made.
    [[nodiscard]] virtual double purse() const = 0;
    // Throw a CommandError that tells why when it is not possible now.
    virtual void sell(const std::string& item) = 0;
    virtual void buy(const std::string& item) = 0;
};

[[nodiscard]] std::unique_ptr<Module> makePrices();

} // namespace accursed
