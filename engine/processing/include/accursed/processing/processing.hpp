// Made by AI
#pragma once

#include <cstddef>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <utility>
#include <vector>

#include "accursed/blocks/blocks.hpp"
#include "accursed/kernel/module.hpp"

namespace accursed {

// What one station is doing.
struct WorkState {
    std::string running;               // the recipe it works on, or empty
    double part = 0;                   // of that, from 0 to 1
    std::string kept;                  // the recipe it goes on with by itself, or empty
    std::size_t orders = 0;            // that still wait
    std::string waits;                 // why it does not go on: "power", "turning", "things", "room", "when", "blocks" or empty
    std::map<std::string, int> inside; // items by their name
};

// Sent on the computer of a guest, for the host: they look into a chest, put something in, or take it out when count
// is less than 0. What the host says about it goes to told().
struct StoreAsked {
    BlockPlace at;
    std::string item; // empty for only a look
    int count = 0;
};

// The "processing" contract: stations that work by themselves on recipes with 'seconds'.
//
// A station that works has one moment in a list, which is when it will be done. One that waits is
// looked at again when what it waits for changes. So nothing goes over all stations, and a thousand
// that stand still cost nothing. Each frame has a small amount of time for this. When there is more
// to do, the clock of the stations waits, so a factory that is too large runs slower and not the game.
//
// Stations use what is in the ones they touch, and in those at the other end of a [line].
class Processing {
public:
    virtual ~Processing() = default;
    [[nodiscard]] virtual WorkState state(const BlockPlace& at) const = 0;
    // How many of an item could be put in, or with a negative number taken out.
    virtual int put(const BlockPlace& at, const std::string& item, int count) = 0;
    // For conveyors and other things that bring and fetch. The station that a block is a part of, when it keeps anything.
    [[nodiscard]] virtual std::optional<BlockPlace> storeAt(const BlockPlace& at) = 0;
    // One thing that can be taken away from there: what a station made, or anything out of a chest. Empty for nothing.
    [[nodiscard]] virtual std::string ready(const BlockPlace& at) = 0;
    // Puts in one, if there is room and a station has a use for it.
    virtual bool bring(const BlockPlace& at, const std::string& item) = 0;
    // Whether bring() would put it in now.
    [[nodiscard]] virtual bool takes(const BlockPlace& at, const std::string& item) = 0;
    // The same as ready(), but only one of those that are wanted.
    [[nodiscard]] virtual std::string readyOf(const BlockPlace& at, const std::function<bool(const std::string&)>& wanted) = 0;

    // For something that hands things to a station and takes back what it makes, such as a press above a conveyor.
    // enough: whether it can do this recipe with what is brought, and for the rest with what it reaches by itself.
    // begin does it. What was brought is used up then. False when it does something else now.
    [[nodiscard]] virtual bool enough(const BlockPlace& at, const std::string& recipe, const std::map<std::string, int>& brought) = 0;
    virtual bool begin(const BlockPlace& at, const std::string& recipe, const std::map<std::string, int>& brought) = 0;
    // What came out of that, each thing by itself. They are only given once.
    virtual std::vector<std::string> finished(const BlockPlace& at) = 0;

    // Where the line of this block goes on through the air, with 'reaches'. Each wire is only there once, at one of its ends.
    [[nodiscard]] virtual std::vector<std::pair<BlockPlace, BlockPlace>> wires() const = 0;
    // The recipe it goes on with, or empty for none.
    virtual bool keep(const BlockPlace& at, const std::string& recipe) = 0;
    [[nodiscard]] virtual std::size_t working() const = 0; // stations that work now
    // For a guest: what is in there now, and how many of what they asked for went in or came out.
    virtual void told(const BlockPlace& at, const std::map<std::string, int>& inside, const std::string& item, int asked, int moved) = 0;
    // Takes out everything that can be carried, such as when a guest digs it up. Works for chests of the land too.
    virtual std::map<std::string, int> emptied(const BlockPlace& at) = 0;
    // The same three for a guest of this name, who has things of their own in a chest with 'each player = yes' in its [loot].
    [[nodiscard]] virtual std::map<std::string, int> insideFor(const std::string& player, const BlockPlace& at) = 0;
    virtual int putFor(const std::string& player, const BlockPlace& at, const std::string& item, int count) = 0;
    virtual std::map<std::string, int> emptiedFor(const std::string& player, const BlockPlace& at) = 0;
    // For stations that something else can move, such as a shaft that turns. These need no power then, and wait when
    // they get neither. pace is how fast one works, or 0 when it stands still.
    virtual void setDriven(std::set<std::string> stations) = 0;
    virtual void drive(const BlockPlace& at, double pace) = 0;
    // The seconds that all stations together may use in each frame.
    virtual void setBudget(double seconds) = 0;
};

[[nodiscard]] std::unique_ptr<Module> makeProcessing();

} // namespace accursed
