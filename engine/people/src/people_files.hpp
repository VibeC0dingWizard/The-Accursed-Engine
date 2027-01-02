// Made by AI
#pragma once

// What games write about their people.

#include <map>
#include <string>
#include <vector>

#include "accursed/project/game_files.hpp"
#include "accursed/project/text_file.hpp"

namespace accursed {

// How somebody looks, such as "hat" with one of {"Wide hat", "Cap"}.
using LookPools = std::map<std::string, std::vector<std::string>>;

// Everybody. One [people].
struct Hiring {
    std::string title = "Hire";
    std::string needs, pays; // a condition, and commands
    double lasts = 1200;     // seconds
};

struct PeopleKind {
    std::vector<std::string> objects;     // the first is for grown-ups, the second, if any, for children, and the third for those under 3
    std::vector<std::string> livesIn;     // kinds of villages and buildings
    std::map<std::string, int> leastIn;   // of those that have a number of their own
    std::vector<std::string> beds;        // blocks
    double perBed = 0.7;
    int least = 4, most = 16;             // in one place
    std::vector<std::string> women, men, families; // names
    LookPools never, womenNever, menNever, childrenNever; // looks that they do not have. An empty list is all but the first choice
    LookPools womenWear, menWear;         // looks of grown-ups only, that change nothing about the others that they have
    LookPools old;                        // looks of those over 60
    LookPools later;                      // looks that nobody has in land from before laterSince, so that everybody there stays as they were
    int laterSince = 0;
    double styles = 0;                    // hearts from which a player can change what they look like, or 0 for never
    double together = 0.7;                // how many houses of a village have its usual race
    std::map<std::string, double> usually; // how many have the first choice of a [look], such as no hat
    double children = 0.15, traits = 0.25; // parts of all
    double friends = 40, follows = 15;    // hearts for being a friend, and for following
    double reach = 64;                    // meters from a player at which they are there
    std::vector<std::string> greets, agrees, refuses, thanks, declines; // what they say
    std::map<std::string, std::string> knows; // kinds of places they tell about, such as "a crypt"
    std::vector<std::string> gives;       // commands of a friend for a present, now and then
    double givesEvery = 900;              // seconds, at least
    // ---- Fighting, and being hired ----
    std::string punishes;                 // commands for a player that somebody who fights has reached
    double angryFor = 30;                 // seconds that they come after a player who hurt one of them
    double offense = 12;                  // hearts that it costs
    std::vector<std::string> hurt;        // what they say then
    Hiring hiring;
    std::string file;
    int line = 0;
};

// What a [job], [personality], [trait], [race], [blend], [age] and [mood] have in common.
struct PersonalKind {
    std::string name, title, text;
    double share = 1;                     // how frequent it is next to the others
    std::vector<std::string> likes, dislikes; // items, or names that they count as
    std::vector<std::string> says;
    LookPools wears;
    double wins = 1, loses = 1;           // how much more or less hearts change when a talk goes well or badly
    double pace = 1;                      // next to the usual one
    double mood = 0;                      // the usual one, or for a [mood] the least that it begins at
    // ---- Of a [job] ----
    std::vector<std::string> places;      // blocks in the village that make it more likely
    int most = 0;                         // in one place, or 0 for any number
    int least = 0, leastSince = 0;        // the first grown-ups of a village get it until there are so many, in land from that version on
    std::string trade;                    // commands
    std::string tradeTitle = "Trade";
    Hiring hiring;                        // instead of that of [people], when it has 'hire pays'
    std::string mainHand, offHand;        // the [held] that they carry
    std::vector<std::string> races, notRaces; // only for these, or not for these. Empty for everybody
    std::string ray;                      // the [school] of the ray that shows when they fight from afar
    LookPools equips;                     // what they wear for it, each a [worn] or nothing
    bool nights = false;                  // up at night. A race with this sleeps by day
    std::string fights;                   // commands for a creature that they hit
    // ---- Of a [race] ----
    std::string object;                   // for its grown-ups, instead of the first of [people]
    bool shown = true;                    // in what one reads about them
    double villages = 0;                  // how many villages are only theirs, from 0 to 1. Those get no others
    int since = 0;                        // the version of the land from which on that is so. Also of a [job]
    bool layer = false;                   // goes on top of another race, in land from layerSince on
    int layerSince = 0;
    std::vector<std::string> marks;       // each [look] that stays as this race has it, under a layer
    // For players, and of a [blend] too
    bool forPlayers = false;
    std::string playersWhen, whenChosen, whenLeft;
    LookPools playersWear;
    std::vector<std::pair<std::string, double>> gives; // values
    std::vector<std::pair<std::string, double>> creatures;
    std::string blendRace, blendLayer;    // of a [blend]
    // ---- Of an [age] ----
    int from = 0;                         // years
    double stops = 0;                     // how many stop working then
    std::string stopsAs;                  // and the job that they have after that
    double fightsEvery = 1.2, fightsReach = 2.4, sees = 16; // seconds and meters
    std::string file;
    int line = 0;
};

// One [way] to talk with somebody.
struct WayKind {
    std::string name, title;
    bool grownUps = false;                // not for children
    bool children = false;                // only for them
    std::string when;                     // a condition
    double chance = 0.7, needs = -100;    // that it goes well, and the hearts it needs
    double hearts = 2, fails = 2, mood = 2;
    std::map<std::string, double> fits;   // by the name of a personality, trait or mood: more or less chance
    std::vector<std::string> good, bad;   // what they say then
    bool tells = false;                   // about a place nearby
    std::string file;
    int line = 0;
};

struct PeopleFiles {
    bool there = false;
    PeopleKind people;
    std::vector<PersonalKind> jobs, personalities, traits, races, blends, ages, moods; // ages and moods from the lowest one
    std::vector<WayKind> ways;
};

[[nodiscard]] PeopleFiles readPeople(const GameData& game);

} // namespace accursed
