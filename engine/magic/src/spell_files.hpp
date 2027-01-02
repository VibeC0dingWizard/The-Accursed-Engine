// Made by AI
#pragma once

// What [spell], [rune], [school], [pool], [status] and [magic] say.

#include <map>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "accursed/project/game_files.hpp"

namespace accursed {

struct Cost {
    std::string name; // a value or an item
    double count = 1;
};

enum class SpellShape {
    self,  // the player
    touch, // the nearest creature where the player points, close by
    bolt,  // flies until it hits something
    beam,  // hits at once
    burst, // around the player
    rain   // bolts that fall on the place where the player points
};

// One [spell]. A [rune] has the same settings, and says how or what as a part of a spell.
struct SpellKind {
    std::string name, title, text, school;
    double level = 0;           // of the school's skill
    std::vector<Cost> costs;
    double castTime = 0, wait = 0;
    SpellShape shape = SpellShape::bolt;
    double reach = 0;           // meters, or 0 for the usual of its shape
    double speed = 24, size = 0.3, gravity = 0;
    double radius = 0;          // of what happens where it lands, or 0 for only what it hits
    int count = 1;
    double spread = 0;          // degrees between bolts, or meters for rain
    int pierces = 0, jumps = 0; // creatures it goes through, and creatures it goes on to
    bool homes = false;
    double lasts = 0, every = 1; // stays there, and works again every so often

    double damage = 0, heals = 0;
    double drains = 0;          // the part of the damage that the player gets as health
    double pushes = 0;          // meters per second, or less than 0 to pull
    double blinks = 0;          // meters that it can bring the player
    double digs = 0;            // blocks around where it lands
    std::vector<std::pair<std::string, std::string>> changes; // blocks, and what they turn into. "nothing" is air
    std::vector<std::pair<std::string, double>> statuses;     // on what it hits, or on the player for self
    std::string summons;
    double stays = 60;          // seconds that a helper does
    std::string when, whenNot;                 // a condition for casting it, and what is said when it is not so
    std::string whenCast, whenHit, whenLanded; // commands

    std::optional<Color> color;
    std::string trail, flash, castFlash; // effects
    std::string sound;
    bool known = false;
    double streams = 0, streamEvery = 0.25; // seconds that it goes on by itself, and between two of them
    bool book = false;                       // too much for bare hands: it needs a page of a grimoire, or a scroll
    std::string scroll;                      // the item that it is written on
    int hands = 1;                           // 2 for one that takes both
    double boost = 1;                        // for how it is cast now
    std::string from;                        // main, off, page or both, for the same
    std::string file;
    int line = 0;

    // ---- Only for a [rune] ----
    enum class Part { none, form, act, change } part = Part::none;
    double stronger = 1, wider = 1, longer = 1, further = 1, dearer = 1;
    int more = 0;
};

struct SchoolKind {
    std::string name, title, skill;
    Color color{0.6f, 0.75f, 1};
    double eachLevel = 1;                        // percent more power for each level of the skill
    std::vector<std::string> power, saving;      // values, in percent
};

// Something that comes back by itself, such as mana. It is also a [value] with the same name.
struct PoolKind {
    std::string name, skill;
    double most = 100, eachLevel = 0, returns = 1, returnsEachLevel = 0, pause = 0, training = 1;
    std::string more, faster;                    // values: more in it, and percent faster
};

struct StatusKind {
    std::string name, title, whenStarts, whenEnds, commands, effect;
    double lasts = 5, every = 1, pace = 1;
    std::string file;
    int line = 0;
};

// One [magic], for everything together.
struct MagicKind {
    std::string life = "life", health = "health"; // values of creatures, and of the player
    std::string power;                            // a value that is set to how strong a spell is, for its commands
    std::string helpers = "1", parts = "3";       // numbers or values: how many at once, and runes of each sort in one spell
    std::string pages = "0";                      // in the grimoire, a number or a value
    std::string bookPower = "0", handPower = "0"; // percent stronger from a page or a scroll, and by hand
    std::string savesHealth = "0", savesItems = "0"; // percent less health for a spell, and percent chance that an item for it is not used up
    std::string criticalChance = "0", criticalDamage = "0", pierces = "0"; // percent of hits that are critical, how much more those do, and how much of what a creature resists does not count
    std::string castsFaster = "0", waitsLess = "0";  // percent faster casting, and percent less time until it can be cast again
    std::vector<Cost> writing;                    // items for a scroll with a spell of the player's own. Without any, those are cast by hand
    std::string bothHands = "1";                  // above 0 when the player can cast with both hands at once
    std::string dualPower = "0", enhancedPower = "0"; // percent stronger for the same spell in both hands, and with a grimoire on top. 0 when the player cannot
    double training = 0.5;                        // for the skill of the school, for each point of a pool that a spell costs
};

// What a creature adds. Settings of an [object].
struct CreatureMagic {
    std::vector<std::string> weak, resists; // schools
    bool friendly = false;
    std::string helps;                      // commands of a helper, about the creature it is at
    double reach = 2, every = 1.5, speed = 7, sees = 18, height = 0.4;
    std::string file;
    int line = 0;
};

struct MagicFiles {
    std::map<std::string, SpellKind> spells, runes;
    std::map<std::string, SchoolKind> schools;
    std::map<std::string, PoolKind> pools;
    std::map<std::string, StatusKind> statuses;
    std::map<std::pair<std::string, std::string>, CreatureMagic> creatures; // by scene and object
    MagicKind magic;
};

// How far a spell goes when it does not say so.
[[nodiscard]] inline double usualReach(SpellShape shape) { return shape == SpellShape::touch ? 3.5 : shape == SpellShape::beam ? 30 : shape == SpellShape::burst ? 5 : 40; }

// The blocks with this name. For a fluid, all of its heights, with a full block first.
[[nodiscard]] std::vector<BlockId> blocksNamed(const BlockKinds& kinds, const std::string& name);

[[nodiscard]] MagicFiles readMagic(const GameData& game);

// One spell out of runes. The first is its form. Empty when they do not go together.
[[nodiscard]] std::optional<SpellKind> joined(const std::string& title, const std::vector<const SpellKind*>& runes);

} // namespace accursed
