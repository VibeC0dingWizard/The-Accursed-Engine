// Made by AI
#include "accursed/processing/processing.hpp"

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <deque>
#include <optional>
#include <random>
#include <set>
#include <sstream>
#include <tuple>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

#include "accursed/commands/commands.hpp"
#include "accursed/gameplay/gameplay.hpp"
#include "accursed/gameplay/stations.hpp"
#include "accursed/interface/interface.hpp"
#include "accursed/kernel/kernel.hpp"
#include "accursed/project/project.hpp"
#include "accursed/stations/stations.hpp"

namespace accursed {

namespace {

// ---- Numbers worth changing ----
constexpr double usualBudget = 0.002;   // seconds in each frame
constexpr std::size_t mostOrders = 99;  // that wait at one station
constexpr int fullAt = 64;              // of one thing it made, a station that goes on by itself stops
constexpr double lookAgain = 5;         // seconds until a condition is asked again
constexpr double mostReach = 64;        // meters from one pole to the next
constexpr std::size_t longest = 20000;  // blocks in one line
constexpr int atOnce = 10;              // things in or out of a chest

constexpr std::array<BlockPlace, 6> ways{BlockPlace{-1, 0, 0}, {1, 0, 0}, {0, -1, 0}, {0, 1, 0}, {0, 0, -1}, {0, 0, 1}};
BlockPlace beside(const BlockPlace& at, const BlockPlace& way) { return {at.x + way.x, at.y + way.y, at.z + way.z}; }

struct Hash {
    std::size_t operator()(const BlockPlace& p) const {
        return static_cast<std::size_t>(p.x) * 73856093u ^ static_cast<std::size_t>(p.y) * 19349663u ^ static_cast<std::size_t>(p.z) * 83492791u;
    }
};

enum class Carries { power, things };

// What can be in a station that nobody built. One [loot].
struct Loot {
    std::string station;
    double chance = 1;
    bool each = false;                      // every player finds their own
    int least = 1, most = 1;                // how many of the choices
    std::vector<std::vector<Amount>> choices;
};

struct Work {
    std::string station;
    std::vector<BlockPlace> parts;         // of the finished shape. Empty while it is not finished
    std::map<std::string, int> inside;
    std::deque<std::string> orders;        // what they need was already taken
    std::string running, kept, last, waits;
    double left = 0;                       // seconds of the running recipe, while it stands still
    double due = 0;                        // when it is done, while busy
    unsigned age = 0;                      // another number when an older moment in the list does not count any more
    bool busy = false, asked = false;
    double pace = 0;                       // of what drives it, or 0 when nothing does
    std::vector<int> nets;                 // of lines that carry things
    int power = 0;                         // the net it gets power from, or 0 when that is not known
    bool handed = false;                   // what it works on was handed to it, and goes back there
    std::vector<std::string> finished;     // of that
};

// Everything that is joined by lines.
struct Net {
    Carries carries = Carries::things;
    std::vector<BlockPlace> lines, works, stores;
    // Things: who has some of an item, and who waits for it.
    std::map<std::string, std::set<BlockPlace>> has;
    std::map<std::string, std::deque<BlockPlace>> wants;
    // Power
    double gives = 0, uses = 0;
    std::deque<BlockPlace> waiting;
};

class ProcessingModule final : public Module, public Processing, public WorkingStations, public GamePart {
public:
    ModuleInfo info() const override {
        return {"AI_accursed-processing", {0, 1}, {{"processing", {1, 5}}}, {{"blocks", {1, 3}}, {"commands", {1, 1}}, {"game parts", {1, 0}}, {"interface", {1, 4}}, {"gameplay", {1, 5}}, {"stations", {1, 1}}}};
    }

    void start(Kernel& kernel) override {
        blocks_ = &kernel.get<Blocks>();
        commands_ = &kernel.get<Commands>();
        interface_ = &kernel.get<Interface>();
        gameplay_ = &kernel.get<Gameplay>();
        stations_ = &kernel.get<Stations>();
        parts_ = &kernel.get<GameParts>();
        parts_->add(*this);
        gameplay_->useWork(this);
        messages_ = &kernel.messages();
        changes_ = kernel.messages().subscribe<BlockChanged>([this](const BlockChanged& change) {
            if (change.scene == scene_ && grid_) changed(change.place, change.block);
        });
        commands_->addReader([this](const std::string& name, const Doer&) -> std::optional<std::string> {
            if (name == "stations working") return std::to_string(working());
            return std::nullopt;
        });
        kernel.provide<Processing>(*this);
    }
    void stop() noexcept override {
        gameplay_->useWork(nullptr);
        parts_->remove(*this);
        changes_.reset();
        project_ = nullptr;
        forget();
        lines_.clear();
        slow_.clear();
        loot_.clear();
    }

    // ---- The contract ----

    void setDriven(std::set<std::string> stations) override { driven_ = std::move(stations); }
    void drive(const BlockPlace& at, double pace) override {
        Work* work = workAt(at);
        if (!work || work->pace == pace) return;
        if (work->busy) halt(*work); // with the old pace, because that is how long it has worked
        work->pace = pace;
        ask(at, *work);
    }

    WorkState state(const BlockPlace& at) const override {
        const auto found = works_.find(at);
        if (found == works_.end()) return {};
        const Work& work = found->second;
        return {work.running, partOf(work), work.kept, work.orders.size(), work.waits, work.inside};
    }
    int put(const BlockPlace& at, const std::string& item, int count) override {
        Work* work = workAt(at);
        if (!work || !gameplay_->knowsItem(item)) return 0;
        const StationKind& kind = kindOf(*work);
        if (count < 0) {
            const int taken = std::min(-count, insideOf(*work, item));
            change(at, *work, item, -taken);
            return -taken;
        }
        if (const int most = roomFor(kind, item); most > 0) count = std::min(count, std::max(most - filled(*work, item), 0));
        change(at, *work, item, count);
        return count;
    }
    std::optional<BlockPlace> storeAt(const BlockPlace& at) override {
        if (!grid_) return std::nullopt;
        const auto station = stationAt(at);
        if (!station || kindOf(works_.at(*station)).holds <= 0) return std::nullopt;
        return station;
    }
    std::string ready(const BlockPlace& at) override {
        return readyOf(at, [](const std::string&) { return true; });
    }
    std::string readyOf(const BlockPlace& at, const std::function<bool(const std::string&)>& wanted) override {
        const Work* work = workAt(at);
        if (!work) return "";
        const auto& recipes = slow_.at(work->station);
        for (const auto& [item, count] : work->inside) {
            if (count <= 0 || !carried(item)) continue;
            // What a station still needs for its own work stays inside.
            if ((recipes.empty() || (makesIt(recipes, item) && !needsIt(recipes, item))) && wanted(item)) return item;
        }
        return "";
    }
    bool takes(const BlockPlace& at, const std::string& item) override {
        const Work* work = workAt(at);
        if (!work || !gameplay_->knowsItem(item) || (!slow_.at(work->station).empty() && !needsIt(slow_.at(work->station), item))) return false;
        const int most = roomFor(kindOf(*work), item);
        return most <= 0 || filled(*work, item) < most;
    }
    bool bring(const BlockPlace& at, const std::string& item) override { return takes(at, item) && put(at, item, 1) == 1; }
    bool enough(const BlockPlace& at, const std::string& recipe, const std::map<std::string, int>& brought) override {
        Work* work = workAt(at);
        if (!work || work->parts.empty() || !does(*work, recipe)) return false;
        const RecipeKind& kind = gameplay_->recipes().at(recipe);
        if (!allowed(kind, at)) return false;
        const auto rest = restOf(kind, brought);
        return std::all_of(rest.begin(), rest.end(), [&](const Amount& need) { return reachable(at, *work, need.item) >= need.count; });
    }
    bool begin(const BlockPlace& at, const std::string& recipe, const std::map<std::string, int>& brought) override {
        if (!enough(at, recipe, brought)) return false;
        Work& work = works_.at(at);
        if (!work.running.empty() || !work.orders.empty()) return false;
        for (const auto& need : restOf(gameplay_->recipes().at(recipe), brought)) (void)collect(at, need.item, need.count);
        work.running = recipe;
        work.left = lengthOf(work);
        work.handed = true;
        ask(at, work);
        return true;
    }
    std::vector<std::string> finished(const BlockPlace& at) override {
        const auto found = works_.find(at);
        return found == works_.end() ? std::vector<std::string>{} : std::exchange(found->second.finished, {});
    }
    std::vector<std::pair<BlockPlace, BlockPlace>> wires() const override {
        std::vector<std::pair<BlockPlace, BlockPlace>> all;
        for (const auto& pole : poles_) {
            for (const auto& other : wiredTo(pole)) {
                if (pole < other) all.emplace_back(pole, other);
            }
        }
        return all;
    }
    bool keep(const BlockPlace& at, const std::string& recipe) override {
        Work* work = workAt(at);
        if (!work || (!recipe.empty() && !does(*work, recipe))) return false;
        work->kept = recipe;
        if (!recipe.empty()) work->last = recipe;
        ask(at, *work);
        return true;
    }
    void told(const BlockPlace& at, const std::map<std::string, int>& inside, const std::string& item, int asked, int moved) override {
        if (gameplay_->knowsItem(item)) {
            // What did not fit comes back to the player, and what they cannot hold goes back in.
            if (asked > 0 && moved < asked) (void)gameplay_->give(item, asked - moved);
            if (moved < 0) {
                const int held = gameplay_->give(item, -moved);
                if (held < -moved) messages_->publish(StoreAsked{at, item, -moved - held});
            }
        }
        if (Work* work = workAt(at)) {
            work->inside.clear();
            for (const auto& [name, count] : inside) {
                if (gameplay_->knowsItem(name) && count > 0) work->inside[name] = count;
            }
        }
    }
    std::map<std::string, int> emptied(const BlockPlace& at) override {
        std::map<std::string, int> all;
        Work* work = workAt(at);
        if (!work) return all;
        for (const auto& [item, count] : std::map(work->inside)) {
            if (!carried(item)) continue;
            all[item] = count;
            change(at, *work, item, -count);
        }
        return all;
    }
    std::map<std::string, int> insideFor(const std::string& player, const BlockPlace& at) override {
        if (auto* own = ownOf(player, at)) return *own;
        return state(at).inside;
    }
    int putFor(const std::string& player, const BlockPlace& at, const std::string& item, int count) override {
        auto* own = ownOf(player, at);
        if (!own) return put(at, item, count);
        if (!gameplay_->knowsItem(item)) return 0;
        const auto there = own->find(item);
        int all = 0;
        for (const auto& [name, some] : *own) all += some;
        // Never less than what is there, and never more than it holds.
        count = count < 0 ? -std::min(-count, there == own->end() ? 0 : there->second) : std::min(count, std::max(stations_->kinds().at(works_.at(at).station).holds - all, 0));
        if (((*own)[item] += count) <= 0) own->erase(item);
        return count;
    }
    std::map<std::string, int> emptiedFor(const std::string& player, const BlockPlace& at) override {
        auto* own = ownOf(player, at);
        return own ? std::exchange(*own, {}) : emptied(at);
    }
    std::size_t working() const override { return working_; }
    void setBudget(double seconds) override { budget_ = std::max(seconds, 0.0); }

    // ---- What the crafting menu asks ----

    int within(const std::string& item, const std::string& recipe, const std::optional<Vec3>& at) const override {
        auto* self = const_cast<ProcessingModule*>(this); // it may be the first time that somebody looks at this station
        const auto place = placeFor(recipe, at);
        return place ? self->reachable(*place, *self->workAt(*place), item) : 0;
    }
    bool can(const std::string& recipe, const std::optional<Vec3>& at) const override {
        const auto place = placeFor(recipe, at);
        if (!place) return false;
        auto* self = const_cast<ProcessingModule*>(this);
        Work& work = *self->workAt(*place);
        if (work.orders.size() >= mostOrders) return false;
        const auto& needs = gameplay_->recipes().at(recipe).needs;
        return std::all_of(needs.begin(), needs.end(), [&](const Amount& need) { return gameplay_->countOf(need.item) + self->reachable(*place, work, need.item) >= need.count; });
    }
    bool order(const std::string& recipe, const std::optional<Vec3>& at) override {
        if (guest()) {
            interface_->say(interface_->translate("Only the host can use this for now"));
            return false;
        }
        if (!can(recipe, at)) return false;
        const BlockPlace place = *placeFor(recipe, at);
        const RecipeKind& kind = gameplay_->recipes().at(recipe);
        // With nothing to put in, there is no reason to ask for it again and again.
        if (kind.needs.empty()) return keep(place, recipe);
        for (const auto& need : kind.needs) {
            const int found = collect(place, need.item, need.count);
            if (found < need.count) (void)gameplay_->take(need.item, need.count - found);
        }
        Work& work = works_.at(place);
        work.orders.push_back(recipe);
        work.last = recipe;
        ask(place, work);
        return true;
    }
    bool open(const std::string& station, const Vec3& at) override {
        const auto kind = stations_->kinds().find(station);
        const BlockPlace place = blockAt(at);
        if (kind == stations_->kinds().end() || kind->second.holds + kind->second.holdsMelted == 0 || !workAt(place)) return false;
        showStore(place);
        return true;
    }
    void fill(MenuData& menu, const std::string&, const Vec3& at) override {
        const BlockPlace place = blockAt(at);
        Work* work = workAt(place);
        if (!work) return;
        menu.pauses = false;
        menu.again = 0.5;
        menu.text = about(place, *work) + (menu.choices.empty() ? "\n" + menu.text : "");
        std::vector<MenuChoice> first;
        if (std::any_of(work->inside.begin(), work->inside.end(), [&](const auto& one) { return carried(one.first); })) first.push_back({say("Take what is inside"), [this, place] { takeAll(place); }, false});
        if (!work->last.empty() && !gameplay_->recipes().at(work->last).title.empty()) {
            MenuChoice line{say("Go on by itself") + ": " + say(gameplay_->recipes().at(work->last).title), {}, false};
            line.value = [this, place] { return say(state(place).kept.empty() ? "Off" : "On"); };
            line.turned = [this, place](int) {
                const auto found = works_.find(place);
                if (found != works_.end() && !guest()) (void)keep(place, found->second.kept.empty() ? found->second.last : "");
            };
            first.push_back(std::move(line));
        }
        if (std::any_of(work->inside.begin(), work->inside.end(), [&](const auto& one) { return !carried(one.first); })) first.push_back({say("Pour away what is melted"), [this, place] { pourAway(place); }, false});
        menu.choices.insert(menu.choices.begin(), std::make_move_iterator(first.begin()), std::make_move_iterator(first.end()));
    }

    // ---- As a part of the game ----

    std::vector<std::string> sections() const override { return {"line", "loot"}; }

    void load(const GameData& game) override {
        std::map<std::string, Carries> lines;
        std::map<std::string, double> reaches;
        for (const auto& [scene, section] : game.others) {
            if (section.kind != "line") continue;
            const auto wrong = [&section = section](const std::string& what) { throw ProjectError(section.file, section.line, what); };
            if (section.name.empty()) wrong("This needs the name of a block, such as [line cable]");
            if (lines.contains(section.name)) wrong("There are two of these named '" + section.name + "'");
            Fields fields(section);
            const std::string carries = lowercase(fields.text("carries", ""));
            if (carries != "power" && carries != "things") wrong("'carries' should be power or things");
            if (const double far_ = fields.number("reaches", 0); far_ != 0) {
                if (carries != "power") wrong("Only a line with 'carries = power' can have 'reaches'");
                if (!(far_ >= 2 && far_ <= 64)) wrong("'reaches' should be from 2 to 64 meters");
                reaches[section.name] = far_;
            }
            fields.finish();
            const bool there = std::any_of(game.scenes.begin(), game.scenes.end(), [&](const auto& scene_) { return scene_.second.landscape && scene_.second.landscape->kinds->find(section.name); });
            if (!there) wrong("There is no [block " + section.name + "]");
            lines[section.name] = carries == "power" ? Carries::power : Carries::things;
        }
        std::vector<Loot> loot;
        for (const auto& [scene, section] : game.others) {
            if (section.kind != "loot") continue;
            const auto wrong = [&section = section](const std::string& what) { throw ProjectError(section.file, section.line, what); };
            Fields fields(section);
            Loot made{.station = fields.text("station", section.name), .chance = fields.number("chance", 1), .each = fields.yes("each player", false)};
            if (made.station.empty()) wrong("Say which station has it, such as: station = old chest");
            if (made.chance < 0 || made.chance > 1) wrong("'chance' should be from 0 to 1");
            const std::string picks = fields.text("picks", "1");
            const auto to = picks.find(" to ");
            const auto least = numberIn(trimmed(picks.substr(0, to))), most = to == std::string::npos ? least : numberIn(trimmed(picks.substr(to + 4)));
            if (!least || !most || *least < 0 || *most < *least || *most > 1000 || *least != std::floor(*least) || *most != std::floor(*most)) wrong("'picks' should be a whole number, or two such as: 2 to 4");
            made.least = static_cast<int>(*least);
            made.most = static_cast<int>(*most);
            std::istringstream choices(fields.text("one of", ""));
            for (std::string choice; std::getline(choices, choice, '|');) {
                std::vector<Amount> things;
                std::istringstream pieces(choice);
                for (std::string piece; std::getline(pieces, piece, ',');) {
                    const auto [first, item] = firstWord(trimmed(piece));
                    if (trimmed(piece).empty()) continue;
                    const auto count = numberIn(first);
                    if (!count || *count < 1 || *count > 1e6 || *count != std::floor(*count) || item.empty()) wrong("'" + trimmed(piece) + "' should be a number and an item, such as 2 iron");
                    if (!gameplay_->knowsItem(item)) wrong("There is no [item " + item + "]");
                    things.push_back({item, static_cast<int>(*count)});
                }
                made.choices.push_back(std::move(things)); // one without anything is bad luck
            }
            if (made.choices.empty()) wrong("Say what can be in there, such as: one of = 2 iron | 1 gold, 3 bread");
            fields.finish();
            loot.push_back(std::move(made));
            lootAt_.emplace_back(section.file, section.line);
        }
        lines_ = std::move(lines);
        reaches_ = std::move(reaches);
        loot_ = std::move(loot);
        lootAt_.erase(lootAt_.begin(), lootAt_.end() - static_cast<std::ptrdiff_t>(loot_.size())); // only those of these files
    }
    void check(const GameData&) override {
        slow_.clear();
        for (const auto& [name, station] : stations_->kinds()) {
            std::set<std::string> mine;
            for (const auto& [recipe, kind] : gameplay_->recipes()) {
                if (kind.seconds > 0 && std::any_of(kind.stations.begin(), kind.stations.end(), [&, name = name](const std::string& wanted) { return stations_->makes(name, wanted); })) mine.insert(recipe);
            }
            if (!mine.empty() || station.givesPower > 0 || station.holds + station.holdsMelted > 0) slow_[name] = std::move(mine);
        }
        for (std::size_t i = 0; i < loot_.size(); ++i) {
            const auto station = stations_->kinds().find(loot_[i].station);
            if (station == stations_->kinds().end() || station->second.holds == 0) throw ProjectError(lootAt_[i].first, lootAt_[i].second, "There is no [station " + loot_[i].station + "] with 'holds' for this");
            for (const auto& choice : loot_[i].choices) {
                for (const auto& amount : choice) {
                    if (!gameplay_->knowsItem(amount.item)) throw ProjectError(lootAt_[i].first, lootAt_[i].second, "There is no [item " + amount.item + "]"); // also not worked like that
                }
            }
        }
        for (const auto& [name, recipe] : gameplay_->recipes()) {
            if (recipe.seconds > 0) {
                if (std::none_of(slow_.begin(), slow_.end(), [&, name = name](const auto& one) { return one.second.contains(name); })) throw ProjectError("[recipe " + name + "]: With 'seconds' it needs a 'station' that has a [station]");
                continue;
            }
            for (const auto* list : {&recipe.needs, &recipe.makes}) {
                for (const auto& amount : *list) {
                    if (!carried(amount.item) && !gameplay_->items().at(amount.item).group) throw ProjectError("[recipe " + name + "]: Nobody can carry '" + amount.item + "', so this needs 'seconds' and a 'station'");
                }
            }
        }
    }

    void enter(Project& project, const RunningScene& scene) override {
        project_ = &project;
        forget();
        scene_ = scene.name;
        grid_ = slow_.empty() ? nullptr : blocks_->find(scene_);
        if (!grid_) return;
        for (const auto& [name, mine] : slow_) {
            if (const auto block = grid_->kinds().find(stations_->kinds().at(name).block)) stationOf_[*block] = name;
        }
        for (const auto& [name, carries] : lines_) {
            if (const auto block = grid_->kinds().find(name)) lineOf_[*block] = carries;
        }
        for (const auto& [name, far_] : reaches_) {
            if (const auto block = grid_->kinds().find(name)) reachOf_[*block] = far_;
        }
        for (const auto& [place, change] : grid_->changes()) {
            if (reachOf_.contains(change.block)) poles_.insert(place);
        }
    }
    void leave() override {
        scene_.clear();
        forget();
    }

    void save(SaveData& to) const override {
        for (const auto& at : looted_) to["looted"][std::to_string(at.x) + " " + std::to_string(at.y) + " " + std::to_string(at.z)] = "yes";
        for (const auto& [at, players] : own_) {
            for (const auto& [player, things] : players) {
                std::string text;
                for (const auto& [item, count] : things) text += std::to_string(count) + " " + item + ";";
                to["own chests"][std::to_string(at.x) + " " + std::to_string(at.y) + " " + std::to_string(at.z) + " " + player] = text;
            }
        }
        for (const auto& [at, work] : works_) {
            if (work.inside.empty() && work.orders.empty() && work.running.empty() && work.kept.empty() && work.last.empty() && work.finished.empty()) continue;
            std::string text = work.running + "|" + textOf(work.busy ? std::max(work.due - now_, 0.0) * paceOf(work) : work.left) + "|" + work.kept + "|" + work.last + "|";
            for (const auto& order : work.orders) text += order + ";";
            text += "|";
            for (const auto& [item, count] : work.inside) text += std::to_string(count) + " " + item + ";";
            if (work.handed || !work.finished.empty()) {
                text += work.handed ? "|handed;" : "|;";
                for (const auto& item : work.finished) text += item + ";";
            }
            to["stations"][std::to_string(at.x) + " " + std::to_string(at.y) + " " + std::to_string(at.z)] = text;
        }
    }
    void restore(const SaveData& from) override {
        settled_ = true;
        if (const auto known = from.find("looted"); known != from.end()) {
            for (const auto& [name, yes] : known->second) {
                std::istringstream place(name);
                BlockPlace at;
                if (place >> at.x >> at.y >> at.z) looted_.insert(at);
            }
        }
        if (const auto known = from.find("own chests"); known != from.end()) {
            for (const auto& [name, text] : known->second) {
                std::istringstream place(name), things(text);
                BlockPlace at;
                std::string player;
                if (!(place >> at.x >> at.y >> at.z) || !std::getline(place >> std::ws, player)) continue;
                auto& own = own_[at][player];
                for (std::string thing; std::getline(things, thing, ';');) {
                    const auto [count, item] = firstWord(thing);
                    if (gameplay_->knowsItem(item)) own[item] = static_cast<int>(std::clamp(numberIn(count).value_or(0), 0.0, 1e6));
                }
            }
        }
        const auto group = from.find("stations");
        if (!grid_ || group == from.end()) return;
        const auto pieces = [](const std::string& text, char between) {
            std::vector<std::string> all(1);
            for (const char letter : text) {
                if (letter == between) all.emplace_back();
                else all.back() += letter;
            }
            return all;
        };
        for (const auto& [name, text] : group->second) {
            std::istringstream place(name);
            BlockPlace at;
            const auto parts = pieces(text, '|');
            if (!(place >> at.x >> at.y >> at.z) || parts.size() < 6 || parts.size() > 7) continue;
            Work* work = workAt(at);
            if (!work) continue;
            const auto known = [&](const std::string& recipe) { return does(*work, recipe) ? recipe : std::string(); };
            work->running = known(parts[0]);
            work->left = std::max(numberIn(parts[1]).value_or(0), 0.0);
            work->kept = known(parts[2]);
            work->last = known(parts[3]);
            for (const auto& order : pieces(parts[4], ';')) {
                if (!known(order).empty()) work->orders.push_back(order);
            }
            for (const auto& thing : pieces(parts[5], ';')) {
                const auto [count, item] = firstWord(thing);
                if (gameplay_->knowsItem(item)) change(at, *work, item, static_cast<int>(std::clamp(numberIn(count).value_or(0), 0.0, 1e6)));
            }
            if (parts.size() == 7) {
                const auto rest = pieces(parts[6], ';');
                work->handed = rest.front() == "handed" && !work->running.empty();
                for (std::size_t i = 1; i < rest.size(); ++i) {
                    if (gameplay_->knowsItem(rest[i])) work->finished.push_back(rest[i]);
                }
            }
            ask(at, *work);
        }
    }

    void tick(double seconds) override {
        nearKnown_ = false;
        settled_ = true;
        if (!project_ || project_->paused() || !grid_ || guest()) return;
        const auto began = std::chrono::steady_clock::now();
        const auto late = [&] { return std::chrono::duration<double>(std::chrono::steady_clock::now() - began).count() >= budget_; };
        // Only when everything of this moment is done, the clock goes on.
        double left = std::min(seconds, 0.25);
        for (int turns = 1; grid_; ++turns) {
            if (!asked_.empty()) {
                const BlockPlace at = asked_.front();
                asked_.pop_front();
                look(at);
            } else if (!timed_.empty() && std::get<0>(*timed_.begin()) <= now_ + left) {
                const auto [due, order, at, age] = *timed_.begin();
                timed_.erase(timed_.begin());
                left -= std::max(due - now_, 0.0);
                now_ = std::max(now_, due);
                happen(at, age);
            } else {
                now_ += left;
                return;
            }
            if (turns % 16 == 0 && late()) return;
        }
    }

private:
    void forget() {
        works_.clear();
        looted_.clear();
        own_.clear();
        settled_ = false;
        partOf_.clear();
        nets_.clear();
        netOf_.clear();
        asked_.clear();
        timed_.clear();
        unfinished_.clear();
        stationOf_.clear();
        lineOf_.clear();
        reachOf_.clear();
        poles_.clear();
        near_.clear();
        nearKnown_ = false;
        grid_ = nullptr;
        now_ = 0;
        order_ = 0;
        working_ = 0;
    }
    [[nodiscard]] bool guest() const { return commands_->read("network", {}).value_or("") == "guest"; }
    [[nodiscard]] std::string say(const std::string& text) const { return interface_->translate(text); }
    [[nodiscard]] bool carried(const std::string& item) const {
        const auto found = gameplay_->items().find(item);
        return found == gameplay_->items().end() || found->second.carried;
    }
    [[nodiscard]] const StationKind& kindOf(const Work& work) const { return stations_->kinds().at(work.station); }
    [[nodiscard]] bool does(const Work& work, const std::string& recipe) const { return slow_.at(work.station).contains(recipe); }
    // It gives power all the time, because there is nothing for it to do.
    [[nodiscard]] bool alwaysGives(const Work& work) const { return kindOf(work).givesPower > 0 && slow_.at(work.station).empty(); }
    [[nodiscard]] bool makesIt(const std::set<std::string>& recipes, const std::string& item) const {
        return std::any_of(recipes.begin(), recipes.end(), [&](const std::string& name) {
            const auto& makes = gameplay_->recipes().at(name).makes;
            return std::any_of(makes.begin(), makes.end(), [&](const auto& amount) { return amount.item == item; });
        });
    }
    [[nodiscard]] bool needsIt(const std::set<std::string>& recipes, const std::string& item) const {
        return std::any_of(recipes.begin(), recipes.end(), [&](const std::string& name) {
            const auto& needs = gameplay_->recipes().at(name).needs;
            return std::any_of(needs.begin(), needs.end(), [&](const auto& amount) {
                const auto fitting = gameplay_->fitting(amount.item);
                return std::find(fitting.begin(), fitting.end(), item) != fitting.end();
            });
        });
    }
    // What a recipe still needs besides this.
    [[nodiscard]] std::vector<Amount> restOf(const RecipeKind& recipe, std::map<std::string, int> brought) const {
        std::vector<Amount> rest;
        for (Amount need : recipe.needs) {
            for (const auto& item : gameplay_->fitting(need.item)) {
                const auto some = brought.find(item);
                if (some == brought.end()) continue;
                const int used = std::min(some->second, need.count);
                some->second -= used;
                need.count -= used;
            }
            if (need.count > 0) rest.push_back(need);
        }
        return rest;
    }
    [[nodiscard]] static int insideOf(const Work& work, const std::string& item) {
        const auto found = work.inside.find(item);
        return found == work.inside.end() ? 0 : found->second;
    }
    [[nodiscard]] int roomFor(const StationKind& kind, const std::string& item) const { return carried(item) ? kind.holds : kind.holdsMelted; }
    // Of everything in there that takes the same room.
    [[nodiscard]] int filled(const Work& work, const std::string& item) const {
        int all = 0;
        for (const auto& [name, count] : work.inside) all += carried(name) == carried(item) ? count : 0;
        return all;
    }
    [[nodiscard]] double lengthOf(const Work& work) const { return gameplay_->recipes().at(work.running).seconds / kindOf(work).speed; }
    [[nodiscard]] double partOf(const Work& work) const {
        if (work.running.empty()) return 0;
        const double left = work.busy ? (work.due - now_) * paceOf(work) : work.left;
        return std::clamp(1 - left / lengthOf(work), 0.0, 1.0);
    }
    [[nodiscard]] Doer doer(const BlockPlace& at) const { return {scene_, project_ ? project_->player() : 0, 0, Vec3{static_cast<double>(at.x), at.y + 0.5, grid_->flat() ? 0.0 : at.z}}; }

    // ---- What is where ----

    // The station with its block at this place. It gets to know it when somebody first asks.
    Work* workAt(const BlockPlace& at) {
        const auto found = works_.find(at);
        if (found != works_.end()) return &found->second;
        if (!grid_) return nullptr;
        const auto kind = stationOf_.find(grid_->at(at));
        if (kind == stationOf_.end()) return nullptr;
        Work& work = works_[at];
        work.station = kind->second;
        measure(at, work);
        // Before anything around it is told, or a row of old chests would open each other one inside the other.
        if (!grid_->changes().contains(at)) work.inside = findLoot(at, work.station);
        dropNear(at, work);
        ask(at, work);
        return &work;
    }
    // What the land put in there, once. The same world always has the same in the same place.
    std::map<std::string, int> findLoot(const BlockPlace& at, const std::string& station) {
        if (guest() || std::none_of(loot_.begin(), loot_.end(), [&](const Loot& one) { return one.station == station; }) || !looted_.insert(at).second) return {};
        return rollLoot(at, station, "");
    }
    // What this player has in a chest of the land where everybody finds their own, or null when it is like any other.
    std::map<std::string, int>* ownOf(const std::string& player, const BlockPlace& at) {
        const Work* work = workAt(at);
        if (guest() || !work || player.empty() || grid_->changes().contains(at)) return nullptr;
        if (std::none_of(loot_.begin(), loot_.end(), [&](const Loot& one) { return one.each && one.station == work->station; })) return nullptr;
        auto& all = own_[at];
        const auto found = all.find(player);
        return &(found != all.end() ? found : all.emplace(player, rollLoot(at, work->station, player)).first)->second;
    }
    std::map<std::string, int> rollLoot(const BlockPlace& at, const std::string& station, const std::string& player) const {
        std::map<std::string, int> all;
        const auto part = [](int number) { return static_cast<std::uint32_t>(number); };
        std::vector<std::uint32_t> from{worldSeed(), part(at.x), part(at.y), part(at.z)};
        for (const char letter : player) from.push_back(static_cast<unsigned char>(letter));
        std::seed_seq mix(from.begin(), from.end());
        std::mt19937 random(mix);
        const int room = stations_->kinds().at(station).holds;
        int filled = 0;
        for (const auto& loot : loot_) {
            if (loot.station != station) continue;
            const double luck = static_cast<double>(random()) / 4294967296.0;
            const int picks = loot.least + static_cast<int>(random() % static_cast<unsigned>(loot.most - loot.least + 1));
            if (luck >= loot.chance) continue;
            // Like cards: none comes twice before all of them came once.
            std::vector<std::size_t> cards;
            for (int i = 0; i < picks; ++i) {
                if (cards.empty()) {
                    for (std::size_t card = 0; card < loot.choices.size(); ++card) cards.push_back(card);
                }
                const std::size_t chosen = random() % cards.size();
                for (const auto& thing : loot.choices[cards[chosen]]) {
                    const int some = std::min(thing.count, room - filled);
                    if (some <= 0) continue;
                    all[thing.item] += some;
                    filled += some;
                }
                cards.erase(cards.begin() + static_cast<std::ptrdiff_t>(chosen));
            }
        }
        return all;
    }
    [[nodiscard]] std::uint32_t worldSeed() const {
        return project_ ? static_cast<std::uint32_t>(std::clamp(numberIn(commands_->read("seed", {}).value_or("")).value_or(1), 0.0, 4294967295.0)) : 1;
    }
    // The block that was there before anybody changed anything.
    [[nodiscard]] BlockId landAt(const BlockPlace& at) const {
        std::array<BlockId, chunkSize> column{};
        const BlockPlace chunk = BlockGrid::chunkOf(at);
        grid_->landscape().column(at.x, at.z, chunk.y * chunkSize, column);
        return column[static_cast<std::size_t>(at.y - chunk.y * chunkSize)];
    }
    // Finds out whether it is finished, and where its blocks are.
    void measure(const BlockPlace& at, Work& work) {
        for (const auto& part : work.parts) partOf_.erase(part);
        work.parts = stations_->places(work.station, at);
        if (work.parts.empty()) unfinished_.insert(at);
        else unfinished_.erase(at);
        for (const auto& part : work.parts) partOf_[part] = at;
    }
    // The place of the station that this block belongs to.
    [[nodiscard]] std::optional<BlockPlace> stationAt(const BlockPlace& at) {
        if (const auto part = partOf_.find(at); part != partOf_.end()) return part->second;
        return workAt(at) ? std::optional(at) : std::nullopt;
    }
    [[nodiscard]] std::optional<Carries> lineAt(const BlockPlace& at) const {
        const auto found = lineOf_.find(grid_->at(at));
        return found == lineOf_.end() ? std::nullopt : std::optional(found->second);
    }
    template <typename Each>
    void around(const Work& work, const BlockPlace& at, const Each& each) const {
        const std::vector<BlockPlace> parts = work.parts.empty() ? std::vector{at} : work.parts;
        for (const auto& part : parts) {
            for (const auto& way : ways) {
                const BlockPlace next = beside(part, way);
                const auto own = partOf_.find(next);
                if (next != at && (own == partOf_.end() || own->second != at)) each(next);
            }
        }
    }
    // The stations that touch it, each once.
    [[nodiscard]] std::vector<BlockPlace> touching(const BlockPlace& at) {
        std::vector<BlockPlace> all;
        const Work own = {.station = {}, .parts = works_.at(at).parts}; // a copy, because looking can find more stations
        around(own, at, [&](const BlockPlace& next) {
            const auto other = stationAt(next);
            if (other && *other != at && std::find(all.begin(), all.end(), *other) == all.end()) all.push_back(*other);
        });
        return all;
    }

    void changed(const BlockPlace& at, BlockId block) {
        nearKnown_ = false;
        // Nobody had looked into this one yet.
        if (settled_ && !loot_.empty() && !works_.contains(at) && !looted_.contains(at) && !guest()) {
            if (const auto was = stationOf_.find(landAt(at)); was != stationOf_.end()) {
                for (const auto& [item, count] : findLoot(at, was->second)) (void)gameplay_->give(item, count);
            }
        }
        const auto known = works_.find(at);
        if (known != works_.end()) {
            const auto kind = stationOf_.find(block);
            if (kind != stationOf_.end() && kind->second == known->second.station) return;
            takeDown(at);
        } else if (const auto part = partOf_.find(at); part != partOf_.end()) {
            const BlockPlace core = part->second;
            Work& work = works_.at(core);
            dropNear(core, work);
            measure(core, work);
            dropNear(core, work);
            ask(core, work);
        }
        for (const auto& core : std::vector<BlockPlace>(unfinished_.begin(), unfinished_.end())) {
            if (std::abs(core.x - at.x) > 16 || std::abs(core.y - at.y) > 16 || std::abs(core.z - at.z) > 16) continue;
            Work& work = works_.at(core);
            measure(core, work);
            if (work.parts.empty()) continue;
            dropNear(core, work);
            ask(core, work);
        }
        // A pole joins others that are not next to it.
        const bool wasPole = poles_.erase(at) > 0, isPole = reachOf_.contains(block);
        if (wasPole || isPole) {
            // Any of these can have a wire to another one now, so all of their nets are looked at again.
            for (const auto& pole : std::vector<BlockPlace>(polesNear(at, 2 * mostReach))) {
                if (const auto net = netOf_.find(pole); net != netOf_.end()) drop(net->second);
            }
            if (isPole) poles_.insert(at);
        }
        // Lines and stations next to it may be joined in another way now.
        if (const auto own = netOf_.find(at); own != netOf_.end()) drop(own->second);
        const bool joins = lineOf_.contains(block);
        if (joins) {
            for (const auto& way : ways) {
                const BlockPlace next = beside(at, way);
                if (const auto net = netOf_.find(next); net != netOf_.end()) drop(net->second);
                if (const auto station = stationAt(next)) {
                    Work& work = works_.at(*station);
                    dropPower(work);
                    ask(*station, work);
                }
            }
        }
        (void)workAt(at);
    }
    // Somebody took it away. What was inside is for the player.
    void takeDown(const BlockPlace& at) {
        own_.erase(at);
        Work gone = works_.at(at);
        if (gone.busy) --working_;
        dropNear(at, works_.at(at));
        for (const auto& part : gone.parts) partOf_.erase(part);
        unfinished_.erase(at);
        works_.erase(at);
        if (!gone.running.empty()) gone.orders.push_back(gone.running);
        for (const auto& order : gone.orders) {
            for (const auto& need : gameplay_->recipes().at(order).needs) {
                if (const auto fitting = gameplay_->fitting(need.item); !fitting.empty()) gone.inside[fitting.front()] += need.count;
            }
        }
        if (guest()) return; // the host sends it
        for (const auto& item : gone.finished) ++gone.inside[item];
        for (const auto& [item, count] : gone.inside) (void)gameplay_->give(item, count);
    }

    // ---- Lines ----

    void drop(int number) {
        const auto found = nets_.find(number);
        if (found == nets_.end()) return;
        const Net net = std::move(found->second);
        nets_.erase(found);
        for (const auto& line : net.lines) netOf_.erase(line);
        for (const auto& at : net.works) {
            const auto work = works_.find(at);
            if (work == works_.end()) continue;
            if (work->second.power == number) work->second.power = 0;
            std::erase(work->second.nets, number);
            ask(at, work->second);
        }
    }
    void dropPower(Work& work) {
        if (work.power != 0) drop(work.power);
    }
    // Everything that this station is joined to is looked at again.
    void dropNear(const BlockPlace& at, Work& work) {
        dropPower(work);
        for (const int net : std::vector<int>(work.nets)) drop(net);
        std::vector<int> old;
        std::vector<BlockPlace> others;
        around(work, at, [&](const BlockPlace& next) {
            if (const auto net = netOf_.find(next); net != netOf_.end()) old.push_back(net->second);
            const auto part = partOf_.find(next);
            const BlockPlace core = part == partOf_.end() ? next : part->second;
            if (works_.contains(core)) others.push_back(core);
        });
        for (const int net : old) drop(net);
        for (const auto& other : others) {
            dropPower(works_.at(other));
            ask(other, works_.at(other));
        }
    }

    [[nodiscard]] static double farFrom(const BlockPlace& a, const BlockPlace& b) { return std::hypot(a.x - b.x, a.y - b.y, a.z - b.z); }
    // The set is in the order of x, so only some of them are looked at.
    [[nodiscard]] std::vector<BlockPlace> polesNear(const BlockPlace& at, double within) const {
        std::vector<BlockPlace> all;
        const int reach = static_cast<int>(std::ceil(within));
        for (auto one = poles_.lower_bound({at.x - reach, std::numeric_limits<int>::min(), 0}); one != poles_.end() && one->x <= at.x + reach; ++one) {
            if (*one != at && farFrom(*one, at) <= within) all.push_back(*one);
        }
        return all;
    }
    // Two poles have a wire when both reach that far, unless a third one is closer to each of them. So a row of poles has
    // one wire from each to the next, and everything that could be joined is.
    [[nodiscard]] std::vector<BlockPlace> wiredTo(const BlockPlace& pole) const {
        const BlockId block = grid_->at(pole);
        const auto own = reachOf_.find(block);
        std::vector<BlockPlace> all;
        if (own == reachOf_.end()) return all;
        const auto around_ = polesNear(pole, own->second);
        const auto joined = [&](const BlockPlace& a, const BlockPlace& b) {
            const auto one = reachOf_.find(grid_->at(a)), two = reachOf_.find(grid_->at(b));
            return one != reachOf_.end() && two != reachOf_.end() && farFrom(a, b) <= std::min(one->second, two->second);
        };
        for (const auto& other : around_) {
            if (!joined(pole, other)) continue;
            const auto length = std::pair(farFrom(pole, other), std::minmax(pole, other));
            const bool shorter = std::any_of(around_.begin(), around_.end(), [&](const BlockPlace& third) {
                return third != other && joined(pole, third) && joined(third, other) && std::pair(farFrom(pole, third), std::minmax(pole, third)) < length && std::pair(farFrom(third, other), std::minmax(third, other)) < length;
            });
            if (!shorter) all.push_back(other);
        }
        return all;
    }

    // The net of a line that carries things.
    int thingNet(const BlockPlace& from) {
        if (const auto known = netOf_.find(from); known != netOf_.end()) return known->second;
        const int number = ++lastNet_;
        Net net;
        std::unordered_set<BlockPlace, Hash> seen{from};
        std::deque<BlockPlace> look{from};
        std::set<BlockPlace> found;
        while (!look.empty() && net.lines.size() < longest) {
            const BlockPlace at = look.front();
            look.pop_front();
            net.lines.push_back(at);
            for (const auto& way : ways) {
                const BlockPlace next = beside(at, way);
                if (lineAt(next) == Carries::things) {
                    if (seen.insert(next).second) look.push_back(next);
                } else if (const auto station = stationAt(next)) found.insert(*station);
            }
        }
        net.works.assign(found.begin(), found.end());
        for (const auto& line : net.lines) netOf_[line] = number;
        for (const auto& at : net.works) {
            Work& work = works_.at(at);
            work.nets.push_back(number);
            if (kindOf(work).holds + kindOf(work).holdsMelted > 0) net.stores.push_back(at);
            for (const auto& [item, count] : work.inside) net.has[item].insert(at);
        }
        nets_[number] = std::move(net);
        return number;
    }
    // All nets of things that a station touches.
    const std::vector<int>& netsOf(const BlockPlace& at) {
        std::vector<BlockPlace> lines;
        around(works_.at(at), at, [&](const BlockPlace& next) {
            if (lineAt(next) == Carries::things && !netOf_.contains(next)) lines.push_back(next);
        });
        for (const auto& line : lines) (void)thingNet(line);
        return works_.at(at).nets;
    }

    // Power goes through lines, and from station to station.
    Net& powerNet(const BlockPlace& from) {
        if (const int known = works_.at(from).power; known != 0) return nets_.at(known);
        const int number = ++lastNet_;
        Net net{.carries = Carries::power};
        std::unordered_set<BlockPlace, Hash> seen{from};
        std::deque<BlockPlace> look{from};
        while (!look.empty() && net.lines.size() + net.works.size() < longest) {
            const BlockPlace at = look.front();
            look.pop_front();
            const auto visit = [&](const BlockPlace& next) {
                if (lineAt(next) == Carries::power) {
                    if (seen.insert(next).second) look.push_back(next);
                } else if (const auto station = stationAt(next)) {
                    const StationKind& kind = kindOf(works_.at(*station));
                    if ((kind.power > 0 || kind.givesPower > 0) && seen.insert(*station).second) look.push_back(*station);
                }
            };
            const auto work = works_.find(at);
            if (work == works_.end()) {
                net.lines.push_back(at);
                for (const auto& way : ways) visit(beside(at, way));
                if (poles_.contains(at)) {
                    for (const auto& other : wiredTo(at)) visit(other);
                }
                continue;
            }
            net.works.push_back(at);
            const Work own = {.station = {}, .parts = work->second.parts};
            around(own, at, visit);
        }
        for (const auto& line : net.lines) netOf_[line] = number;
        for (const auto& at : net.works) {
            Work& work = works_.at(at);
            work.power = number;
            const StationKind& kind = kindOf(work);
            if (work.busy) net.uses += drawOf(work);
            if (!work.parts.empty() && (work.busy || alwaysGives(work))) net.gives += kind.givesPower;
        }
        return nets_[number] = std::move(net);
    }

    // ---- Things ----

    void change(const BlockPlace& at, Work& work, const std::string& item, int by) {
        if (by == 0) return;
        const int now = work.inside[item] += by;
        if (now <= 0) work.inside.erase(item);
        for (const int number : work.nets) {
            auto& has = nets_.at(number).has;
            if (now > 0) has[item].insert(at);
            else if (const auto who = has.find(item); who != has.end()) who->second.erase(at);
        }
        if (by < 0) {
            // There is room again.
            if (work.waits == "room") ask(at, work);
            return;
        }
        tell(at, work, item);
    }
    // Those that wait for this look again, the one that waits longest first.
    void tell(const BlockPlace& at, Work& work, const std::string& item) {
        ask(at, work);
        for (const auto& other : touching(at)) {
            if (Work& next = works_.at(other); next.waits == "things") ask(other, next);
        }
        for (const int number : netsOf(at)) {
            auto& wants = nets_.at(number).wants;
            const auto who = wants.find(item);
            if (who == wants.end()) continue;
            const std::deque<BlockPlace> all = std::move(who->second);
            wants.erase(who);
            for (const auto& other : all) {
                if (const auto found = works_.find(other); found != works_.end()) ask(other, found->second);
            }
        }
    }
    // Whether another station can have this from it: not what it needs for its own work.
    [[nodiscard]] bool shares(const Work& work, const std::string& item) const {
        if (work.kept.empty()) return true;
        const auto& needs = gameplay_->recipes().at(work.kept).needs;
        return std::none_of(needs.begin(), needs.end(), [&](const Amount& need) {
            if (need.item == item) return true;
            const auto fitting = gameplay_->fitting(need.item);
            return std::find(fitting.begin(), fitting.end(), item) != fitting.end();
        });
    }
    // Every station it can get this from, itself first. Stops when 'each' says that it is enough.
    template <typename Each>
    void sources(const BlockPlace& at, const std::string& item, const Each& each) {
        std::set<BlockPlace> done{at};
        if (insideOf(works_.at(at), item) > 0 && each(at)) return;
        for (const auto& other : touching(at)) {
            done.insert(other);
            const Work& work = works_.at(other);
            if (insideOf(work, item) > 0 && shares(work, item) && each(other)) return;
        }
        for (const int number : std::vector<int>(netsOf(at))) {
            const auto& has = nets_.at(number).has;
            const auto who = has.find(item);
            if (who == has.end()) continue;
            for (const auto& other : std::vector<BlockPlace>(who->second.begin(), who->second.end())) {
                if (done.insert(other).second && shares(works_.at(other), item) && each(other)) return;
            }
        }
    }
    [[nodiscard]] int reachable(const BlockPlace& at, Work&, const std::string& wanted) {
        int all = 0;
        for (const auto& item : gameplay_->fitting(wanted)) {
            sources(at, item, [&](const BlockPlace& other) {
                all += insideOf(works_.at(other), item);
                return false;
            });
        }
        return all;
    }
    // Takes up to this many of it out of the stations around.
    int collect(const BlockPlace& at, const std::string& wanted, int count) {
        int found = 0;
        for (const auto& item : gameplay_->fitting(wanted)) {
            if (found >= count) break;
            sources(at, item, [&](const BlockPlace& other) {
                Work& work = works_.at(other);
                const int some = std::min(count - found, insideOf(work, item));
                change(other, work, item, -some);
                found += some;
                return found >= count;
            });
        }
        return found;
    }
    // Good and bad ones together.
    [[nodiscard]] int insideAll(const Work& work, const std::string& item) const {
        int all = 0;
        for (const auto& one : gameplay_->fitting(item)) all += insideOf(work, one);
        return all;
    }
    // Whether a station near it goes on with a recipe that needs this.
    [[nodiscard]] bool wanted(const BlockPlace& at, const std::string& item) {
        const auto wants = [&](const BlockPlace& other) { return other != at && !shares(works_.at(other), item); };
        const auto near = touching(at);
        if (std::any_of(near.begin(), near.end(), wants)) return true;
        const std::vector<int> nets = netsOf(at);
        return std::any_of(nets.begin(), nets.end(), [&](int number) { return std::any_of(nets_.at(number).works.begin(), nets_.at(number).works.end(), wants); });
    }
    // What was made goes to a chest or a tank, if there is one with room. Some of it stays for a
    // station that needs it, or the chest that something came from would take it back.
    void putAway(const BlockPlace& at, const std::string& item) {
        std::optional<int> keeps; // only when there is a chest at all
        const auto stays = [&] {
            if (!keeps) keeps = wanted(at, item) ? fullAt / 2 : 0;
            return *keeps;
        };
        const auto into = [&](const BlockPlace& other) {
            const Work& store = works_.at(other);
            const int most = roomFor(kindOf(store), item);
            const int have = insideOf(works_.at(at), item);
            if (most == 0 || have == 0 || other == at || store.parts.empty()) return;
            const int some = std::min(have - stays(), most - filled(store, item));
            if (some <= 0) return;
            change(at, works_.at(at), item, -some);
            change(other, works_.at(other), item, some);
        };
        if (roomFor(kindOf(works_.at(at)), item) > 0) return; // it keeps them itself
        for (const auto& other : touching(at)) into(other);
        for (const int number : std::vector<int>(netsOf(at))) {
            if (insideOf(works_.at(at), item) == 0) return;
            for (const auto& other : std::vector<BlockPlace>(nets_.at(number).stores)) into(other);
        }
    }

    // ---- Work ----

    [[nodiscard]] bool isDriven(const Work& work) const { return driven_.contains(work.station); }
    // What it takes from the cables. One that is driven takes nothing.
    [[nodiscard]] double drawOf(const Work& work) const { return isDriven(work) && work.pace > 0 ? 0 : kindOf(work).power; }
    // One that works by itself too gets faster with it, and never slower.
    [[nodiscard]] double paceOf(const Work& work) const { return !isDriven(work) ? 1 + work.pace : work.pace > 0 ? work.pace : 1; }
    void waitToTurn(const BlockPlace& at, Work& work) {
        // Without power it waits for that too, whichever comes first.
        if (kindOf(work).power > 0) waitForPower(at, work);
        work.waits = "turning";
    }

    void ask(const BlockPlace& at, Work& work) {
        if (work.asked) return;
        work.asked = true;
        asked_.push_back(at);
    }

    // One station has its turn.
    void look(const BlockPlace& at) {
        const auto found = works_.find(at);
        if (found == works_.end()) return;
        Work& work = found->second; // stays where it is, also when more stations are found
        work.asked = false;
        const StationKind& kind = kindOf(work);
        if (work.parts.empty()) {
            if (work.busy) halt(work);
            work.waits = "blocks";
            return;
        }
        if (kind.power > 0 || kind.givesPower > 0) (void)powerNet(at);
        if (work.busy) {
            const Net& net = nets_.contains(work.power) ? nets_.at(work.power) : nothing_;
            if (drawOf(work) > 0 && net.uses > net.gives) {
                halt(work);
                waitForPower(at, work);
            }
            return;
        }
        if (work.running.empty() && !next(at, work)) return;
        if (isDriven(work) && work.pace <= 0 && kind.power <= 0) {
            waitToTurn(at, work);
            return;
        }
        if (drawOf(work) > 0) {
            const Net& net = nets_.at(work.power);
            if (net.uses + kind.power > net.gives) {
                isDriven(work) ? waitToTurn(at, work) : waitForPower(at, work);
                return;
            }
        }
        work.busy = true;
        work.waits.clear();
        work.due = now_ + work.left / paceOf(work);
        ++work.age;
        ++working_;
        timed_.insert({work.due, ++order_, at, work.age});
        if (work.power != 0) {
            nets_.at(work.power).uses += drawOf(work);
            if (kind.givesPower > 0) {
                nets_.at(work.power).gives += kind.givesPower;
                morePower(work.power);
            }
        }
    }
    // Chooses what to do now, and takes what that needs.
    bool next(const BlockPlace& at, Work& work) {
        if (!work.orders.empty()) {
            work.running = work.orders.front();
            work.orders.pop_front();
            work.left = lengthOf(work);
            return true;
        }
        work.waits.clear();
        if (work.kept.empty()) return false;
        const RecipeKind& recipe = gameplay_->recipes().at(work.kept);
        for (const auto& made : recipe.makes) {
            const int own = roomFor(kindOf(work), made.item);
            if (own > 0 ? filled(work, made.item) + made.count > own : insideAll(work, made.item) >= std::max(fullAt, made.count)) {
                work.waits = "room";
                return false;
            }
        }
        if (!allowed(recipe, at)) {
            work.waits = "when";
            timed_.insert({now_ + lookAgain, ++order_, at, ++work.age});
            return false;
        }
        bool all = true;
        for (const auto& need : recipe.needs) {
            if (reachable(at, work, need.item) >= need.count) continue;
            all = false;
            for (const int number : std::vector<int>(netsOf(at))) {
                for (const auto& item : gameplay_->fitting(need.item)) {
                    auto& wants = nets_.at(number).wants[item];
                    if (std::find(wants.begin(), wants.end(), at) == wants.end()) wants.push_back(at);
                }
            }
        }
        if (!all) {
            work.waits = "things";
            return false;
        }
        for (const auto& need : recipe.needs) (void)collect(at, need.item, need.count);
        work.running = work.kept;
        work.left = lengthOf(work);
        return true;
    }
    [[nodiscard]] bool allowed(const RecipeKind& recipe, const BlockPlace& at) const {
        try {
            return recipe.when.empty() || commands_->isSo(recipe.when, doer(at));
        } catch (const std::exception&) {
            return false; // something it is about is not there now
        }
    }

    // It stands still in the middle of something, and can go on later.
    void halt(Work& work) {
        work.left = std::max(work.due - now_, 0.0) * paceOf(work);
        rest(work);
    }
    void rest(Work& work) {
        work.busy = false;
        ++work.age;
        --working_;
        const StationKind& kind = kindOf(work);
        const auto net = nets_.find(work.power);
        if (net == nets_.end()) return;
        net->second.uses -= drawOf(work);
        if (kind.givesPower > 0) {
            net->second.gives -= kind.givesPower;
            // Those that have too little now find out one after the other, the last one first.
            if (net->second.uses > net->second.gives) {
                double much = net->second.uses - net->second.gives;
                for (auto at = net->second.works.rbegin(); at != net->second.works.rend() && much > 0; ++at) {
                    Work& other = works_.at(*at);
                    if (!other.busy || drawOf(other) <= 0) continue;
                    much -= drawOf(other);
                    ask(*at, other);
                }
            }
        } else morePower(work.power);
    }
    void waitForPower(const BlockPlace& at, Work& work) {
        work.waits = "power";
        auto& waiting = nets_.at(work.power).waiting;
        if (std::find(waiting.begin(), waiting.end(), at) == waiting.end()) waiting.push_back(at);
    }
    // As many as there is power for, the one that waits longest first.
    void morePower(int number) {
        Net& net = nets_.at(number);
        double room = net.gives - net.uses;
        while (!net.waiting.empty() && room > 0) {
            const BlockPlace at = net.waiting.front();
            net.waiting.pop_front();
            const auto found = works_.find(at);
            if (found == works_.end() || found->second.busy) continue;
            room -= kindOf(found->second).power;
            ask(at, found->second);
        }
    }

    void happen(const BlockPlace& at, unsigned age) {
        const auto found = works_.find(at);
        if (found == works_.end() || found->second.age != age) return;
        Work& work = found->second;
        if (!work.busy) {
            ask(at, work); // to look at a condition again
            return;
        }
        const RecipeKind recipe = gameplay_->recipes().at(work.running); // a copy, because commands can change everything
        work.running.clear();
        const bool handed = std::exchange(work.handed, false);
        // One that goes on with the same does not let go of its power in between.
        const bool goesOn = kindOf(work).givesPower > 0 && next(at, work);
        if (goesOn) {
            work.due = now_ + work.left / paceOf(work);
            timed_.insert({work.due, ++order_, at, ++work.age});
        } else {
            rest(work);
            ask(at, work);
        }
        std::vector<std::string> done;
        for (const auto& made : recipe.makes) {
            if (handed) {
                for (int i = 0; i < made.count; ++i) work.finished.push_back(gameplay_->made(made.item));
                continue;
            }
            done.push_back(gameplay_->made(made.item));
            change(at, work, done.back(), made.count);
        }
        for (const auto& item : done) putAway(at, item);
        if (!recipe.whenMade.empty()) (void)commands_->run(recipe.whenMade, doer(at));
    }

    // ---- For the player ----

    // The station for a recipe: the one that is used, or the nearest one that can do it.
    [[nodiscard]] std::optional<BlockPlace> placeFor(const std::string& recipe, const std::optional<Vec3>& at) const {
        auto* self = const_cast<ProcessingModule*>(this);
        const auto good = [&](const BlockPlace& place) {
            const Work* work = self->workAt(place);
            return work && !work->parts.empty() && does(*work, recipe);
        };
        if (!grid_) return std::nullopt;
        if (at) return good(blockAt(*at)) ? std::optional(blockAt(*at)) : std::nullopt;
        if (!nearKnown_) {
            nearKnown_ = true;
            near_.clear();
            for (const auto& [station, place] : stations_->within()) {
                if (slow_.contains(station)) near_.push_back(place);
            }
        }
        const auto found = std::find_if(near_.begin(), near_.end(), good);
        return found == near_.end() ? std::nullopt : std::optional(*found);
    }

    [[nodiscard]] std::string list(const Work& work, bool canCarry) const {
        std::string all;
        for (const auto& [item, count] : work.inside) {
            if (carried(item) == canCarry) all += (all.empty() ? "" : ", ") + std::to_string(count) + " " + say(gameplay_->items().at(item).title);
        }
        return all;
    }
    [[nodiscard]] std::string about(const BlockPlace& at, Work& work) {
        std::string text;
        const auto add = [&](const std::string& line) { text += (text.empty() ? "" : "\n") + line; };
        const StationKind& kind = kindOf(work);
        if (!work.running.empty()) {
            add(say(gameplay_->recipes().at(work.running).title) + "   " + std::to_string(static_cast<int>(std::floor(partOf(work) * 100))) + "%" + (work.orders.empty() ? "" : "   " + std::to_string(work.orders.size()) + " " + say("more after this")));
        }
        if (work.waits == "things") add(say("Waits for more to work with"));
        if (work.waits == "room") add(say("Waits until there is room"));
        if (work.waits == "power") add(say("Waits for power"));
        if (work.waits == "turning") add(say(kind.power > 0 ? "Waits for something that turns it, or for power" : "Waits for something that turns it"));
        if (work.waits == "when") add(say("This does not work here now"));
        if (kind.power > 0 || kind.givesPower > 0) {
            const Net& net = powerNet(at);
            add(say("Power") + "   " + textOf(net.uses) + " / " + textOf(net.gives) + (kind.power > 0 ? "   " + say("Needs") + " " + textOf(kind.power) : ""));
        }
        const std::string things = list(work, true), melted = list(work, false);
        if (!things.empty()) add(say("Inside") + ": " + things);
        if (!melted.empty()) add(say("Melted") + ": " + melted);
        return text;
    }
    // As much as the player has room for.
    void takeOut(const BlockPlace& at, const std::string& item, int count) {
        const auto found = works_.find(at);
        if (found == works_.end()) return;
        if (guest()) return messages_->publish(StoreAsked{at, item, -std::min(count, insideOf(found->second, item))});
        const int given = gameplay_->give(item, std::min(count, insideOf(found->second, item)));
        change(at, found->second, item, -given);
    }
    void takeAll(const BlockPlace& at) {
        for (const auto& [item, count] : state(at).inside) {
            if (carried(item)) takeOut(at, item, count);
        }
    }
    void pourAway(const BlockPlace& at) {
        const auto found = works_.find(at);
        if (found == works_.end() || guest()) return;
        for (const auto& [item, count] : state(at).inside) {
            if (!carried(item)) change(at, found->second, item, -count);
        }
    }

    void showStore(const BlockPlace& at) {
        MenuData menu{.title = say(kindOf(works_.at(at)).title), .pauses = false, .tabs = {"Inside", "Put in"}, .again = 0.5};
        menu.refill = [this, at](MenuData& data) {
            data.choices.clear();
            const auto found = works_.find(at);
            if (guest() && found != works_.end()) messages_->publish(StoreAsked{at, "", 0});
            if (found == works_.end()) {
                data.text = say("It is gone");
                return;
            }
            const Work& work = found->second;
            const StationKind& kind = kindOf(work);
            data.text.clear();
            int things = 0, melted = 0;
            for (const auto& [item, count] : work.inside) (carried(item) ? things : melted) += count;
            if (kind.holds > 0) data.text += std::to_string(things) + " / " + std::to_string(kind.holds);
            if (kind.holdsMelted > 0) data.text += (data.text.empty() ? "" : "\n") + say("Melted") + "   " + std::to_string(melted) + " / " + std::to_string(kind.holdsMelted);
            const bool out = data.tab == 0;
            if (out && things > 0) data.choices.push_back({say("Take everything"), [this, at] { takeAll(at); }, false});
            for (const auto& [item, about] : gameplay_->items()) {
                const int count = out ? insideOf(work, item) : gameplay_->count(item);
                if (count < 1 || (!out && kind.holds == 0)) continue;
                MenuChoice line{say(about.title) + "   x" + std::to_string(count), [this, at, item = item, out] {
                    if (out) return takeOut(at, item, atOnce);
                    if (!works_.contains(at)) return;
                    if (guest()) return messages_->publish(StoreAsked{at, item, gameplay_->take(item, std::min(atOnce, gameplay_->count(item)))});
                    const int some = put(at, item, std::min(atOnce, gameplay_->count(item)));
                    (void)gameplay_->give(item, -some);
                }, false};
                line.dim = !about.carried;
                line.details = [this, title = about.title, text = about.text] { return std::vector<MenuDetail>{{MenuDetail::Look::title, say(title)}, {MenuDetail::Look::usual, say(text)}}; };
                data.choices.push_back(std::move(line));
            }
            if (out && melted > 0) data.choices.push_back({say("Pour away what is melted"), [this, at] { pourAway(at); }, false});
            if (data.choices.empty()) data.text += "\n" + say(out ? "There is nothing inside" : "You carry nothing");
        };
        interface_->open(std::move(menu));
    }

    std::vector<Loot> loot_;
    std::vector<std::pair<std::string, int>> lootAt_;     // the file and the line of each, for mistakes
    std::map<BlockPlace, std::map<std::string, std::map<std::string, int>>> own_; // what each guest has in a chest of the land
    std::set<BlockPlace> looted_;                         // where the land already gave what it had
    bool settled_ = false;                                // whether all changes of a saved game are there
    MessageBus* messages_ = nullptr;
    std::map<std::string, Carries> lines_;                // by block
    std::map<std::string, std::set<std::string>> slow_;   // the recipes of each station that works by itself
    std::unordered_map<BlockId, std::string> stationOf_;
    std::unordered_map<BlockId, Carries> lineOf_;
    std::map<std::string, double> reaches_;               // of poles, by block
    std::unordered_map<BlockId, double> reachOf_;
    std::set<BlockPlace> poles_;                          // that somebody built

    std::unordered_map<BlockPlace, Work, Hash> works_;
    std::unordered_map<BlockPlace, BlockPlace, Hash> partOf_; // the station of each block of one
    std::set<BlockPlace> unfinished_;
    std::unordered_map<int, Net> nets_;
    std::unordered_map<BlockPlace, int, Hash> netOf_;         // of each block of a line
    const Net nothing_{};
    int lastNet_ = 0;

    std::deque<BlockPlace> asked_;
    std::set<std::tuple<double, std::uint64_t, BlockPlace, unsigned>> timed_; // when, in which order, where
    double now_ = 0, budget_ = usualBudget;
    std::uint64_t order_ = 0;
    std::size_t working_ = 0;

    mutable std::vector<BlockPlace> near_; // of the player, in this frame
    mutable bool nearKnown_ = false;

    std::string scene_;
    const BlockGrid* grid_ = nullptr;
    Blocks* blocks_ = nullptr;
    Commands* commands_ = nullptr;
    Interface* interface_ = nullptr;
    Gameplay* gameplay_ = nullptr;
    std::set<std::string> driven_;
    Stations* stations_ = nullptr;
    GameParts* parts_ = nullptr;
    Project* project_ = nullptr;
    Subscription changes_;
};

} // namespace

std::unique_ptr<Module> makeProcessing() { return std::make_unique<ProcessingModule>(); }

} // namespace accursed
