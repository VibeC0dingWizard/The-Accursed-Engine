// Made by AI
#pragma once

#include <cstddef>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "accursed/blocks/blocks.hpp"
#include "accursed/kernel/module.hpp"

namespace accursed {

// The "belts" contract: conveyors that carry who stands on them, and bring things from one station to the next, with
// [conveyor], and depots, where things lie still, with [depot]. It also draws the wires between poles that carry power.
//
// Things come to the middle of each place from behind, and what was worked on there goes on from just after it. So
// nothing is worked on twice by the same machine.
class Belts {
public:
    virtual ~Belts() = default;
    [[nodiscard]] virtual std::size_t carried() const = 0; // things that lie on conveyors and depots now

    // ---- For machines that work with what lies there. On the computer of a guest, nothing lies anywhere ----

    struct Lying {
        std::string item;
        bool done = false;   // it is past the middle, or was worked on
        bool middle = false; // it has come to the middle. Always so on a depot
    };
    // Whether things can lie at this place of the current scene, and whether they stay there.
    [[nodiscard]] virtual bool carries(const BlockPlace& at) const = 0;
    [[nodiscard]] virtual bool isDepot(const BlockPlace& at) const = 0;
    [[nodiscard]] virtual std::vector<Lying> lying(const BlockPlace& at) = 0; // the one that is furthest comes first
    // Puts one in the middle, if there is room. done is for what was worked on here.
    virtual bool lay(const BlockPlace& at, const std::string& item, bool done = false) = 0;
    // Takes away the first one that is wanted, and tells which one that was. Empty for none.
    virtual std::string lift(const BlockPlace& at, const std::function<bool(const Lying&)>& wanted) = 0;
    // What is for a machine here stops in the middle, while this says so. Null for no longer.
    virtual void stopHere(const BlockPlace& at, std::function<bool(const std::string& item)> wanted) = 0;
    // Nothing comes to the middle while a machine works there. This is what one sees there meanwhile, or empty for
    // nothing. Without a value, things go on.
    virtual void hold(const BlockPlace& at, std::optional<std::string> item) = 0;
    // The color that an item has on a conveyor.
    [[nodiscard]] virtual Color colorOf(const std::string& item) = 0;
};

[[nodiscard]] std::unique_ptr<Module> makeBelts();

} // namespace accursed
