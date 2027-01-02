// Made by AI
#pragma once

// Building blocks for the rules of a game: values, items, recipes, quests, conversations and
// abilities. What they mean is up to the game's files. The engine itself knows no health or money.

#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "accursed/kernel/module.hpp"

namespace accursed {

// A number the game remembers. One [value].
struct ValueKind {
    std::string name, title;
    double start = 0;
    std::optional<double> least, most;
    double eachSecond = 0;   // how much it changes by itself
    bool resets = false;     // starts again with every scene
    std::string whenLeast, whenMost, whenChanged; // commands
};

// Something the player can carry. One [item].
struct ItemKind {
    std::string name, title, text;
    int most = 999;
    double weight = 0;       // of one
    std::string whenUsed;    // commands
    bool usedUp = true;      // whether using it takes one away
    bool carried = true;     // no for what only exists inside stations, such as molten iron
    std::vector<std::string> category; // and the category inside that, and so on
    std::vector<std::string> counts;   // other names it can be used for in a recipe, such as vegetable
    bool group = false;      // only such a name. Nobody can have one of it
    double rank = 0;         // of those that count as the same, the lowest is used first
};

struct Amount {
    std::string item;
    int count = 1;
};
// One [recipe].
struct RecipeKind {
    std::string name, title;
    std::vector<Amount> needs, makes;
    std::vector<std::string> stations; // one of these is needed, or empty for anywhere
    std::string when, whenMade;   // a condition, and commands
    double seconds = 0;           // that a station works on it by itself, or 0 for at once
    std::vector<std::string> category; // empty for the one of what it makes
    std::string family;           // recipes with the same one are one line, and players choose which of them next
    bool exactly = false;         // nothing that only counts as what it needs will do
};

enum class QuestState { hidden, open, done };
// One [quest].
struct QuestKind {
    std::string name, title, text;
    std::string doneWhen, whenDone; // a condition, and commands
    bool starts = true;             // open from the start
};

// How much the player can carry. One [carrying]. Above most there is no sprinting, and from twice
// that much on the player only crawls.
struct CarryingKind {
    double most = 100;
    std::string mostValue;   // or the name of the value that says how much, such as one that skills change
    double crawl = 0.2;      // how much of the usual speed is left
    // Commands for every so many meters walked with at least this share of the most, such as those that train a skill.
    std::string whenCarried;
    double every = 10, from = 0.5;
};

// Sent when a value or the number of an item changed. object is empty for the game's own.
struct ValueChanged {
    std::string name, object;
    double before = 0, now = 0;
};
struct QuestChanged {
    std::string quest;
    QuestState state = QuestState::hidden;
};

// Worked items are kinds of their own that are not in the files: "steel sword~3" is a steel sword with something more about it.
// Everything about it is in the name after the ~, so that it is the same in saved games and on other computers.
constexpr char workedMark = '~';
[[nodiscard]] inline std::string itemBase(const std::string& item) { return item.substr(0, item.find(workedMark)); }

class CraftingStations; // these two are in stations.hpp
class WorkingStations;

// The "gameplay" contract. Games use it with sections and commands. This is for modules.
class Gameplay {
public:
    virtual ~Gameplay() = default;

    // A value of the game, or of one object by its name. Throws CommandError when there is no such value.
    [[nodiscard]] virtual double value(const std::string& name, const std::string& object = "") const = 0;
    virtual void setValue(const std::string& name, double number, const std::string& object = "") = 0;
    // The same without doing any commands, for a value that was changed on another computer.
    virtual void putValue(const std::string& name, double number, const std::string& object = "") = 0;
    [[nodiscard]] virtual const std::map<std::string, ValueKind>& values() const = 0;

    [[nodiscard]] virtual int count(const std::string& item) const = 0;
    // How many there was room for. A negative count takes away, or nothing at all when there are too few.
    virtual int give(const std::string& item, int count) = 0;
    // Every item that a recipe can take for this one: the item itself, and all that count as it.
    [[nodiscard]] virtual std::vector<std::string> fitting(const std::string& item) const = 0;
    [[nodiscard]] virtual int countOf(const std::string& item) const = 0; // of all those together
    // Takes away as many of them as there are, up to count, and tells how many that was.
    virtual int take(const std::string& item, int count) = 0;
    // For a part of the game that knows more items than the files. It adds them each time the game loads.
    virtual void addItem(ItemKind item) = 0;
    // Whether there is such an item. A worked one begins to exist when its base does.
    [[nodiscard]] virtual bool knowsItem(const std::string& item) const = 0;
    // Finishes the kind of a worked item, which starts as a copy of its base. False when nobody can have made that. Null for none.
    virtual void useWorker(std::function<bool(ItemKind& item)> worker) = 0;
    // The same for the worked items of one base alone, such as potions that players mix. This one is asked first. Null for none.
    virtual void useWorkerOf(const std::string& base, std::function<bool(ItemKind& item)> worker) = 0;
    // The names of what the player has of this item, worked or not. The best names come last.
    [[nodiscard]] virtual std::vector<std::string> carriedOf(const std::string& item) const = 0;
    // What a sum such as "smithing*0.5+luck" is now. It can have values, and what texts can show. Empty when it is none.
    [[nodiscard]] virtual std::optional<double> sum(const std::string& text) const = 0;
    // Decides what really comes out when a recipe makes an item, such as a good or a bad one. Null for the item itself.
    virtual void useMaker(std::function<std::string(const std::string& item)> maker) = 0;
    [[nodiscard]] virtual std::string made(const std::string& item) const = 0;
    [[nodiscard]] virtual const std::map<std::string, ItemKind>& items() const = 0;
    [[nodiscard]] virtual double weight() const = 0; // of everything the player carries

    [[nodiscard]] virtual bool canCraft(const std::string& recipe) const = 0;
    virtual bool craft(const std::string& recipe) = 0;
    [[nodiscard]] virtual const std::map<std::string, RecipeKind>& recipes() const = 0;
    // Null takes them away.
    virtual void useStations(CraftingStations* stations) = 0;
    virtual void useWork(WorkingStations* work) = 0;

    [[nodiscard]] virtual QuestState quest(const std::string& name) const = 0;
    virtual void setQuest(const std::string& name, QuestState state) = 0;
};

[[nodiscard]] std::unique_ptr<Module> makeGameplay();

} // namespace accursed
