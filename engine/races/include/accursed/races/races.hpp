// Made by AI
#pragma once

// The race of the player, and what goes on top of it, such as an elf who is a vampire.

#include <memory>
#include <string>
#include <vector>

#include "accursed/kernel/module.hpp"

namespace accursed {

// The "races" contract. Players choose one [race] with players = yes of those that the people of villages have. One with
// layer = yes happens to them instead, for as long as its condition is so. A [blend] is for both together.
class Races {
public:
    virtual ~Races() = default;

    // The name of the [race] of the player, or empty in a game without any for players.
    [[nodiscard]] virtual std::string race() const = 0;
    virtual void choose(const std::string& race) = 0;
    // The names of those on top of it now.
    [[nodiscard]] virtual std::vector<std::string> layers() const = 0;
    // For people, such as "Elf vampire".
    [[nodiscard]] virtual std::string title() const = 0;
};

[[nodiscard]] std::unique_ptr<Module> makeRaces();

} // namespace accursed
