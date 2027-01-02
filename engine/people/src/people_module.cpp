// Made by AI
#include "accursed/people/people.hpp"

#include <algorithm>
#include <cmath>
#include <map>
#include <random>
#include <set>
#include <sstream>
#include <tuple>
#include <utility>

#include "accursed/building/building.hpp"
#include "accursed/commands/commands.hpp"
#include "accursed/creatures/creatures.hpp"
#include "accursed/gameplay/gameplay.hpp"
#include "accursed/holding/holding.hpp"
#include "accursed/interface/interface.hpp"
#include "accursed/kernel/kernel.hpp"
#include "accursed/looks/looks.hpp"
#include "accursed/names/names.hpp"
#include "accursed/network/network.hpp"
#include "accursed/project/project.hpp"
#include "accursed/world/world_module.hpp"
#include "people_files.hpp"

namespace accursed {

namespace {

// ---- Numbers worth changing ----
constexpr double looksEvery = 1;        // seconds between two looks for villages nearby
constexpr double appearsEvery = 0.1;    // seconds between two of them
constexpr double leavesAt = 1.6;        // times the reach at which they are gone again
constexpr double returnsAfter = 600;    // seconds until somebody who was lost is back
constexpr int villageEdge = 100;        // blocks from the middle of a village to its furthest house
constexpr double talksWithin = 14;      // meters
constexpr double followsAt = 3;         // meters that stay between them
constexpr double jumpsAfter = 28;       // meters after which somebody who follows is brought along
constexpr double walksHome = 14;        // meters from home at which they go back
constexpr double byHand = 4;            // meters: who fights from further away does not swing a weapon
constexpr double knocksFor = 8;         // seconds before the door at night until they are inside
constexpr double looksForEnemies = 0.4;  // seconds between two looks of those who fight
constexpr double fightPace = 1.8;       // times their usual speed, towards an enemy
constexpr double leavesLeader = 14;     // meters from the player they follow at which they let an enemy go
constexpr double heardWithin = 26;      // meters at which others see that one of them is hurt
constexpr double boredBy = 0.12;        // less chance for each talk of the last minutes
constexpr double forgetsTalks = 60;     // seconds for one of those
constexpr double forgetsGifts = 300;
constexpr double calmsEvery = 30;       // seconds in which a mood gets one closer to the usual one
constexpr double likedGift = 8, plainGift = 2, dislikedGift = 4; // hearts
constexpr double leastHearts = -100, mostHearts = 200, mostMood = 100;
constexpr double heartsAtOnce = 50; // that a guest can tell the host about
constexpr int placesWithin = 700;       // blocks to a place that they tell about
constexpr std::size_t lineLength = 46;  // letters in a line of the menu
constexpr const char* menuName = "AI_people";
constexpr const char* channel = "people";

// A row of numbers that is the same each time.
class Luck {
public:
    explicit Luck(std::uint32_t seed) : random_(seed) {}
    double roll() { return static_cast<double>(random_()) / 4294967296.0; } // the library's own ways differ between compilers
    std::size_t below(std::size_t count) { return std::min(static_cast<std::size_t>(roll() * static_cast<double>(count)), count - 1); }
    template <typename One> const One& oneOf(const std::vector<One>& all) { return all[below(all.size())]; }

private:
    std::mt19937 random_;
};

std::vector<std::string> split(const std::string& text, char between, std::size_t most = 1000) {
    std::vector<std::string> all;
    std::size_t from = 0;
    while (all.size() + 1 < most) {
        const auto at = text.find(between, from);
        if (at == std::string::npos) break;
        all.push_back(text.substr(from, at - from));
        from = at + 1;
    }
    all.push_back(text.substr(from));
    return all;
}
std::string partOf(const std::vector<std::string>& all, std::size_t i) { return i < all.size() ? all[i] : ""; }

std::string replaced(std::string text, const std::string& what, const std::string& with) {
    for (auto at = text.find(what); at != std::string::npos; at = text.find(what, at + with.size())) text.replace(at, what.size(), with);
    return text;
}

// So that a long answer does not make the menu as wide as the window.
std::string inLines(const std::string& text) {
    std::string all;
    std::size_t length = 0;
    std::istringstream words(text);
    for (std::string word; words >> word;) {
        if (length > 0 && length + word.size() + 1 > lineLength) {
            all += "\n";
            length = 0;
        } else if (length > 0) {
            all += " ";
            ++length;
        }
        all += word;
        length += word.size();
    }
    return all;
}

Vec3 middleOf(const BlockPlace& at) { return {static_cast<double>(at.x), at.y + 0.5, static_cast<double>(at.z)}; }
double away(const Vec3& a, const Vec3& b) { return std::hypot(a.x - b.x, a.y - b.y, a.z - b.z); }

bool isIn(const std::string& name, const std::vector<std::string>& all) { return std::find(all.begin(), all.end(), name) != all.end(); }

class PeopleModule final : public Module, public People, public GamePart {
public:
    ModuleInfo info() const override {
        return {"AI_accursed-people", {0, 1}, {{"people", {1, 8}}},
                {{"world", {1, 0}}, {"blocks", {1, 1}}, {"world building", {2, 7}}, {"commands", {1, 0}}, {"interface", {1, 0}}, {"gameplay", {1, 0}}, {"looks", {1, 4}}, {"holding", {1, 1}}, {"names", {1, 2}}, {"network", {1, 3}}, {"game parts", {1, 2}}}};
    }

    void start(Kernel& kernel) override {
        world_ = &kernel.get<World>();
        blocks_ = &kernel.get<Blocks>();
        building_ = &kernel.get<WorldBuilding>();
        commands_ = &kernel.get<Commands>();
        interface_ = &kernel.get<Interface>();
        gameplay_ = &kernel.get<Gameplay>();
        looks_ = &kernel.get<Looks>();
        holding_ = &kernel.get<Holding>();
        names_ = &kernel.get<Names>();
        network_ = &kernel.get<Network>();
        parts_ = &kernel.get<GameParts>();
        parts_->add(*this);
        messages_ = &kernel.messages();
        heard_ = kernel.messages().subscribe<ChannelHeard>([this](const ChannelHeard& message) {
            if (message.channel == channel && project_ && files_.there) guest() ? fromHost(message.text) : fromGuest(message.from, message.text);
        });
        arrived_ = kernel.messages().subscribe<GuestArrived>([this](const GuestArrived& guest) {
            for (const auto& [object, id] : objects_) tellAbout(object, guest.number);
            for (const auto& [who, count] : hearts_) {
                if (who.second == nameOf(guest.number)) network_->send(channel, "likes;" + who.first + ";" + textOf(std::round(count)), guest.number);
            }
        });
        commands_->add({"meet", "meet: talks with the villager that is used", [this](const std::string&, const Doer& doer) { meet(doer.object); }, [this](const std::string& rest) {
            if (!rest.empty()) throw CommandError("'" + rest + "' does not belong here");
        }});
        commands_->add({"offend", "offend: for 'when hit' of a villager. They like the player less, and those who fight come", [this](const std::string&, const Doer& doer) {
            if (project_ && personOf(doer.object)) say("offend", doer.object, "");
        }, [this](const std::string& rest) {
            if (!rest.empty()) throw CommandError("'" + rest + "' does not belong here");
        }});
        commands_->addReader([this](const std::string& name, const Doer& doer) -> std::optional<std::string> {
            if (name == "friends" && !files_.people.objects.empty()) {
                const auto many = std::count_if(hearts_.begin(), hearts_.end(), [this](const auto& one) { return one.first.second == me() && one.second >= files_.people.friends; });
                return std::to_string(many);
            }
            if (name != "person" && name != "job" && name != "hearts" && name != "personality") return std::nullopt;
            const Person* person = personOf(doer.object);
            if (!person) return std::nullopt;
            if (name == "hearts") return textOf(std::round(hearts(person->id)));
            const std::string about = name == "person" ? person->first : name == "job" ? person->job : person->personality;
            return about.empty() ? "none" : about;
        });
        kernel.provide<People>(*this);
    }

    void useEnemies(std::function<std::optional<bool>(const Person& person, ObjectId object)> isEnemy) override { isEnemy_ = std::move(isEnemy); }
    std::optional<bool> isEnemy(const Person& person, ObjectId object) const override { return isEnemy_ ? isEnemy_(person, object) : std::nullopt; }

    void stop() noexcept override {
        heard_.reset();
        arrived_.reset();
        parts_->remove(*this);
        files_ = {};
        project_ = nullptr;
        forget();
    }

    // ---- The contract ----

    std::optional<Person> who(ObjectId object) const override {
        const Person* found = personOf(object);
        return found ? std::optional(*found) : std::nullopt;
    }
    std::vector<std::pair<ObjectId, Person>> here() const override {
        std::vector<std::pair<ObjectId, Person>> all;
        for (const auto& [object, id] : objects_) {
            const PlacedObject* placed = project_ ? project_->find(object) : nullptr;
            const auto person = persons_.find(id);
            if (placed && person != persons_.end()) all.push_back({placed->id, person->second});
        }
        return all;
    }
    double hearts(const std::string& person) const override { return heartsOf(person, me()); }
    void addHearts(const std::string& person, double by) override {
        changeHearts(person, me(), by);
        // The host knows best, so it hears of it as well.
        for (const auto& [object, id] : objects_) {
            if (guest() && id == person) return network_->send(channel, "likes;" + network_->nameThere(object) + ";" + textOf(std::clamp(by, -heartsAtOnce, heartsAtOnce)));
        }
    }
    void reply(const std::string& text) override {
        if (const Person* person = personOf(met_)) answer_ = filled(text, *person, me());
    }
    const std::string& answer() const override { return answer_; }
    void addHeartsFor(const std::string& person, const std::string& player, double by) override { changeHearts(person, player, by); }
    double heartsFor(const std::string& person, const std::string& player) const override { return heartsOf(person, player); }

    std::optional<Village> villageAt(const Vec3& place, double within) override {
        if (!files_.there || !project_ || scene_.empty() || !blocks_->find(scene_)) return std::nullopt;
        // Asked often, and always about the same few places.
        const Home* best = nullptr;
        double least = within;
        for (const auto& [key, village] : villages_) {
            const double far_ = std::max(std::abs(village.of.middle.x - place.x), std::abs(village.of.middle.z - place.z));
            if (far_ > least) continue;
            least = far_;
            best = &village;
        }
        if (!best) {
            const auto all = building_->settlements(scene_, blockAt(place), static_cast<int>(within), files_.people.livesIn);
            if (all.empty()) return std::nullopt;
            settle(all.front());
            best = &villages_.at(keyOf(all.front()));
        }
        Village found{.id = keyOf(best->of), .of = best->of, .people = {}};
        for (const auto& id : best->people) found.people.push_back(persons_.at(id));
        return found;
    }
    void settleIn(const std::string& village, int number, const Settler& settler) override {
        const auto to = villages_.find(village);
        const std::string id = village + " " + std::to_string(number);
        if (to == villages_.end() || persons_.contains(id) || gone_.contains(id)) return;
        std::set<std::string> called;
        for (const auto& one : to->second.people) called.insert(persons_.at(one).first);
        Person person = born(to->second.of, number, static_cast<std::size_t>(number), false, to->second.workplaces, to->second.taken, called, settler.job);
        person.home = settler.bed;
        if (!settler.first.empty()) {
            person.first = settler.first;
            person.family = settler.family;
            person.woman = settler.woman;
            person.age = settler.age;
            person.startAge = settler.startAge >= 0 ? settler.startAge : settler.age;
            person.traits.clear();
            if (named(files_.personalities, settler.personality)) person.personality = settler.personality;
            if (person.age < 18 && !person.job.empty()) --to->second.taken[person.job];
            if (person.age < 18) person.job.clear();
            person.looks = settler.looks;
            person.race = raceIn(person.looks);
            person.kin = kinIn(person);
            dressForJob(person);
            show(person);
            person.mood = usualMood(person);
        } else if (!settler.job.empty()) keepsJob_.insert(id);
        if (const auto kept = kept_.find(id); kept != kept_.end()) read(kept->second, person);
        to->second.people.push_back(id);
        persons_[id] = std::move(person);
    }
    Settler somebody(bool woman, int age) override {
        Luck luck(static_cast<std::uint32_t>(random_()));
        Person person;
        person.woman = woman;
        person.age = age;
        Settler made{.bed = {}};
        if (files_.there) made.first = luck.oneOf(woman ? files_.people.women : files_.people.men);
        made.woman = woman;
        made.age = age;
        made.looks = looksOf(person, luck);
        return made;
    }
    std::vector<RaceKind> races() const override {
        std::vector<RaceKind> all;
        for (const auto& one : files_.races) {
            RaceKind made{.name = one.name, .title = one.title, .text = one.text, .layer = one.layer, .forPlayers = one.forPlayers, .when = one.playersWhen, .looks = {}, .marks = one.marks, .gives = one.gives, .whenChosen = one.whenChosen, .whenLeft = one.whenLeft, .share = one.share, .creatures = one.creatures, .file = one.file, .line = one.line};
            for (const auto& look : one.marks) made.looks[look] = one.wears.at(look);
            for (const auto& [look, titles] : one.playersWear) {
                if (!titles.empty()) made.looks[look] = titles;
            }
            all.push_back(std::move(made));
        }
        return all;
    }
    std::vector<BlendKind> blends() const override {
        std::vector<BlendKind> all;
        for (const auto& one : files_.blends) all.push_back({one.blendRace, one.blendLayer, one.title, one.text, one.gives, one.file, one.line});
        return all;
    }
    void moveOut(const std::string& village, int number) override {
        const auto from = villages_.find(village);
        const std::string id = village + " " + std::to_string(number);
        if (from == villages_.end() || !persons_.contains(id)) return;
        std::erase(from->second.people, id);
        sendOff(id);
        persons_.erase(id);
        kept_.erase(id);
        fighters_.erase(id);
        asleep_.erase(id);
        trips_.erase(id);
        tools_.erase(id);
        indoors_.erase(id);
    }
    void setGone(const std::string& id, bool gone) override {
        if (!gone) {
            if (gone_.erase(id) > 0) lost_.erase(id); // back at once
            return;
        }
        gone_.insert(id);
        if (persons_.contains(id)) moveOut(id.substr(0, id.rfind(' ')), static_cast<int>(numberIn(id.substr(id.rfind(' ') + 1)).value_or(0)));
    }
    void appear(const std::string& id, const Vec3& ground) override {
        if (guest() || !project_ || !persons_.contains(id)) return;
        for (const auto& [object, who] : objects_) {
            if (who == id && project_->find(object)) return;
        }
        putThere(id, ground);
    }
    bool isFree(const std::string& id) const override {
        const auto person = persons_.find(id);
        if (guest() || !project_ || person == persons_.end() || !person->second.order.empty() || asleep_.contains(id)) return false;
        if (const auto fighter = fighters_.find(id); fighter != fighters_.end() && fighter->second.enemy != 0 && scene()->has(fighter->second.enemy)) return false;
        if (rests(person->second, commands_->read("night", {}).value_or("no") == "yes")) return false;
        return std::any_of(objects_.begin(), objects_.end(), [&](const auto& one) { return one.second == id && project_->find(one.first); });
    }
    void setTrip(const std::string& id, const std::optional<Trip>& trip) override {
        if (trip) trips_[id] = *trip;
        else trips_.erase(id);
    }
    void setTool(const std::string& id, const std::string& held, bool swings) override {
        const auto found = persons_.find(id);
        if (held.empty()) tools_.erase(id);
        else tools_[id] = held;
        for (const auto& [object, who] : objects_) {
            const PlacedObject* placed = who == id && found != persons_.end() ? project_->find(object) : nullptr;
            if (!placed || !scene()->has(placed->id)) continue;
            holding_->show(placed->id, holdsOf(found->second));
            holding_->swing(placed->id, swings && !held.empty());
        }
    }
    bool fights(const std::string& id) const override {
        const auto found = persons_.find(id);
        const auto* job = found == persons_.end() ? nullptr : named(files_.jobs, found->second.job);
        return job && !job->fights.empty();
    }
    void cheerOne(const std::string& id, double by) override {
        const auto found = persons_.find(id);
        if (found != persons_.end() && !guest()) changeMood(found->second, by);
    }
    std::vector<std::string> villages() const override {
        std::vector<std::string> all;
        for (const auto& [id, village] : villages_) all.push_back(id);
        return all;
    }
    std::optional<Village> village(const std::string& id) const override {
        const auto found = villages_.find(id);
        if (found == villages_.end()) return std::nullopt;
        Village made{.id = id, .of = found->second.of, .people = {}};
        for (const auto& one : found->second.people) made.people.push_back(persons_.at(one));
        return made;
    }
    std::optional<Person> person(const std::string& id) const override {
        const auto found = persons_.find(id);
        return found == persons_.end() ? std::nullopt : std::optional(found->second);
    }
    std::string setAge(const std::string& id, int age, const std::string& job) override {
        const auto found = persons_.find(id);
        if (found == persons_.end() || found->second.age == age) return "";
        Person& person = found->second;
        const std::string before = objectFor(person);
        const auto* stage = stageOf(person);
        person.age = age;
        if (age >= 18 && person.job.empty()) {
            const auto village = villages_.find(id.substr(0, id.rfind(' ')));
            person.job = job;
            if (job.empty() && village != villages_.end()) {
                std::set<std::string> called;
                person.job = born(village->second.of, static_cast<int>(numberIn(id.substr(id.rfind(' ') + 1)).value_or(0)), 0, false, village->second.workplaces, village->second.taken, called).job;
            }
            dressForJob(person);
        }
        if (const auto* now = stageOf(person); now != stage) {
            grownOld(person);
            dressAgain(id);
        }
        show(person);
        if (objectFor(person) != before) sendOff(id);
        return person.job;
    }
    void rename(const std::string& id, const std::string& first) override {
        const auto found = persons_.find(id);
        if (found == persons_.end() || first.empty()) return;
        found->second.first = first;
        dressAgain(id);
    }
    void setHome(const std::string& id, const BlockPlace& bed) override {
        const auto found = persons_.find(id);
        if (found == persons_.end() || guest()) return;
        found->second.home = bed;
        found->second.moved = true;
        tellOf(id);
    }
    void setOrder(const std::string& id, const std::string& order, const std::string& player) override {
        const auto found = persons_.find(id);
        if (found == persons_.end() || guest()) return;
        found->second.order = order;
        found->second.follows = order == "follow" || found->second.hired > 0 ? player : "";
        tellOf(id);
    }
    void addPart(TalkPart& part) override { talkers_.push_back(&part); }
    void removePart(TalkPart& part) override { std::erase(talkers_, &part); }
    [[nodiscard]] bool isJob(const std::string& name) const override { return named(files_.jobs, name) != nullptr; }
    void cheer(const std::string& village, double by) override {
        const auto to = villages_.find(village);
        if (to == villages_.end() || guest()) return;
        for (const auto& id : to->second.people) changeMood(persons_.at(id), by);
    }

    void talk(ObjectId object, const std::string& way) override { say("talk", object, way); }
    void give(ObjectId object, const std::string& item) override {
        if (gameplay_->count(item) > 0) say("give", object, item);
    }
    void ask(ObjectId object, const std::string& order) override { say("ask", object, order); }

    void meet(ObjectId object) override {
        const Person* person = personOf(object);
        if (!person) return;
        met_ = object;
        answer_.clear();
        say("meet", object, "");
        MenuData menu{.title = person->first + (person->family.empty() ? "" : " " + person->family), .text = "", .choices = {}, .name = menuName};
        menu.atSide = true;
        menu.again = 0.25; // what the host of a shared game answers comes a little later
        menu.refill = [this](MenuData& data) { fillMenu(data); };
        interface_->open(std::move(menu));
    }

    // ---- As a part of the game ----

    std::vector<std::string> sections() const override { return {"people", "job", "personality", "trait", "race", "blend", "age", "mood", "way"}; }

    static void checkLooks(const std::vector<std::pair<std::string, std::vector<std::string>>>& all, const LookPools& pools, const std::string& file, int line) {
        for (const auto& [look, titles] : pools) {
            const auto found = std::find_if(all.begin(), all.end(), [&wanted = look](const auto& one) { return one.first == wanted; });
            if (found == all.end()) throw ProjectError(file, line, "There is no [look " + look + "]");
            for (const auto& title : titles) {
                if (std::find(found->second.begin(), found->second.end(), title) == found->second.end()) throw ProjectError(file, line, "'" + look + "' has no choice named '" + title + "'");
            }
        }
    }
    void load(const GameData& game) override {
        PeopleFiles files = readPeople(game);
        if (files.there) {
            const auto all = looks_->choices();
            const auto known = [&](const LookPools& pools, const std::string& file, int line) { checkLooks(all, pools, file, line); };
            for (const auto* pools : {&files.people.never, &files.people.womenNever, &files.people.menNever, &files.people.childrenNever, &files.people.womenWear, &files.people.menWear, &files.people.old, &files.people.later}) known(*pools, files.people.file, files.people.line);
        }
        {
            const auto all = looks_->choices();
            const auto known = [&](const LookPools& pools, const std::string& file, int line) { checkLooks(all, pools, file, line); };
            for (const auto* kinds : {&files.jobs, &files.personalities, &files.traits, &files.races, &files.blends, &files.ages}) {
                for (const auto& one : *kinds) known(one.wears, one.file, one.line), known(one.playersWear, one.file, one.line);
            }
        }
        files_ = std::move(files);
        persons_.clear();
        villages_.clear();
    }

    void check(const GameData& game) override {
        if (!files_.there) return;
        const auto checked = [&](const std::string& line, const std::string& file, int at) {
            try {
                if (!line.empty()) commands_->check(line);
            } catch (const std::exception& problem) {
                throw ProjectError(file, at, problem.what());
            }
        };
        for (const auto& line : files_.people.gives) checked(line, files_.people.file, files_.people.line);
        const auto checkHiring = [&](const Hiring& hiring, const std::string& file, int line) {
            checked(hiring.pays, file, line);
            if (!hiring.needs.empty()) checked("if " + hiring.needs + ": pause", file, line);
        };
        checked(files_.people.punishes, files_.people.file, files_.people.line);
        checkHiring(files_.people.hiring, files_.people.file, files_.people.line);
        for (const auto& way : files_.ways) {
            if (!way.when.empty()) checked("if " + way.when + ": pause", way.file, way.line);
        }
        for (const auto& job : files_.jobs) {
            checked(job.trade, job.file, job.line);
            checked(job.fights, job.file, job.line);
            checkHiring(job.hiring, job.file, job.line);
            for (const auto& held : {job.mainHand, job.offHand}) {
                if (!held.empty() && !holding_->knows(held)) throw ProjectError(job.file, job.line, "There is no [held " + held + "]");
            }
        }
        for (const auto& age : files_.ages) {
            if (!age.mainHand.empty() && !holding_->knows(age.mainHand)) throw ProjectError(age.file, age.line, "There is no [held " + age.mainHand + "]");
        }
        const auto& items = gameplay_->items();
        for (const auto* kinds : {&files_.jobs, &files_.personalities, &files_.traits, &files_.races, &files_.blends, &files_.ages}) {
            for (const auto& one : *kinds) {
                for (const auto* list : {&one.races, &one.notRaces}) {
                    for (const auto& race : *list) {
                        if (!named(files_.races, race)) throw ProjectError(one.file, one.line, "There is no [race " + race + "]");
                    }
                }
                if (!one.ray.empty() && std::none_of(game.others.begin(), game.others.end(), [&](const auto& other) { return other.section.kind == "school" && other.section.name == one.ray; })) throw ProjectError(one.file, one.line, "There is no [school " + one.ray + "]");
                for (const auto& [place, things] : one.equips) {
                    for (const auto& thing : things) {
                        if (thing != "nothing" && !looks_->knowsWorn(thing)) throw ProjectError(one.file, one.line, "There is no [worn " + thing + "]");
                    }
                }
                for (const auto* list : {&one.likes, &one.dislikes}) {
                    for (const auto& name : *list) {
                        if (!items.contains(name)) throw ProjectError(one.file, one.line, "There is no [item " + name + "]");
                    }
                }
            }
        }
    }

    void enter(Project& project, const RunningScene& scene) override {
        project_ = &project;
        scene_ = scene.name;
        forget();
    }
    void leave() override {
        forget();
        project_ = nullptr;
        scene_.clear();
    }
    void removed(const PlacedObject& object) override { objects_.erase(object.name); }

    // Only those who changed are kept, because the others are made again just the same.
    void save(SaveData& to) const override {
        for (const auto& [object, id] : objects_) {
            if (!guest() && project_ && project_->find(object)) to["people here"][object] = id;
        }
        for (const auto& [id, line] : changes()) to["people"][id] = line;
        if (guest()) return;
        for (const auto& [who, count] : hearts_) to["hearts"][who.first + "/" + who.second] = textOf(std::round(count * 100) / 100);
    }
    void restore(const SaveData& from) override {
        const auto group = [&](const std::string& name) {
            const auto found = from.find(name);
            return found == from.end() ? std::map<std::string, std::string>{} : found->second;
        };
        kept_ = group("people");
        objects_ = group("people here");
        dressed_.clear();
        hearts_.clear();
        for (const auto& [who, count] : group("hearts")) {
            const auto parts = split(who, '/', 2);
            hearts_[{parts.front(), partOf(parts, 1)}] = std::clamp(numberIn(count).value_or(0), leastHearts, mostHearts);
        }
    }

    void tick(double seconds) override {
        if (!files_.there || !project_ || scene_.empty() || !blocks_->find(scene_)) return;
        dressAll();
        if (project_->paused() || guest()) return;
        const std::vector<Vec3> players = places();
        if (players.empty()) return;
        time_ += seconds;
        if ((untilLook_ -= seconds) <= 0) {
            untilLook_ = looksEvery;
            findVillages(players);
            sendAway(players);
            for (auto& [id, person] : persons_) {
                const double usual = usualMood(person), step = looksEvery / calmsEvery;
                person.mood += std::clamp(usual - person.mood, -step, step);
            }
        }
        if ((untilAppears_ -= seconds) <= 0) {
            untilAppears_ = appearsEvery;
            bringOne(players);
        }
        lead(seconds);
    }

private:
    struct Home { // a village, with who lives there
        Settlement of;
        std::vector<std::string> people;
        std::map<std::string, int> workplaces, taken; // blocks to work at, and how many have each job
    };
    struct Reply {
        std::string said, takes; // and the item that they take
        int present = -1;        // the number of a gift for the player
    };

    [[nodiscard]] bool guest() const { return network_->role() == NetworkRole::guest; }
    // Hearts are for a name, and the one who owns the world has none.
    [[nodiscard]] std::string me() const { return guest() ? nameOf(network_->number()) : ""; }
    [[nodiscard]] std::string nameOf(int number) const {
        for (const auto& one : network_->players()) {
            if (one.number == number) return number == network_->number() && !guest() ? "" : one.name;
        }
        return "";
    }
    [[nodiscard]] ObjectId playerNamed(const std::string& name) const {
        if (name == me()) return project_->player();
        for (const auto& one : network_->players()) {
            if (one.name == name && one.number != network_->number()) return network_->figure(one.number);
        }
        return 0;
    }

    void forget() {
        villages_.clear();
        persons_.clear();
        gone_.clear();
        objects_.clear();
        dressed_.clear();
        kept_.clear();
        hearts_.clear();
        bored_.clear();
        gifts_.clear();
        presents_.clear();
        lost_.clear();
        keepsJob_.clear();
        asleep_.clear();
        trips_.clear();
        tools_.clear();
        indoors_.clear();
        fighters_.clear();
        angry_.clear();
        told_.clear();
        answer_.clear();
        met_ = 0;
        untilLook_ = 0;
    }

    [[nodiscard]] const Scene* scene() const { return world_->findScene(scene_); }
    [[nodiscard]] std::vector<Vec3> places() const {
        std::vector<Vec3> all;
        for (const ObjectId id : project_->everyone()) all.push_back(scene()->placement(id).position);
        return all;
    }
    [[nodiscard]] static double nearest(const std::vector<Vec3>& players, const Vec3& at) {
        double least = 1e9;
        for (const auto& one : players) least = std::min(least, std::hypot(one.x - at.x, one.z - at.z));
        return least;
    }
    [[nodiscard]] std::string objectOf(ObjectId id) const {
        if (!project_ || id == 0) return "";
        for (const auto& [name, person] : objects_) {
            const PlacedObject* placed = project_->find(name);
            if (placed && placed->id == id) return name;
        }
        return "";
    }
    [[nodiscard]] const Person* personOf(ObjectId object) const {
        const auto found = objects_.find(objectOf(object));
        const auto person = found == objects_.end() ? persons_.end() : persons_.find(found->second);
        return person == persons_.end() ? nullptr : &person->second;
    }

    template <typename All> [[nodiscard]] static const typename All::value_type* named(const All& all, const std::string& name) {
        const auto found = std::find_if(all.begin(), all.end(), [&](const auto& one) { return one.name == name; });
        return found == all.end() ? nullptr : &*found;
    }
    // Everything that makes somebody who they are.
    [[nodiscard]] std::vector<const PersonalKind*> kindsOf(const Person& person) const {
        std::vector<const PersonalKind*> all;
        if (const auto* job = named(files_.jobs, person.job)) all.push_back(job);
        if (const auto* personality = named(files_.personalities, person.personality)) all.push_back(personality);
        for (const auto& name : person.traits) {
            if (const auto* trait = named(files_.traits, name)) all.push_back(trait);
        }
        if (const auto* kin = named(files_.races, person.kin)) all.push_back(kin);
        if (const auto* race = named(files_.races, person.race)) all.push_back(race);
        if (const auto* blend = named(files_.blends, person.kin + " " + person.race)) all.push_back(blend);
        if (const auto* stage = stageOf(person)) all.push_back(stage);
        return all;
    }

    // ---- Races and ages ----

    // The one that says how large somebody is.
    [[nodiscard]] const PersonalKind* bodyOf(const Person& person) const { return named(files_.races, person.kin.empty() ? person.race : person.kin); }
    [[nodiscard]] std::string kinIn(const Person& person) const {
        const auto* race = named(files_.races, person.race);
        const auto all = looksIn(person.looks);
        const auto found = all.find("kin");
        if (!race || !race->layer || found == all.end()) return "";
        const auto* kin = named(files_.races, found->second);
        return kin && !kin->layer ? kin->name : "";
    }

    // The last [age] that they reached.
    [[nodiscard]] const PersonalKind* stageOf(const Person& person) const {
        const PersonalKind* now = nullptr;
        for (const auto& one : files_.ages) {
            if (person.age >= one.from) now = &one;
        }
        return now;
    }
    [[nodiscard]] static std::map<std::string, std::string> looksIn(const std::string& line) {
        std::map<std::string, std::string> all;
        for (const auto& one : split(line, ';')) {
            if (const auto is = one.find('='); is != std::string::npos) all[one.substr(0, is)] = one.substr(is + 1);
        }
        return all;
    }
    [[nodiscard]] static std::string lineOf(const std::map<std::string, std::string>& looks) {
        std::string line;
        for (const auto& [look, title] : looks) line += (line.empty() ? "" : ";") + look + "=" + title;
        return line;
    }
    [[nodiscard]] std::string raceIn(const std::string& looks) const {
        const auto all = looksIn(looks);
        const auto found = all.find("race");
        return found != all.end() && named(files_.races, found->second) ? found->second : "";
    }
    // The same luck each time for the same person and reason.
    [[nodiscard]] static Luck luckOf(const Person& person, std::uint32_t reason) {
        for (const char c : person.id) reason = reason * 31 + static_cast<unsigned char>(c);
        return Luck(reason);
    }
    // Looks that only grown women or men have. They are not a part of what somebody is born with, so everybody in
    // older worlds has them too, and stays the same otherwise.
    [[nodiscard]] bool forGrownUps(const std::string& look) const { return files_.people.womenWear.contains(look) || files_.people.menWear.contains(look); }
    [[nodiscard]] std::set<std::string> notFor(const Person& person) const {
        std::set<std::string> all;
        if (person.age >= 18) return all;
        for (const auto* pools : {&files_.people.womenWear, &files_.people.menWear}) {
            for (const auto& [look, titles] : *pools) all.insert(look);
        }
        return all;
    }
    // Before age and work change anything about them, or as a player wanted it.
    [[nodiscard]] std::string usualLooks(const Person& person, bool styled = true) const {
        auto looks = looksIn(!styled || person.styled.empty() ? person.looks : person.styled);
        for (const auto& look : notFor(person)) looks.erase(look);
        const LookPools& pools = person.woman ? files_.people.womenWear : files_.people.menWear;
        // What a player chose for them from before there were such looks has none.
        const bool none = std::none_of(pools.begin(), pools.end(), [&](const auto& one) { return looks.contains(one.first); });
        if (none && person.age >= 18) {
            Luck luck = luckOf(person, 53);
            for (const auto& [look, titles] : pools) {
                if (!titles.empty()) looks[look] = luck.oneOf(titles);
            }
        }
        return lineOf(looks);
    }
    // What age changes about their looks goes over those that they were born with, which their children can have.
    void show(Person& person) const {
        const auto* stage = stageOf(person);
        person.shown = usualLooks(person);
        const auto* job = named(files_.jobs, person.job);
        std::string worn;
        if (job && !job->equips.empty()) {
            Luck choice = luckOf(person, 37);
            for (const auto& [place, things] : job->equips) {
                const std::string thing = things.empty() ? "" : choice.oneOf(things);
                if (looks_->knowsWorn(thing)) worn += (worn.empty() ? ";worn=" : "/") + thing;
            }
        }
        if (!stage || stage->wears.empty() || !person.styled.empty()) {
            person.shown += worn;
            return;
        }
        auto looks = looksIn(person.shown);
        Luck luck = luckOf(person, 11);
        for (const auto& [look, titles] : stage->wears) {
            if (!titles.empty()) looks[look] = luck.oneOf(titles);
        }
        person.shown = lineOf(looks) + worn;
    }
    // Some of the old ones do not work any more.
    void grownOld(Person& person) const {
        const auto* stage = stageOf(person);
        if (!stage || stage->stopsAs.empty() || person.job.empty() || person.job == stage->stopsAs || keepsJob_.contains(person.id)) return;
        if (luckOf(person, 23).roll() >= stage->stops) return;
        person.job = stage->stopsAs;
        dressForJob(person);
    }
    void dressAgain(const std::string& id) {
        for (const auto& [object, who] : objects_) {
            const PlacedObject* placed = who == id ? project_->find(object) : nullptr;
            if (placed) dressed_.erase(placed->id);
        }
    }
    [[nodiscard]] double usualMood(const Person& person) const {
        double mood = 0;
        for (const auto* one : kindsOf(person)) mood += one->mood;
        return std::clamp(mood, -mostMood, mostMood);
    }
    [[nodiscard]] const PersonalKind* moodOf(const Person& person) const {
        const PersonalKind* now = files_.moods.empty() ? nullptr : &files_.moods.front();
        for (const auto& one : files_.moods) {
            if (person.mood >= one.mood) now = &one;
        }
        return now;
    }

    // ---- Who lives where ----

    void findVillages(const std::vector<Vec3>& players) {
        for (const auto& player : players) {
            for (const auto& one : building_->settlements(scene_, blockAt(player), static_cast<int>(files_.people.reach) + villageEdge, files_.people.livesIn)) settle(one);
        }
        // Those who moved away from their village are there without it.
        for (const auto& [id, line] : kept_) {
            const auto home = homeIn(line);
            if (home && !villages_.contains(id.substr(0, id.rfind(' '))) && nearest(players, middleOf(*home)) <= files_.people.reach) findVillageOf(id);
        }
    }
    void findVillageOf(const std::string& person) {
        const auto parts = split(person, ' ');
        const auto x = numberIn(parts.front()), z = numberIn(partOf(parts, 1));
        if (!x || !z || std::abs(*x) > 1e6 || std::abs(*z) > 1e6) return;
        for (const auto& of : building_->settlements(scene_, {static_cast<int>(*x), 0, static_cast<int>(*z)}, 0, files_.people.livesIn)) settle(of);
    }
    static std::string keyOf(const Settlement& of) { return std::to_string(of.middle.x) + " " + std::to_string(of.middle.z); }

    void settle(const Settlement& of) {
        if (villages_.contains(keyOf(of))) return;
        Home& village = villages_[keyOf(of)];
        village.of = of;
        const PeopleKind& kind = files_.people;
        const auto beds = building_->furniture(scene_, of, kind.beds);
        auto& [place_, people_, workplaces, taken] = village;
        std::vector<std::string> wanted;
        for (const auto& job : files_.jobs) wanted.insert(wanted.end(), job.places.begin(), job.places.end());
        for (const auto& [block, place] : building_->furniture(scene_, of, wanted)) ++workplaces[block];
        // Beds that are close to each other are in the same house, and those who sleep there are a family.
        std::vector<std::size_t> house(beds.size());
        for (std::size_t i = 0; i < beds.size(); ++i) {
            house[i] = i;
            for (std::size_t j = 0; j < i; ++j) {
                if (std::max(std::abs(beds[i].second.x - beds[j].second.x), std::abs(beds[i].second.z - beds[j].second.z)) <= 9) {
                    house[i] = house[j];
                    break;
                }
            }
        }
        std::set<std::size_t> grownUps; // houses with one
        const auto least = kind.leastIn.find(of.kind);
        const int count = std::clamp(static_cast<int>(std::lround(static_cast<double>(beds.size()) * kind.perBed)), least == kind.leastIn.end() ? kind.least : least->second, kind.most);
        std::set<std::string> called;
        for (int i = 0; i < count; ++i) {
            // Beds from all over the place, so that no house is left out.
            const std::size_t bed = beds.empty() ? 0 : static_cast<std::size_t>(i) * beds.size() / static_cast<std::size_t>(count);
            const std::size_t home = beds.empty() ? static_cast<std::size_t>(i / 2) : house[bed];
            Person person = born(of, i, home, grownUps.contains(home), workplaces, taken, called);
            person.home = beds.empty() ? of.middle : beds[bed].second;
            if (person.age >= 18) grownUps.insert(home);
            if (gone_.contains(person.id)) continue;
            if (const auto kept = kept_.find(person.id); kept != kept_.end()) read(kept->second, person);
            village.people.push_back(person.id);
            persons_[person.id] = std::move(person);
        }
    }

    [[nodiscard]] Person born(const Settlement& of, int number, std::size_t house, bool canBeChild, const std::map<std::string, int>& workplaces, std::map<std::string, int>& taken, std::set<std::string>& called, const std::string& job = "") const {
        const PeopleKind& kind = files_.people;
        Luck luck(of.seed + 7919u * static_cast<std::uint32_t>(number + 1)), family(of.seed + 104729u * static_cast<std::uint32_t>(house + 1));
        Person made{.id = keyOf(of) + " " + std::to_string(number)};
        made.woman = luck.roll() < 0.5;
        // Two with the same name in one village would be confusing.
        for (int i = 0; i < 6; ++i) {
            made.first = luck.oneOf(made.woman ? kind.women : kind.men);
            if (called.insert(made.first).second) break;
        }
        if (!kind.families.empty()) made.family = family.oneOf(kind.families);
        const bool child = kind.objects.size() > 1 && canBeChild && luck.roll() < kind.children;
        std::tie(made.race, made.kin) = raceOf(of, house);
        made.age = child ? 5 + static_cast<int>(luck.below(9)) : 18 + static_cast<int>(std::pow(luck.roll(), 1.4) * 60);
        const auto byShare = [&](const std::vector<PersonalKind>& all, const auto& share) -> std::string {
            double sum = 0;
            for (const auto& one : all) sum += share(one);
            double left = luck.roll() * sum;
            for (const auto& one : all) {
                if (const double part = share(one); part > 0 && (left -= part) < 0) return one.name;
            }
            return "";
        };
        made.personality = byShare(files_.personalities, [](const PersonalKind& one) { return one.share; });
        if (!child) {
            const auto can = [&](const PersonalKind& one) { return of.version >= one.since && (one.races.empty() || isIn(made.race, one.races)) && !isIn(made.race, one.notRaces); };
            const auto needed = std::find_if(files_.jobs.begin(), files_.jobs.end(), [&](const PersonalKind& one) { return taken[one.name] < one.least && of.version >= one.leastSince && can(one); });
            made.job = !job.empty() ? job : needed != files_.jobs.end() ? needed->name : byShare(files_.jobs, [&](const PersonalKind& one) {
                if ((one.most > 0 && taken[one.name] >= one.most) || !can(one)) return 0.0;
                if (one.places.empty()) return one.share;
                int there = 0;
                for (const auto& block : one.places) there += workplaces.contains(block) ? workplaces.at(block) : 0;
                return one.share * (there == 0 ? 0.25 : 1 + std::min(there, 4));
            });
            if (!made.job.empty()) ++taken[made.job];
        }
        if (luck.roll() < kind.traits) {
            if (std::string trait = byShare(files_.traits, [](const PersonalKind& one) { return one.share; }); !trait.empty()) made.traits.push_back(std::move(trait));
        }
        made.startAge = made.age;
        made.looks = looksOf(made, luck, of.version);
        if (job.empty()) grownOld(made);
        show(made);
        made.mood = usualMood(made);
        return made;
    }
    // Most houses of a village are of the same race, and everybody in a house is. The second one is below a layer.
    [[nodiscard]] std::pair<std::string, std::string> raceOf(const Settlement& of, std::size_t house) const {
        if (files_.races.empty()) return {};
        const auto any = [&](Luck& luck, bool below) {
            const auto part = [&](const PersonalKind& one) { return of.version < one.since || (below && one.layer) ? 0 : one.share; };
            double sum = 0;
            for (const auto& one : files_.races) sum += part(one);
            double left = luck.roll() * sum;
            for (const auto& one : files_.races) {
                if (part(one) > 0 && (left -= part(one)) < 0) return one.name;
            }
            return below ? std::string() : files_.races.front().name;
        };
        const auto here = [&](bool below) {
            Luck own(of.seed + 15485863u * static_cast<std::uint32_t>(house + 1)), all(of.seed + 32452843u);
            return own.roll() < files_.people.together ? any(all, below) : any(own, below);
        };
        const auto with = [&](const std::string& race) -> std::pair<std::string, std::string> {
            const auto* kind = named(files_.races, race);
            return {race, kind && kind->layer && of.version >= kind->layerSince ? here(true) : ""};
        };
        // Some races have villages of their own, but not where somebody was before there were any.
        double left = Luck(of.seed + 49979687u).roll();
        for (const auto& one : files_.races) {
            if (one.villages <= 0 || (left -= one.villages) >= 0) continue;
            if (of.version >= one.since) return with(one.name);
            break;
        }
        return with(here(false));
    }

    [[nodiscard]] std::string looksOf(const Person& person, Luck& luck, int version = 1000000) const {
        const PeopleKind& kind = files_.people;
        std::map<std::string, std::string> chosen;
        for (auto [look, titles] : looks_->choices()) {
            if (forGrownUps(look)) continue; // see usualLooks
            const std::string usual = titles.front();
            static const LookPools nothing;
            const LookPools& later = version < kind.laterSince ? kind.later : nothing;
            if (const auto found = later.find(look); found != later.end() && found->second.empty()) continue;
            for (const auto* never : {&later, &kind.never, person.woman ? &kind.womenNever : &kind.menNever, person.age < 18 ? &kind.childrenNever : &nothing}) {
                const auto found = never->find(look);
                if (found == never->end()) continue;
                std::erase_if(titles, [&](const std::string& title) { return title != usual && (found->second.empty() || std::find(found->second.begin(), found->second.end(), title) != found->second.end()); });
            }
            const double first = luck.roll();
            const auto usually = kind.usually.find(look);
            // With a number of its own the first one is as frequent as that, and otherwise as the rest.
            const bool counted = usually != kind.usually.end() && titles.size() > 1;
            const std::string title = counted ? titles[1 + luck.below(titles.size() - 1)] : luck.oneOf(titles);
            chosen[look] = counted && first < usually->second ? usual : title;
        }
        const auto wear = [&](const LookPools& pools, const std::vector<std::string>& stays = {}) {
            for (const auto& [look, titles] : pools) {
                if (!titles.empty() && !isIn(look, stays)) chosen[look] = luck.oneOf(titles);
            }
        };
        const auto* kin = named(files_.races, person.kin);
        if (person.age < 16 && chosen.contains("beard")) chosen.erase("beard");
        for (const auto* one : kindsOf(person)) {
            if (one != stageOf(person)) wear(one->wears, kin && one->name == person.race ? kin->marks : std::vector<std::string>{}); // see show
        }
        if (person.age > 60) wear(kind.old);
        if (!person.race.empty()) chosen["race"] = person.race;
        if (!person.kin.empty()) chosen["kin"] = person.kin;
        return lineOf(chosen);
    }

    // What a job lets them wear.
    void dressForJob(Person& person) const {
        const auto* job = named(files_.jobs, person.job);
        if (!job) return;
        auto chosen = looksIn(person.looks);
        Luck luck = luckOf(person, 5);
        for (const auto& [look, titles] : job->wears) {
            if (!titles.empty()) chosen[look] = luck.oneOf(titles);
        }
        person.looks = lineOf(chosen);
    }
    [[nodiscard]] const std::string& objectFor(const Person& person) const {
        const auto& all = files_.people.objects;
        if (const auto* race = bodyOf(person); race && person.age >= 18 && !race->object.empty()) return race->object;
        return all[person.age >= 18 || all.size() < 2 ? 0 : person.age < 3 && all.size() > 2 ? 2 : 1];
    }
    // Their object goes away. When they still live there, they come back a moment later.
    void sendOff(const std::string& id) {
        for (const auto& [object, who] : std::map(objects_)) {
            if (who != id || guest()) continue;
            const PlacedObject* placed = project_->find(object);
            objects_.erase(object);
            if (placed) (void)commands_->run("disappear", {scene_, project_->player(), placed->id});
        }
    }
    void tellOf(const std::string& id) {
        for (const auto& [object, who] : objects_) {
            if (who == id) tellAbout(object, 0);
        }
    }

    // ---- What changed about them, as text ----

    [[nodiscard]] static std::string written(const Person& person) { return textOf(std::round(person.mood)) + ";" + person.order + ";" + textOf(std::ceil(person.hired)) + ";" + (person.moved ? std::to_string(person.home.x) + " " + std::to_string(person.home.y) + " " + std::to_string(person.home.z) : "") + ";" + person.follows + ";" + inOneWord(person.styled); }
    // Without a ;, which is between the others.
    [[nodiscard]] static std::string inOneWord(std::string looks) {
        std::replace(looks.begin(), looks.end(), ';', '|');
        return looks;
    }
    static std::optional<BlockPlace> homeIn(const std::string& line) {
        const auto parts = split(line, ';', 6);
        const auto at = split(parts.size() > 4 ? parts[3] : "", ' ');
        const auto x = numberIn(at.front()), y = numberIn(partOf(at, 1)), z = numberIn(partOf(at, 2));
        if (!x || !y || !z || std::max({std::abs(*x), std::abs(*y), std::abs(*z)}) > 1e6) return std::nullopt;
        return BlockPlace{static_cast<int>(*x), static_cast<int>(*y), static_cast<int>(*z)};
    }
    void read(const std::string& line, Person& person) const {
        const auto parts = split(line, ';', 6);
        person.mood = std::clamp(numberIn(parts.front()).value_or(0), -mostMood, mostMood);
        person.order = partOf(parts, 1) == "stay" || partOf(parts, 1) == "follow" ? parts[1] : "";
        // Games from before anybody could be hired have the name there.
        person.hired = parts.size() > 4 ? std::clamp(numberIn(parts[2]).value_or(0), 0.0, 1e6) : 0;
        person.follows = person.order == "follow" || person.hired > 0 ? partOf(parts, std::min<std::size_t>(parts.size() - 1, 4)) : "";
        std::string styled = partOf(parts, 5);
        std::replace(styled.begin(), styled.end(), '|', ';');
        if (styled = looks_->cleaned(styled); styled != person.styled) {
            person.styled = styled;
            show(person);
        }
        if (const auto home = homeIn(line)) {
            person.home = *home;
            person.moved = true;
        }
    }
    [[nodiscard]] std::map<std::string, std::string> changes() const {
        if (guest()) return {};
        std::map<std::string, std::string> all = kept_;
        for (const auto& [id, person] : persons_) {
            if (!person.order.empty() || person.moved || !person.styled.empty() || std::abs(person.mood - usualMood(person)) >= 1) all[id] = written(person);
            else all.erase(id);
        }
        return all;
    }

    // ---- Coming and going ----

    void bringOne(const std::vector<Vec3>& players) {
        std::set<std::string> there;
        for (auto one = objects_.begin(); one != objects_.end();) {
            if (project_->find(one->first)) there.insert((one++)->second);
            else {
                lost_[one->second] = time_ + returnsAfter;
                one = objects_.erase(one);
            }
        }
        const BlockGrid& grid = *blocks_->find(scene_);
        for (const auto& [key, village] : villages_) {
            for (const auto& id : village.people) {
                if (there.contains(id)) continue;
                const Person& person = persons_.at(id);
                if (nearest(players, middleOf(person.home)) > files_.people.reach) continue;
                if (const auto lost = lost_.find(id); lost != lost_.end() && lost->second > time_) continue;
                const auto feet = outside(grid, person);
                if (!feet) {
                    lost_[id] = time_ + 10; // tries again later
                    continue;
                }
                return putThere(id, {static_cast<double>(feet->x), static_cast<double>(feet->y), static_cast<double>(feet->z)});
            }
        }
    }

    void putThere(const std::string& id, const Vec3& ground) {
        const std::string& object = objectFor(persons_.at(id));
        const auto& all = project_->game().scenes.at(scene_).objects;
        const auto data = std::find_if(all.begin(), all.end(), [&](const ObjectData& one) { return one.name == object; });
        if (data == all.end()) return;
        const double tall = data->body ? data->body->size.y : 1;
        const Vec3 at{ground.x, ground.y + tall / 2 + 0.01, ground.z};
        const ObjectId made = project_->make(object, &at);
        for (const auto& one : project_->objects()) {
            if (one.id == made) objects_[one.name] = id;
        }
    }

    // Before their house, under the open sky. The same place each time, as long as nobody builds there.
    [[nodiscard]] static std::optional<BlockPlace> outside(const BlockGrid& grid, const Person& person) { return outside(grid, person, person.home); }
    [[nodiscard]] static std::optional<BlockPlace> outside(const BlockGrid& grid, const Person& person, const BlockPlace& of) {
        std::uint32_t seed = 17;
        for (const char c : person.id) seed = seed * 31 + static_cast<unsigned char>(c);
        Luck luck(seed);
        for (int i = 0; i < 60; ++i) {
            const double reach = 5 + i / 4.0, angle = luck.roll() * 6.28318, far = reach * (0.5 + 0.5 * luck.roll());
            BlockPlace at = of;
            at.x += static_cast<int>(std::lround(std::cos(angle) * far));
            at.z += grid.flat() ? 0 : static_cast<int>(std::lround(std::sin(angle) * far));
            at.y = grid.landscape().surface(at.x, at.z);
            const BlockId below = grid.at({at.x, at.y - 1, at.z});
            if (below == air || !grid.kinds().kind(below).solid) continue;
            bool open = true;
            for (int up = 0; up < 14 && open; ++up) open = grid.isFree({at.x, at.y + up, at.z});
            if (open) return at;
        }
        return std::nullopt;
    }

    void sendAway(const std::vector<Vec3>& players) {
        for (const auto& [object, id] : std::map(objects_)) {
            const PlacedObject* placed = project_->find(object);
            const auto person = persons_.find(id);
            if (!placed) continue;
            if (nearest(players, scene()->placement(placed->id).position) <= files_.people.reach * leavesAt) continue;
            if (person != persons_.end() && person->second.order == "follow" && playerNamed(person->second.follows) != 0) continue;
            objects_.erase(object); // so that they are not lost
            (void)commands_->run("disappear", {scene_, project_->player(), placed->id});
        }
    }

    [[nodiscard]] std::string holdsOf(const Person& person) const {
        const auto *works = named(files_.jobs, person.job), *stage = stageOf(person);
        const auto tool = tools_.find(person.id);
        const std::string main = tool != tools_.end() ? tool->second : works && !works->mainHand.empty() ? works->mainHand : stage ? stage->mainHand : "";
        std::string holds = main.empty() ? "" : "main hand=" + main;
        if (works && !works->offHand.empty()) holds += (holds.empty() ? "" : ";") + ("off hand=" + works->offHand);
        return holds;
    }

    // Gives those who just came their name and their face. On a guest their village can still be unknown.
    void dressAll() {
        for (auto one = objects_.begin(); one != objects_.end(); ++one) {
            const auto& [object, id] = *one;
            const PlacedObject* placed = project_->find(object);
            if (!placed || dressed_.contains(placed->id)) continue;
            if (!persons_.contains(id)) findVillageOf(id);
            // From an older version of the game, or somebody who comes in a moment, such as a child who was born there.
            const auto found = persons_.find(id);
            if (found == persons_.end()) continue;
            dressed_.insert(placed->id);
            const Person& person = found->second;
            if (const auto told = told_.find(id); told != told_.end()) read(told->second, found->second);
            looks_->dress(placed->id, person.shown);
            if (const std::string holds = holdsOf(person); !holds.empty()) holding_->show(placed->id, holds);
            std::string title = person.first;
            if (const auto* job = named(files_.jobs, person.job)) title += ", " + interface_->translate(job->title);
            names_->setName(placed->id, title);
            double pace = 1;
            for (const auto* kind : kindsOf(person)) pace *= kind->pace;
            project_->setPaceOf(placed->id, pace);
            if (!guest()) tellAbout(object, 0);
        }
    }

    // ---- Where they go ----

    // Close to where the bed is, with room to stand.
    [[nodiscard]] static std::optional<Vec3> inside(const BlockGrid& grid, const BlockPlace& bed, double tall) {
        for (int reach = 1; reach <= 3; ++reach) {
            for (int dx = -reach; dx <= reach; ++dx) {
                for (int dz = -reach; dz <= reach; ++dz) {
                    const BlockPlace at{bed.x + dx, bed.y, bed.z + dz};
                    const BlockId below = grid.at({at.x, at.y - 1, at.z});
                    if (std::max(std::abs(dx), std::abs(dz)) != reach || below == air || !grid.kinds().kind(below).solid) continue;
                    if (grid.isFree(at) && grid.isFree({at.x, at.y + 1, at.z})) return Vec3{static_cast<double>(at.x), at.y + tall / 2 + 0.02, static_cast<double>(at.z)};
                }
            }
        }
        return std::nullopt;
    }
    void putAt(ObjectId id, const Vec3& at) {
        Scene* now = world_->findScene(scene_);
        Placement place = now->placement(id);
        place.position = at;
        now->place(id, place);
    }
    // At night they go to their bed, and in the morning they come out again. Doors only open for players, so after
    // some time before it they are on the other side. False when there is nowhere to go.
    bool sleeps(const std::string& id, const Person& person, ObjectId object, const Vec3& at, double tall, bool night, double seconds) {
        const auto in = asleep_.find(id);
        if (!night) {
            if (in == asleep_.end()) return false;
            asleep_.erase(in);
            const BlockGrid& grid = *blocks_->find(scene_);
            if (const auto feet = outside(grid, person)) putAt(object, {static_cast<double>(feet->x), feet->y + tall / 2 + 0.02, static_cast<double>(feet->z)});
            return false;
        }
        const Vec3 home = middleOf(person.home);
        if (in != asleep_.end() && in->second <= 0) {
            project_->direct(object, Errand{});
            return true;
        }
        double& left = asleep_.try_emplace(id, knocksFor).first->second;
        if (std::hypot(at.x - home.x, at.z - home.z) < walksHome) left -= seconds;
        else left -= seconds / 5; // so that nobody walks all night
        project_->direct(object, Errand{.goal = Vec3{home.x, at.y, home.z}});
        if (left > 0) return true;
        left = 0;
        const auto place = inside(*blocks_->find(scene_), person.home, tall);
        if (place) putAt(object, *place);
        return true;
    }

    // Where their work sends them. Once they are inside they stay there until it sends them somewhere else.
    void travel(const std::string& id, const Person& person, ObjectId object, const Vec3& at, double tall, double seconds) {
        const auto found = trips_.find(id);
        const std::optional<BlockPlace> to = found == trips_.end() ? std::nullopt : found->second.beside;
        if (const auto in = indoors_.find(id); in != indoors_.end() && (!to || *to != in->second.first)) {
            const auto [place, left] = in->second;
            indoors_.erase(in);
            const auto feet = left <= 0 ? outside(*blocks_->find(scene_), person, place) : std::nullopt;
            if (feet) putAt(object, {static_cast<double>(feet->x), feet->y + tall / 2 + 0.02, static_cast<double>(feet->z)});
        }
        if (found == trips_.end()) return;
        const Trip& trip = found->second;
        if (to) {
            double& left = indoors_.try_emplace(id, *to, knocksFor).first->second.second;
            if (left > 0 && std::hypot(at.x - trip.goal.x, at.z - trip.goal.z) < walksHome && (left -= seconds) <= 0) {
                if (const auto place = inside(*blocks_->find(scene_), *to, tall)) putAt(object, *place);
            }
            if (left <= 0) return project_->direct(object, Errand{});
        }
        project_->direct(object, trip.speed > 0 ? Errand{.goal = trip.goal, .speed = trip.speed} : Errand{});
    }

    // Whether it is the time that they sleep. Those with a job for the night never do, and some races sleep by day.
    [[nodiscard]] bool rests(const Person& person, bool night) const {
        const auto* job = named(files_.jobs, person.job);
        const auto* race = named(files_.races, person.race);
        return !(job && job->nights) && night != (race && race->nights);
    }

    std::function<std::optional<bool>(const Person&, ObjectId)> isEnemy_;
    struct Fighter {
        ObjectId enemy = 0;
        std::string player; // whose figure that is
        bool isPlayer = false;
        double untilLook = 0, rests = 0;
    };

    // Who somebody goes after: a player who hurt one of the village, or else the nearest creature that comes after players.
    [[nodiscard]] Fighter enemyOf(const Person& person, const Vec3& at, double sees) const {
        const std::string& id = person.id;
        Fighter found;
        for (const auto& [who, until] : angry_) {
            const ObjectId figure = who.first == id.substr(0, id.rfind(' ')) && until > time_ ? playerNamed(who.second) : 0;
            if (figure == 0 || !scene()->has(figure) || away(at, scene()->placement(figure).position) > sees * 1.5) continue;
            found.enemy = figure;
            found.player = who.second;
            found.isPlayer = true;
            return found;
        }
        for (const auto& one : project_->objects()) {
            if (!one.data || !one.data->npc || objects_.contains(one.name) || !scene()->has(one.id)) continue;
            const double far = away(at, scene()->placement(one.id).position);
            if (far > sees) continue;
            if (!isEnemy(person, one.id).value_or(one.data->chases > 0)) continue;
            sees = far;
            found.enemy = one.id;
        }
        return found;
    }
    // False when there is nothing to fight for them.
    bool fight(const std::string& id, const Person& person, ObjectId object, const Vec3& at, double seconds) {
        const auto* job = named(files_.jobs, person.job);
        if (!job || job->fights.empty()) return false;
        Fighter& now = fighters_[id];
        now.rests -= seconds;
        if ((now.untilLook -= seconds) <= 0) {
            const double rests = now.rests;
            now = enemyOf(person, at, job->sees);
            now.rests = rests;
            now.untilLook = looksForEnemies;
        }
        if (now.enemy == 0 || !scene()->has(now.enemy)) return false;
        const Vec3 there = scene()->placement(now.enemy).position;
        const double far = away(at, there);
        if (const ObjectId leader = person.order == "follow" ? playerNamed(person.follows) : 0; leader != 0 && scene()->has(leader) && away(at, scene()->placement(leader).position) > leavesLeader) return false;
        if (far > job->fightsReach) {
            if (person.order == "stay") return false;
            project_->direct(object, Errand{.goal = there, .speed = fightPace});
            return true;
        }
        // Slowly enough to stay there, and to look at it.
        project_->direct(object, Errand{.goal = there, .speed = 0.05});
        if (now.rests > 0) return true;
        now.rests = job->fightsEvery;
        if (const std::string name = objectOf(object); !name.empty()) {
            messages_->publish(ObjectAttacks{name, job->fightsReach > byHand, now.enemy, job->ray});
            // Guests see the ray too, and the movement comes by itself.
            const auto enemy = std::find_if(project_->objects().begin(), project_->objects().end(), [&](const PlacedObject& one) { return one.id == now.enemy; });
            if (!job->ray.empty() && network_->role() == NetworkRole::host && enemy != project_->objects().end()) network_->send(channel, "ray;" + name + ";" + job->ray + ";" + enemy->name);
        }
        if (!now.isPlayer) (void)commands_->run(job->fights, {scene_, project_->player(), now.enemy});
        else if (now.player == me()) {
            if (!files_.people.punishes.empty()) (void)commands_->run(files_.people.punishes, {scene_, project_->player(), object});
        } else {
            for (const auto& one : network_->players()) {
                if (one.name == now.player) network_->send(channel, "punished", one.number);
            }
        }
        return true;
    }

    void lead(double seconds) {
        const bool night = commands_->read("night", {}).value_or("no") == "yes";
        for (const auto& [object, id] : std::map(objects_)) {
            const auto found = persons_.find(id);
            const PlacedObject* placed = project_->find(object);
            if (found == persons_.end() || !placed) continue;
            Person& person = found->second;
            if (person.hired > 0 && (person.hired -= seconds) <= 0) {
                person.hired = 0;
                person.order.clear();
                person.follows.clear();
                tellAbout(object, 0);
            }
            const Vec3 at = scene()->placement(placed->id).position;
            if (fight(id, person, placed->id, at, seconds)) continue;
            if (person.order.empty()) {
                if (sleeps(id, person, placed->id, at, placed->data->body ? placed->data->body->size.y : 1, rests(person, night), seconds)) {
                    indoors_.erase(id);
                    continue;
                }
                travel(id, person, placed->id, at, placed->data->body ? placed->data->body->size.y : 1, seconds);
                if (trips_.contains(id)) continue;
                const Vec3 home = middleOf(person.home);
                const double far = std::hypot(at.x - home.x, at.z - home.z);
                // Their usual walks are around the place where they appeared, which is not far from their house.
                if (far > walksHome * 3) project_->direct(placed->id, Errand{.goal = Vec3{home.x, at.y, home.z}});
                else if (far < walksHome) project_->direct(placed->id, std::nullopt);
                continue;
            }
            Errand errand;
            if (const ObjectId leader = person.order == "follow" ? playerNamed(person.follows) : 0; leader != 0 && scene()->has(leader)) {
                const Vec3 there = scene()->placement(leader).position;
                const double far = away(at, there);
                if (far > followsAt) errand = {.goal = there, .speed = std::clamp(far / 5, 1.0, 2.6)};
                if (far > jumpsAfter) bringTo(placed->id, there);
            }
            project_->direct(placed->id, errand);
        }
    }
    void bringTo(ObjectId id, const Vec3& leader) {
        const BlockGrid& grid = *blocks_->find(scene_);
        for (const auto& [dx, dz] : {std::pair{2, 0}, {-2, 0}, {0, 2}, {0, -2}}) {
            const BlockPlace to = blockAt({leader.x + dx, leader.y - 0.3, leader.z + dz});
            const BlockId below = grid.at({to.x, to.y - 1, to.z});
            if (below == air || !grid.kinds().kind(below).solid || !grid.isFree(to) || !grid.isFree({to.x, to.y + 1, to.z})) continue;
            Scene* now = world_->findScene(scene_);
            Placement place = now->placement(id);
            place.position = {static_cast<double>(to.x), leader.y + 0.1, static_cast<double>(to.z)};
            now->place(id, place);
            return;
        }
    }

    // ---- Talking, decided by the host ----

    [[nodiscard]] double heartsOf(const std::string& person, const std::string& player) const {
        const auto found = hearts_.find({person, player});
        return found == hearts_.end() ? 0 : found->second;
    }
    void changeHearts(const std::string& person, const std::string& player, double by) {
        double& now = hearts_[{person, player}];
        now = std::clamp(now + by, leastHearts, mostHearts);
        if (now == 0) hearts_.erase({person, player});
    }
    static void changeMood(Person& person, double by) { person.mood = std::clamp(person.mood + by, -mostMood, mostMood); }
    // How often something happened lately. Each one is forgotten after a while.
    double recently(std::map<std::string, std::pair<double, double>>& all, const std::string& what, double forgets, double more) {
        auto& [count, when] = all[what];
        count = std::max(count - (time_ - when) / forgets, 0.0);
        when = time_;
        return std::exchange(count, count + more);
    }

    std::string pick(const std::vector<std::string>& lines) { return lines.empty() ? "" : lines[std::uniform_int_distribution<std::size_t>(0, lines.size() - 1)(random_)]; }
    double roll() { return std::uniform_real_distribution<double>(0, 1)(random_); }

    [[nodiscard]] std::string filled(std::string text, const Person& person, const std::string& player) const {
        const auto village = villages_.find(person.id.substr(0, person.id.rfind(' ')));
        const auto* job = named(files_.jobs, person.job);
        text = replaced(std::move(text), "<me>", person.first);
        text = replaced(std::move(text), "<family>", person.family);
        text = replaced(std::move(text), "<player>", player.empty() ? "friend" : player);
        text = replaced(std::move(text), "<village>", village == villages_.end() || village->second.of.name.empty() ? "our village" : village->second.of.name);
        return replaced(std::move(text), "<job>", job ? job->title : "child");
    }

    Reply meets(Person& person, const std::string& player) {
        std::vector<std::string> lines;
        for (TalkPart* one : talkers_) {
            const auto more = one->greets(person, player);
            lines.insert(lines.end(), more.begin(), more.end());
        }
        if (lines.empty()) {
            lines = files_.people.greets;
            for (const auto* one : kindsOf(person)) lines.insert(lines.end(), one->says.begin(), one->says.end());
            const auto* mood = moodOf(person);
            for (int i = 0; mood && i < 2; ++i) lines.insert(lines.end(), mood->says.begin(), mood->says.end());
        }
        Reply reply{.said = pick(lines), .takes = ""};
        // Friends have something for the player now and then.
        if (const auto last = presents_.find(person.id + "/" + player); !files_.people.gives.empty() && heartsOf(person.id, player) >= files_.people.friends && (last == presents_.end() || time_ - last->second >= files_.people.givesEvery)) {
            presents_[person.id + "/" + player] = time_;
            reply.present = static_cast<int>(std::uniform_int_distribution<std::size_t>(0, files_.people.gives.size() - 1)(random_));
        }
        return reply;
    }

    Reply talks(Person& person, const std::string& player, const WayKind& way) {
        const double now = heartsOf(person.id, player);
        if (now < way.needs || (way.grownUps && person.age < 18) || (way.children && person.age >= 18)) return {.said = pick(way.bad), .takes = ""};
        double chance = way.chance + now / 400 + person.mood / 400 - boredBy * recently(bored_, person.id + "/" + player, forgetsTalks, 1);
        double wins = 1, loses = 1;
        const auto fit = [&](const std::string& name) {
            const auto found = way.fits.find(name);
            if (found != way.fits.end()) chance += found->second;
        };
        for (const auto* one : kindsOf(person)) {
            fit(one->name);
            wins *= one->wins;
            loses *= one->loses;
        }
        if (const auto* mood = moodOf(person)) fit(mood->name);
        // Nothing is certain, unless the game says so with 0 or 1.
        chance = way.chance >= 1 ? 1 : way.chance <= 0 ? 0 : std::clamp(chance, 0.02, 0.98);
        if (roll() >= chance) {
            changeHearts(person.id, player, -way.fails * loses);
            changeMood(person, -way.mood);
            return {.said = pick(way.bad), .takes = ""};
        }
        changeHearts(person.id, player, way.hearts * wins);
        changeMood(person, way.mood);
        const std::string place = way.tells ? placeNear(person) : "";
        return {.said = place.empty() ? pick(way.good) : place, .takes = ""};
    }

    // "There is an old crypt to the north, some 240 steps from here."
    std::string placeNear(const Person& person) {
        std::vector<std::string> kinds;
        for (const auto& [kind, title] : files_.people.knows) kinds.push_back(kind);
        if (kinds.empty()) return "";
        auto all = building_->settlements(scene_, person.home, placesWithin, kinds);
        std::erase_if(all, [&](const Settlement& one) { return std::max(std::abs(one.middle.x - person.home.x), std::abs(one.middle.z - person.home.z)) < 60; });
        if (all.size() > 8) all.resize(8);
        if (all.empty()) return "";
        const Settlement& one = all[std::uniform_int_distribution<std::size_t>(0, all.size() - 1)(random_)];
        const double x = one.middle.x - person.home.x, z = one.middle.z - person.home.z;
        static const std::vector<std::string> sides{"east", "north-east", "north", "north-west", "west", "south-west", "south", "south-east"};
        const std::string side = sides[static_cast<std::size_t>(std::lround(std::atan2(z, x) / 0.7853981634) + 8) % 8];
        return "There is " + files_.people.knows.at(one.kind) + (one.name.empty() ? "" : " named " + one.name) + " to the " + side + ", some " + std::to_string(static_cast<int>(std::lround(std::hypot(x, z) / 10)) * 10) + " steps from here.";
    }

    // Items can be liked by their own name, or by what they count as.
    [[nodiscard]] bool isOneOf(const std::string& item, const std::vector<std::string>& names) const {
        const auto kind = gameplay_->items().find(item);
        if (kind == gameplay_->items().end()) return false;
        return std::any_of(names.begin(), names.end(), [&](const std::string& name) { return name == item || std::find(kind->second.counts.begin(), kind->second.counts.end(), name) != kind->second.counts.end(); });
    }
    Reply takes(Person& person, const std::string& player, const std::string& item) {
        double likes = 0;
        for (const auto* one : kindsOf(person)) likes += (isOneOf(item, one->likes) ? 1 : 0) - (isOneOf(item, one->dislikes) ? 1 : 0);
        if (likes < 0) {
            changeHearts(person.id, player, -dislikedGift);
            changeMood(person, -dislikedGift);
            return {.said = pick(files_.people.declines), .takes = ""};
        }
        // The same thing again and again is worth less and less.
        const double again = recently(gifts_, person.id + "/" + player + "/" + item, forgetsGifts, 1), worth = (likes > 0 ? likedGift : plainGift) / std::pow(2, again);
        if (worth < 0.5) return {.said = pick(files_.people.declines), .takes = ""};
        changeHearts(person.id, player, worth);
        changeMood(person, worth);
        for (TalkPart* one : talkers_) one->took(person, player, item);
        return {.said = pick(files_.people.thanks), .takes = item};
    }

    Reply asked(Person& person, const std::string& player, const std::string& order) {
        const bool own = (person.order != "follow" && person.hired <= 0) || person.follows == player;
        const auto* job = named(files_.jobs, person.job);
        if (own && order == "hire" && person.age >= 18) {
            person.hired = (job && !job->hiring.pays.empty() ? job->hiring : files_.people.hiring).lasts;
            person.order = "follow";
            person.follows = player;
            return {.said = pick(files_.people.agrees), .takes = ""};
        }
        if (own && person.hired > 0) {
            // They do what they are paid for, and going on as usual ends it.
            person.order = order == "follow" || order == "stay" ? order : "";
            if (person.order.empty()) person.hired = 0;
            person.follows = person.hired > 0 ? player : "";
            return {.said = pick(files_.people.agrees), .takes = ""};
        }
        if (!own || (!order.empty() && (heartsOf(person.id, player) < files_.people.follows || (order == "follow" && person.age < 18)))) return {.said = pick(files_.people.refuses), .takes = ""};
        person.order = order == "follow" || order == "stay" ? order : "";
        person.follows = order == "follow" ? player : "";
        return {.said = pick(files_.people.agrees), .takes = ""};
    }

    // Somebody of the village was hurt by a player.
    Reply offended(Person& person, const std::string& player, ObjectId object) {
        changeMood(person, -files_.people.offense);
        changeHearts(person.id, player, -files_.people.offense);
        const Vec3 at = scene()->placement(object).position;
        for (const auto& [name, id] : objects_) {
            const PlacedObject* placed = id == person.id ? nullptr : project_->find(name);
            if (placed && persons_.contains(id) && away(at, scene()->placement(placed->id).position) <= heardWithin) changeHearts(id, player, -files_.people.offense / 3);
        }
        if (files_.people.angryFor > 0) angry_[{person.id.substr(0, person.id.rfind(' ')), player}] = time_ + files_.people.angryFor;
        return {.said = pick(files_.people.hurt), .takes = ""};
    }

    // what is "meet", "talk", "give", "ask" or "offend".
    Reply decide(const std::string& what, const std::string& object, const std::string& about, const std::string& player) {
        const auto found = objects_.find(object);
        const auto person = found == objects_.end() ? persons_.end() : persons_.find(found->second);
        if (person == persons_.end()) return {};
        Reply reply;
        for (TalkPart* one : talkers_) {
            const auto answer = what == "give" ? one->given(person->second, player, about) : what == "ask" ? one->asked(person->second, player, about) : std::nullopt;
            if (!answer) continue;
            reply.said = filled(answer->said, person->second, player);
            if (answer->takes) reply.takes = about;
            tellAbout(object, 0);
            return reply;
        }
        if (what == "style") {
            if (!canStyle(person->second, heartsOf(person->first, player))) return {};
            const std::string looks = looks_->cleaned(about);
            person->second.styled = looks == looks_->cleaned(usualLooks(person->second, false)) ? "" : looks;
            show(person->second);
            dressAgain(person->first);
            reply.said = pick(files_.people.thanks);
        } else if (what == "meet") reply = meets(person->second, player);
        else if (const auto* way = named(files_.ways, about); what == "talk" && way) reply = talks(person->second, player, *way);
        else if (what == "give" && gameplay_->items().contains(about)) reply = takes(person->second, player, about);
        else if (what == "ask") reply = asked(person->second, player, about);
        else if (const PlacedObject* placed = project_->find(object); what == "offend" && placed) reply = offended(person->second, player, placed->id);
        reply.said = filled(reply.said, person->second, player);
        tellAbout(object, 0);
        return reply;
    }

    void say(const std::string& what, ObjectId id, const std::string& about) {
        const std::string object = objectOf(id);
        if (object.empty()) return;
        if (guest()) return network_->send(channel, what + ";" + network_->nameThere(object) + ";" + about);
        const Reply reply = decide(what, object, about, me());
        if (what != "offend") return hear(reply);
        if (!reply.said.empty()) interface_->say(reply.said);
    }
    void hear(const Reply& reply) {
        answer_ = reply.said;
        if (!reply.takes.empty()) (void)gameplay_->give(reply.takes, -1);
        if (reply.present >= 0 && static_cast<std::size_t>(reply.present) < files_.people.gives.size()) (void)commands_->run(files_.people.gives[static_cast<std::size_t>(reply.present)], {scene_, project_->player(), met_});
    }

    // ---- Between computers ----
    // The host tells: "is;object;person;mood;order;follows" and "said;object;hearts;present;item;text".
    // And "loud;text", "punished", and "likes;person;hearts" for those that a new guest knows from before.
    // Guests ask: "talk;object;joke", and the same with the other words of 'decide'. And "likes;object;5" when they did something for them.

    void tellAbout(const std::string& object, int to) {
        const auto id = objects_.find(object);
        const auto person = id == objects_.end() ? persons_.end() : persons_.find(id->second);
        if (network_->role() == NetworkRole::host && person != persons_.end()) network_->send(channel, "is;" + object + ";" + person->first + ";" + written(person->second), to);
    }
    void fromGuest(int number, const std::string& text) {
        const auto parts = split(text, ';', 3);
        const std::string object = partOf(parts, 1), player = nameOf(number);
        const PlacedObject* placed = objects_.contains(object) ? project_->find(object) : nullptr;
        const ObjectId figure = network_->figure(number);
        // Not from the other side of the world.
        if (player.empty() || !placed || figure == 0 || !scene()->has(figure) || away(scene()->placement(figure).position, scene()->placement(placed->id).position) > talksWithin) return;
        if (parts.front() == "likes") return changeHearts(objects_.at(object), player, std::clamp(numberIn(partOf(parts, 2)).value_or(0), -heartsAtOnce, heartsAtOnce));
        const Reply reply = decide(parts.front(), object, partOf(parts, 2), player);
        if (parts.front() == "offend") {
            if (!reply.said.empty()) network_->send(channel, "loud;" + reply.said, number);
            return;
        }
        network_->send(channel, "said;" + object + ";" + textOf(std::round(heartsOf(objects_.at(object), player))) + ";" + std::to_string(reply.present) + ";" + reply.takes + ";" + reply.said, number);
    }
    void fromHost(const std::string& text) {
        const auto parts = split(text, ';', text.starts_with("is;") ? 9 : 6);
        const std::string object = network_->nameHere(partOf(parts, 1));
        if (parts.front() == "ray") {
            if (const PlacedObject* enemy = project_ ? project_->find(network_->nameHere(partOf(parts, 3))) : nullptr) messages_->publish(ObjectAttacks{object, true, enemy->id, partOf(parts, 2)});
        } else if (parts.front() == "is") {
            const std::string& id = parts.size() > 2 ? parts[2] : "";
            objects_[object] = id;
            told_[id] = partOf(parts, 3) + ";" + partOf(parts, 4) + ";" + partOf(parts, 5) + ";" + partOf(parts, 6) + ";" + partOf(parts, 7) + ";" + partOf(parts, 8);
            if (const auto person = persons_.find(id); person != persons_.end()) {
                const std::string before = person->second.styled;
                read(told_[id], person->second);
                if (person->second.styled != before) dressAgain(id);
            }
        } else if (parts.front() == "loud") {
            interface_->say(text.substr(5));
        } else if (parts.front() == "punished") {
            if (!files_.people.punishes.empty()) (void)commands_->run(files_.people.punishes, {scene_, project_->player(), 0});
        } else if (parts.front() == "likes") {
            hearts_[{partOf(parts, 1), me()}] = std::clamp(numberIn(partOf(parts, 2)).value_or(0), leastHearts, mostHearts);
        } else if (parts.front() == "said" && parts.size() == 6) {
            const auto person = objects_.find(object);
            if (person == objects_.end()) return;
            hearts_[{person->second, me()}] = std::clamp(numberIn(parts[2]).value_or(0), leastHearts, mostHearts);
            const std::string& item = parts[4];
            hear({.said = parts[5], .takes = gameplay_->knowsItem(item) && gameplay_->count(item) > 0 ? item : "", .present = static_cast<int>(std::clamp(numberIn(parts[3]).value_or(-1), -1.0, 1000.0))});
        }
    }

    // ---- The menu ----

    void fillMenu(MenuData& menu) {
        menu.choices.clear();
        const Person* person = personOf(met_);
        if (!person) {
            menu.text = interface_->translate("They are gone");
            menu.choices.push_back({"Goodbye", {}});
            return;
        }
        const auto translated = [this](const std::string& text) { return interface_->translate(text); };
        const auto *job = named(files_.jobs, person->job), *personality = named(files_.personalities, person->personality), *mood = moodOf(*person);
        std::string about = (job ? translated(job->title) : translated(person->age < 18 ? "Child" : "Villager")) + ", " + std::to_string(person->age);
        if (const auto* kin = named(files_.races, person->kin); kin && kin->shown) about = translated(kin->title) + ", " + about;
        if (const auto* race = named(files_.races, person->race); race && race->shown) about = translated(race->title) + ", " + about;
        if (personality) about += ", " + translated(personality->title);
        for (const auto& name : person->traits) {
            if (const auto* trait = named(files_.traits, name)) about += ", " + translated(trait->title);
        }
        const double now = std::round(hearts(person->id));
        menu.text = inLines(about) + "\n" + (mood ? translated("Feels") + " " + translated(mood->title) + "   " : "") + translated("Hearts") + " " + textOf(now) + (now >= files_.people.friends ? " (" + translated("friend") + ")" : "");
        if (!answer_.empty()) menu.text += "\n\n" + inLines("\"" + answer_ + "\"");

        const ObjectId whom = met_;
        for (TalkPart* one : talkers_) {
            if (const std::string line = one->about(*person); !line.empty()) menu.text = inLines(line) + "\n" + menu.text;
            for (const auto& choice : one->choices(*person)) {
                menu.choices.push_back({choice.title, [this, whom, choice] {
                    if (choice.can && choice.here) choice.here();
                    else if (choice.can) ask(whom, choice.asks);
                }, false});
                menu.choices.back().dim = !choice.can;
            }
        }
        for (const auto& way : files_.ways) {
            if ((way.grownUps && person->age < 18) || (way.children && person->age >= 18) || (!way.when.empty() && !commands_->isSo(way.when, {scene_, project_->player(), whom}))) continue;
            const bool can = now >= way.needs;
            menu.choices.push_back({translated(way.title) + (can ? "" : " (" + textOf(way.needs) + " " + translated("hearts") + ")"), [this, whom, name = way.name, can] {
                if (can) talk(whom, name);
            }, false});
            menu.choices.back().dim = !can;
        }
        if (canStyle(*person, now)) {
            menu.choices.push_back({"Change what they look like", [this, whom] {
                const Person* one = personOf(whom);
                if (!one) return;
                looks_->edit(whom, one->first, usualLooks(*one), [this, whom](const std::string& looks) {
                    if (project_ && scene() && personOf(whom)) say("style", whom, looks);
                }, notFor(*one));
            }, false});
        }
        menu.choices.push_back({"Give something", [this, whom] { openGifts(whom); }, false});
        if (person->age >= 18) {
            const auto order = [&](const std::string& title, const std::string& what) {
                menu.choices.push_back({title, [this, whom, what] { ask(whom, what); }, false});
            };
            if (person->order != "follow") order("Follow me", "follow");
            if (person->order != "stay") order("Stay here", "stay");
            if (!person->order.empty()) order("Go on as usual", "");
            const Hiring& hiring = job && !job->hiring.pays.empty() ? job->hiring : files_.people.hiring;
            const std::string pays = hiring.pays, needs = hiring.needs;
            if (!pays.empty() && person->hired <= 0 && (person->order != "follow" || person->follows == me())) {
                const Doer doer{scene_, project_->player(), whom};
                const bool can = needs.empty() || commands_->isSo(needs, doer);
                menu.choices.push_back({translated(hiring.title), [this, whom, can, doer, pays] {
                    if (!can) return;
                    if (commands_->run(pays, doer)) ask(whom, "hire");
                }, false});
                menu.choices.back().dim = !can;
            }
        }
        if (job && !job->trade.empty()) menu.choices.push_back({job->tradeTitle, [this, whom, trade = job->trade] { (void)commands_->run(trade, {scene_, project_->player(), whom}); }});
        menu.choices.push_back({"Goodbye", {}});
    }

    [[nodiscard]] bool canStyle(const Person& person, double hearts) const { return files_.people.styles > 0 && person.age >= 3 && hearts >= files_.people.styles; }

    void openGifts(ObjectId whom) {
        MenuData menu{.title = interface_->translate("Give something"), .text = "", .choices = {}, .name = menuName};
        for (const auto& [name, kind] : gameplay_->items()) {
            const int count = gameplay_->count(name);
            if (count <= 0) continue;
            menu.choices.push_back({interface_->translate(kind.title) + (count > 1 ? " (" + std::to_string(count) + ")" : ""), [this, whom, item = name] { give(whom, item); }});
            menu.choices.back().path = kind.category;
        }
        if (menu.choices.empty()) menu.text = interface_->translate("You carry nothing");
        menu.choices.push_back({"Back", {}});
        interface_->open(std::move(menu));
    }

    World* world_ = nullptr;
    Blocks* blocks_ = nullptr;
    WorldBuilding* building_ = nullptr;
    Commands* commands_ = nullptr;
    Interface* interface_ = nullptr;
    Gameplay* gameplay_ = nullptr;
    Looks* looks_ = nullptr;
    Holding* holding_ = nullptr;
    Names* names_ = nullptr;
    Network* network_ = nullptr;
    GameParts* parts_ = nullptr;
    Project* project_ = nullptr;
    MessageBus* messages_ = nullptr;
    Subscription heard_, arrived_;

    PeopleFiles files_;
    std::set<std::string> keepsJob_; // those who came for a certain job, such as travelers
    std::string scene_;
    std::map<std::string, Home> villages_;       // by the place of their middle
    std::map<std::string, Person> persons_;         // everybody of those
    std::set<std::string> gone_;                    // see setGone
    std::map<std::string, std::string> objects_;    // the name of an object, and who it is
    std::set<ObjectId> dressed_;
    std::vector<TalkPart*> talkers_;
    std::map<std::string, std::string> kept_;       // from the saved game, also about villages that are far away
    std::map<std::string, std::string> told_;       // the same from the host
    std::map<std::pair<std::string, std::string>, double> hearts_; // of a person, for a player
    std::map<std::string, std::pair<double, double>> bored_, gifts_; // how many lately, and when
    std::map<std::string, double> presents_, lost_; // times
    std::map<std::string, Fighter> fighters_;
    std::map<std::pair<std::string, std::string>, double> angry_; // a village at a player, and until when
    std::map<std::string, double> asleep_; // seconds until they are inside, at night
    std::map<std::string, Trip> trips_;        // of those who work
    std::map<std::string, std::string> tools_; // what they hold for it
    std::map<std::string, std::pair<BlockPlace, double>> indoors_; // the block that they work at, and seconds until they are there
    double time_ = 0, untilLook_ = 0, untilAppears_ = 0;
    ObjectId met_ = 0;     // who the menu is about
    std::string answer_;   // what they said last
    std::mt19937 random_{std::random_device{}()};
};

} // namespace

std::unique_ptr<Module> makePeople() { return std::make_unique<PeopleModule>(); }

} // namespace accursed
