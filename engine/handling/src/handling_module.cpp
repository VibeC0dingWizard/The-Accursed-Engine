// Made by AI
#include "accursed/handling/handling.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <map>
#include <optional>
#include <sstream>
#include <utility>
#include <vector>

#include "accursed/belts/belts.hpp"
#include "accursed/commands/commands.hpp"
#include "accursed/gameplay/gameplay.hpp"
#include "accursed/interface/interface.hpp"
#include "accursed/kernel/kernel.hpp"
#include "accursed/machines/machines.hpp"
#include "accursed/network/network.hpp"
#include "accursed/processing/processing.hpp"
#include "accursed/project/project.hpp"
#include "accursed/rendering/rendering.hpp"
#include "accursed/rotation/rotation.hpp"
#include "accursed/stations/stations.hpp"
#include "accursed/world/geometry.hpp"
#include "accursed/world/world_module.hpp"

namespace accursed {

namespace {

// ---- Numbers worth changing ----
constexpr double seen = 48;           // meters from the player, for heads and arms that are drawn
constexpr double usualTurns = 64;     // each minute, for a handler that is as fast as it says
constexpr double fastestPace = 4;     // times as fast as that
constexpr double triesAgain = 0.1;    // seconds, when there was nothing to move
constexpr double thingSize = 0.3;     // as on conveyors
constexpr double headDown = 0.7;      // meters that a head goes down to what lies there
constexpr double reachesFrom = 12;    // meters, for guests
constexpr int atOnce = 8;             // things that a player puts on a depot
constexpr char between = '^';         // parts of settings. The network changes a | into something else
constexpr double degrees = 57.29577951308232;
const std::string channel = "handling", placesMenu = "handling places";

constexpr std::array<BlockPlace, 6> ways{BlockPlace{-1, 0, 0}, {1, 0, 0}, {0, -1, 0}, {0, 1, 0}, {0, 0, -1}, {0, 0, 1}};
constexpr int front = 4; // where a block looks before it is turned
BlockPlace sum(const BlockPlace& a, const BlockPlace& b) { return {a.x + b.x, a.y + b.y, a.z + b.z}; }
BlockPlace less(const BlockPlace& a, const BlockPlace& b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
Vec3 inWorld(const BlockPlace& at) { return {static_cast<double>(at.x), static_cast<double>(at.y), static_cast<double>(at.z)}; }
double farFrom(const BlockPlace& a, const BlockPlace& b) { return std::hypot(a.x - b.x, a.y - b.y, a.z - b.z); }
std::string textOfPlace(const BlockPlace& at) { return std::to_string(at.x) + " " + std::to_string(at.y) + " " + std::to_string(at.z); }
std::vector<std::string> pieces(const std::string& text, char mark) {
    std::vector<std::string> all(1);
    for (const char letter : text) {
        if (letter == mark) all.emplace_back();
        else all.back() += letter;
    }
    return all;
}

enum class Is { funnelIn, funnelOut, press, arm };

// One [handler].
struct HandlerKind {
    std::string block;
    Is is = Is::funnelOut;
    std::string other;         // the block that a funnel turns into for the other way, or empty
    double seconds = 0;        // for one thing, one reach, or a recipe without seconds of its own
    double reaches = 4;        // of an arm, meters
    bool turns = false;        // only works while something turns it
    bool stops = false;        // while it has a signal
    bool chooses = true;       // whether players can say what it moves
    Vec3 head{0, 0, 0};        // the size of what goes down to the thing, or 0 for nothing
    bool headTurns = false;
    Color color{0.5f, 0.5f, 0.52f}, second{0.78f, 0.63f, 0.19f}; // of the head, or of the two halves of an arm
};

struct Handler {
    const HandlerKind* kind = nullptr;
    std::set<std::string> filter;
    std::map<BlockPlace, ArmUse> uses; // of an arm

    // ---- A press or a deployer ----
    std::optional<BlockPlace> below;   // where the things lie that it works on
    bool works = false;
    std::string recipe;                // one without seconds, which it does by itself
    double left = 0;                   // seconds of that
    std::string seenThere;             // what one sees under it
    std::vector<std::string> out;      // that it still has to put down

    // ---- All others ----
    double wait = 0;
    std::string hand;                  // what an arm carries
    std::optional<BlockPlace> aim;     // where it reaches to
    double part = 1;                   // of the way there
    std::array<double, 3> from{0, 1, 0.6}, now{0, 1, 0.6}; // around, out and up, from its shoulder
    std::size_t turn = 0;              // so that each of its places has a turn

    std::array<ObjectId, 3> shown{};
    double angle = 0;
};

class HandlingModule final : public Module, public Handling, public GamePart {
public:
    ModuleInfo info() const override {
        return {"AI_accursed-handling", {0, 1}, {{"handling", {1, 0}}},
                {{"world", {1, 0}}, {"rendering", {1, 7}}, {"blocks", {1, 3}}, {"belts", {1, 1}}, {"machines", {1, 1}}, {"processing", {1, 5}}, {"rotation", {1, 0}}, {"stations", {1, 1}}, {"gameplay", {1, 5}}, {"interface", {1, 4}}, {"network", {1, 3}}, {"commands", {1, 0}}, {"game parts", {1, 2}}}};
    }

    void start(Kernel& kernel) override {
        world_ = &kernel.get<World>();
        rendering_ = &kernel.get<Rendering>();
        blocks_ = &kernel.get<Blocks>();
        belts_ = &kernel.get<Belts>();
        machines_ = &kernel.get<Machines>();
        processing_ = &kernel.get<Processing>();
        rotation_ = &kernel.get<Rotation>();
        stations_ = &kernel.get<Stations>();
        gameplay_ = &kernel.get<Gameplay>();
        interface_ = &kernel.get<Interface>();
        network_ = &kernel.get<Network>();
        commands_ = &kernel.get<Commands>();
        parts_ = &kernel.get<GameParts>();
        parts_->add(*this);
        changed_ = kernel.messages().subscribe<BlockChanged>([this](const BlockChanged& change) {
            if (change.scene == scene_ && grid_) changed(change.place, change.block);
        });
        heard_ = kernel.messages().subscribe<ChannelHeard>([this](const ChannelHeard& message) {
            if (message.channel == channel && grid_) letters_.push_back(message);
        });
        commands_->add({"handle", "handle: opens the menu of the funnel, arm or depot that is used", [this](const std::string&, const Doer& doer) {
            if (!doer.at || !grid_) throw CommandError("This belongs to a block, in its 'when used'");
            open(blockAt(*doer.at));
        }, [](const std::string& rest) {
            if (!rest.empty()) throw CommandError("'handle' needs nothing after it");
        }});
        kernel.provide<Handling>(*this);
    }
    void stop() noexcept override {
        parts_->remove(*this);
        changed_.reset();
        heard_.reset();
        project_ = nullptr;
        scene_.clear();
        forget();
        kinds_.clear();
    }

    // ---- The contract ----

    std::size_t handlers() const override { return handlers_.size(); }
    bool setFilter(const BlockPlace& at, std::set<std::string> items) override {
        const auto found = handlers_.find(at);
        if (found == handlers_.end() || !found->second.kind->chooses) return false;
        std::erase_if(items, [&](const std::string& item) { return !gameplay_->knowsItem(item); });
        found->second.filter = std::move(items);
        return true;
    }
    std::set<std::string> filter(const BlockPlace& at) const override {
        const auto found = handlers_.find(at);
        return found == handlers_.end() ? std::set<std::string>{} : found->second.filter;
    }
    bool setUse(const BlockPlace& arm, const BlockPlace& place, ArmUse use) override {
        const auto found = handlers_.find(arm);
        if (found == handlers_.end() || found->second.kind->is != Is::arm || arm == place || farFrom(arm, place) > found->second.kind->reaches) return false;
        if (use == ArmUse::nothing) found->second.uses.erase(place);
        else found->second.uses[place] = use;
        if (found->second.aim == place) found->second.aim.reset();
        return true;
    }
    ArmUse use(const BlockPlace& arm, const BlockPlace& place) const override {
        const auto found = handlers_.find(arm);
        if (found == handlers_.end()) return ArmUse::nothing;
        const auto one = found->second.uses.find(place);
        return one == found->second.uses.end() ? ArmUse::nothing : one->second;
    }
    std::string inHand(const BlockPlace& arm) const override {
        const auto found = handlers_.find(arm);
        return found == handlers_.end() ? "" : found->second.hand;
    }

    // ---- As a part of the game ----

    std::vector<std::string> sections() const override { return {"handler"}; }

    void load(const GameData& game) override {
        std::vector<HandlerKind> kinds;
        const auto has = [&](const std::string& kind, const std::string& name) {
            return std::any_of(game.others.begin(), game.others.end(), [&](const OtherSection& one) { return one.section.kind == kind && one.section.name == name; });
        };
        const auto isBlock = [&](const std::string& name) {
            return std::any_of(game.scenes.begin(), game.scenes.end(), [&](const auto& one) { return one.second.landscape && one.second.landscape->kinds->find(name); });
        };
        for (const auto& [scene, section] : game.others) {
            if (section.kind != "handler") continue;
            const auto wrong = [&section = section](const std::string& what) { throw ProjectError(section.file, section.line, what); };
            if (section.name.empty()) wrong("This needs the name of a block, such as [handler funnel]");
            if (std::any_of(kinds.begin(), kinds.end(), [&section = section](const auto& one) { return one.block == section.name; })) wrong("There is already a [handler " + section.name + "]");
            if (!isBlock(section.name)) wrong("There is no [block " + section.name + "]");
            Fields fields(section);
            HandlerKind made{.block = section.name};
            const std::string is = lowercase(fields.text("is", ""));
            if (is == "funnel") {
                const std::string moves = lowercase(fields.text("moves", "out"));
                if (moves != "in" && moves != "out") wrong("'moves' should be in, to put things into a chest, or out");
                made.is = moves == "in" ? Is::funnelIn : Is::funnelOut;
                made.other = fields.text("other way", "");
                if (!made.other.empty() && (!isBlock(made.other) || !has("handler", made.other))) wrong("There is no [handler " + made.other + "] for 'other way'");
            } else if (is == "press") {
                made.is = Is::press;
                if (!has("station", section.name)) wrong("A press needs a [station " + section.name + "], which says what it makes");
            } else if (is == "arm") made.is = Is::arm;
            else wrong("'is' should be funnel, press or arm");
            made.seconds = fields.number("seconds", made.is == Is::press ? 2 : made.is == Is::arm ? 0.6 : 0.4);
            if (!(made.seconds >= 0.05 && made.seconds <= 600)) wrong("'seconds' should be from 0.05 to 600");
            if (made.is == Is::arm) {
                made.reaches = fields.number("reaches", made.reaches);
                if (!(made.reaches >= 1 && made.reaches <= 8)) wrong("'reaches' should be from 1 to 8 meters");
                made.second = fields.color("second color", made.second);
            }
            if (made.is == Is::press) {
                made.head = fields.vector("head", made.head);
                made.headTurns = fields.yes("head turns", false);
                if (!(made.head.x >= 0 && made.head.y >= 0 && made.head.z >= 0 && made.head.x <= 1 && made.head.y <= 1 && made.head.z <= 1)) wrong("'head' should be three sizes from 0 to 1 meter");
            } else made.chooses = fields.yes("chooses", true);
            made.color = fields.color("color", made.color);
            made.turns = fields.yes("turns", false);
            if (made.turns && !has("turning", section.name)) wrong("'turns' needs a [turning " + section.name + "]");
            made.stops = fields.yes("stops with signal", false);
            if (made.stops && !has("machine", section.name)) wrong("'stops with signal' needs a [machine " + section.name + "]");
            fields.finish();
            kinds.push_back(std::move(made));
        }
        kinds_ = std::move(kinds);
    }
    void check(const GameData&) override {
        recipes_.clear();
        for (const auto& kind : kinds_) {
            if (kind.is != Is::press) continue;
            auto& mine = recipes_[kind.block];
            for (const auto& [name, recipe] : gameplay_->recipes()) {
                if (recipe.needs.empty() || std::none_of(recipe.stations.begin(), recipe.stations.end(), [&](const std::string& wanted) { return stations_->makes(kind.block, wanted); })) continue;
                for (const auto& need : recipe.needs) {
                    for (const auto& item : gameplay_->fitting(need.item)) {
                        auto& all = mine[item];
                        if (std::find(all.begin(), all.end(), name) == all.end()) all.push_back(name);
                    }
                }
            }
        }
    }

    void enter(Project& project, const RunningScene& scene) override {
        project_ = &project;
        forget();
        scene_ = scene.name;
        grid_ = kinds_.empty() ? nullptr : blocks_->find(scene_);
        if (!grid_) return;
        for (const auto& kind : kinds_) {
            if (const auto block = grid_->kinds().find(kind.block)) kindOf_[*block] = &kind;
        }
        findHandlers();
    }
    void leave() override {
        forget();
        scene_.clear();
    }

    void save(SaveData& to) const override {
        for (const auto& [at, one] : handlers_) {
            if (one.filter.empty() && one.uses.empty() && !one.works && one.out.empty() && one.hand.empty()) continue;
            std::string text = one.hand + "|" + (one.works ? "works" : "") + "|" + one.recipe + "|" + textOf(one.left) + "|" + one.seenThere + "|";
            for (const auto& item : one.out) text += item + ";";
            to["handlers"][textOfPlace(at)] = text + "|" + settingsOf(one);
        }
    }
    void restore(const SaveData& from) override {
        if (!grid_) return;
        dropShown();
        handlers_.clear();
        findHandlers();
        const auto group = from.find("handlers");
        if (group == from.end() || guest()) return;
        for (const auto& [name, text] : group->second) {
            std::istringstream place(name);
            BlockPlace at;
            const auto parts = pieces(text, '|');
            if (!(place >> at.x >> at.y >> at.z) || parts.size() != 7 || !handlers_.contains(at)) continue;
            Handler& one = handlers_.at(at);
            const auto item = [&](const std::string& wanted) { return gameplay_->knowsItem(wanted) ? wanted : std::string(); };
            one.hand = one.kind->is == Is::arm ? item(parts[0]) : "";
            if (one.kind->is == Is::press) {
                one.works = parts[1] == "works";
                one.recipe = gameplay_->recipes().contains(parts[2]) ? parts[2] : "";
                if (one.recipe.empty() && !parts[2].empty()) one.works = false;
                one.left = std::clamp(numberIn(parts[3]).value_or(0), 0.0, 600.0);
                one.seenThere = item(parts[4]);
                for (const auto& thing : pieces(parts[5], ';')) {
                    if (!item(thing).empty()) one.out.push_back(thing);
                }
            }
            useSettings(at, one, parts[6]);
        }
    }

    void tick(double seconds) override {
        if (!project_ || !grid_) return;
        for (const auto& letter : std::exchange(letters_, {})) hear(letter);
        showMark();
        if (project_->paused()) return;
        for (auto& [at, one] : handlers_) {
            if (!guest()) {
                switch (one.kind->is) {
                case Is::funnelIn:
                case Is::funnelOut: runFunnel(at, one, seconds); break;
                case Is::press: runPress(at, one, seconds); break;
                case Is::arm: runArm(at, one, seconds); break;
                }
            }
            show(at, one, seconds);
        }
    }

private:
    [[nodiscard]] bool guest() const { return network_->role() == NetworkRole::guest; }
    [[nodiscard]] std::string say(const std::string& text) const { return interface_->translate(text); }
    [[nodiscard]] Scene* scene() const { return scene_.empty() ? nullptr : world_->findScene(scene_); }

    void drop(ObjectId& shown) {
        if (Scene* now = scene(); now && shown != 0 && now->has(shown)) now->remove(shown);
        shown = 0;
    }
    void dropShown() {
        for (auto& [at, one] : handlers_) {
            for (auto& shown : one.shown) drop(shown);
        }
        drop(mark_);
    }
    void forget() {
        dropShown();
        handlers_.clear();
        workedBy_.clear();
        kindOf_.clear();
        letters_.clear();
        told_.clear();
        grid_ = nullptr;
    }
    void findHandlers() {
        for (const auto& [place, change] : grid_->changes()) {
            if (const auto kind = kindOf_.find(change.block); kind != kindOf_.end()) handlers_[place].kind = kind->second;
        }
    }
    void changed(const BlockPlace& at, BlockId block) {
        const auto kind = kindOf_.find(block);
        const auto found = handlers_.find(at);
        if (found != handlers_.end()) {
            Handler& one = found->second;
            if (kind != kindOf_.end() && (kind->second == one.kind || kind->second->block == one.kind->other)) {
                one.kind = kind->second; // a funnel for the other way keeps what it moves
                return;
            }
            letGo(at, one);
            for (auto& shown : one.shown) drop(shown);
            if (!guest()) {
                if (!one.hand.empty()) (void)gameplay_->give(one.hand, 1);
                for (const auto& item : one.out) (void)gameplay_->give(item, 1);
                // What a [station] worked on comes back from there.
                if (!one.recipe.empty()) {
                    for (const auto& need : gameplay_->recipes().at(one.recipe).needs) {
                        if (const auto fitting = gameplay_->fitting(need.item); !fitting.empty()) (void)gameplay_->give(fitting.front(), need.count);
                    }
                }
            }
            handlers_.erase(found);
        }
        if (kind != kindOf_.end()) handlers_[at].kind = kind->second;
    }

    // ---- Places ----

    [[nodiscard]] BlockPlace frontOf(const BlockPlace& at) const { return ways[static_cast<std::size_t>(turnedSide(front, grid_->turnAt(at)))]; }
    [[nodiscard]] double paceOf(const BlockPlace& at, const Handler& one) const {
        if (one.kind->stops && machines_->on(at)) return 0;
        return one.kind->turns ? std::min(std::abs(rotation_->speedAt(at)) / usualTurns, fastestPace) : 1;
    }
    [[nodiscard]] static bool moves(const Handler& one, const std::string& item) { return one.filter.empty() || one.filter.contains(item); }
    // Whether this lies there for a machine above it.
    [[nodiscard]] bool isForPress(const BlockPlace& place, const Belts::Lying& thing) {
        const auto press = workedBy_.find(place);
        return press != workedBy_.end() && !thing.done && canUse(press->second, place, thing.item);
    }
    [[nodiscard]] bool takes(const BlockPlace& place, const std::string& item) {
        if (belts_->carries(place)) return true;
        const auto store = processing_->storeAt(place);
        return store && processing_->takes(*store, item);
    }
    bool giveTo(const BlockPlace& place, const std::string& item) {
        if (belts_->carries(place)) return belts_->lay(place, item);
        const auto store = processing_->storeAt(place);
        return store && processing_->bring(*store, item);
    }
    // One thing out of there, or empty.
    std::string takeFrom(const BlockPlace& place, const std::function<bool(const std::string&)>& wanted) {
        if (belts_->carries(place)) return belts_->lift(place, [&](const Belts::Lying& thing) { return wanted(thing.item) && !isForPress(place, thing); });
        const auto store = processing_->storeAt(place);
        if (!store) return "";
        const std::string item = processing_->readyOf(*store, wanted);
        return !item.empty() && processing_->put(*store, item, -1) == -1 ? item : "";
    }

    // ---- Funnels ----

    // Where things lie that it works with: in front of it, below it, or below that place in front.
    [[nodiscard]] std::optional<BlockPlace> besideFunnel(const BlockPlace& at) const {
        const BlockPlace ahead = sum(at, frontOf(at)), down{0, -1, 0};
        for (const auto& place : {ahead, sum(at, down), sum(ahead, down)}) {
            if (belts_->carries(place)) return place;
        }
        return std::nullopt;
    }
    void runFunnel(const BlockPlace& at, Handler& one, double seconds) {
        if (paceOf(at, one) <= 0 || (one.wait -= seconds * paceOf(at, one)) > 0) return;
        one.wait = 0;
        const auto store = processing_->storeAt(less(at, frontOf(at)));
        if (!store) {
            one.wait = triesAgain;
            return;
        }
        const auto place = besideFunnel(at);
        if (one.kind->is == Is::funnelIn) {
            // Each frame, because things on a belt only come by.
            if (place) (void)belts_->lift(*place, [&](const Belts::Lying& thing) { return moves(one, thing.item) && !isForPress(*place, thing) && processing_->bring(*store, thing.item); });
            return;
        }
        // Without a belt, it can go right into the next chest.
        const auto next = place ? std::nullopt : processing_->storeAt(sum(at, frontOf(at)));
        if (!place && (!next || *next == *store)) {
            one.wait = triesAgain;
            return;
        }
        const std::string item = processing_->readyOf(*store, [&](const std::string& wanted) { return moves(one, wanted) && (place || processing_->takes(*next, wanted)); });
        if (item.empty() || !giveTo(place ? *place : *next, item)) {
            one.wait = triesAgain;
            return;
        }
        (void)processing_->put(*store, item, -1);
        one.wait = one.kind->seconds;
    }

    // ---- Presses and deployers ----

    // What a recipe would take of these things, which lie there by themselves.
    [[nodiscard]] std::map<std::string, int> broughtFor(const std::string& recipe, std::map<std::string, int> there) const {
        std::map<std::string, int> brought;
        for (const auto& need : gameplay_->recipes().at(recipe).needs) {
            int left = need.count;
            for (const auto& item : gameplay_->fitting(need.item)) {
                const auto some = there.find(item);
                if (some == there.end()) continue;
                const int used = std::min(some->second, left);
                if (used <= 0) continue;
                some->second -= used;
                left -= used;
                brought[item] += used;
            }
        }
        return brought;
    }
    [[nodiscard]] bool could(const BlockPlace& at, const std::string& recipe, const std::map<std::string, int>& brought) {
        const RecipeKind& kind = gameplay_->recipes().at(recipe);
        if (kind.seconds > 0) return processing_->enough(at, recipe, brought);
        int needed = 0, have = 0;
        for (const auto& need : kind.needs) needed += need.count;
        for (const auto& [item, count] : brought) have += count;
        if (have < needed) return false;
        try {
            return kind.when.empty() || commands_->isSo(kind.when, doer(at));
        } catch (const std::exception&) {
            return false;
        }
    }
    [[nodiscard]] Doer doer(const BlockPlace& at) const { return {scene_, project_->player(), 0, Vec3{static_cast<double>(at.x), at.y + 0.5, static_cast<double>(at.z)}}; }
    // The recipe for one of these things. With more than one, it is the one that needs the most different things.
    [[nodiscard]] std::string recipeFor(const BlockPlace& at, const std::string& item, const std::map<std::string, int>& there) {
        const auto mine = recipes_.find(handlers_.at(at).kind->block);
        if (mine == recipes_.end()) return "";
        const auto all = mine->second.find(item);
        if (all == mine->second.end()) return "";
        const std::string kept = processing_->state(at).kept;
        std::string best;
        for (const auto& recipe : all->second) {
            if (!kept.empty() && recipe != kept) continue;
            if (!best.empty() && gameplay_->recipes().at(recipe).needs.size() <= gameplay_->recipes().at(best).needs.size()) continue;
            const auto brought = broughtFor(recipe, there);
            if (brought.contains(item) && could(at, recipe, brought)) best = recipe;
        }
        return best;
    }
    [[nodiscard]] bool canUse(const BlockPlace& at, const BlockPlace& place, const std::string& item) {
        std::map<std::string, int> there{{item, 1}};
        if (belts_->isDepot(place)) there = lyingAt(place);
        if (!there.contains(item)) ++there[item];
        return !recipeFor(at, item, there).empty();
    }
    // What came there and was not worked on yet. On a conveyor only what is in the middle.
    [[nodiscard]] std::map<std::string, int> lyingAt(const BlockPlace& place) {
        std::map<std::string, int> there;
        for (const auto& thing : belts_->lying(place)) {
            if (thing.middle && !thing.done) ++there[thing.item];
        }
        return there;
    }
    void letGo(const BlockPlace& at, Handler& one) {
        if (!one.below) return;
        if (const auto mine = workedBy_.find(*one.below); mine != workedBy_.end() && mine->second == at) {
            workedBy_.erase(mine);
            belts_->stopHere(*one.below, nullptr);
            belts_->hold(*one.below, std::nullopt);
        }
        one.below.reset();
    }
    void runPress(const BlockPlace& at, Handler& one, double seconds) {
        const BlockPlace place{at.x, at.y - 2, at.z};
        const bool there = belts_->carries(place) && grid_->at({at.x, at.y - 1, at.z}) == air;
        if (one.below && !there) letGo(at, one);
        if (there && !one.below && !workedBy_.contains(place)) {
            one.below = place;
            workedBy_[place] = at;
            belts_->stopHere(place, [this, at, place](const std::string& item) { return canUse(at, place, item); });
            if (one.works || !one.out.empty()) belts_->hold(place, one.seenThere);
        }
        if (one.works) {
            if (!one.recipe.empty()) {
                if ((one.left -= seconds * paceOf(at, one)) <= 0) {
                    const RecipeKind recipe = gameplay_->recipes().at(one.recipe); // a copy, because commands can change everything
                    one.recipe.clear();
                    for (const auto& made : recipe.makes) {
                        for (int i = 0; i < made.count; ++i) one.out.push_back(gameplay_->made(made.item));
                    }
                    one.works = false;
                    if (!recipe.whenMade.empty()) (void)commands_->run(recipe.whenMade, doer(at));
                }
            } else {
                one.out = processing_->finished(at);
                // With nothing to wait for, somebody changed the game's files.
                if (!one.out.empty() || processing_->state(at).running.empty()) one.works = false;
            }
            if (one.works) return;
            one.seenThere.clear();
            if (one.below) belts_->hold(*one.below, one.out.empty() ? std::nullopt : std::optional<std::string>(""));
        }
        if (!one.below) return;
        if (!one.out.empty()) {
            if (!belts_->lay(*one.below, one.out.front(), true)) return;
            one.out.erase(one.out.begin());
            if (one.out.empty()) belts_->hold(*one.below, std::nullopt);
            return;
        }
        // Nothing is taken before there is something that goes with it.
        const auto things = lyingAt(place);
        for (const auto& [item, count] : things) {
            const std::string recipe = recipeFor(at, item, things);
            if (recipe.empty()) continue;
            const auto brought = broughtFor(recipe, things);
            if (gameplay_->recipes().at(recipe).seconds > 0) {
                if (!processing_->begin(at, recipe, brought)) continue;
            } else {
                one.recipe = recipe;
                one.left = one.kind->seconds;
            }
            for (const auto& [used, many] : brought) {
                for (int i = 0; i < many; ++i) (void)belts_->lift(place, [&, used = used](const Belts::Lying& thing) { return thing.middle && !thing.done && thing.item == used; });
            }
            one.works = true;
            one.seenThere = item;
            belts_->hold(place, item);
            return;
        }
    }

    // ---- Arms ----

    // Around, out and up from its shoulder to what lies at a place.
    [[nodiscard]] std::array<double, 3> handAt(const BlockPlace& at, const BlockPlace& place) const {
        const Vec3 gap = geometry::minus(geometry::plus(inWorld(place), {0, 1 + thingSize, 0}), shoulder(at));
        return {std::atan2(gap.x, gap.z), std::hypot(gap.x, gap.z), gap.y};
    }
    [[nodiscard]] static Vec3 shoulder(const BlockPlace& at) { return geometry::plus(inWorld(at), {0, 0.75, 0}); }
    static void reach(Handler& one, const BlockPlace& place) {
        if (one.aim == place) return;
        one.aim = place;
        one.part = 0;
        one.from = one.now;
    }
    // The places for this, beginning with the one whose turn it is.
    [[nodiscard]] static std::vector<BlockPlace> placesFor(const Handler& one, ArmUse use) {
        std::vector<BlockPlace> all;
        for (const auto& [place, its] : one.uses) {
            if (its == use) all.push_back(place);
        }
        if (!all.empty()) std::rotate(all.begin(), all.begin() + static_cast<std::ptrdiff_t>(one.turn % all.size()), all.end());
        return all;
    }
    void runArm(const BlockPlace& at, Handler& one, double seconds) {
        const double pace = paceOf(at, one);
        if (pace <= 0) return;
        if (one.aim && one.part < 1) {
            one.part = std::min(one.part + seconds * pace / one.kind->seconds, 1.0);
            const auto to = handAt(at, *one.aim);
            const double smooth = one.part * one.part * (3 - 2 * one.part);
            one.now = {one.from[0] + std::remainder(to[0] - one.from[0], 2 * 3.14159265358979) * smooth, one.from[1] + (to[1] - one.from[1]) * smooth, one.from[2] + (to[2] - one.from[2]) * smooth + 0.5 * std::sin(3.14159265358979 * one.part)};
            if (one.part < 1) return;
        }
        if ((one.wait -= seconds) > 0) return;
        one.wait = 0;
        const auto to = placesFor(one, ArmUse::puts);
        if (!one.hand.empty()) {
            if (one.aim && use(at, *one.aim) == ArmUse::puts && giveTo(*one.aim, one.hand)) {
                one.hand.clear();
                ++one.turn;
                return;
            }
            // Another one that has room, when this one has none.
            const auto next = std::find_if(to.begin(), to.end(), [&](const BlockPlace& place) { return place != one.aim && takes(place, one.hand); });
            if (next != to.end()) reach(one, *next);
            one.wait = triesAgain;
            return;
        }
        const auto wanted = [&](const std::string& item) {
            return moves(one, item) && std::any_of(to.begin(), to.end(), [&](const BlockPlace& place) { return takes(place, item); });
        };
        if (one.aim && use(at, *one.aim) == ArmUse::takes) {
            one.hand = takeFrom(*one.aim, wanted);
            if (!one.hand.empty()) {
                const auto next = std::find_if(to.begin(), to.end(), [&](const BlockPlace& place) { return takes(place, one.hand); });
                if (next != to.end()) reach(one, *next);
                return;
            }
        }
        for (const auto& place : placesFor(one, ArmUse::takes)) {
            if (place == one.aim || !hasFor(place, wanted)) continue;
            reach(one, place);
            return;
        }
        // It waits above the belt it takes from, so that it does not come too late for each thing.
        if (!one.aim || use(at, *one.aim) != ArmUse::takes) {
            if (const auto from = placesFor(one, ArmUse::takes); !from.empty()) reach(one, from.front());
        }
    }
    [[nodiscard]] bool hasFor(const BlockPlace& place, const std::function<bool(const std::string&)>& wanted) {
        if (belts_->carries(place)) {
            const auto things = belts_->lying(place);
            return std::any_of(things.begin(), things.end(), [&](const Belts::Lying& thing) { return wanted(thing.item) && !isForPress(place, thing); });
        }
        const auto store = processing_->storeAt(place);
        return store && !processing_->readyOf(*store, wanted).empty();
    }

    // ---- What one sees ----

    void show(const BlockPlace& at, Handler& one, double seconds) {
        Scene& now = *scene();
        const ObjectId player = project_->player();
        const Vec3 gap = now.has(player) ? geometry::minus(now.placement(player).position, inWorld(at)) : Vec3{};
        const bool close = std::hypot(gap.x, gap.y, gap.z) < seen;
        const auto put = [&](std::size_t which, const Placement& placement, const auto& look) {
            ObjectId& shown = one.shown[which];
            if (shown == 0 || !now.has(shown)) {
                shown = now.add(placement);
                rendering_->setLook(scene_, shown, look());
            } else now.place(shown, placement);
        };
        if (!close || (one.kind->is == Is::press && (!one.below || one.kind->head.x <= 0)) || one.kind->is == Is::funnelIn || one.kind->is == Is::funnelOut) {
            for (auto& shown : one.shown) drop(shown);
            return;
        }
        if (one.kind->is == Is::press) {
            double part = 0;
            if (one.works) part = one.recipe.empty() ? processing_->state(at).part : std::clamp(1 - one.left / one.kind->seconds, 0.0, 1.0);
            if (one.works && one.kind->headTurns) one.angle = std::fmod(one.angle + 360 * seconds * std::max(paceOf(at, one), 0.25), 360.0);
            // Something that turns stays down for as long as it works.
            const double down = one.kind->headTurns ? std::min(1.0, 6 * std::min(part, 1 - part)) : std::sin(3.14159265358979 * part);
            const Vec3 size = one.kind->head;
            put(0, {geometry::plus(inWorld(at), {0, -headDown * down, 0}), {0, one.angle, 0}}, [&] {
                Look look{.parts = {}};
                look.parts.push_back({.position = {0, size.y / 2, 0}, .size = size, .color = one.kind->color});
                look.parts.push_back({.position = {0, size.y + headDown / 2, 0}, .size = {0.14, headDown, 0.14}, .color = {0.66f, 0.67f, 0.7f}});
                return look;
            });
            return;
        }
        // An arm of two halves: both are as long, and the elbow is above the line to the hand.
        const double half = (one.kind->reaches + 1) / 2, out = one.now[1], up = one.now[2];
        const double line = std::clamp(std::hypot(out, up), 0.1, 2 * half - 0.01);
        const double rise = std::atan2(up, out), bend = std::acos(line / 2 / half);
        const Vec3 from = shoulder(at);
        const auto point = [&](double far_, double angle) { return geometry::plus(from, {std::sin(one.now[0]) * std::cos(angle) * far_, std::sin(angle) * far_, std::cos(one.now[0]) * std::cos(angle) * far_}); };
        const Vec3 elbow = point(half, rise + bend), hand = point(line, rise);
        const auto beam = [&](std::size_t which, const Vec3& a, const Vec3& b, const Color& color, double thick) {
            const Vec3 all = geometry::minus(b, a);
            const Turn turn{-std::atan2(all.y, std::hypot(all.x, all.z)) * degrees, std::atan2(all.x, all.z) * degrees, 0};
            put(which, {geometry::times(geometry::plus(a, b), 0.5), turn}, [&] {
                Look look{.parts = {}};
                look.parts.push_back({.size = {thick, thick, half}, .color = color});
                look.parts.push_back({.position = {0, 0, half / 2}, .size = {thick * 1.7, thick * 1.7, thick * 1.7}, .color = {0.42f, 0.43f, 0.46f}});
                return look;
            });
        };
        beam(0, from, elbow, one.kind->color, 0.2);
        beam(1, elbow, hand, one.kind->second, 0.14);
        if (one.hand.empty()) return drop(one.shown[2]);
        put(2, {geometry::minus(hand, {0, thingSize / 2, 0}), {}}, [&] { return Look{.color = belts_->colorOf(one.hand), .size = {thingSize, thingSize, thingSize}, .parts = {}}; });
    }
    // The place that is chosen in the menu of an arm.
    void showMark() {
        const MenuData* menu = interface_->menu();
        if (!menu || menu->name != placesMenu || interface_->chosen() >= listed_.size()) return drop(mark_);
        const BlockPlace& marked = listed_[interface_->chosen()];
        Scene& now = *scene();
        const Vec3 place = geometry::plus(inWorld(marked), {0, 0.5, 0});
        if (mark_ == 0 || !now.has(mark_)) {
            mark_ = now.add({place, {}});
            Look look{.parts = {}, .onTop = true, .glow = true};
            look.parts.push_back({.size = {1.06, 1.06, 1.06}, .color = {1, 0.84f, 0.3f}, .clear = 0.6f});
            rendering_->setLook(scene_, mark_, std::move(look));
        } else now.place(mark_, {place, {}});
    }

    // ---- Settings, as one line of text: what it moves ^ what an arm does where ----

    [[nodiscard]] static std::string settingsOf(const Handler& one) {
        std::string text;
        for (const auto& item : one.filter) text += item + ";";
        text += between;
        for (const auto& [place, use] : one.uses) text += textOfPlace(place) + (use == ArmUse::takes ? " takes;" : " puts;");
        return text;
    }
    void useSettings(const BlockPlace& at, Handler& one, const std::string& text) {
        const auto parts = pieces(text, between);
        if (parts.size() < 2) return;
        one.filter.clear();
        for (const auto& item : pieces(parts[0], ';')) {
            if (gameplay_->knowsItem(item)) one.filter.insert(item);
        }
        one.uses.clear();
        for (const auto& line : pieces(parts[1], ';')) {
            std::istringstream words(line);
            BlockPlace place;
            std::string use;
            if (words >> place.x >> place.y >> place.z >> use && (use == "takes" || use == "puts")) (void)setUse(at, place, use == "takes" ? ArmUse::takes : ArmUse::puts);
        }
    }

    // ---- Playing together ----

    // Does this here, or asks the host to. from is the player who wants it, or 0 for the one of this computer.
    void ask(const std::string& what, const BlockPlace& at, const std::string& rest = "") {
        if (guest()) network_->send(channel, what + " " + textOfPlace(at) + " " + rest);
        // A guest sees settings change at once, so that a quick second press goes on from there. The answer of the host counts.
        if (!guest() || what == "filter" || what == "use") act(what, at, rest, 0);
    }
    void giveBack(const std::string& item, int count, int from) {
        if (count <= 0) return;
        if (from == 0) (void)gameplay_->give(item, count);
        else network_->send(channel, "have 0 0 0 " + std::to_string(count) + " " + item, from);
    }
    void act(const std::string& what, const BlockPlace& at, const std::string& rest, int from) {
        const auto found = handlers_.find(at);
        if (what == "filter" && found != handlers_.end() && gameplay_->knowsItem(rest)) {
            auto items = found->second.filter;
            if (items.erase(rest) == 0) items.insert(rest);
            (void)setFilter(at, std::move(items));
        } else if (what == "use") {
            std::istringstream words(rest);
            BlockPlace place;
            int number = 0;
            if (words >> place.x >> place.y >> place.z >> number) (void)setUse(at, place, static_cast<ArmUse>(std::clamp(number, 0, 2)));
        } else if (what == "flip" && found != handlers_.end() && !found->second.kind->other.empty()) {
            if (const auto block = grid_->kinds().find(found->second.kind->other)) blocks_->setBlock(scene_, at, *block, grid_->turnAt(at));
        } else if (what == "put") {
            const auto [number, item] = firstWord(rest);
            const int count = static_cast<int>(std::clamp(numberIn(number).value_or(0), 0.0, 64.0));
            if (!gameplay_->knowsItem(item)) return;
            int left = count;
            while (left > 0 && belts_->isDepot(at) && belts_->lay(at, item)) --left;
            giveBack(item, left, from);
        } else if (what == "take" && belts_->isDepot(at)) {
            while (true) {
                const std::string item = belts_->lift(at, [&](const Belts::Lying& thing) { return rest.empty() || thing.item == rest; });
                if (item.empty()) break;
                giveBack(item, 1, from);
            }
        }
    }
    void hear(const ChannelHeard& letter) {
        std::istringstream words(letter.text);
        std::string what, rest;
        BlockPlace at;
        if (!(words >> what >> at.x >> at.y >> at.z)) return;
        std::getline(words >> std::ws, rest);
        if (guest()) {
            if (what == "state") {
                told_[at] = rest;
                if (const auto found = handlers_.find(at); found != handlers_.end()) useSettings(at, found->second, rest);
            }
            if (what == "have") {
                const auto [number, item] = firstWord(rest);
                if (gameplay_->knowsItem(item)) (void)gameplay_->give(item, static_cast<int>(std::clamp(numberIn(number).value_or(0), 0.0, 64.0)));
            }
            return;
        }
        const ObjectId who = network_->figure(letter.from);
        Scene& now = *scene();
        const Vec3 gap = who != 0 && now.has(who) ? geometry::minus(now.placement(who).position, inWorld(at)) : Vec3{1e9, 0, 0};
        if (std::hypot(gap.x, gap.y, gap.z) > reachesFrom) {
            const auto [number, item] = firstWord(rest);
            if (what == "put" && gameplay_->knowsItem(item)) giveBack(item, static_cast<int>(std::clamp(numberIn(number).value_or(0), 0.0, 64.0)), letter.from);
            return;
        }
        if (what != "look") act(what, at, rest, letter.from);
        network_->send(channel, "state " + textOfPlace(at) + " " + aboutIt(at), letter.from);
    }
    // For a guest: its settings, and what lies there.
    [[nodiscard]] std::string aboutIt(const BlockPlace& at) {
        const auto found = handlers_.find(at);
        std::string text = (found == handlers_.end() ? std::string(1, between) : settingsOf(found->second)) + between;
        for (const auto& [item, count] : piled(at)) text += std::to_string(count) + " " + item + ";";
        return text;
    }
    [[nodiscard]] std::map<std::string, int> piled(const BlockPlace& at) {
        std::map<std::string, int> all;
        if (!guest()) {
            for (const auto& thing : belts_->lying(at)) ++all[thing.item];
            return all;
        }
        const auto parts = pieces(told_[at], between);
        if (parts.size() != 3) return all;
        for (const auto& line : pieces(parts[2], ';')) {
            const auto [number, item] = firstWord(line);
            if (gameplay_->knowsItem(item)) all[item] = static_cast<int>(numberIn(number).value_or(0));
        }
        return all;
    }

    // ---- Menus ----

    [[nodiscard]] std::string titleOf(const std::string& item) const {
        const auto found = gameplay_->items().find(item);
        return say(found == gameplay_->items().end() || found->second.title.empty() ? item : found->second.title);
    }
    // items is for the second menu of an arm, with what it moves.
    void open(const BlockPlace& at, bool items = false) {
        const bool depot = belts_->isDepot(at);
        if (!depot && !handlers_.contains(at)) return;
        MenuData menu{.title = titleOf(grid_->kinds().kind(grid_->at(at)).name), .pauses = false, .atSide = true, .tabs = {}, .again = 0.5};
        if (depot) menu.tabs = {"Lies here", "Put down"};
        const bool places = !depot && !items && handlers_.at(at).kind->is == Is::arm;
        if (places) menu.name = placesMenu;
        menu.refill = [this, at, depot, places](MenuData& data) {
            data.choices.clear();
            data.text.clear();
            if (guest()) network_->send(channel, "look " + textOfPlace(at));
            if (depot) return fillDepot(data, at);
            const auto found = handlers_.find(at);
            if (found == handlers_.end()) {
                data.text = say("It is gone");
                return;
            }
            if (places) fillPlaces(data, at, found->second);
            else fillFilter(data, at, found->second);
        };
        interface_->open(std::move(menu));
    }
    void fillDepot(MenuData& data, const BlockPlace& at) {
        if (data.tab == 0) {
            const auto things = piled(at);
            if (things.empty()) data.text = say("Nothing lies here");
            if (things.size() > 1) data.choices.push_back({say("Take everything"), [this, at] { ask("take", at); }, false});
            for (const auto& [item, count] : things) data.choices.push_back({titleOf(item) + "   x" + std::to_string(count), [this, at, item = item] { ask("take", at, item); }, false});
            return;
        }
        for (const auto& [item, kind] : gameplay_->items()) {
            const int count = gameplay_->count(item);
            if (count < 1 || !kind.carried) continue;
            data.choices.push_back({titleOf(item) + "   x" + std::to_string(count), [this, at, item = item] {
                const int some = gameplay_->take(item, std::min(atOnce, gameplay_->count(item)));
                if (some > 0) ask("put", at, std::to_string(some) + " " + item);
            }, false});
        }
        if (data.choices.empty()) data.text = say("You carry nothing");
    }
    void fillFilter(MenuData& data, const BlockPlace& at, const Handler& one) {
        if (!one.kind->other.empty()) {
            MenuChoice line{say("Way"), [this, at] { ask("flip", at); }, false};
            line.value = [this, at] {
                const auto found = handlers_.find(at);
                return say(found != handlers_.end() && found->second.kind->is == Is::funnelIn ? "Puts into the chest" : "Takes out of the chest");
            };
            line.turned = [this, at](int) { ask("flip", at); };
            data.choices.push_back(std::move(line));
        }
        if (!one.kind->chooses) return;
        data.text = say(one.filter.empty() ? "Moves everything. Choose what it should move, and it leaves all else" : "Moves only what is chosen here");
        // What could be meant: what is chosen, what the player has, and what is in the chest.
        std::set<std::string> items = one.filter;
        for (const auto& [item, kind] : gameplay_->items()) {
            if (kind.carried && gameplay_->count(item) > 0) items.insert(item);
        }
        const auto look = [&](const BlockPlace& place) {
            if (const auto store = processing_->storeAt(place)) {
                for (const auto& [item, count] : processing_->state(*store).inside) items.insert(item);
            }
            for (const auto& thing : belts_->lying(place)) items.insert(thing.item);
        };
        if (one.kind->is == Is::arm) {
            for (const auto& [place, use] : one.uses) look(place);
        } else look(less(at, frontOf(at)));
        for (const auto& item : items) {
            MenuChoice line{titleOf(item), [this, at, item] { ask("filter", at, item); }, false};
            line.value = [this, at, item] { return filter(at).contains(item) ? say("Yes") : std::string("-"); };
            line.turned = [this, at, item](int) { ask("filter", at, item); };
            data.choices.push_back(std::move(line));
        }
    }
    void fillPlaces(MenuData& data, const BlockPlace& at, const Handler& one) {
        const int far_ = static_cast<int>(one.kind->reaches);
        std::set<BlockPlace> places;
        for (const auto& [place, use] : one.uses) places.insert(place);
        for (int x = -far_; x <= far_; ++x) {
            for (int y = -far_; y <= far_; ++y) {
                for (int z = -far_; z <= far_; ++z) {
                    const BlockPlace place{at.x + x, at.y + y, at.z + z};
                    if (place == at || farFrom(at, place) > one.kind->reaches) continue;
                    if (belts_->carries(place) || processing_->storeAt(place) == place) places.insert(place);
                }
            }
        }
        data.text = say(places.empty() ? "There is no chest, station, conveyor or depot in its reach" : "Say where it takes things from, and where it puts them. The chosen place is marked");
        std::vector<BlockPlace> sorted(places.begin(), places.end());
        std::stable_sort(sorted.begin(), sorted.end(), [&](const BlockPlace& a, const BlockPlace& b) { return farFrom(at, a) < farFrom(at, b); });
        for (const auto& place : sorted) {
            std::string where;
            const auto add = [&](int by, const char* more, const char* fewer) {
                if (by != 0) where += (where.empty() ? "" : ", ") + std::to_string(std::abs(by)) + " " + say(by > 0 ? more : fewer);
            };
            add(place.x - at.x, "east", "west");
            add(place.z - at.z, "south", "north");
            add(place.y - at.y, "up", "down");
            const auto next = [this, at, place](int by) { ask("use", at, textOfPlace(place) + " " + std::to_string((static_cast<int>(use(at, place)) + by + 3) % 3)); };
            MenuChoice line{titleOf(grid_->kinds().kind(grid_->at(place)).name) + "   " + where, [next] { next(1); }, false};
            line.value = [this, at, place] {
                const ArmUse now = use(at, place);
                return now == ArmUse::nothing ? std::string("-") : say(now == ArmUse::takes ? "Takes from it" : "Puts into it");
            };
            line.turned = next;
            data.choices.push_back(std::move(line));
        }
        listed_ = std::move(sorted);
        if (one.kind->chooses) data.choices.push_back({say("What it moves") + (one.filter.empty() ? "" : " (" + std::to_string(one.filter.size()) + ")"), [this, at] { open(at, true); }, false});
    }

    World* world_ = nullptr;
    Rendering* rendering_ = nullptr;
    Blocks* blocks_ = nullptr;
    Belts* belts_ = nullptr;
    Machines* machines_ = nullptr;
    Processing* processing_ = nullptr;
    Rotation* rotation_ = nullptr;
    Stations* stations_ = nullptr;
    Gameplay* gameplay_ = nullptr;
    Interface* interface_ = nullptr;
    Network* network_ = nullptr;
    Commands* commands_ = nullptr;
    GameParts* parts_ = nullptr;
    Project* project_ = nullptr;
    const BlockGrid* grid_ = nullptr;
    std::string scene_;
    std::vector<HandlerKind> kinds_;
    std::map<std::string, std::map<std::string, std::vector<std::string>>> recipes_; // of a press, by what they need
    std::map<BlockId, const HandlerKind*> kindOf_;
    std::map<BlockPlace, Handler> handlers_;   // that somebody built
    std::map<BlockPlace, BlockPlace> workedBy_; // the press above a place
    std::vector<ChannelHeard> letters_;
    std::map<BlockPlace, std::string> told_;   // on a guest, what the host said about each
    std::vector<BlockPlace> listed_;            // the lines of the menu of an arm
    ObjectId mark_ = 0;
    Subscription changed_, heard_;
};

} // namespace

std::unique_ptr<Module> makeHandling() { return std::make_unique<HandlingModule>(); }

} // namespace accursed
