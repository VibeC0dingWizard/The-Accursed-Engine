// Made by AI
#include <algorithm>
#include <array>
#include <cmath>
#include <map>
#include <sstream>

#include "accursed/builders/builders.hpp"
#include "accursed/building/building.hpp"
#include "accursed/commands/commands.hpp"
#include "accursed/gameplay/gameplay.hpp"
#include "accursed/interface/interface.hpp"
#include "accursed/kernel/kernel.hpp"
#include "accursed/network/network.hpp"
#include "accursed/project/game_part.hpp"
#include "accursed/project/project.hpp"
#include "accursed/project/text_file.hpp"
#include "accursed/rigging/rigging.hpp"
#include "accursed/towns/towns.hpp"
#include "accursed/world/world_module.hpp"

namespace accursed {

namespace {

// ---- Numbers worth changing ----
constexpr int steepest = 7;              // blocks between the highest and the lowest ground below a building
constexpr int around = 2;                // blocks next to it that have to be free as well
constexpr std::size_t lookedAt = 600;    // blocks at most in each step, for those that are right already
constexpr double tellsEvery = 2;         // seconds until guests hear how far it is
constexpr double asksToMove = 8;         // seconds between two messages to whoever stands in the way
constexpr std::size_t mostSites = 12;
constexpr double furthestAsked = 40;     // blocks from a guest to what they want built
constexpr const char* channel = "builders";
constexpr const char* menuName = "builders";

std::vector<std::string> split(const std::string& text, char between) {
    std::vector<std::string> all;
    std::size_t from = 0;
    for (auto at = text.find(between); at != std::string::npos; at = text.find(between, from)) {
        all.push_back(text.substr(from, at - from));
        from = at + 1;
    }
    all.push_back(text.substr(from));
    return all;
}

struct PlanKind { // [plan <name>]
    std::string name, title, building, file;
    int line = 0;
    std::vector<std::pair<std::string, int>> takes; // items
    std::string whenDone;                           // commands
};
struct BuildersKind { // [builders]
    bool there = false;
    std::string file;
    int line = 0;
    double speed = 8;        // blocks each second
    std::string marker;      // the name of an object that shows the corners
    std::string whenBuilds;  // commands, once in a while, at the block that was set
    double every = 0.7;      // seconds between those
};

struct Site : BuildingSite {
    std::vector<PlannedBlock> blocks;
    double owed = 0, untilNoise = 0, untilAsk = 0; // blocks, seconds and seconds
};

class BuildersModule final : public Module, public Builders, public GamePart {
public:
    ModuleInfo info() const override {
        return {"AI_accursed-builders", {0, 1}, {{"builders", {1, 0}}},
                {{"world", {1, 0}}, {"blocks", {1, 1}}, {"world building", {2, 9}}, {"commands", {1, 0}}, {"interface", {1, 0}}, {"gameplay", {1, 0}}, {"network", {1, 3}}, {"rigging", {1, 0}}, {"towns", {1, 1}}, {"game parts", {1, 2}}}};
    }

    void start(Kernel& kernel) override {
        world_ = &kernel.get<World>();
        blocks_ = &kernel.get<Blocks>();
        building_ = &kernel.get<WorldBuilding>();
        commands_ = &kernel.get<Commands>();
        interface_ = &kernel.get<Interface>();
        gameplay_ = &kernel.get<Gameplay>();
        network_ = &kernel.get<Network>();
        rigging_ = &kernel.get<Rigging>();
        towns_ = &kernel.get<Towns>();
        parts_ = &kernel.get<GameParts>();
        parts_->add(*this);
        heard_ = kernel.messages().subscribe<ChannelHeard>([this](const ChannelHeard& message) {
            if (message.channel == channel && project_ && kind_.there) guest() ? fromHost(message.text) : fromGuest(message.from, message.text);
        });
        commands_->add({"raise", "raise <plan>: asks whether the building of this [plan] should be put up in front of the player", [this](const std::string& rest, const Doer&) {
            if (project_ && kind_.there) propose(planNamed(rest));
        }, [this](const std::string& rest) { (void)planNamed(rest); }});
        commands_->addReader([this](const std::string& name, const Doer&) -> std::optional<std::string> {
            if (!kind_.there || name != "building site") return std::nullopt;
            return nearestSite();
        });
        kernel.provide<Builders>(*this);
    }
    void stop() noexcept override {
        heard_.reset();
        parts_->remove(*this);
        kind_ = {};
        plans_.clear();
        project_ = nullptr;
        forget();
    }

    // ---- The contract ----

    std::vector<BuildingSite> sites() const override { return {sites_.begin(), sites_.end()}; }

    std::string problem(const std::string& plan, const BlockPlace& at, int way) const override {
        const auto found = plans_.find(plan);
        const BlockGrid* grid = blocks_->find(scene_);
        if (found == plans_.end() || !grid) return "This can not be built here";
        const auto all = building_->planned(scene_, found->second.building, at, way);
        if (all.empty()) return "This can not be built here";
        const Area area = areaOf(all);
        int low = grid->landscape().surface(at.x, at.z), high = low;
        for (int x = area.low.x; x <= area.high.x; ++x) {
            for (int z = area.low.z; z <= area.high.z; ++z) {
                const int ground = grid->landscape().surface(x, z);
                if (grid->landscape().top(x, z) > ground) return "There is water here";
                low = std::min(low, ground);
                high = std::max(high, ground);
            }
        }
        if (high - low > steepest) return "The ground is too steep here";
        for (const auto& one : sites_) {
            const Area other = areaOf(one.blocks);
            if (area.low.x <= other.high.x + around && other.low.x <= area.high.x + around && area.low.z <= other.high.z + around && other.low.z <= area.high.z + around) return "Something else is being built here";
        }
        // Neither over what players made, nor over what the world has.
        const int reach = std::max({area.high.x - at.x, at.x - area.low.x, area.high.z - at.z, at.z - area.low.z}) + around;
        if (building_->isBuilt(scene_, {at.x, low, at.z}, reach)) return "Something is in the way here";
        return "";
    }

    bool begin(const std::string& plan, const BlockPlace& at, int way) override {
        if (!project_ || !kind_.there || guest() || sites_.size() >= mostSites || !problem(plan, at, way).empty()) return false;
        Site made = siteOf(plan, at, way);
        sites_.push_back(std::move(made));
        tellAll();
        return true;
    }

    // ---- As a part of the game ----

    std::vector<std::string> sections() const override { return {"builders", "plan"}; }

    void load(const GameData& game) override {
        BuildersKind kind;
        std::map<std::string, PlanKind> plans;
        for (const auto& [scene, section] : game.others) {
            const auto wrong = [&section = section](const std::string& what) { throw ProjectError(section.file, section.line, what); };
            if (section.kind == "builders") {
                if (kind.there) wrong("There is more than one [builders]");
                Fields fields(section);
                kind = {.there = true, .file = section.file, .line = section.line, .speed = fields.number("speed", 8), .marker = fields.text("marker", ""), .whenBuilds = fields.text("when builds", ""), .every = fields.number("every", 0.7)};
                if (!(kind.speed >= 0.01 && kind.speed <= 10000)) wrong("'speed' should be from 0.01 to 10000 blocks each second");
                if (!(kind.every >= 0.05 && kind.every <= 1000)) wrong("'every' should be from 0.05 to 1000 seconds");
                fields.finish();
            } else if (section.kind == "plan") {
                Fields fields(section);
                PlanKind made{.name = section.name, .title = fields.text("title", section.name), .building = fields.text("building", section.name), .file = section.file, .line = section.line};
                if (made.name.empty() || made.name.find_first_of(";^") != std::string::npos) wrong("This needs a name, such as [plan cottage]");
                std::istringstream takes(fields.text("takes", ""));
                for (std::string one; std::getline(takes, one, ',');) {
                    one = trimmed(one);
                    const auto space = one.find(' ');
                    const auto number = space == std::string::npos ? std::nullopt : numberIn(one.substr(0, space));
                    if (number && !(*number >= 1 && *number <= 1e6)) wrong("'" + one + "' should have a number of at least 1");
                    if (!one.empty()) made.takes.push_back(number ? std::pair{trimmed(one.substr(space + 1)), static_cast<int>(*number)} : std::pair{one, 1});
                }
                made.whenDone = fields.text("when done", "");
                fields.finish();
                plans[made.name] = std::move(made);
            }
        }
        if (!plans.empty() && !kind.there) throw ProjectError(plans.begin()->second.file, plans.begin()->second.line, "[plan] needs a [builders] as well");
        kind_ = std::move(kind);
        plans_ = std::move(plans);
    }
    void check(const GameData& game) override {
        const auto commands = [&](const std::string& line, const std::string& file, int at) {
            if (line.empty()) return;
            try {
                commands_->check(line);
            } catch (const std::exception& problem) {
                throw ProjectError(file, at, problem.what());
            }
        };
        commands(kind_.whenBuilds, kind_.file, kind_.line);
        if (!kind_.marker.empty()) {
            const bool known = std::any_of(game.scenes.begin(), game.scenes.end(), [&](const auto& scene) {
                return std::any_of(scene.second.objects.begin(), scene.second.objects.end(), [&](const ObjectData& one) { return one.name == kind_.marker; });
            });
            if (!known) throw ProjectError(kind_.file, kind_.line, "There is no [object " + kind_.marker + "]");
        }
        for (const auto& [name, plan] : plans_) {
            if (!building_->canPlan(plan.building)) throw ProjectError(plan.file, plan.line, "There is no [building " + plan.building + "], and no structure with this name");
            for (const auto& [item, count] : plan.takes) {
                if (!gameplay_->items().contains(item)) throw ProjectError(plan.file, plan.line, "There is no [item " + item + "]");
            }
            commands(plan.whenDone, plan.file, plan.line);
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

    // "0 = cottage^12 3 -4^2^350"
    void save(SaveData& to) const override {
        if (guest()) return;
        for (std::size_t i = 0; i < sites_.size(); ++i) to["builders"][std::to_string(i)] = textOf(sites_[i]) + "^" + std::to_string(sites_[i].done);
    }
    void restore(const SaveData& from) override {
        forget();
        const auto found = from.find("builders");
        if (found == from.end() || !blocks_->find(scene_)) return;
        for (const auto& [key, value] : found->second) {
            const auto parts = split(value, '^');
            const auto done = parts.size() == 4 ? numberIn(parts[3]) : std::nullopt;
            if (!done || sites_.size() >= mostSites) continue;
            Site made = siteIn(parts);
            if (made.blocks.empty()) continue;
            made.done = static_cast<std::size_t>(std::clamp(*done, 0.0, static_cast<double>(made.all)));
            sites_.push_back(std::move(made));
        }
    }

    void tick(double seconds) override {
        if (!kind_.there || !project_ || scene_.empty()) return;
        if (!markers_.empty() && (!interface_->menu() || interface_->menu()->name != menuName)) unmark();
        if (project_->paused() || guest() || !blocks_->find(scene_)) return;
        for (std::size_t i = 0; i < sites_.size();) {
            if (work(sites_[i], seconds)) {
                ++i;
                continue;
            }
            const Site done = std::move(sites_[i]);
            sites_.erase(sites_.begin() + static_cast<std::ptrdiff_t>(i));
            const PlanKind& plan = plans_.at(done.plan);
            loud(interface_->translate(plan.title) + ": " + interface_->translate("it is finished"));
            if (const auto inside = roomIn(done)) towns_->notice(*inside);
            if (!plan.whenDone.empty()) (void)commands_->run(plan.whenDone, {scene_, project_->player(), 0, middle(done.at)});
            tellAll();
        }
        if (network_->role() != NetworkRole::host || sites_.empty() || (untilTell_ -= seconds) > 0) return;
        untilTell_ = tellsEvery;
        tellAll();
    }

private:
    struct Area {
        BlockPlace low, high;
    };

    [[nodiscard]] bool guest() const { return network_->role() == NetworkRole::guest; }
    [[nodiscard]] static Vec3 middle(const BlockPlace& at) { return {static_cast<double>(at.x), at.y + 0.5, static_cast<double>(at.z)}; }
    [[nodiscard]] static Area areaOf(const std::vector<PlannedBlock>& all) {
        Area area{all.front().place, all.front().place};
        for (const auto& one : all) {
            area.low = {std::min(area.low.x, one.place.x), std::min(area.low.y, one.place.y), std::min(area.low.z, one.place.z)};
            area.high = {std::max(area.high.x, one.place.x), std::max(area.high.y, one.place.y), std::max(area.high.z, one.place.z)};
        }
        return area;
    }
    void forget() {
        sites_.clear();
        told_.clear();
        markers_.clear();
        untilTell_ = 0;
    }
    const PlanKind& planNamed(const std::string& name) const {
        const auto found = plans_.find(trimmed(name));
        if (found == plans_.end()) throw CommandError("There is no [plan " + trimmed(name) + "]");
        return found->second;
    }

    // First everything that is in the way, from the top. Then what is built, from the bottom.
    [[nodiscard]] Site siteOf(const std::string& plan, const BlockPlace& at, int way) const {
        Site made;
        made.plan = plan;
        made.at = at;
        made.way = way;
        made.blocks = building_->planned(scene_, plans_.at(plan).building, at, way);
        std::vector<PlannedBlock> clears;
        for (const auto& one : made.blocks) clears.push_back({one.place, air, {}, {}});
        std::sort(clears.begin(), clears.end(), [](const PlannedBlock& a, const PlannedBlock& b) { return std::tuple(-a.place.y, a.place.x, a.place.z) < std::tuple(-b.place.y, b.place.x, b.place.z); });
        // The ground stays until its own block comes.
        const BlockGrid* grid = blocks_->find(scene_);
        std::erase_if(clears, [&](const PlannedBlock& one) { return one.place.y < grid->landscape().surface(one.place.x, one.place.z); });
        std::erase_if(made.blocks, [&](const PlannedBlock& one) { return one.block == air && one.panels == Panels{} && one.place.y >= grid->landscape().surface(one.place.x, one.place.z); });
        std::sort(made.blocks.begin(), made.blocks.end(), [](const PlannedBlock& a, const PlannedBlock& b) { return std::tuple(a.place.y, a.place.x, a.place.z) < std::tuple(b.place.y, b.place.x, b.place.z); });
        made.blocks.insert(made.blocks.begin(), clears.begin(), clears.end());
        made.all = made.blocks.size();
        return made;
    }
    [[nodiscard]] static std::string textOf(const BuildingSite& one) {
        return one.plan + "^" + std::to_string(one.at.x) + " " + std::to_string(one.at.y) + " " + std::to_string(one.at.z) + "^" + std::to_string(one.way);
    }
    // Empty when the text makes no sense, or the game does not have it any more.
    [[nodiscard]] Site siteIn(const std::vector<std::string>& parts) const {
        const auto place = parts.size() >= 3 ? split(parts[1], ' ') : std::vector<std::string>{};
        if (place.size() != 3 || !plans_.contains(parts[0])) return {};
        std::array<double, 4> numbers{};
        for (std::size_t i = 0; i < 4; ++i) {
            const auto number = numberIn(i < 3 ? place[i] : parts[2]);
            if (!number || std::abs(*number) > 1e6) return {};
            numbers[i] = *number;
        }
        return siteOf(parts[0], {static_cast<int>(numbers[0]), static_cast<int>(numbers[1]), static_cast<int>(numbers[2])}, std::clamp(static_cast<int>(numbers[3]), 0, 3));
    }

    // A free place on its lowest floor, close to its middle.
    [[nodiscard]] std::optional<BlockPlace> roomIn(const Site& site) const {
        const BlockGrid& grid = *blocks_->find(scene_);
        const auto all = building_->planned(scene_, plans_.at(site.plan).building, site.at, site.way);
        std::map<BlockPlace, BlockId> is;
        for (const auto& one : all) is[one.place] = one.panels == Panels{} ? one.block : std::max<BlockId>(one.block, 1);
        const auto solid = [&](const BlockPlace& at) {
            const auto one = is.find(at);
            return one != is.end() && one->second != air;
        };
        std::optional<BlockPlace> best;
        int least = 0;
        for (const auto& [at, block] : is) {
            if (block != air || grid.at(at) != air || !solid({at.x, at.y - 1, at.z})) continue;
            bool below = false; // a roof or a ceiling
            for (int up = 1; up < 12 && !below; ++up) below = solid({at.x, at.y + up, at.z});
            const int far = std::abs(at.x - site.at.x) + std::abs(at.z - site.at.z) + 4 * std::abs(at.y - site.at.y);
            if (!below || (best && far >= least)) continue;
            best = at;
            least = far;
        }
        return best;
    }

    // False when it is finished.
    bool work(Site& site, double seconds) {
        const BlockGrid& grid = *blocks_->find(scene_);
        site.owed = std::min(site.owed + seconds * kind_.speed, std::max(kind_.speed, 1.0));
        site.untilNoise -= seconds;
        site.untilAsk -= seconds;
        for (std::size_t looked = 0; looked < lookedAt && site.done < site.all; ++looked) {
            const PlannedBlock& next = site.blocks[site.done];
            if (grid.panelsAt(next.place) == next.panels && grid.at(next.place) == next.block && (next.block == air || grid.turnAt(next.place) == next.turn)) {
                ++site.done;
                continue;
            }
            if (site.owed < 1) return true;
            if ((next.block != air || next.panels != Panels{}) && inTheWay(next.place)) {
                if (site.untilAsk <= 0) loud(interface_->translate("Somebody stands where a wall should be"));
                if (site.untilAsk <= 0) site.untilAsk = asksToMove;
                return true;
            }
            blocks_->setBlock(scene_, next.place, next.block, next.turn);
            for (int side = 0; side < 6; ++side) blocks_->setPanel(scene_, next.place, side, next.panels[static_cast<std::size_t>(side)]);
            site.owed -= 1;
            ++site.done;
            if (kind_.whenBuilds.empty() || site.untilNoise > 0) continue;
            site.untilNoise = kind_.every;
            (void)commands_->run(kind_.whenBuilds, {scene_, project_->player(), 0, middle(next.place)});
        }
        return site.done < site.all;
    }
    [[nodiscard]] bool inTheWay(const BlockPlace& at) const {
        const Scene* scene = world_->findScene(scene_);
        std::vector<ObjectId> all{project_->player()};
        for (const auto& one : network_->players()) all.push_back(network_->figure(one.number));
        return scene && std::any_of(all.begin(), all.end(), [&](ObjectId one) {
            if (one == 0 || !scene->has(one)) return false;
            const Vec3 place = scene->placement(one).position;
            return std::abs(place.x - at.x) < 0.9 && std::abs(place.z - at.z) < 0.9 && std::abs(place.y - (at.y + 0.5)) < 1.5;
        });
    }

    // ---- Asking for it ----

    void propose(const PlanKind& plan) {
        const Scene* scene = world_->findScene(scene_);
        const ObjectId player = project_->player();
        const BlockGrid* grid = blocks_->find(scene_);
        if (!grid || !scene || player == 0 || !scene->has(player)) return;
        for (const auto& [item, count] : plan.takes) {
            if (gameplay_->count(item) < count) return interface_->say(interface_->translate("You do not have everything for that"));
        }
        // In front of the player, with its door to them.
        const Placement at = scene->placement(player);
        const double angle = rigging_->rig(scene_, player) ? rigging_->facing(scene_, player).across * 0.01745329252 : 0;
        const Vec3 front{-std::sin(angle), 0, -std::cos(angle)};
        const bool alongX = std::abs(front.x) > std::abs(front.z);
        const int way = alongX ? (front.x > 0 ? 2 : 0) : (front.z > 0 ? 3 : 1);
        const BlockPlace from = blockAt(at.position);
        const auto size = building_->planned(scene_, plan.building, from, way);
        if (size.empty()) return interface_->say(interface_->translate("This can not be built here"));
        const Area area = areaOf(size);
        const int away = 2 + (alongX ? (front.x > 0 ? from.x - area.low.x : area.high.x - from.x) : (front.z > 0 ? from.z - area.low.z : area.high.z - from.z));
        BlockPlace place{from.x + (alongX ? (front.x > 0 ? away : -away) : 0), 0, from.z + (alongX ? 0 : (front.z > 0 ? away : -away))};
        place.y = grid->landscape().surface(place.x, place.z);
        const std::string why = problem(plan.name, place, way);

        MenuData menu{.title = interface_->translate(plan.title), .text = "", .choices = {}, .pauses = false, .name = menuName};
        menu.atSide = true;
        const std::string wide = std::to_string(area.high.x - area.low.x + 1), deep = std::to_string(area.high.z - area.low.z + 1);
        menu.text = wide + " x " + deep + " " + interface_->translate("blocks, right in front of you, with the door on your side") + ".";
        if (!why.empty()) menu.text += "\n\n" + interface_->translate(why) + ".";
        menu.choices.push_back({"Build it here", [this, name = plan.name, place, way, ok = why.empty()] {
            if (ok) order(name, place, way);
        }});
        menu.choices.back().dim = !why.empty();
        menu.choices.push_back({"Not here", {}});
        interface_->open(std::move(menu));
        const int dx = place.x - from.x, dz = place.z - from.z;
        mark({area.low.x + dx, 0, area.low.z + dz}, {area.high.x + dx, 0, area.high.z + dz});
    }
    void order(const std::string& plan, const BlockPlace& at, int way) {
        if (guest()) return network_->send(channel, "raise;" + textOf(BuildingSite{.plan = plan, .at = at, .way = way}));
        if (begin(plan, at, way)) agreed(plan);
    }
    void agreed(const std::string& plan) {
        const auto found = plans_.find(plan);
        if (found == plans_.end()) return;
        for (const auto& [item, count] : found->second.takes) (void)gameplay_->give(item, -std::min(count, gameplay_->count(item)));
        interface_->say(interface_->translate("The builders start right away"));
    }

    // Only on this computer, and only while the menu is open.
    void mark(const BlockPlace& low, const BlockPlace& high) {
        if (kind_.marker.empty() || guest()) return;
        unmark();
        const Landscape& land = blocks_->find(scene_)->landscape();
        for (const auto& [x, z] : {std::pair{low.x, low.z}, {low.x, high.z}, {high.x, low.z}, {high.x, high.z}}) {
            const Vec3 at{static_cast<double>(x), land.surface(x, z) + 0.6, static_cast<double>(z)};
            const ObjectId made = project_->make(kind_.marker, &at);
            for (const auto& one : project_->objects()) {
                if (one.id == made) markers_.push_back(one.name);
            }
        }
    }
    void unmark() {
        const auto all = std::exchange(markers_, {});
        for (const auto& name : all) {
            if (const PlacedObject* one = project_->find(name)) (void)commands_->run("disappear", {scene_, project_->player(), one->id});
        }
    }

    // ---- Between computers ----
    // A guest asks with "raise;cottage^12 3 -4^2". The host answers "yes;cottage" or "no;why", tells everybody
    // "loud;text", and "sites;cottage^12 3 -4^2^30|..." with how many percent are done.

    void loud(const std::string& text) {
        interface_->say(text);
        if (network_->role() == NetworkRole::host) network_->send(channel, "loud;" + text);
    }
    void tellAll() {
        if (network_->role() != NetworkRole::host) return;
        std::string text = "sites";
        for (const auto& one : sites_) text += ";" + textOf(one) + "^" + std::to_string(one.done * 100 / std::max<std::size_t>(one.all, 1));
        network_->send(channel, text);
    }
    void fromGuest(int number, const std::string& text) {
        const auto parts = split(text, ';');
        const auto asked = parts.size() == 2 && parts[0] == "raise" ? split(parts[1], '^') : std::vector<std::string>{};
        const Scene* scene = world_->findScene(scene_);
        const ObjectId figure = network_->figure(number);
        const auto place = asked.size() == 3 ? split(asked[1], ' ') : std::vector<std::string>{};
        if (place.size() != 3 || !scene || figure == 0 || !scene->has(figure) || !plans_.contains(asked[0])) return;
        const auto x = numberIn(place[0]), z = numberIn(place[2]), way = numberIn(asked[2]);
        const Vec3 near = scene->placement(figure).position;
        if (!x || !z || !way || !(std::hypot(*x - near.x, *z - near.z) <= furthestAsked) || !(*way >= 0 && *way <= 3)) return;
        BlockPlace at{static_cast<int>(*x), 0, static_cast<int>(*z)};
        at.y = blocks_->find(scene_)->landscape().surface(at.x, at.z);
        const std::string why = problem(asked[0], at, static_cast<int>(*way));
        network_->send(channel, begin(asked[0], at, static_cast<int>(*way)) ? "yes;" + asked[0] : "no;" + (why.empty() ? "There is too much to build already" : why), number);
    }
    void fromHost(const std::string& text) {
        const auto parts = split(text, ';');
        if (parts[0] == "yes" && parts.size() == 2) agreed(parts[1]);
        else if ((parts[0] == "no" || parts[0] == "loud") && parts.size() == 2) interface_->say(interface_->translate(parts[1]));
        else if (parts[0] == "sites") {
            told_.clear();
            for (std::size_t i = 1; i < parts.size() && told_.size() < mostSites; ++i) {
                const auto one = split(parts[i], '^');
                const auto place = one.size() == 4 ? split(one[1], ' ') : std::vector<std::string>{};
                const auto done = place.size() == 3 ? numberIn(one[3]) : std::nullopt;
                if (!done || !plans_.contains(one[0])) continue;
                BuildingSite made{.plan = one[0], .done = static_cast<std::size_t>(std::clamp(*done, 0.0, 100.0)), .all = 100};
                made.at = {static_cast<int>(numberIn(place[0]).value_or(0)), static_cast<int>(numberIn(place[1]).value_or(0)), static_cast<int>(numberIn(place[2]).value_or(0))};
                told_.push_back(made);
            }
        }
    }

    // "Cottage: 45%", of the nearest one that is not far, or empty.
    [[nodiscard]] std::string nearestSite() const {
        const Scene* scene = project_ ? world_->findScene(scene_) : nullptr;
        const ObjectId player = project_ ? project_->player() : 0;
        if (!scene || player == 0 || !scene->has(player)) return "";
        const Vec3 at = scene->placement(player).position;
        std::string text;
        double nearest = furthestAsked;
        const auto look = [&](const BuildingSite& one) {
            const double far = std::hypot(one.at.x - at.x, one.at.z - at.z);
            if (far > nearest || !plans_.contains(one.plan)) return;
            nearest = far;
            text = interface_->translate(plans_.at(one.plan).title) + ": " + std::to_string(one.done * 100 / std::max<std::size_t>(one.all, 1)) + "%";
        };
        if (guest()) std::for_each(told_.begin(), told_.end(), look);
        else std::for_each(sites_.begin(), sites_.end(), look);
        return text;
    }

    World* world_ = nullptr;
    Blocks* blocks_ = nullptr;
    WorldBuilding* building_ = nullptr;
    Commands* commands_ = nullptr;
    Interface* interface_ = nullptr;
    Gameplay* gameplay_ = nullptr;
    Network* network_ = nullptr;
    Rigging* rigging_ = nullptr;
    Towns* towns_ = nullptr;
    GameParts* parts_ = nullptr;
    Project* project_ = nullptr;
    Subscription heard_;

    BuildersKind kind_;
    std::map<std::string, PlanKind> plans_;
    std::string scene_;
    std::vector<Site> sites_;
    std::vector<BuildingSite> told_;   // for a guest, with percents
    std::vector<std::string> markers_; // names of objects
    double untilTell_ = 0;
};

} // namespace

std::unique_ptr<Module> makeBuilders() { return std::make_unique<BuildersModule>(); }

} // namespace accursed
