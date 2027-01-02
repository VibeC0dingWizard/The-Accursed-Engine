// Made by AI
#pragma once

#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "accursed/blocks/blocks.hpp"
#include "accursed/building/building.hpp"
#include "accursed/kernel/module.hpp"
#include "accursed/world/scene.hpp"

namespace accursed {

// Somebody who lives in a village. The same world always has the same people.
struct Person {
    std::string id;     // where they live and their number there, such as "200 -400 3"
    std::string first, family;
    bool woman = false;
    int age = 30;       // years
    int startAge = 30;  // how old they were at first, whatever happened since
    std::string looks;  // those they were born with, see Looks::chosen. Their race is there too, such as "race=elf"
    std::string styled; // what a player chose for them instead, or empty
    std::string shown;  // what they look like now, such as with gray hair
    std::string race;   // the name of a [race], or empty
    std::string kin;    // when that one is a layer, such as vampire, the [race] below it, or empty. Also in looks, such as "kin=elf"
    std::string job, personality; // names of a [job] and a [personality], or empty
    std::vector<std::string> traits;
    BlockPlace home;    // their bed, or the middle of the village

    // What can change.
    double mood = 0;    // from -100 to 100
    bool moved = false; // to another home than their first
    std::string order;  // empty, "stay" or "follow"
    double hired = 0;    // seconds that they still work for that player
    std::string follows; // the name of the player, when that is the order. Empty is the one who owns the world
};

// Somebody who comes to live in a village. Without a first name, everything but the bed and the job is as chance has it.
struct Settler {
    BlockPlace bed;
    std::string job = {}, first = {}, family = {}, personality = {}, looks = {};
    bool woman = false;
    int age = 0;
    int startAge = -1; // when it is not the same, see Person
};

// What players have of a [race]. Villagers have the same ones.
struct RaceKind {
    std::string name, title, text;
    bool layer = false;                // goes on top of another race, such as vampire
    bool forPlayers = false;           // can be chosen, or with a layer, happens
    std::string when;                  // the condition for a layer
    std::map<std::string, std::vector<std::string>> looks; // of a [look] the choices that come with it. A player begins with the first one
    std::vector<std::string> marks;    // each [look] that stays theirs under a layer
    std::vector<std::pair<std::string, double>> gives; // values
    std::string whenChosen, whenLeft;  // commands
    double share = 0;                  // how frequent it is next to the others
    std::vector<std::pair<std::string, double>> creatures; // values of creatures that have it
    std::string file;
    int line = 0;
};
// A race and a layer together, such as [blend elf vampire].
struct BlendKind {
    std::string race, layer, title, text;
    std::vector<std::pair<std::string, double>> gives; // on top of those of both
    std::string file;
    int line = 0;
};

// Lets other modules take part in talking, such as with marriage. What is decided, the host decides. A player is a
// name, which is empty for the one who owns the world.
class TalkPart {
public:
    struct Answer {
        std::string said;   // can have <me>, <player> and so on
        bool takes = false; // the item
    };
    struct Choice {
        std::string title, asks; // what 'asked' gets when it is chosen
        bool can = true;
        std::function<void()> here = {}; // done on this computer, instead of asking the host
    };
    virtual ~TalkPart() = default;
    // Nothing when it is a gift like any other.
    virtual std::optional<Answer> given(const Person& person, const std::string& player, const std::string& item) = 0;
    virtual std::optional<Answer> asked(const Person& person, const std::string& player, const std::string& what) = 0;
    // They took a gift, and did not dislike it.
    virtual void took(const Person&, const std::string& /*player*/, const std::string& /*item*/) {}
    // What they say when the player comes, instead of what they say to everybody. Empty for the usual.
    [[nodiscard]] virtual std::vector<std::string> greets(const Person& person, const std::string& player) = 0;
    // On every computer, for its own player: what can be asked, and a line about them, or empty.
    [[nodiscard]] virtual std::vector<Choice> choices(const Person& person) = 0;
    [[nodiscard]] virtual std::string about(const Person& person) = 0;
};

// Where somebody goes for their work.
struct Trip {
    Vec3 goal;
    double speed = 1;                   // a part of their own. With 0 they stand still
    std::optional<BlockPlace> beside;   // with one, they are inside next to this block after they came close. Doors only open for players
};

// A place where people live together.
struct Village {
    std::string id;     // such as "200 -400", the place of its middle
    Settlement of;
    std::vector<Person> people;
};

// The "people" contract: villages have people with names, faces, jobs, personalities and moods, who can be talked to
// and given things, and who like each player more or less. Games use [people], [job], [personality], [trait], [mood],
// [race], [blend], [age] and [way], and the command "meet".
class People {
public:
    virtual ~People() = default;

    // Who an object is, or nothing when it is not one of them.
    [[nodiscard]] virtual std::optional<Person> who(ObjectId object) const = 0;
    // Everybody who is there now, with their objects.
    [[nodiscard]] virtual std::vector<std::pair<ObjectId, Person>> here() const = 0;

    // How much somebody likes the player of this computer, from -100 to 200.
    [[nodiscard]] virtual double hearts(const std::string& person) const = 0;
    virtual void addHearts(const std::string& person, double by) = 0;

    // The same for a player of a shared game, by name. The one who owns the world has none. Only the host knows it of everybody.
    [[nodiscard]] virtual double heartsFor(const std::string& person, const std::string& player) const = 0;
    virtual void addHeartsFor(const std::string& person, const std::string& player, double by) = 0;

    // The nearest village with its middle within so many blocks along x or z.
    [[nodiscard]] virtual std::optional<Village> villageAt(const Vec3& place, double within) = 0;
    // One more of the people, who comes from elsewhere and sleeps at this place. The same number is always the same
    // person. Whoever asks for it has to do so again when the game is loaded, and on each computer.
    virtual void settleIn(const std::string& village, int number, const Settler& settler) = 0;
    // A name and a face for somebody new.
    [[nodiscard]] virtual Settler somebody(bool woman, int age) = 0;
    // That person goes away again, on each computer that asks for it.
    virtual void moveOut(const std::string& village, int number) = 0;
    // Somebody who is dead or otherwise not there, whatever made them live there, until this is called again. Lasts
    // until the scene ends, on each computer that asks for it.
    virtual void setGone(const std::string& id, bool gone) = 0;
    // For the host: somebody who is not there now stands on the ground at this place, and goes home from there.
    virtual void appear(const std::string& id, const Vec3& ground) = 0;
    // As the files have them.
    [[nodiscard]] virtual std::vector<RaceKind> races() const = 0;
    [[nodiscard]] virtual std::vector<BlendKind> blends() const = 0;
    [[nodiscard]] virtual bool isJob(const std::string& name) const = 0;
    // Of the villages that are known now, which are those where players were, the ids, and each of them.
    [[nodiscard]] virtual std::vector<std::string> villages() const = 0;
    [[nodiscard]] virtual std::optional<Village> village(const std::string& id) const = 0;
    [[nodiscard]] virtual std::optional<Person> person(const std::string& id) const = 0;
    // Somebody gets older, on each computer that asks for it. A child who is grown up then needs a job, and this gives
    // the name of one that fits when 'job' is empty.
    virtual std::string setAge(const std::string& id, int age, const std::string& job = "") = 0;
    virtual void rename(const std::string& id, const std::string& first) = 0;
    // For the host: where they sleep, and what they do, whoever they like. See Person::order.
    virtual void setHome(const std::string& id, const BlockPlace& bed) = 0;
    virtual void setOrder(const std::string& id, const std::string& order, const std::string& player) = 0;
    virtual void addPart(TalkPart& part) = 0;
    virtual void removePart(TalkPart& part) = 0;
    // For the host: whether somebody can do something of their own now. They are there, awake, and neither fight nor do
    // what a player asked them for. Only then they go where setTrip says, until that is called again without one.
    [[nodiscard]] virtual bool isFree(const std::string& id) const = 0;
    virtual void setTrip(const std::string& id, const std::optional<Trip>& trip) = 0;
    // On this computer: what they have in their hand for their work, a [held], and whether they swing it. Empty for the usual.
    virtual void setTool(const std::string& id, const std::string& held, bool swings) = 0;
    // Says whether an object is an enemy of somebody. Without an answer it is when it comes after players.
    virtual void useEnemies(std::function<std::optional<bool>(const Person& person, ObjectId object)> isEnemy) = 0;
    // What that says, or nothing. Those whose job is to fight go after their enemies, and others flee from them.
    [[nodiscard]] virtual std::optional<bool> isEnemy(const Person& person, ObjectId object) const = 0;
    // Whether their job is one that goes after monsters.
    [[nodiscard]] virtual bool fights(const std::string& id) const = 0;
    virtual void cheerOne(const std::string& id, double by) = 0; // the mood
    // Changes the mood of everybody there.
    virtual void cheer(const std::string& village, double by) = 0;

    // Opens the menu for talking.
    virtual void meet(ObjectId object) = 0;
    // One [way] of talking, a gift, or asking for "follow", "stay", or nothing to go on as usual. What they say
    // back is in answer(). A guest gets it a moment later, because the host decides.
    virtual void talk(ObjectId object, const std::string& way) = 0;
    virtual void give(ObjectId object, const std::string& item) = 0;
    virtual void ask(ObjectId object, const std::string& order) = 0;
    [[nodiscard]] virtual const std::string& answer() const = 0;
    // On this computer, whoever the player talks to says this. It can have <me>, <player> and so on.
    virtual void reply(const std::string& text) = 0;
};

[[nodiscard]] std::unique_ptr<Module> makePeople();

} // namespace accursed
