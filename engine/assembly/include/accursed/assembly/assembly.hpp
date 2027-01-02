// Made by AI
#pragma once

// Tools, weapons and armor that players put together from parts, such as a blade, a guard, a grip and a pommel.
// Each part has its own material, quality and enchantments, and all of them work together in the finished thing.

#include <array>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "accursed/gameplay/gameplay.hpp"
#include "accursed/kernel/module.hpp"
#include "accursed/rendering/rendering.hpp"

namespace accursed {

// One part. Alone it is an item such as "long blade~steel.3.flames:12.x90".
struct MadePart {
    struct Enchantment {
        std::string name; // of an [enchantment]
        int strength = 1;
    };
    std::string component;              // of a [component], which is an [item] too
    std::vector<std::string> materials; // one, or two that are mixed
    int quality = 0;                    // 1 for the first of the levels of [assembling], and so on
    std::array<int, 3> hones{};         // how often it was honed to be sharper, quicker and handier
    std::vector<Enchantment> enchantments;
    struct Ornament {
        std::string name, material; // of an [ornament] and a [stuff]
    };
    std::vector<Ornament> ornaments; // such as a gem that is set into it. One of each kind
    int charge = 0;                     // uses, for enchantments that need some
};
// What was put together, such as "sword~long blade.steel.3.flames:12.x90~leather grip.leather.1".
struct MadeThing {
    std::string base; // of an [assembly], which is an [item] and a [gear] too
    std::vector<MadePart> parts;
};
// Names without anything about whether the game has such things. Each thing has only one name.
[[nodiscard]] std::string nameOf(const MadePart& part);
[[nodiscard]] std::string nameOf(const MadeThing& thing);

// Sent when a made thing became another one, so that what others know about it can go along.
struct MadeChanged {
    std::string before, now;
};

// The "assembly" contract.
class Assembly {
public:
    virtual ~Assembly() = default;

    // What an item is, or empty when it is no such thing.
    [[nodiscard]] virtual std::optional<MadePart> part(const std::string& item) const = 0;
    [[nodiscard]] virtual std::optional<MadeThing> thing(const std::string& item) const = 0;
    // The names of all components, and of everything that can be put together.
    [[nodiscard]] virtual std::vector<std::string> components() const = 0;
    [[nodiscard]] virtual std::vector<std::string> assemblies() const = 0;
    // Where the things are worn that a component can be in, and how much of the strength of an enchantment it takes.
    [[nodiscard]] virtual std::vector<std::string> slotsOf(const std::string& component) const = 0;
    // Whether it goes into something that hits or digs, and not only into armor.
    [[nodiscard]] virtual bool strikes(const std::string& component) const = 0;
    // How it looks, or nothing when it is not made of parts.
    [[nodiscard]] virtual std::vector<LookPart> look(const std::string& item) const = 0;
    // What a component looks like on somebody who wears it: the name of a [worn], or empty. And the color of a part.
    [[nodiscard]] virtual std::string wornOf(const std::string& component) const = 0;
    [[nodiscard]] virtual Color colorOf(const MadePart& part) const = 0;
    // The items that a part was made of, with those of its ornaments.
    [[nodiscard]] virtual std::vector<Amount> costOf(const MadePart& part) const = 0;
    [[nodiscard]] virtual double magicOf(const std::string& component) const = 0;
    // The enchantments of all parts together. The same one on another part adds only a share of its strength.
    [[nodiscard]] virtual std::vector<MadePart::Enchantment> together(const MadeThing& thing) const = 0;

    // Title, text and weight of such an item, and what it does as gear. For the module that also knows about enchantments.
    virtual void finish(ItemKind& item) const = 0;
    virtual void finish(struct GearKind& gear) const = 0;
    // Asked before something is taken apart. It gives the reason why not, or nothing.
    virtual void askBefore(std::function<std::string(const std::string& item)> whyNot) = 0;

    // The best quality that the player can work with now.
    [[nodiscard]] virtual int reachable() const = 0;
    // These throw a CommandError that tells why when it is not possible now, and give the name of what came out.
    virtual std::string make(const std::string& component, const std::vector<std::string>& materials) = 0;
    virtual std::string join(const std::string& assembly, const std::vector<std::string>& parts) = 0;
    virtual void takeApart(const std::string& item) = 0;
    // Puts an ornament on a part, or takes them all off again, which gives the materials back.
    virtual std::string decorate(const std::string& part, const std::string& ornament, const std::string& material) = 0;
    virtual std::string strip(const std::string& part) = 0;
    virtual std::string rework(const std::string& item) = 0; // every part of it gets as good as the player can make it
    virtual void mend(const std::string& item) = 0;
    // What it was used for makes it ready to be honed. Which is 0 for sharper, 1 for quicker and 2 for handier.
    [[nodiscard]] virtual bool canHone(const std::string& item) const = 0;
    virtual std::string hone(const std::string& item, int which) = 0;
};

[[nodiscard]] std::unique_ptr<Module> makeAssembly();

} // namespace accursed
