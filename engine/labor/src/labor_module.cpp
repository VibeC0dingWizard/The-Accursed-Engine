// Made by AI
#include <algorithm>
#include <chrono>
#include <cmath>
#include <map>
#include <optional>
#include <random>
#include <set>
#include <unordered_map>

#include "accursed/blocks/blocks.hpp"
#include "accursed/building/building.hpp"
#include "accursed/commands/commands.hpp"
#include "accursed/fishing/fishing.hpp"
#include "accursed/gameplay/gameplay.hpp"
#include "accursed/growing/growing.hpp"
#include "accursed/holding/holding.hpp"
#include "accursed/interface/interface.hpp"
#include "accursed/kernel/kernel.hpp"
#include "accursed/labor/labor.hpp"
#include "accursed/network/network.hpp"
#include "accursed/people/people.hpp"
#include "accursed/project/project.hpp"
#include "accursed/towns/towns.hpp"
#include "accursed/world/world_module.hpp"
#include "labor_files.hpp"

namespace accursed {

namespace {

// ---- Numbers worth changing ----
constexpr double stepsEvery = 0.1;       // seconds between two looks at what everybody does
constexpr double looksFor = 0.0008;      // seconds of each step that go to looking around a village for places to work
constexpr double looksAgain = 600;       // seconds between two looks around the whole village
constexpr int looksApart = 2;            // blocks between two places that are looked at
constexpr std::size_t mostPlaces = 60;   // that are kept of each kind
constexpr double walks = 2;              // meters a second that somebody goes at least, if nothing is in the way
constexpr double waits = 10;             // more seconds until they give up
constexpr double near = 1.4, nearWater = 1.2, nearMiddle = 5; // meters at which they are there
constexpr double goodEnough = 7;         // meters at which they do it from where they are when they cannot get closer
constexpr double farGoes = 0.75;         // part of the reach at which it is outside of the village
constexpr double hurries = 20;           // seconds that a plant grows sooner when somebody looks after it
constexpr double eatsFor = 5;            // seconds
constexpr double worksEvery = 1.6;       // seconds between two 'when works'
constexpr double chaseFor = 45, chases = 1.9; // seconds after an animal, and times the usual speed
constexpr double hitsEvery = 1.3;        // seconds
constexpr double betweenTasks = 45;      // seconds on the way for each task, for those who are far away from all players
constexpr double awake = 0.6;            // part of the day
constexpr double mostAway = 3600;        // seconds of work that a village has done at most when a player comes back
constexpr double awayFrom = 60;          // seconds without players until that counts
constexpr int fieldsApart = 2;           // blocks between two fields
constexpr int pondWide = 2;               // blocks from the middle of a pond to its edge
constexpr int openSky = 6;               // free blocks above a field
constexpr double carriesBack = 8;        // of the scarcest goods, that somebody who trades brings home
constexpr double edge = 25;              // more blocks than the reach that still belong to a village
constexpr double sharesHelp = 0.35;       // helping others is at most this part of one's own work
constexpr double carriesMade = 0.3;       // how often somebody who makes goods in a house brings them to the middle, instead of having them picked up
constexpr int belowHouses = 1, aboveHouses = 12; // blocks from the ground to where people work in a house. Not in a cellar
constexpr int plenty = 999;              // what a shop has where there is no village
constexpr double tellsEvery = 0.5;       // seconds between two messages about a store
constexpr const char* channel = "labor";
constexpr const char* menuName = "AI_store";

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
Vec3 middleOf(const BlockPlace& at) { return {static_cast<double>(at.x), at.y + 0.5, static_cast<double>(at.z)}; }
double across(const Vec3& a, const Vec3& b) { return std::hypot(a.x - b.x, a.z - b.z); }

class LaborModule final : public Module, public Labor, public GamePart, public TalkPart {
public:
    ModuleInfo info() const override {
        return {"AI_accursed-labor", {0, 1}, {{"labor", {1, 0}}},
                {{"world", {1, 0}}, {"blocks", {1, 1}}, {"world building", {2, 7}}, {"commands", {1, 0}}, {"interface", {1, 0}}, {"gameplay", {1, 0}}, {"growing", {1, 1}}, {"fishing", {1, 1}}, {"holding", {1, 1}}, {"people", {1, 5}}, {"towns", {1, 2}}, {"network", {1, 3}}, {"game parts", {1, 2}}}};
    }

    void start(Kernel& kernel) override {
        world_ = &kernel.get<World>();
        blocks_ = &kernel.get<Blocks>();
        building_ = &kernel.get<WorldBuilding>();
        commands_ = &kernel.get<Commands>();
        interface_ = &kernel.get<Interface>();
        gameplay_ = &kernel.get<Gameplay>();
        growing_ = &kernel.get<Growing>();
        fishing_ = &kernel.get<Fishing>();
        holding_ = &kernel.get<Holding>();
        people_ = &kernel.get<People>();
        towns_ = &kernel.get<Towns>();
        network_ = &kernel.get<Network>();
        parts_ = &kernel.get<GameParts>();
        parts_->add(*this);
        people_->addPart(*this);
        heard_ = kernel.messages().subscribe<ChannelHeard>([this](const ChannelHeard& message) {
            if (message.channel == channel && project_ && files_.labor.there) guest() ? fromHost(message.text) : fromGuest(message.from, message.text);
        });
        arrived_ = kernel.messages().subscribe<GuestArrived>([this](const GuestArrived& one) {
            for (const auto& [village, store] : stores_) {
                for (const auto& [item, count] : store.has) network_->send(channel, "store;" + village + ";" + item + ";" + std::to_string(count), one.number);
            }
            for (const auto& [person, seen] : seen_) network_->send(channel, wordsOf(person, seen), one.number);
        });
        commands_->add({"village store", "village store: shows what the village here has, and who does what", [this](const std::string&, const Doer&) { openStore(); }, [](const std::string& rest) {
            if (!rest.empty()) throw CommandError("'" + rest + "' does not belong here");
        }});
        const auto trades = [this](int way) {
            return [this, way](const std::string& rest, const Doer&) {
                const Amount all = amountIn(rest);
                const std::string village = villageHere();
                if (village.empty()) return;
                if (guest()) network_->send(channel, (way > 0 ? "more;" : "less;") + all.item + ";" + std::to_string(all.count));
                else trade(village, all.item, all.count * way);
            };
        };
        const auto readable = [this](const std::string& rest) { (void)amountIn(rest); };
        commands_->add({"village sells", "village sells 4 carrot: takes that out of the store of the village here, and its worth goes to the treasury", trades(-1), readable});
        commands_->add({"village gets", "village gets 2 iron: puts that in the store of the village here", trades(1), readable});
        commands_->addReader([this](const std::string& name, const Doer& doer) -> std::optional<std::string> {
            if (!files_.labor.there || !project_) return std::nullopt;
            if (name == "doing") {
                const auto person = people_->who(doer.object);
                if (!person) return std::nullopt;
                const std::string what = doing(person->id);
                return what.empty() ? "nothing" : what;
            }
            if (!name.starts_with("village store ")) return std::nullopt;
            const std::string village = villageHere();
            const auto store = stores_.find(village);
            if (village.empty()) return std::to_string(plenty);
            return std::to_string(store == stores_.end() ? 0 : countOf(store->second, name.substr(14)));
        });
        towns_->offer({"What the village has, and who is at work", [this] { return files_.labor.there; }, [this] { openStore(); }});
        kernel.provide<Labor>(*this);
    }

    void stop() noexcept override {
        heard_.reset();
        arrived_.reset();
        people_->removePart(*this);
        parts_->remove(*this);
        files_ = {};
        project_ = nullptr;
        forget();
    }

    // ---- The contract ----

    std::map<std::string, int> store(const std::string& village) const override {
        const auto found = stores_.find(village);
        return found == stores_.end() ? std::map<std::string, int>{} : found->second.has;
    }
    void add(const std::string& village, const std::string& item, int by) override {
        if (guest() || !files_.labor.there) return;
        if (Store* store = open(village)) put(*store, item, by);
    }
    std::string doing(const std::string& person) const override {
        const auto found = seen_.find(person);
        return found == seen_.end() ? "" : interface_->translate(found->second.title);
    }
    void openStore() override {
        const std::string village = villageHere();
        if (!files_.labor.there || village.empty()) return interface_->say(interface_->translate("There is no village here"));
        if (!guest()) (void)open(village);
        const auto about = people_->village(village);
        MenuData menu{.title = about && !about->of.name.empty() ? about->of.name : interface_->translate("The village"), .text = "", .choices = {}, .name = menuName};
        menu.tabs = {"Goods", "At work"};
        menu.again = 1;
        menu.refill = [this, village](MenuData& data) { fill(data, village); };
        interface_->open(std::move(menu));
    }

    // ---- In a talk ----

    std::optional<Answer> given(const Person&, const std::string&, const std::string&) override { return std::nullopt; }
    std::optional<Answer> asked(const Person&, const std::string&, const std::string&) override { return std::nullopt; }
    std::vector<std::string> greets(const Person&, const std::string&) override { return {}; }
    std::vector<Choice> choices(const Person&) override { return {}; }
    std::string about(const Person& person) override {
        const std::string now = doing(person.id);
        return now.empty() ? "" : interface_->translate("At work") + ": " + now;
    }

    // ---- As a part of the game ----

    std::vector<std::string> sections() const override { return {"labor", "task", "goods"}; }
    void load(const GameData& game) override {
        files_ = readLabor(game);
        goods_.clear();
        for (const auto& one : files_.goods) goods_[one.item] = one;
        // Whoever works does so by the files from before.
        for (auto& [id, worker] : workers_) finish(id, worker);
        workers_.clear();
        for (auto& [id, one] : stores_) one.around = one.next = {};
        wanted_.clear();
    }
    void check(const GameData& game) override {
        const auto item = [&](const std::string& name, const std::string& file, int line) {
            if (!gameplay_->knowsItem(name)) throw ProjectError(file, line, "There is no [item " + name + "]");
        };
        const auto block = [&](const std::string& name, const TaskKind& task) {
            const bool known = std::any_of(game.scenes.begin(), game.scenes.end(), [&](const auto& scene) { return scene.second.landscape && scene.second.landscape->kinds->find(name); });
            if (!known) throw ProjectError(task.file, task.line, "There is no [block " + name + "]");
        };
        for (const auto& name : files_.labor.meals) item(name, files_.labor.file, files_.labor.line);
        for (const auto& one : files_.goods) item(one.item, files_.labor.file, files_.labor.line);
        for (const auto& task : files_.tasks) {
            const auto wrong = [&](const std::string& what) { throw ProjectError(task.file, task.line, what); };
            for (const auto& job : task.jobs) {
                if (!people_->isJob(job)) wrong("There is no [job " + job + "]");
            }
            if (!task.holds.empty() && !holding_->knows(task.holds)) wrong("There is no [held " + task.holds + "]");
            for (const auto& [name, load] : task.crops) {
                block(name, task);
                if (!growing_->kinds().contains(name)) wrong("There is no [growing " + name + "], so this never gets ripe");
                if (growing_->kinds().at(name).structure) wrong("'" + name + "' becomes something big, which cannot grow on a field");
            }
            for (const auto& [name, load] : task.prey) {
                const bool known = std::any_of(game.scenes.begin(), game.scenes.end(), [&](const auto& scene) {
                    return std::any_of(scene.second.objects.begin(), scene.second.objects.end(), [&](const ObjectData& one) { return one.name == name; });
                });
                if (!known) wrong("There is no [object " + name + "]");
            }
            for (const auto& name : task.at) block(name, task);
            if (!task.pond.empty()) block(task.pond, task);
            for (const auto* list : {&task.crops, &task.prey}) {
                for (const auto& [name, load] : *list) {
                    for (const auto& one : load) item(one.item, task.file, task.line);
                }
            }
            for (const auto& load : task.gives) {
                for (const auto& one : load) item(one.item, task.file, task.line);
            }
            for (const auto& one : task.takes) item(one.item, task.file, task.line);
            for (const auto& line : {task.whenWorks, task.whenDone}) {
                try {
                    if (!line.empty()) commands_->check(line);
                } catch (const std::exception& problem) {
                    wrong(problem.what());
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

    void save(SaveData& to) const override {
        if (guest() || !files_.labor.there) return;
        to["labor"]["clock"] = textOf(std::round(clock_));
        for (const auto& [village, one] : stores_) {
            to["labor"][village] = textOf(std::round(one.last)) + ";" + textOf(std::round(one.arrived));
            // Also none of it, because a store that nobody knows yet begins with something.
            for (const auto& [item, count] : one.has) to["village store"][village + "/" + item] = std::to_string(count);
            // What somebody has in their hands is not lost.
            std::string fields;
            for (const auto& field : one.fields) fields += (fields.empty() ? "" : ";") + std::to_string(field.x) + " " + std::to_string(field.z) + " " + std::to_string(field.wide) + " " + field.crop;
            if (!fields.empty()) to["village fields"][village] = fields;
        }
        for (const auto& [id, worker] : workers_) {
            const std::string village = villageOf(id);
            for (const auto& [item, count] : worker.carries) {
                const auto store = stores_.find(village);
                if (store == stores_.end()) continue;
                to["village store"][village + "/" + item] = std::to_string(std::min(countOf(store->second, item) + count, std::max(mostOf(item), countOf(store->second, item))));
            }
        }
    }
    void restore(const SaveData& from) override {
        forget();
        const auto group = [&](const std::string& name) {
            const auto found = from.find(name);
            return found == from.end() ? std::map<std::string, std::string>{} : found->second;
        };
        for (const auto& [village, line] : group("labor")) {
            if (village == "clock") {
                clock_ = std::max(numberIn(line).value_or(0), 0.0);
                continue;
            }
            const auto parts = split(line, ';', 2);
            Store& one = stores_[village];
            one.last = numberIn(parts.front()).value_or(0);
            one.arrived = parts.size() > 1 ? numberIn(parts[1]).value_or(0) : 0;
        }
        for (const auto& [name, count] : group("village store")) {
            const auto parts = split(name, '/', 2);
            const auto store = stores_.find(parts.front());
            if (store != stores_.end() && parts.size() > 1 && gameplay_->knowsItem(parts[1])) store->second.has[parts[1]] = static_cast<int>(std::clamp(numberIn(count).value_or(0), 0.0, 1e6));
        }
        for (const auto& [village, line] : group("village fields")) {
            const auto store = stores_.find(village);
            if (store == stores_.end()) continue;
            for (const auto& one : split(line, ';')) {
                const auto parts = split(one, ' ', 4);
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wmaybe-uninitialized" // GCC 13 thinks a checked optional is unset
                const auto x = numberIn(parts.front()), z = parts.size() > 1 ? numberIn(parts[1]) : std::nullopt, wide = parts.size() > 2 ? numberIn(parts[2]) : std::nullopt;
                if (!x || !z || !wide || parts.size() < 4 || std::abs(x.value()) > 1e6 || std::abs(z.value()) > 1e6 || wide.value() < 1 || wide.value() > 9) continue;
                store->second.fields.push_back({static_cast<int>(x.value()), static_cast<int>(z.value()), static_cast<int>(wide.value()), parts[3]});
#pragma GCC diagnostic pop
            }
        }
    }

    void tick(double seconds) override {
        if (!files_.labor.there || !project_ || scene_.empty() || !blocks_->find(scene_) || project_->paused()) return;
        showAll(seconds);
        if (guest()) return;
        clock_ += seconds;
        if ((untilStep_ += seconds) < stepsEvery) return;
        const double step = std::exchange(untilStep_, 0.0);
        std::map<std::string, std::pair<ObjectId, Person>> here;
        for (const auto& [object, person] : people_->here()) here[person.id] = {object, person};
        // Whoever went away brought home what they had.
        for (auto one = workers_.begin(); one != workers_.end();) {
            if (here.contains(one->first)) ++one;
            else {
                finish(one->first, one->second);
                one = workers_.erase(one);
            }
        }
        std::set<std::string> villages;
        for (const auto& [id, one] : here) villages.insert(villageOf(id));
        for (const auto& id : villages) {
            Store* store = open(id);
            if (!store) continue;
            arrivals(*store);
            lookAround(*store);
            store->last = clock_;
        }
        for (const auto& [id, one] : here) {
            Store* store = open(villageOf(id));
            if (!store || !world_->findScene(scene_)->has(one.first)) continue;
            Worker& worker = workers_[id];
            if (worker.untilMeal < 0) worker.untilMeal = files_.labor.eatsEvery * roll();
            worker.untilMeal = std::max(worker.untilMeal - step, 0.0);
            if (!people_->isFree(id)) {
                if (worker.stage != Stage::rest) finish(id, worker);
                worker.left = std::max(worker.left, 2.0);
                continue;
            }
            goOn(*store, worker, one.second, one.first, step);
        }
        tellStores(step);
    }

private:
    struct Field { // of a village, with one crop. The lowest corner
        int x = 0, z = 0, wide = 4;
        std::string crop;
    };
    struct Water { // where somebody can stand to fish
        BlockPlace feet, water;
    };
    struct Around { // what there is to work with around a village
        bool done = false;
        double when = 0; // it was done
        int next = 0; // of the places to look at
        std::vector<Water> waters;
        std::map<std::string, std::vector<BlockPlace>> blocks; // by the name of a block, the free place next to it
        std::map<std::string, std::vector<std::pair<std::string, BlockPlace>>> inside; // by the name of a task, its blocks in the houses
    };
    struct Store {
        std::string id;
        BlockPlace middle;
        bool ready = false;              // its middle is known, and it has what it begins with
        std::map<std::string, int> has;
        std::set<std::string> changed;   // since guests heard of it
        std::vector<Field> fields;
        double last = -1, arrived = 0;   // the time when somebody was there, and when goods arrived
        std::map<std::string, double> owed; // parts of goods that arrive
        Around around, next;             // and what is found on another look, because players change things
    };
    enum class Stage { rest, go, work, chase, bring, eat };
    struct Worker {
        Stage stage = Stage::rest;
        const TaskKind* task = nullptr;
        double left = 3, patience = 0, untilNoise = 0, untilMeal = -1;
        std::vector<Vec3> stops;              // where they go, one after the other
        std::vector<BlockPlace> blocks;       // what is there, for the same ones, or empty
        std::size_t stop = 0;
        bool inside = false, outThere = false; // in a house, or somewhere outside of the village
        std::string prey;                      // the name of its object
        double hits = 0;
        std::string meal;
        std::map<std::string, int> carries;
    };
    // What everybody can see of somebody at work.
    struct Seen {
        std::string title, holds;
        bool swings = false;
        std::optional<Vec3> line; // where the float is
        bool operator==(const Seen&) const = default;
    };

    [[nodiscard]] bool guest() const { return network_->role() == NetworkRole::guest; }
    [[nodiscard]] static std::string villageOf(const std::string& person) { return person.substr(0, person.rfind(' ')); }
    double roll() { return std::uniform_real_distribution<double>(0, 1)(random_); }
    std::size_t below(std::size_t count) { return std::uniform_int_distribution<std::size_t>(0, count - 1)(random_); }

    void forget() {
        for (const auto& [id, one] : seen_) {
            if (one.line) fishing_->showLine(objectOf(id), std::nullopt);
        }
        stores_.clear();
        workers_.clear();
        seen_.clear();
        shown_.clear();
        wanted_.clear();
        clock_ = untilStep_ = untilTold_ = hereUntil_ = 0;
        here_.clear();
    }

    // ---- Stores ----

    [[nodiscard]] static int countOf(const Store& store, const std::string& item) {
        const auto found = store.has.find(item);
        return found == store.has.end() ? 0 : found->second;
    }
    [[nodiscard]] int mostOf(const std::string& item) const {
        const auto kind = goods_.find(item);
        return kind == goods_.end() || kind->second.most <= 0 ? files_.labor.keeps : kind->second.most;
    }
    void put(Store& store, const std::string& item, int by) {
        int& now = store.has[item];
        const int before = now;
        now = std::clamp(now + by, 0, std::max(now, mostOf(item)));
        if (now != before) store.changed.insert(item);
    }
    void put(Store& store, const std::map<std::string, int>& all) {
        for (const auto& [item, count] : all) put(store, item, count);
    }
    void trade(const std::string& village, const std::string& item, int by) {
        Store* store = open(village);
        if (!store) return;
        put(*store, item, by);
        if (by < 0) earn(*store, item, -by);
    }
    void earn(const Store& store, const std::string& item, int count) {
        const auto kind = goods_.find(item);
        if (kind != goods_.end() && kind->second.worth > 0) towns_->earn(store.id, kind->second.worth * count);
    }
    [[nodiscard]] Amount amountIn(const std::string& text) const {
        const auto [first, rest] = firstWord(text);
        const auto count = numberIn(first);
        const Amount made = count && !rest.empty() ? Amount{rest, static_cast<int>(std::clamp(*count, 1.0, 1e6))} : Amount{text, 1};
        if (!gameplay_->items().contains(made.item)) throw CommandError("There is no [item " + made.item + "]");
        return made;
    }

    // The village where the player of this computer is, or empty. Shops ask for it once for each of their goods.
    [[nodiscard]] std::string villageHere() {
        const Scene* scene = project_ ? world_->findScene(scene_) : nullptr;
        if (!scene || !scene->has(project_->player())) return "";
        const Vec3 at = scene->placement(project_->player()).position;
        const auto now = std::chrono::steady_clock::now();
        if (across(at, hereAt_) < 1 && hereUntil_ > 0 && now - hereSince_ < std::chrono::milliseconds(500)) return here_;
        hereAt_ = at;
        hereUntil_ = 1;
        hereSince_ = now;
        const auto village = people_->villageAt(at, files_.labor.reach + edge);
        return here_ = village ? village->id : "";
    }

    // Null when nobody knows this village.
    Store* open(const std::string& id) {
        Store& store = stores_[id];
        if (store.ready) return &store;
        const auto village = people_->village(id);
        if (!village) {
            if (store.last < 0) stores_.erase(id);
            return nullptr;
        }
        store.id = id;
        store.middle = village->of.middle;
        store.ready = true;
        if (store.last < 0) { // for the first time
            store.last = store.arrived = clock_;
            for (const auto& [item, kind] : goods_) {
                if (kind.starts > 0) put(store, item, kind.starts);
            }
        } else if (clock_ - store.last > awayFrom) {
            catchUp(store, *village, std::min(clock_ - store.last, mostAway));
        }
        return &store;
    }
    void arrivals(Store& store) {
        const double days = (clock_ - store.arrived) / files_.labor.day;
        if (days < 0.02) return;
        store.arrived = clock_;
        for (const auto& [item, kind] : goods_) {
            if (kind.arrives <= 0) continue;
            double& owed = store.owed[item];
            owed += kind.arrives * std::min(days, 5.0);
            const int whole = static_cast<int>(owed);
            owed -= whole;
            if (whole > 0) put(store, item, whole);
        }
    }

    // What they did while no player was near, without anybody walking anywhere.
    void catchUp(Store& store, const Village& village, double seconds) {
        std::vector<std::pair<const Person*, int>> rounds;
        int most = 0;
        for (const auto& one : village.people) {
            const auto all = tasksOf(one);
            if (all.empty()) continue;
            const TaskKind& usual = *all.front();
            const int times = std::min(static_cast<int>(seconds * awake / (usual.seconds * usual.times + betweenTasks + files_.labor.rests)), 60);
            rounds.push_back({&one, times});
            most = std::max(most, times);
        }
        const double meals = seconds * awake / files_.labor.eatsEvery * static_cast<double>(village.people.size());
        double eaten = 0;
        for (int round = 0; round < most; ++round) {
            for (const auto& [person, times] : rounds) {
                const TaskKind* task = round < times ? choose(store, *person) : nullptr;
                if (!task) continue;
                std::map<std::string, int> made;
                if (task->work == Work::make) {
                    for (const auto& one : task->takes) (void)take(store, one);
                }
                for (int i = 0; i < task->times; ++i) {
                    if (task->work == Work::grow) more(made, task->crops[cropFor(store, *task)].second);
                    else if (task->work == Work::hunt && task->gives.empty()) more(made, task->prey[below(task->prey.size())].second);
                    else if (task->work == Work::trade) travel(store, made);
                    else if (!task->gives.empty()) more(made, task->gives[below(task->gives.size())]);
                }
                // A field only gives something once it is ripe again.
                if (task->work == Work::grow) {
                    for (auto& [item, count] : made) count = std::max(count / 2, 1);
                }
                put(store, made);
            }
            for (; eaten < meals * (round + 1) / most; ++eaten) {
                if (const std::string meal = mealIn(store); !meal.empty()) eat(store, meal);
            }
        }
    }

    // ---- What there is around a village ----

    // The free place on the ground, or nothing where a wall, a fluid or something else is.
    [[nodiscard]] static std::optional<BlockPlace> standing(const BlockGrid& grid, int x, int z) {
        const BlockPlace at{x, grid.landscape().surface(x, z), z};
        const BlockId below = grid.at({x, at.y - 1, z});
        if (below == air || !grid.kinds().kind(below).solid) return std::nullopt;
        for (int up = 0; up < 2; ++up) {
            const BlockId there = grid.at({x, at.y + up, z});
            if (grid.panelsAt({x, at.y + up, z}) != Panels{}) return std::nullopt;
            if (there != air && (grid.kinds().kind(there).solid || !grid.kinds().kind(there).fluid.empty())) return std::nullopt;
        }
        return at;
    }
    [[nodiscard]] static std::optional<BlockPlace> beside(const BlockGrid& grid, int x, int z, int y) {
        for (const auto& [dx, dz] : {std::pair{1, 0}, {-1, 0}, {0, 1}, {0, -1}, {1, 1}, {-1, 1}, {1, -1}, {-1, -1}}) {
            const auto feet = standing(grid, x + dx, z + dz);
            if (feet && std::abs(feet->y - y) <= 1) return feet;
        }
        return std::nullopt;
    }
    void lookAround(Store& store) {
        if (store.around.done && clock_ - store.around.when < looksAgain) return;
        Around& all = store.around.done ? store.next : store.around;
        const BlockGrid& grid = *blocks_->find(scene_);
        if (wanted_.empty()) {
            wanted_.push_back(air);
            for (const auto& task : files_.tasks) {
                if (task.work != Work::gather) continue;
                for (const auto& name : task.at) {
                    if (const auto id = grid.kinds().find(name)) {
                        wanted_.push_back(*id);
                        if (const BlockId grown = grid.kinds().asGrown(*id); grown != *id) wanted_.push_back(grown);
                    }
                }
            }
            std::sort(wanted_.begin(), wanted_.end());
        }
        if (all.next == 0) {
            const auto village = people_->village(store.id);
            for (const auto& task : files_.tasks) {
                if (!village || task.work != Work::make || task.at.empty()) continue;
                auto places = building_->furniture(scene_, village->of, task.at);
                std::erase_if(places, [&](const auto& one) {
                    const int up = one.second.y - grid.landscape().surface(one.second.x, one.second.z);
                    return up < -belowHouses || up > aboveHouses;
                });
                all.inside[task.name] = std::move(places);
            }
        }
        const int reach = static_cast<int>(files_.labor.reach) / looksApart, wide = 2 * reach + 1;
        const auto begun = std::chrono::steady_clock::now();
        do {
            if (all.next >= wide * wide) {
                all.done = true;
                all.when = clock_;
                if (&all == &store.next) store.around = std::exchange(store.next, {});
                return;
            }
            // Next to each other, because a part of the world is only made once.
            const int number = all.next++;
            lookAt(all, grid, store.middle.x + (number / wide - reach) * looksApart, store.middle.z + (number % wide - reach) * looksApart);
        } while (std::chrono::duration<double>(std::chrono::steady_clock::now() - begun).count() < looksFor);
    }
    void lookAt(Around& all, const BlockGrid& grid, int x, int z) {
        const int top = grid.landscape().top(x, z);
        for (int y = top - 1; y <= top + 2; ++y) {
            const BlockId id = grid.at({x, y, z});
            if (id == air) continue;
            const BlockKind& kind = grid.kinds().kind(id);
            if (!kind.fluid.empty() && y <= top) {
                if (all.waters.size() < mostPlaces && grid.at({x, y + 1, z}) == air) addWater(all, grid, {x, y, z}, id);
                return;
            }
            if (!std::binary_search(wanted_.begin(), wanted_.end(), id)) continue;
            auto& places = all.blocks[kind.name];
            // Ground is something to stand on, and all else something to stand beside.
            const auto feet = y < top ? standing(grid, x, z) : beside(grid, x, z, y);
            if (!feet) continue;
            if (places.size() < mostPlaces) places.push_back(*feet);
            else places[below(places.size())] = *feet;
            return;
        }
    }
    void addWater(Around& all, const BlockGrid& grid, const BlockPlace& water, BlockId id) {
        const std::string& fluid = grid.kinds().kind(id).fluid;
        const auto same = [&](int x, int z) {
            const BlockId there = grid.at({x, water.y, z});
            return there != air && grid.kinds().kind(there).fluid == fluid;
        };
        int many = 0;
        for (int dx = -1; dx <= 1; ++dx) {
            for (int dz = -1; dz <= 1; ++dz) many += same(water.x + dx, water.z + dz);
        }
        if (many < 4) return;
        for (int far = 1; far <= 5; ++far) {
            for (const auto& [dx, dz] : {std::pair{1, 0}, {-1, 0}, {0, 1}, {0, -1}}) {
                const auto feet = standing(grid, water.x + dx * far, water.z + dz * far);
                if (!feet || feet->y - water.y < 0 || feet->y - water.y > 3) continue;
                all.waters.push_back({*feet, water});
                return;
            }
        }
    }
    // For villages without water. On ground that is as the world made it, under the open sky, where it is even enough.
    void digPond(Store& store, const TaskKind& task) {
        const BlockGrid& grid = *blocks_->find(scene_);
        const auto water = grid.kinds().find(task.pond);
        if (!water || grid.flat()) return;
        const int reach = static_cast<int>(files_.labor.reach), rim = pondWide + 1;
        for (int i = 0; i < 24; ++i) {
            const double angle = roll() * 6.28318, far = 12 + std::max(reach - 16, 0) * roll();
            const int x = store.middle.x + static_cast<int>(std::cos(angle) * far), z = store.middle.z + static_cast<int>(std::sin(angle) * far);
            if (!isFree(store, x - rim, z - rim, 2 * rim + 1)) continue;
            const int top = grid.landscape().surface(x, z);
            if (building_->isBuilt(scene_, {x, top, z}, rim)) continue;
            bool good = true;
            for (int dx = -rim; dx <= rim && good; ++dx) {
                for (int dz = -rim; dz <= rim && good; ++dz) {
                    int height = 0;
                    good = untouched(grid, x + dx, z + dz, height) && height >= top && height <= top + 1;
                    for (int deep = 2; deep <= 4 && good; ++deep) {
                        const BlockId below = grid.at({x + dx, top - deep, z + dz});
                        good = below != air && grid.kinds().kind(below).solid;
                    }
                }
            }
            if (!good) continue;
            for (int dx = -pondWide; dx <= pondWide; ++dx) {
                for (int dz = -pondWide; dz <= pondWide; ++dz) {
                    if (std::abs(dx) == pondWide && std::abs(dz) == pondWide) continue;
                    const bool deep = std::abs(dx) < pondWide && std::abs(dz) < pondWide;
                    for (int up = 1; up >= 0; --up) {
                        if (grid.at({x + dx, top + up, z + dz}) != air) blocks_->setBlock(scene_, {x + dx, top + up, z + dz}, air);
                    }
                    for (int down = 1; down <= (deep ? 2 : 1); ++down) blocks_->setBlock(scene_, {x + dx, top - down, z + dz}, *water);
                }
            }
            for (const auto& [dx, dz] : {std::pair{pondWide, 0}, {-pondWide, 0}, {0, pondWide}, {0, -pondWide}}) addWater(store.around, grid, {x + dx, top - 1, z + dz}, *water);
            return;
        }
    }
    // Somewhere outside of the village.
    [[nodiscard]] std::optional<Vec3> outThere(const Store& store) {
        const BlockGrid& grid = *blocks_->find(scene_);
        for (int i = 0; i < 12; ++i) {
            const double angle = roll() * 6.28318, far = files_.labor.reach * (farGoes + (1 - farGoes) * roll());
            const auto feet = standing(grid, store.middle.x + static_cast<int>(std::lround(std::cos(angle) * far)), grid.flat() ? 0 : store.middle.z + static_cast<int>(std::lround(std::sin(angle) * far)));
            if (feet) return middleOf(*feet);
        }
        return std::nullopt;
    }

    // ---- Fields ----

    // Whether this crop could grow there.
    [[nodiscard]] bool canPlant(const BlockGrid& grid, const std::string& crop, int x, int z, int& height) const {
        if (!untouched(grid, x, z, height)) return false;
        return growing_->groundFor(crop, grid.kinds().kind(grid.at({x, height - 1, z})).name) != Growing::Ground::bad;
    }
    // Ground that is as the world made it, under the open sky.
    [[nodiscard]] static bool untouched(const BlockGrid& grid, int x, int z, int& top) {
        top = grid.landscape().surface(x, z);
        const BlockPlace ground{x, top - 1, z}, at{x, top, z};
        const BlockId below = grid.at(ground);
        if (below == air || !grid.kinds().kind(below).solid || grid.changes().contains(ground) || grid.changes().contains(at)) return false;
        for (int up = 0; up < openSky; ++up) {
            const BlockId there = grid.at({x, top + up, z});
            if (there == air) continue;
            // Grass and flowers make room.
            const BlockKind& kind = grid.kinds().kind(there);
            if (up > 0 || kind.solid || !kind.fluid.empty()) return false;
        }
        return true;
    }
    [[nodiscard]] std::size_t cropFor(const Store& store, const TaskKind& task) {
        std::size_t best = 0;
        double least = 1e9;
        for (std::size_t i = 0; i < task.crops.size(); ++i) {
            const std::string& item = task.crops[i].second.front().item;
            const auto fields = std::count_if(store.fields.begin(), store.fields.end(), [&, name = task.crops[i].first](const Field& one) { return one.crop == name; });
            const double full = static_cast<double>(countOf(store, item)) / mostOf(item) + 0.5 * static_cast<double>(fields) + 0.4 * roll();
            if (full >= least) continue;
            least = full;
            best = i;
        }
        return best;
    }
    [[nodiscard]] bool isFree(const Store& store, int x, int z, int wide) const {
        return std::none_of(store.fields.begin(), store.fields.end(), [&](const Field& one) {
            return x < one.x + one.wide + fieldsApart && one.x < x + wide + fieldsApart && z < one.z + one.wide + fieldsApart && one.z < z + wide + fieldsApart;
        });
    }
    bool newField(Store& store, const TaskKind& task) {
        const BlockGrid& grid = *blocks_->find(scene_);
        const std::string& crop = task.crops[cropFor(store, task)].first;
        const int reach = static_cast<int>(files_.labor.reach);
        for (int i = 0; i < 24; ++i) {
            // The first ones are close to the houses.
            const double angle = roll() * 6.28318, far = 8 + (reach - 8) * roll() * (0.4 + 0.6 * i / 24);
            const int x = store.middle.x + static_cast<int>(std::cos(angle) * far), z = grid.flat() ? 0 : store.middle.z + static_cast<int>(std::sin(angle) * far);
            if (!isFree(store, x, z, task.plot)) continue;
            int first = 0;
            bool good = canPlant(grid, crop, x, z, first);
            for (int dx = 0; dx < task.plot && good; ++dx) {
                for (int dz = 0; dz < (grid.flat() ? 1 : task.plot) && good; ++dz) {
                    int height = 0;
                    good = canPlant(grid, crop, x + dx, z + dz, height) && std::abs(height - first) <= 1;
                }
            }
            if (!good) continue;
            store.fields.push_back({x, z, task.plot, crop});
            return true;
        }
        return false;
    }
    enum class Plant { none, empty, growing, ripe };
    // What there is to do at one place of a field.
    [[nodiscard]] Plant plantAt(const Field& field, const BlockPlace& at) const {
        const BlockGrid& grid = *blocks_->find(scene_);
        const auto kind = growing_->kinds().find(field.crop);
        if (kind == growing_->kinds().end()) return Plant::none;
        const BlockId there = grid.at(at), below = grid.at({at.x, at.y - 1, at.z});
        const std::string name = there == air ? "" : grid.kinds().kind(there).name;
        if (name == kind->second.becomes) return Plant::ripe;
        if (name == field.crop) return Plant::growing;
        if (below == air || growing_->groundFor(field.crop, grid.kinds().kind(below).name) == Growing::Ground::bad) return Plant::none;
        // Something else is only cleared away when the world put it there.
        return there == air || (!grid.changes().contains(at) && !grid.kinds().kind(there).solid && grid.kinds().kind(there).fluid.empty()) ? Plant::empty : Plant::none;
    }
    [[nodiscard]] const Field* fieldAt(const Store& store, const BlockPlace& at) const {
        const auto found = std::find_if(store.fields.begin(), store.fields.end(), [&](const Field& one) { return at.x >= one.x && at.x < one.x + one.wide && at.z >= one.z && at.z < one.z + one.wide; });
        return found == store.fields.end() ? nullptr : &*found;
    }
    // The places of the field with the most to do that nobody else is at.
    bool toField(Store& store, Worker& worker, const TaskKind& task) {
        const BlockGrid& grid = *blocks_->find(scene_);
        const auto mine = [&](const Field& field) { return std::any_of(task.crops.begin(), task.crops.end(), [&](const auto& one) { return one.first == field.crop; }); };
        std::vector<BlockPlace> best, growing;
        const auto look = [&] {
            for (const auto& field : store.fields) {
                if (!mine(field)) continue;
                const bool taken = std::any_of(workers_.begin(), workers_.end(), [&](const auto& one) {
                    return &one.second != &worker && one.second.task && one.second.task->work == Work::grow && !one.second.blocks.empty() && fieldAt(store, one.second.blocks.front()) == &field;
                });
                if (taken) continue;
                std::vector<BlockPlace> now;
                for (int dx = 0; dx < field.wide; ++dx) {
                    for (int i = 0; i < (grid.flat() ? 1 : field.wide); ++i) {
                        // There and back again, so that nobody runs across it all the time.
                        const int dz = dx % 2 == 0 || grid.flat() ? i : field.wide - 1 - i;
                        const BlockPlace at{field.x + dx, grid.landscape().surface(field.x + dx, field.z + dz), field.z + dz};
                        const Plant plant = plantAt(field, at);
                        if (plant == Plant::ripe || plant == Plant::empty) now.push_back(at);
                        else if (plant == Plant::growing) growing.push_back(at);
                    }
                }
                if (now.size() > best.size()) best = now;
            }
        };
        look();
        if (best.empty()) {
            const auto village = people_->village(store.id);
            const auto fields = std::count_if(store.fields.begin(), store.fields.end(), mine);
            const auto who = !village ? 0 : std::max<std::ptrdiff_t>(1, std::count_if(village->people.begin(), village->people.end(), [&](const Person& one) { return does(one, task); }));
            if (fields < who + 1 && newField(store, task)) look();
        }
        if (best.empty() && !growing.empty()) best = {growing[below(growing.size())]}; // to look after it
        if (best.size() > static_cast<std::size_t>(task.times)) best.resize(static_cast<std::size_t>(task.times));
        for (const auto& at : best) {
            worker.blocks.push_back(at);
            worker.stops.push_back(middleOf(at));
        }
        return !best.empty();
    }
    // The ground comes first, and what grows there after that. True when they are not done at this place.
    bool farm(const Store& store, Worker& worker, const BlockPlace& at) {
        const Field* field = fieldAt(store, at);
        const BlockGrid& grid = *blocks_->find(scene_);
        const auto seedling = field ? grid.kinds().find(field->crop) : std::nullopt;
        if (!seedling) return false;
        const Plant plant = plantAt(*field, at);
        const BlockPlace ground{at.x, at.y - 1, at.z};
        const std::string below = grid.at(ground) == air ? "" : grid.kinds().kind(grid.at(ground)).name;
        if (plant == Plant::empty && growing_->groundFor(field->crop, below) == Growing::Ground::needsTilling) {
            if (grid.at(at) != air) blocks_->setBlock(scene_, at, air);
            blocks_->setBlock(scene_, ground, *grid.kinds().find(growing_->tilled(below)));
            return true;
        }
        if (plant == Plant::growing) (void)growing_->hurry(at, 0, hurries);
        if (plant == Plant::ripe) {
            const auto crop = std::find_if(worker.task->crops.begin(), worker.task->crops.end(), [&](const auto& one) { return one.first == field->crop; });
            if (crop != worker.task->crops.end()) more(worker.carries, crop->second);
        }
        if (plant == Plant::ripe || plant == Plant::empty) blocks_->setBlock(scene_, at, *seedling);
        return false;
    }

    // ---- Choosing what to do ----

    static bool does(const Person& person, const TaskKind& task) { return !person.job.empty() && std::find(task.jobs.begin(), task.jobs.end(), person.job) != task.jobs.end(); }
    [[nodiscard]] std::vector<const TaskKind*> tasksOf(const Person& person) const {
        std::vector<const TaskKind*> all;
        std::optional<Village> village;
        for (const auto& task : files_.tasks) {
            if (does(person, task)) all.push_back(&task);
            else if (task.helped && person.age >= 18 && !people_->fights(person.id)) {
                if (!village) village = people_->village(villageOf(person.id));
                if (village && std::none_of(village->people.begin(), village->people.end(), [&](const Person& one) { return does(one, task); })) all.push_back(&task);
            }
        }
        return all;
    }
    [[nodiscard]] bool isOne(const std::string& item, const std::string& name) const {
        if (item == name) return true;
        const auto kind = gameplay_->items().find(item);
        return kind != gameplay_->items().end() && std::find(kind->second.counts.begin(), kind->second.counts.end(), name) != kind->second.counts.end();
    }
    [[nodiscard]] int countLike(const Store& store, const std::string& name) const {
        int all = 0;
        for (const auto& [item, count] : store.has) all += isOne(item, name) ? count : 0;
        return all;
    }
    // Of what there is the most of first. False when there is not enough.
    bool take(Store& store, const Amount& what) {
        if (countLike(store, what.item) < what.count) return false;
        for (int i = 0; i < what.count; ++i) {
            const std::string* best = nullptr;
            int most = 0;
            for (const auto& [item, count] : store.has) {
                if (count <= most || !isOne(item, what.item)) continue;
                best = &item;
                most = count;
            }
            if (best) put(store, std::string(*best), -1);
        }
        return true;
    }
    static void more(std::map<std::string, int>& all, const Load& load) {
        for (const auto& one : load) all[one.item] += one.count;
    }
    // How much a village has of what a task gives, from 0 to 1.
    [[nodiscard]] double fullness(const Store& store, const TaskKind& task) const {
        double least = 1;
        const auto look = [&](const Load& load) {
            for (const auto& one : load) least = std::min(least, static_cast<double>(countOf(store, one.item)) / mostOf(one.item));
        };
        for (const auto& [name, load] : task.crops) look(load);
        for (const auto& [name, load] : task.prey) look(load);
        for (const auto& load : task.gives) look(load);
        return task.work == Work::fish || task.work == Work::trade ? 0.4 : least;
    }
    const TaskKind* choose(const Store& store, const Person& person) {
        std::vector<const TaskKind*> all;
        std::vector<double> shares;
        std::vector<bool> own;
        double mine = 0, help = 0;
        for (const TaskKind* task : tasksOf(person)) {
            if (std::any_of(task->takes.begin(), task->takes.end(), [&](const Amount& one) { return countLike(store, one.item) < one.count; })) continue;
            const double full = fullness(store, *task);
            if (full >= 1 || task->share <= 0) continue;
            all.push_back(task);
            shares.push_back(task->share * (1.2 - full));
            own.push_back(does(person, *task));
            (own.back() ? mine : help) += shares.back();
        }
        // Their own job comes first, however much there is to help with.
        if (mine > 0 && help > mine * sharesHelp) {
            for (std::size_t i = 0; i < all.size(); ++i) shares[i] *= own[i] ? 1 : mine * sharesHelp / help;
        }
        return all.empty() ? nullptr : all[static_cast<std::size_t>(std::discrete_distribution<int>(shares.begin(), shares.end())(random_))];
    }
    bool begin(Store& store, Worker& worker, const Person& person, const Vec3& at) {
        const TaskKind* task = choose(store, person);
        if (!task) return false;
        Worker next;
        next.untilMeal = worker.untilMeal;
        next.task = task;
        bool can = false;
        if (task->work == Work::grow) can = toField(store, worker = next, *task);
        else {
            if (task->work == Work::fish) {
                if (store.around.waters.empty() && !task->pond.empty()) digPond(store, *task);
                std::vector<Water> good;
                for (const auto& one : store.around.waters) {
                    const bool taken = std::any_of(workers_.begin(), workers_.end(), [&](const auto& other) { return !other.second.blocks.empty() && other.second.blocks.front() == one.water; });
                    if (!taken) good.push_back(one);
                }
                if (!good.empty()) {
                    const Water& one = good[below(good.size())];
                    for (int i = 0; i < task->times; ++i) {
                        next.stops.push_back(middleOf(one.feet));
                        next.blocks.push_back(one.water);
                    }
                    can = true;
                }
            } else if (task->work == Work::make) {
                const auto found = store.around.inside.find(task->name);
                BlockPlace block = person.home;
                if (found != store.around.inside.end() && !found->second.empty()) block = found->second[below(found->second.size())].second;
                next.inside = true;
                next.stops.assign(static_cast<std::size_t>(task->times), middleOf(block));
                next.blocks.assign(static_cast<std::size_t>(task->times), block);
                can = true;
                for (const auto& one : task->takes) can = can && take(store, one);
            } else if (task->work == Work::gather && !task->at.empty()) {
                std::vector<BlockPlace> places;
                for (const auto& name : task->at) {
                    if (const auto found = store.around.blocks.find(name); found != store.around.blocks.end()) places.insert(places.end(), found->second.begin(), found->second.end());
                }
                if (!places.empty()) {
                    next.stops.assign(static_cast<std::size_t>(task->times), middleOf(places[below(places.size())]));
                    can = true;
                }
            }
            // What nobody saw nearby, they look for outside of the village.
            if (!can && task->work != Work::fish && task->work != Work::make) {
                if (const auto place = outThere(store)) {
                    next.stops.assign(static_cast<std::size_t>(task->times), *place);
                    next.outThere = can = true;
                }
            }
            worker = std::move(next);
        }
        if (!can) {
            worker.task = nullptr;
            worker.stops.clear();
            worker.blocks.clear();
            return false;
        }
        go(person.id, worker, at);
        see(person.id, {.title = task->title, .holds = task->holds});
        return true;
    }

    // ---- Doing it ----

    [[nodiscard]] static double timeFor(const Vec3& from, const Vec3& to) { return waits + 1.6 * across(from, to) / walks; }
    void go(const std::string& id, Worker& worker, const Vec3& at) {
        worker.stage = Stage::go;
        const Vec3& to = worker.stops[worker.stop];
        worker.patience = timeFor(at, to);
        people_->setTrip(id, Trip{.goal = to, .beside = worker.inside ? std::optional(worker.blocks[worker.stop]) : std::nullopt});
    }
    void rest(const std::string& id, Worker& worker, double seconds) {
        const double meal = worker.untilMeal;
        worker = {};
        worker.untilMeal = meal;
        worker.left = seconds;
        people_->setTrip(id, std::nullopt);
        see(id, {});
    }
    // They stop, whatever they do. What they have is brought home.
    void finish(const std::string& id, Worker& worker) {
        if (const auto store = stores_.find(villageOf(id)); store != stores_.end()) put(store->second, worker.carries);
        rest(id, worker, files_.labor.rests * roll());
    }
    void run(const std::string& line, ObjectId object, const Vec3& at) {
        if (!line.empty()) (void)commands_->run(std::string(line), {scene_, project_->player(), object, at});
    }

    void goOn(Store& store, Worker& worker, const Person& person, ObjectId object, double seconds) {
        const std::string& id = person.id;
        const Vec3 at = world_->findScene(scene_)->placement(object).position;
        worker.left -= seconds;
        worker.patience -= seconds;
        switch (worker.stage) {
        case Stage::rest:
            if (worker.left > 0) return;
            if (worker.untilMeal <= 0 && person.age >= 3 && !files_.labor.meals.empty()) return toMeal(store, worker, person, at);
            if (person.age < 18 || !store.around.done || !begin(store, worker, person, at)) worker.left = files_.labor.rests * (0.5 + roll());
            return;
        case Stage::go: {
            const double far = across(at, worker.stops[worker.stop]);
            if (worker.task->work == Work::hunt && lookForPrey(worker, id, at)) return;
            // Those who are in a house by now cannot be seen, so nobody knows how close they are.
            const bool there = far <= (worker.task->work == Work::fish ? nearWater : near) || (worker.inside && far < 5);
            if (!there && worker.patience > 0) return;
            if (!there && !worker.outThere && !worker.inside && far > goodEnough) {
                if (worker.carries.empty()) return rest(id, worker, 4);
                return bring(store, worker, id, at);
            }
            return work(worker, person, at);
        }
        case Stage::work: {
            if (worker.task->work == Work::hunt && lookForPrey(worker, id, at)) return;
            // Hunters only wait here. What they do to an animal comes with each hit.
            if (worker.task->work != Work::hunt && (worker.untilNoise -= seconds) <= 0 && !worker.task->whenWorks.empty()) {
                worker.untilNoise = worksEvery;
                run(worker.task->whenWorks, object, worker.blocks.empty() ? at : middleOf(worker.blocks[worker.stop]));
            }
            if (worker.left > 0) return;
            if (!done(store, worker, object, at)) {
                worker.left = worker.task->seconds;
                return;
            }
            if (worker.inside && worker.stop + 1 >= worker.stops.size() && roll() >= carriesMade) return finish(id, worker);
            if (++worker.stop >= worker.stops.size()) return worker.carries.empty() ? rest(id, worker, files_.labor.rests * (0.5 + roll())) : bring(store, worker, id, at);
            if (across(worker.stops[worker.stop], worker.stops[worker.stop - 1]) < 0.5) return work(worker, person, at);
            see(id, {.title = worker.task->title, .holds = worker.task->holds});
            return go(id, worker, at);
        }
        case Stage::chase: return chase(store, worker, id, object, at, seconds);
        case Stage::bring:
            if (worker.patience > 0 && across(at, middleOf(store.middle)) > nearMiddle) return;
            return finish(id, worker);
        case Stage::eat:
            if (worker.stop == 0) { // on the way
                if (worker.patience > 0 && across(at, middleOf(store.middle)) > nearMiddle) return;
                worker.stop = 1;
                worker.left = eatsFor;
                people_->setTrip(id, Trip{.goal = at, .speed = 0});
                return;
            }
            if (worker.left > 0) return;
            // Somebody else can have been faster.
            if (const std::string meal = countOf(store, worker.meal) > 0 ? worker.meal : mealIn(store); !meal.empty()) {
                eat(store, meal);
                people_->cheerOne(id, files_.labor.fed);
            }
            worker.untilMeal = files_.labor.eatsEvery * (0.8 + 0.4 * roll());
            return rest(id, worker, files_.labor.rests * roll());
        }
    }
    void work(Worker& worker, const Person& person, const Vec3& at) {
        const TaskKind& task = *worker.task;
        worker.stage = Stage::work;
        worker.left = task.seconds * (task.work == Work::fish ? 0.6 + 0.8 * roll() : 1);
        worker.untilNoise = 0.4;
        Seen seen{.title = task.title, .holds = task.holds, .swings = task.swings};
        if (worker.inside) {
            see(person.id, seen);
            return;
        }
        people_->setTrip(person.id, Trip{.goal = at, .speed = 0});
        if (task.work == Work::fish) {
            const BlockPlace& water = worker.blocks[worker.stop];
            seen.line = Vec3{static_cast<double>(water.x), water.y + 0.95, static_cast<double>(water.z)};
        }
        see(person.id, seen);
    }
    // False when there is more to do at the same place.
    bool done(Store& store, Worker& worker, ObjectId object, const Vec3& at) {
        const TaskKind& task = *worker.task;
        switch (task.work) {
        case Work::grow:
            if (farm(store, worker, worker.blocks[worker.stop])) return false;
            break;
        case Work::fish:
            if (const auto caught = fishing_->bites(worker.blocks[worker.stop], task.level)) worker.carries[caught->first] += caught->second;
            break;
        case Work::trade: travel(store, worker.carries); break;
        default:
            if (!task.gives.empty()) more(worker.carries, task.gives[below(task.gives.size())]);
        }
        run(task.whenDone, object, worker.blocks.empty() ? at : middleOf(worker.blocks[worker.stop]));
        return true;
    }
    void bring(const Store& store, Worker& worker, const std::string& id, const Vec3& at) {
        worker.stage = Stage::bring;
        const Vec3 to = middleOf(store.middle);
        worker.patience = timeFor(at, to);
        people_->setTrip(id, Trip{.goal = to});
        see(id, {.title = files_.labor.bringTitle});
    }

    // Takes what there is the most of to another village, and brings back what there is the least of.
    void travel(Store& store, std::map<std::string, int>& back) {
        const GoodsKind *most = nullptr, *least = nullptr;
        double high = 0.5, low = 0.5;
        for (const auto& [item, kind] : goods_) {
            if (kind.worth <= 0) continue;
            const double full = static_cast<double>(countOf(store, item)) / mostOf(item) + 0.01 * roll();
            if (full > high) {
                high = full;
                most = &kind;
            }
            if (full < low) {
                low = full;
                least = &kind;
            }
        }
        if (most) {
            const int sold = std::max(countOf(store, most->item) / 3, 1);
            put(store, most->item, -sold);
            earn(store, most->item, sold);
        }
        if (least) back[least->item] += std::max(static_cast<int>(std::min(carriesBack, mostOf(least->item) / 3.0)), 1);
    }

    // ---- Hunting ----

    bool lookForPrey(Worker& worker, const std::string& id, const Vec3& at) {
        const Scene& scene = *world_->findScene(scene_);
        const PlacedObject* best = nullptr;
        double nearest = worker.task->sees;
        for (const auto& one : project_->objects()) {
            if (!one.data || !scene.has(one.id)) continue;
            const double far = across(at, scene.placement(one.id).position);
            if (far >= nearest || std::none_of(worker.task->prey.begin(), worker.task->prey.end(), [&](const auto& kind) { return kind.first == one.data->name; })) continue;
            if (std::any_of(workers_.begin(), workers_.end(), [&](const auto& other) { return other.second.prey == one.name; })) continue;
            nearest = far;
            best = &one;
        }
        if (!best) return false;
        worker.prey = best->name;
        worker.stage = Stage::chase;
        worker.patience = chaseFor;
        worker.hits = 0;
        worker.left = 0;
        see(id, {.title = worker.task->title, .holds = worker.task->holds});
        return true;
    }
    void chase(Store& store, Worker& worker, const std::string& id, ObjectId object, const Vec3& at, double) {
        const TaskKind& task = *worker.task;
        const PlacedObject* prey = project_->find(worker.prey);
        const Scene& scene = *world_->findScene(scene_);
        if (!prey || !prey->data || !scene.has(prey->id) || worker.patience <= 0) return worker.carries.empty() ? rest(id, worker, 5) : bring(store, worker, id, at);
        const Vec3 there = scene.placement(prey->id).position;
        if (across(at, there) > task.reach) return people_->setTrip(id, Trip{.goal = there, .speed = chases});
        people_->setTrip(id, Trip{.goal = there, .speed = 0.05}); // slowly enough to stay there, and to look at it
        if (worker.left > 0) return;
        worker.left = hitsEvery;
        see(id, {.title = task.title, .holds = task.holds, .swings = task.swings});
        run(task.whenWorks, prey->id, there);
        if (++worker.hits < task.hits) return;
        prey = project_->find(worker.prey); // the commands can have done anything
        if (prey && prey->data) {
            const auto kind = std::find_if(task.prey.begin(), task.prey.end(), [&](const auto& one) { return one.first == prey->data->name; });
            if (kind != task.prey.end()) more(worker.carries, kind->second);
            run(task.whenDone, object, there);
            (void)commands_->run("disappear", {scene_, project_->player(), prey->id});
        }
        worker.prey.clear();
        if (++worker.stop < worker.stops.size()) return go(id, worker, at);
        bring(store, worker, id, at);
    }

    // ---- Meals, which they get from each other ----

    [[nodiscard]] std::string mealIn(const Store& store) {
        std::vector<std::string> all;
        std::vector<double> shares;
        for (const auto& [item, count] : store.has) {
            if (count <= 0 || std::none_of(files_.labor.meals.begin(), files_.labor.meals.end(), [&, name = item](const std::string& meal) { return isOne(name, meal); })) continue;
            all.push_back(item);
            shares.push_back(count);
        }
        return all.empty() ? "" : all[static_cast<std::size_t>(std::discrete_distribution<int>(shares.begin(), shares.end())(random_))];
    }
    void eat(Store& store, const std::string& meal) {
        put(store, meal, -1);
        earn(store, meal, 1);
    }
    void toMeal(Store& store, Worker& worker, const Person& person, const Vec3& at) {
        const std::string meal = mealIn(store);
        if (meal.empty()) {
            people_->cheerOne(person.id, -files_.labor.hungry);
            worker.untilMeal = files_.labor.eatsEvery / 2;
            return;
        }
        worker = {.stage = Stage::eat, .meal = meal};
        const Vec3 to = middleOf(store.middle);
        worker.patience = timeFor(at, to);
        people_->setTrip(person.id, Trip{.goal = to});
        see(person.id, {.title = files_.labor.mealTitle});
    }

    // ---- What one sees of it, on every computer ----

    void see(const std::string& id, const Seen& what) {
        const auto before = seen_.find(id);
        if (before == seen_.end() ? what == Seen{} : before->second == what) return;
        if (what == Seen{}) seen_.erase(id);
        else seen_[id] = what;
        if (network_->role() == NetworkRole::host) network_->send(channel, wordsOf(id, what));
    }
    [[nodiscard]] static std::string wordsOf(const std::string& id, const Seen& what) {
        std::string line = "does;" + id + ";" + (what.line ? textOf(what.line->x) + " " + textOf(what.line->y) + " " + textOf(what.line->z) : "") + ";" + (what.swings ? "1" : "") + ";" + what.holds;
        return line + ";" + what.title;
    }
    [[nodiscard]] ObjectId objectOf(const std::string& id) const {
        for (const auto& [object, person] : people_->here()) {
            if (person.id == id) return object;
        }
        return 0;
    }
    void showAll(double seconds) {
        if ((untilShown_ -= seconds) > 0) return;
        untilShown_ = stepsEvery;
        if (seen_.empty() && shown_.empty()) return;
        std::map<std::string, ObjectId> here;
        for (const auto& [object, person] : people_->here()) here[person.id] = object;
        for (auto one = shown_.begin(); one != shown_.end();) {
            const auto now = seen_.find(one->first);
            const auto object = here.find(one->first);
            const bool there = object != here.end() && object->second == one->second.first;
            if (there && now != seen_.end() && now->second == one->second.second) {
                ++one;
                continue;
            }
            if (one->second.second.line) fishing_->showLine(one->second.first, std::nullopt);
            if (now == seen_.end() || !there) people_->setTool(one->first, "", false);
            one = shown_.erase(one);
        }
        for (const auto& [id, what] : seen_) {
            const auto object = here.find(id);
            if (object == here.end() || shown_.contains(id)) continue;
            people_->setTool(id, what.holds, what.swings);
            if (what.line) fishing_->showLine(object->second, what.line);
            shown_[id] = {object->second, what};
        }
    }

    // ---- Between computers ----
    // The host tells "store;village;item;count" and "does;person;where the float is;1 when it swings;held;title".
    // Guests tell "less;item;count" after they bought something in the village where they are, and "more;item;count".

    void tellStores(double seconds) {
        if ((untilTold_ -= seconds) > 0) return;
        untilTold_ = tellsEvery;
        for (auto& [village, store] : stores_) {
            if (network_->role() == NetworkRole::host) {
                for (const auto& item : store.changed) network_->send(channel, "store;" + village + ";" + item + ";" + std::to_string(countOf(store, item)));
            }
            store.changed.clear();
        }
    }
    void fromGuest(int number, const std::string& text) {
        const auto parts = split(text, ';', 3);
        const Scene* scene = world_->findScene(scene_);
        const ObjectId figure = network_->figure(number);
        if (parts.size() < 3 || !gameplay_->knowsItem(parts[1]) || !scene || figure == 0 || !scene->has(figure)) return;
        const auto village = people_->villageAt(scene->placement(figure).position, files_.labor.reach + edge);
        const int count = static_cast<int>(std::clamp(numberIn(parts[2]).value_or(0), 0.0, 1000.0));
        if (village && (parts.front() == "more" || parts.front() == "less")) trade(village->id, parts[1], parts.front() == "more" ? count : -count);
    }
    void fromHost(const std::string& text) {
        const auto parts = split(text, ';', 6);
        if (parts.front() == "store" && parts.size() == 4) {
            stores_[parts[1]].has[parts[2]] = static_cast<int>(std::clamp(numberIn(parts[3]).value_or(0), 0.0, 1e6));
        } else if (parts.front() == "does" && parts.size() == 6) {
            Seen what{.title = parts[5], .holds = parts[4], .swings = parts[3] == "1"};
            const auto at = split(parts[2], ' ');
            if (at.size() == 3) what.line = Vec3{numberIn(at[0]).value_or(0), numberIn(at[1]).value_or(0), numberIn(at[2]).value_or(0)};
            if (what == Seen{}) seen_.erase(parts[1]);
            else seen_[parts[1]] = what;
        }
    }

    // ---- The menu ----

    void fill(MenuData& menu, const std::string& id) {
        const auto t = [this](const std::string& text) { return interface_->translate(text); };
        menu.choices.clear();
        const auto store = stores_.find(id);
        const auto village = people_->village(id);
        if (menu.tab == 0) {
            menu.text = t("What the people here made, found and traded. Shops sell it.");
            for (const auto& [name, kind] : gameplay_->items()) {
                const int count = store == stores_.end() ? 0 : countOf(store->second, name);
                if (count <= 0) continue;
                menu.choices.push_back({t(kind.title.empty() ? name : kind.title), {}, false});
                menu.choices.back().path = kind.category;
                menu.choices.back().value = [count] { return std::to_string(count); };
            }
            if (menu.choices.empty()) menu.text = t("The store is empty");
        } else if (village) {
            menu.text = "";
            for (const auto& person : village->people) {
                const std::string now = doing(person.id);
                menu.choices.push_back({person.first, {}, false});
                menu.choices.back().value = [now, idle = t("Nothing special")] { return now.empty() ? idle : now; };
                menu.choices.back().dim = now.empty();
            }
        }
        menu.choices.push_back({t("Close"), {}});
    }

    World* world_ = nullptr;
    Blocks* blocks_ = nullptr;
    WorldBuilding* building_ = nullptr;
    Commands* commands_ = nullptr;
    Interface* interface_ = nullptr;
    Gameplay* gameplay_ = nullptr;
    Growing* growing_ = nullptr;
    Fishing* fishing_ = nullptr;
    Holding* holding_ = nullptr;
    People* people_ = nullptr;
    Towns* towns_ = nullptr;
    Network* network_ = nullptr;
    GameParts* parts_ = nullptr;
    Project* project_ = nullptr;
    Subscription heard_, arrived_;

    LaborFiles files_;
    std::map<std::string, GoodsKind> goods_;
    std::string scene_;
    std::map<std::string, Store> stores_;     // by village
    std::map<std::string, Worker> workers_;   // by person
    std::map<std::string, Seen> seen_;        // of those who are at work
    std::map<std::string, std::pair<ObjectId, Seen>> shown_; // what this computer shows of it now
    std::vector<BlockId> wanted_;             // blocks that somebody works at, sorted
    double clock_ = 0, untilStep_ = 0, untilTold_ = 0, untilShown_ = 0;
    std::string here_;                        // see villageHere
    Vec3 hereAt_;
    double hereUntil_ = 0;
    std::chrono::steady_clock::time_point hereSince_;
    std::mt19937 random_{std::random_device{}()};
};

} // namespace

std::unique_ptr<Module> makeLabor() { return std::make_unique<LaborModule>(); }

} // namespace accursed
