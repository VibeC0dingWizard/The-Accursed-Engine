// Made by AI
#pragma once

#include <memory>
#include <set>
#include <string>
#include <utility>
#include <vector>

#include "accursed/interface/interface.hpp"
#include "accursed/kernel/module.hpp"
#include <functional>

#include "accursed/world/scene.hpp"

namespace accursed {

// Sent when the player looks different.
struct LooksChanged {};

// One more page of the menu where players choose what they look like, from another module.
struct LooksPage {
    std::string title;
    std::function<void(MenuData&)> fill; // the choices, each time that the menu shows it. Can change the text too
    std::function<void()> mixed;         // after "Surprise me" or "Start over" changed everything
};

// The "looks" contract: players choose what their character looks like. The body stays the one in the game's
// files. Games use [looks], [look] and [worn], and the commands "looks" and "wear". With [form] and the command "become" they
// are something else for a while, such as a wolf.
class Looks {
public:
    virtual ~Looks() = default;

    // The menu where the player chooses, next to a picture of the character.
    virtual void open() = 0;
    [[nodiscard]] virtual bool isOpen() const = 0;
    // The same menu for somebody else, who has the body of this object. 'done' gets what was chosen, as in chosen().
    // Each [look] in 'without' is not for them, and not in the menu. One with players only = yes stays as it is.
    virtual void edit(ObjectId object, const std::string& title, const std::string& looks, std::function<void(const std::string&)> done, const std::set<std::string>& without = {}) = 0;
    // Only what this game knows, as in chosen(). For text from elsewhere.
    [[nodiscard]] virtual std::string cleaned(const std::string& looks) const = 0;

    // Everything that was chosen, as one line of text, such as "hair=Long;skin=Dark".
    [[nodiscard]] virtual std::string chosen() const = 0;
    // The same with what the player wears, and the form that they have now, such as "hair=Long;form=wolf". Only for showing them to others.
    [[nodiscard]] virtual std::string shown() const = 0;
    // Before the other pages of the menu, but not when it is about somebody else.
    virtual void addPage(const std::string& name, LooksPage page) = 0;
    virtual void removePage(const std::string& name) = 0;
    // Shows over what was chosen and stays when that changes, such as red eyes. Written as in chosen(). Empty for nothing.
    virtual void setOver(const std::string& looks) = 0;
    // What it does not know, such as from another version of the game, is left out.
    virtual void choose(const std::string& looks) = 0;
    // What the player wears over that, as names of [worn] with a / between them. What it does not know is left out.
    virtual void setWorn(const std::string& worn) = 0;
    // Whether there is such a [worn]. With a color at the end, such as "plate+A0B0C0", all that is gray on it has that color. The looks for 'dress' can have them too, such as "hair=Long;worn=iron helmet/iron boots".
    [[nodiscard]] virtual bool knowsWorn(const std::string& name) const = 0;
    // Everything there is to choose from: the name of each [look], and its choices. The first one is the usual one.
    [[nodiscard]] virtual std::vector<std::pair<std::string, std::vector<std::string>>> choices() const = 0;
    // Dresses something else that has the body of the player, such as somebody who plays along. An object of the
    // game with the same model keeps its own size, so it can be a child.
    virtual void dress(ObjectId object, const std::string& looks) = 0;
};

[[nodiscard]] std::unique_ptr<Module> makeLooks();

} // namespace accursed
