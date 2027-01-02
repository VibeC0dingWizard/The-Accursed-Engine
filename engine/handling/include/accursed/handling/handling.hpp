// Made by AI
#pragma once

#include <cstddef>
#include <memory>
#include <set>
#include <string>

#include "accursed/blocks/blocks.hpp"
#include "accursed/kernel/module.hpp"

namespace accursed {

// What an arm does with a place that it reaches.
enum class ArmUse { nothing, takes, puts };

// The "handling" contract: machines that work with what lies on conveyors and depots, with [handler]. Funnels go between
// those and chests, presses and deployers work on what comes by below them, and arms reach from one place to another.
class Handling {
public:
    virtual ~Handling() = default;
    [[nodiscard]] virtual std::size_t handlers() const = 0; // in the current scene
    // What a funnel or an arm moves. Nothing at all in the set is for everything. False when there is none at this place.
    virtual bool setFilter(const BlockPlace& at, std::set<std::string> items) = 0;
    [[nodiscard]] virtual std::set<std::string> filter(const BlockPlace& at) const = 0;
    // What the arm at this place does with another one. False when it does not reach that.
    virtual bool setUse(const BlockPlace& arm, const BlockPlace& place, ArmUse use) = 0;
    [[nodiscard]] virtual ArmUse use(const BlockPlace& arm, const BlockPlace& place) const = 0;
    // What an arm has in its hand now, or empty.
    [[nodiscard]] virtual std::string inHand(const BlockPlace& arm) const = 0;
};

[[nodiscard]] std::unique_ptr<Module> makeHandling();

} // namespace accursed
