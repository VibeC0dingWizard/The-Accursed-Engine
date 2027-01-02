// Made by AI
// Builds scenes from a game's data and runs the simple behaviours that need no
// code: player controls, and what happens when a player touches something.

#include "accursed/project/project.hpp"

#include <algorithm>
#include <charconv>
#include <chrono>
#include <cmath>
#include <limits>
#include <functional>
#include <future>
#include <map>
#include <numbers>
#include <optional>
#include <random>
#include <set>
#include <sstream>
#include <tuple>
#include <utility>
#include <vector>

#include "accursed/ai/ai.hpp"
#include "accursed/animation/animation.hpp"
#include "accursed/audio/audio.hpp"
#include "accursed/commands/commands.hpp"
#include "accursed/input/input.hpp"
#include "accursed/kernel/kernel.hpp"
#include "accursed/platform/platform.hpp"
#include "accursed/rigging/rigging.hpp"
#include "accursed/world/geometry.hpp"
#include "accursed/world/world_module.hpp"

namespace accursed {

namespace {

constexpr double swimSpeed = 4, swimDrag = 0.65, sinkSpeed = 2, glideSpeed = 2.5; // meters per second up in a fluid, the part of walking that is left, how fast one sinks at most, and the same for those who fly
constexpr double kneesBelow = 0.25;           // of how tall someone is, below their middle
constexpr double caveBegins = 2, caveFades = 8; // meters below the ground: where the background of caves begins, and until it is all there is
constexpr double outOfTheWay = 100000;       // meters above the world, for a player who is not there
constexpr double secondsBetweenChecks = 0.5; // how often to look for saved files
constexpr double checkTakes = 0.1;           // seconds before that when it begins, next to the game, because it takes long with many files
constexpr std::size_t manyFiles = 300;       // from this many on the game does not wait for it
constexpr double hitReach = 3.5;             // meters from the player to the nearest side of what they can hit
constexpr double turnPerPixel = 0.15;         // degrees that the camera turns for each pixel of the mouse
constexpr double turnPerSecond = 150;         // and with a stick or a key
constexpr double zoomStep = 0.85;             // times the distance, for each step of the wheel
constexpr double zoomSpeed = 14;              // how quickly the camera gets there
constexpr double closestCamera = 2, furthestCamera = 26; // meters. Closer is first person
constexpr double eyesDown = 5;                // degrees down at most, when first person begins
constexpr double lowestCamera = -55, steepestCamera = 85; // degrees down
constexpr double cameraLine = 40;            // meters behind the player that are searched for walls
constexpr double cameraGap = 0.35;           // meters between the camera and a wall
constexpr double cameraBack = 0.15;          // meters that it moves back in each step when the wall is gone
constexpr double forgetAfter = 5;            // seconds until an object that was made and is gone is forgotten
constexpr double buildReach = 6;             // meters from the player to a block they can change
constexpr double walkSpeed = 3;              // meters per second at which the walk animation has its own speed
constexpr double hopReach = 2.0 / 25;        // seconds in the air for each meter a second upwards, with the usual gravity
constexpr double hopRest = 0.45;             // seconds that a hopping NPC stays on the ground
constexpr double hopTurnSpeed = 150;         // degrees per second, slower so that a soft body does not twist
constexpr double npcTurnSpeed = 270;         // degrees per second
constexpr double determinedRests = 3;       // times as long between two of those that look further
constexpr double fleesEvery = 0.3;          // seconds between two looks whether an NPC is in a bad place
constexpr int fleesTo = 8;                   // meters around it where it looks for a better one
constexpr double squeezedTo = 0.45;          // meters that are enough for an NPC that squeezes
constexpr double squeezedFor = 0.4;          // seconds that it stays small at least
constexpr double hoverRises = 1.5;           // meters a second up and down, for an ethereal one that hovers
constexpr double hoverTurns = 6;             // how quickly it changes its way
constexpr double pathEvery = 0.8;            // seconds between two looks for a way
constexpr double callReach = 20;             // meters an NPC can call others of its group
constexpr double deepestDrop = 3;            // meters an NPC dares to go down at once
constexpr double eyeHeight = 0.375;          // above the middle, as a part of the whole height
constexpr double thinSample = 0.8;            // the same for a panel
constexpr int panelsOfBlock = 4;
constexpr double panelHardness = 0.5;         // how long a panel takes to dig, compared with a block
constexpr double sampleSize = 0.35;          // of the small block that shows how the next one will be turned
constexpr double pointerSpeed = 0.9;         // of the window's height each second, with a controller
constexpr double useReach = 2.5;             // meters from the player to something they can use
constexpr double usePointed = 4;             // the same for what they point at
constexpr double betweenBlocks = 0.2;         // seconds between blocks that take no time, while the button is down
constexpr double knockEvery = 0.35;          // seconds between two sounds of digging
constexpr Color crackColor{0.07f, 0.06f, 0.07f};
constexpr Color outlineColor{0.93f, 0.92f, 0.85f}; // around the block that is pointed at
constexpr std::array<std::uint8_t, 3> hostileColor{255, 60, 48}; // of the reticle
constexpr double outlineThick = 0.018, outlineOut = 0.012; // meters
constexpr std::size_t mostTrunk = 3000; // blocks of one trunk. Bigger ones do not come down
constexpr int leavesReach = 6;          // blocks from a trunk to the leaves it holds
// The cracks in a block that is being dug, in sixteenths of a side: left, bottom, width and height. They grow from the middle.
constexpr std::array<std::array<int, 4>, 14> crackLines{{{7, 7, 3, 1}, {9, 8, 1, 3}, {5, 6, 2, 1}, {10, 10, 2, 1}, {5, 3, 1, 3}, {7, 4, 1, 3}, {11, 11, 1, 3}, {3, 3, 2, 1}, {8, 3, 3, 1}, {12, 13, 3, 1}, {5, 8, 1, 4}, {1, 2, 2, 1}, {11, 2, 1, 1}, {2, 11, 3, 1}}};
constexpr const char* startOf = "start "; // and the scene, in saved games
constexpr double flightTurns = 2.2;          // how fast one that flies gets to another speed and direction
constexpr double fightingRoom = 0.65;       // meters that one with an attack leaves between its side and whoever it is after
constexpr double stepLength = 1.6;           // meters between two footsteps that can be heard

// A player or an NPC.
struct Character {
    ObjectId id = 0;
    Placement start;
    double speed = 0, jump = 0, watches = 0, sprint = 1;
    std::string animation; // while standing still
    Facing facing;         // at first
    bool rigged = false;
    double wanders = 0, chases = 0;
    std::string stepSound, jumpSound, chaseSound; // or empty
    double walked = 0; // meters since the last footstep

    // For NPCs.
    std::string mindName, group;
    bool needsToSee = false;
    std::string chasesWhen;
    std::unique_ptr<Mind> mind = {}; // or empty for one that only stands there
    bool hunting = false, arrived = false, stuck = false;
    std::optional<Vec3> goal = {};   // where it is going. Directions are the model's own: y is up
    std::vector<Vec3> path = {};     // the places on the way there, or empty to go straight
    double pathLeft = 0;             // seconds until it looks for the way again
    bool swims = false;              // lives in a fluid, and never leaves it
    double weight = 0;               // its gravity, while it flies and has none
    double drift = 0;                // seconds it has swum, for going up and down
    bool keepsOff = false;           // has an attack, so it does not have to walk into anybody
    double hops = 0, hopLeft = 0;    // how fast it hops up, or 0 to walk, and seconds until the next hop
    bool ethereal = false;           // goes through everything
    std::optional<Vec3> refuge = {}; // where it goes to get out of a bad place
    double fleeLeft = 0;             // seconds until it looks again whether this is one
    std::optional<double> turnsAside = 0.0; // degrees that an ethereal one goes past what is bad, or empty when it cannot
    Vec3 fullSize;                   // of one that squeezes, or nothing
    bool turnsUp = true;             // whether an ethereal one can go up or down as it wants to
    double smallLeft = 0;            // seconds that it stays small
};


// An object that makes a sound by itself.
struct Noise {
    ObjectId id = 0;
    std::string sound;
    double every = 0; // seconds, or 0 for all the time
    double left = 0;  // until the next time
};

// The parts of a running scene that the text files gave a behaviour.
struct Behaviours {
    std::vector<Character> players, npcs;
    std::map<ObjectId, std::string> touched, used, hit; // lines of commands
    std::map<ObjectId, std::string> touchSounds;
    std::vector<Noise> noises;
    std::vector<PlacedObject> objects;
    std::set<std::string> names; // of every object there was
    std::map<std::string, int> counts; // the last number of each name
    std::map<std::string, std::pair<std::string, Vec3>> made; // by a command: from which object, and where
};

class ProjectModule final : public Module, public Project {
public:
    ProjectModule(std::filesystem::path folder, std::function<GameExtras()> extras, bool still) : folder_(std::move(folder)), extras_(std::move(extras)), still_(still) {}

    ModuleInfo info() const override {
        return {"AI_accursed-project",
                {0, 1},
                {{"project", {1, 20}}},
                {{"platform", {1, 1}}, {"world", {1, 0}}, {"physics", {1, 6}}, {"rendering", {1, 12}}, {"rigging", {1, 2}}, {"animation", {1, 0}}, {"blocks", {1, 1}}, {"audio", {1, 0}}, {"input", {1, 0}}, {"assets", {1, 1}}, {"ai", {1, 0}}, {"commands", {1, 0}}, {"game parts", {1, 4}}}};
    }

    void start(Kernel& kernel) override {
        platform_ = &kernel.get<Platform>();
        world_ = &kernel.get<World>();
        physics_ = &kernel.get<Physics>();
        rendering_ = &kernel.get<Rendering>();
        rigging_ = &kernel.get<Rigging>();
        animation_ = &kernel.get<Animation>();
        blocks_ = &kernel.get<Blocks>();
        audio_ = &kernel.get<Audio>();
        input_ = &kernel.get<Input>();
        assets_ = &kernel.get<Assets>();
        ai_ = &kernel.get<Ai>();
        commands_ = &kernel.get<Commands>();
        parts_ = &kernel.get<GameParts>();
        messages_ = &kernel.messages();
        addCommands();
        failures_ = kernel.messages().subscribe<CommandFailed>([this](const CommandFailed& failed) {
            platform_->setTitle("PROBLEM: '" + failed.text + "': " + failed.problem);
        });
        doings_ = kernel.messages().subscribe<ActionChanged>([this](const ActionChanged& change) {
            if (change.down && !current_.empty() && !paused_) act(change.action);
        });
        turns_ = kernel.messages().subscribe<MouseTurned>([this](const MouseTurned& mouse) {
            mouseTurned_.first += mouse.x * turnPerPixel;
            mouseTurned_.second += mouse.y * turnPerPixel;
        });
        touches_ = kernel.messages().subscribe<Touched>([this](const Touched& message) { onTouched(message); });

        assets_->openGame(folder_);
        saved_ = assets_->times();
        kernel.provide<Project>(*this);
        game_ = read();
        for (const auto& action : game_.actions) input_->setAction(action);
        audio_->setSounds(game_.sounds);
        enter(game_.start);
    }

    void update(double seconds) override {
        sinceCheck_ += seconds;
        if (sinceCheck_ >= secondsBetweenChecks - checkTakes && !looking_.valid()) {
            looking_ = std::async(std::launch::async, [folders = assets_->folders()] { return openAssets(folders)->times(); });
        }
        const bool seen = looking_.valid() && (saved_.size() < manyFiles || looking_.wait_for(std::chrono::seconds(0)) == std::future_status::ready);
        if (reload_ || (sinceCheck_ >= secondsBetweenChecks && seen)) {
            sinceCheck_ = 0;
            const SaveTimes now = reload_ ? assets_->times() : looking_.get();
            looking_ = {};
            reloadIfSaved(now);
        }
        if (!next_.empty()) enter(std::exchange(next_, {}));
        steer(seconds);
        if (paused_) {
            updateParts(seconds);
            return;
        }
        if ((untilCarried_ -= seconds) <= 0) lookAtMore(100);
        point(seconds);
        control();
        if (!guided_) {
            roam(seconds);
            watch();
        }
        for (auto* all : {&running_.players, &running_.npcs}) {
            for (auto& one : *all) {
                animate(one);
                step(one, seconds);
            }
        }
        makeNoises(seconds);
        hear();
        keepDigging(seconds);
        showSample();
        showOutline();
        comeDown();
        updateParts(seconds);
        forgetGone(seconds);
    }

    void stop() noexcept override {
        if (parts_ && !current_.empty()) {
            for (auto* part : parts()) part->leave();
        }
        doings_.reset();
        fighter_ = nullptr;
        noticer_ = nullptr;
        warner_ = nullptr;
        turns_.reset();
        orbit_.reset();
        away_ = 0;
        throughEyes_ = false;
        touches_.reset();
        failures_.reset();
        kept_.clear();
        restoring_.reset();
        paused_ = guided_ = reload_ = absent_ = false;
        before_.clear();
        seed_.reset();
        land_.clear();
        building_.reset();
        thin_ = false;
        quarters_.clear();
        carried_.clear();
        others_.clear();
        pointer_.reset();
        sample_ = cracks_ = outline_ = 0;
        holds_ = false;
        dug_.reset();
        running_ = {};
        current_.clear();
        next_.clear();
        problem_.clear();
        sinceCheck_ = 0;
    }

    const std::string& currentScene() const override { return current_; }
    const SceneData& areaAt(const Vec3& at) const override { return areaOf(game_.scenes.at(current_), at); }
    const std::string& problem() const override { return problem_; }

    void goTo(const std::string& scene) override {
        if (!game_.scenes.contains(scene)) throw ProjectError("There is no scene named '" + scene + "'");
        next_ = scene;
    }

    const GameData& game() const override { return checking_ ? *checking_ : game_; }
    const std::vector<PlacedObject>& objects() const override { return running_.objects; }
    const PlacedObject* find(const std::string& name) const override {
        const Scene* scene = world_->findScene(current_);
        for (const auto& object : running_.objects) {
            if (object.name == name && scene && scene->has(object.id)) return &object;
        }
        return nullptr;
    }
    ObjectId player() const override { return running_.players.empty() ? 0 : running_.players.front().id; }

    ObjectId make(const std::string& name, const Vec3* at) override {
        Scene& scene = *world_->findScene(current_);
        const auto& all = game_.scenes.at(current_).objects;
        const auto found = std::find_if(all.begin(), all.end(), [&](const ObjectData& object) { return object.name == name; });
        if (found == all.end()) throw ProjectError("There is no object named '" + name + "' in this scene to make");
        const BlockGrid* grid = blocks_->find(current_);
        const auto object = std::make_shared<const ObjectData>(fitted(*found, tall(scene)));
        Placement place = placesOf(*object, grid ? &grid->landscape() : nullptr).front();
        if (at) place.position = *at;
        const ObjectId id = add(scene, object, place, running_);
        const PlacedObject& made = running_.objects.back();
        running_.made[made.name] = {name, place.position};
        for (auto* part : parts()) part->added(made);
        return id;
    }

    ObjectId makeFigure(const Vec3& at) override {
        const auto like = std::find_if(running_.objects.begin(), running_.objects.end(), [](const PlacedObject& object) { return object.data->player; });
        if (like == running_.objects.end()) return 0;
        Scene& scene = *world_->findScene(current_);
        const ObjectId id = scene.add({at, {}});
        dress(scene, id, *like->data);
        return id;
    }
    void setOthers(std::vector<ObjectId> objects) override { others_ = std::move(objects); }
    void setGuided(bool guided) override { guided_ = guided; }
    std::vector<ObjectId> everyone() const override {
        std::vector<ObjectId> all;
        const Scene* scene = world_->findScene(current_);
        if (!scene) return all;
        if (const ObjectId own = player(); !absent_ && own != 0 && scene->has(own)) all.push_back(own);
        for (const ObjectId other : others_) {
            if (scene->has(other)) all.push_back(other);
        }
        return all;
    }
    void setAbsent(bool absent) override {
        if (absent == absent_) return;
        if (absent) {
            pause(false);
            before_ = save();
        }
        absent_ = absent;
    }

    void pause(bool paused) override {
        if (absent_) paused = false;
        paused_ = paused;
        if (!current_.empty()) physics_->setPaused(current_, paused);
    }
    bool paused() const override { return paused_; }
    void useFighter(Fighter* fighter) override { fighter_ = fighter; }
    bool strike() override { return hit(); }
    bool strike(ObjectId object, const Vec3& way) override { return canStrike(object) && hit(object, way); }
    bool canStrike(ObjectId object) const override {
        const Scene* scene = current_.empty() ? nullptr : world_->findScene(current_);
        return scene && !paused_ && !running_.players.empty() && scene->has(running_.players.front().id) && running_.hit.contains(object) && scene->has(object);
    }
    std::optional<BlockHit> pointed(bool fluidsToo) const override {
        const auto pointer = input_->pointer();
        const BlockGrid* grid = current_.empty() ? nullptr : blocks_->find(current_);
        const Scene* scene = world_->findScene(current_);
        if (!pointer || !grid || running_.players.empty() || !scene->has(running_.players.front().id)) return std::nullopt;
        const Sight sight = rendering_->sightAt(pointer->x, pointer->y);
        const BlockPlace flat = blockAt({sight.from.x, sight.from.y, 0});
        const auto hit = grid->flat() ? std::optional(BlockHit{flat, flat}) : firstBlock(*grid, sight.from, sight.direction, 100, fluidsToo);
        if (!hit) return std::nullopt;
        const Vec3 way = geometry::minus(middleOf(hit->block), scene->placement(running_.players.front().id).position);
        return std::sqrt(geometry::dot(way, way)) <= buildReach ? hit : std::nullopt;
    }
    std::optional<Usable> usable() const override {
        if (current_.empty() || paused_ || running_.players.empty()) return std::nullopt;
        const ObjectId player = running_.players.front().id;
        if (!world_->findScene(current_)->has(player)) return std::nullopt;
        const auto found = toUse(player);
        return found ? std::optional(found->what) : std::nullopt;
    }
    bool cameraTurns() const override {
        const auto scene = game_.scenes.find(current_);
        if (absent_ || scene == game_.scenes.end() || !scene->second.cameraTurns || !walksDeep()) return false;
        return player() != 0 && rendering_->orbit().has_value();
    }
    bool firstPerson() const override { return throughEyes_ && cameraTurns(); }
    void turnCamera(double across, double down) override {
        if (!cameraTurns()) return;
        startOrbit();
        orbit_->across = std::remainder(orbit_->across + across, 360.0);
        orbit_->down = std::clamp(orbit_->down + down, throughEyes_ ? -steepestCamera : lowestCamera, steepestCamera);
    }
    void zoomCamera(double steps) override {
        if (!cameraTurns()) return;
        startOrbit();
        if (throughEyes_) {
            if (steps >= 0) return;
            throughEyes_ = false;
            away_ = orbit_->away = closestCamera;
            orbit_->down = downBefore_;
            return;
        }
        // The last step before the eyes always is the closest one, so that nobody gets there by accident.
        if (steps > 0 && away_ <= closestCamera) {
            throughEyes_ = true;
            downBefore_ = orbit_->down;
            orbit_->down = std::min(orbit_->down, eyesDown); // most of the time from above, which would show only the ground
        }
        else away_ = std::clamp(away_ * std::pow(zoomStep, steps), closestCamera, furthestCamera);
    }
    void setPace(double part, bool sprints) override {
        pace_ = std::max(part, 0.0);
        sprints_ = sprints;
    }
    void setWings(double rise) override { wings_ = std::max(rise, 0.0); }
    void setStride(double walking, double jumping) override {
        stride_ = std::max(walking, 0.0);
        leap_ = std::max(jumping, 0.0);
    }
    void direct(ObjectId npc, const std::optional<Errand>& errand) override {
        if (errand) errands_[npc] = *errand;
        else errands_.erase(npc);
    }
    void setPaceOf(ObjectId object, double part) override {
        if (part == 1) paces_.erase(object);
        else paces_[object] = std::max(part, 0.0);
    }
    void setGait(ObjectId object, const std::optional<Gait>& gait) override {
        if (gait) gaits_[object] = *gait;
        else gaits_.erase(object);
    }
    void useNoticer(Noticer* noticer) override { noticer_ = noticer; }
    void useWarner(Warner* warner) override { warner_ = warner; }
    void hold(ObjectId object, std::optional<Held> held) override {
        if (held) held_[object] = std::move(*held);
        else held_.erase(object);
    }
    std::string chosenBlock() const override {
        const BlockGrid* grid = builds() ? blocks_->find(current_) : nullptr;
        return !grid || nextBlock() == air ? "" : grid->kinds().kind(nextBlock()).name;
    }
    std::string diggingUp() const override {
        const BlockGrid* grid = dug_ && dug_->seconds > 0 ? blocks_->find(current_) : nullptr;
        return grid ? grid->kinds().kind(dug_->block).name : "";
    }
    bool digUp(const BlockPlace& place) override { return digOut(place, true); }
    void setSky(const Color& color) override {
        sky_ = color;
        const auto scene = game_.scenes.find(current_);
        if (scene != game_.scenes.end() && (!scene->second.caveBackground || !blocks_->find(current_))) rendering_->setBackground(color);
    }
    void useDigger(Digger* digger) override {
        digger_ = digger;
        letGo();
    }

    // ---- Thin walls. Four panels are made of one block, and what is left of a block is kept for the next ones ----

    // A block that is pointed at, or one of the panels in its place.
    struct Spot {
        BlockPlace place;
        int panel = -1;
        bool operator==(const Spot&) const = default;
    };
    [[nodiscard]] static BlockId blockIn(const BlockGrid& grid, const Spot& spot) { return spot.panel < 0 ? grid.at(spot.place) : grid.panelAt(spot.place, spot.panel); }
    [[nodiscard]] static Vec3 middleIn(const Spot& spot) {
        if (spot.panel < 0) return middleOf(spot.place);
        const Vec3 middle = panelBox(spot.panel).middle;
        return {spot.place.x + middle.x, spot.place.y + middle.y, spot.place.z + middle.z};
    }
    [[nodiscard]] std::string itemOf(BlockId block) const {
        const auto& sounds = game_.scenes.at(current_).landscape->sounds;
        const auto found = sounds.find(blocks_->find(current_)->kinds().kind(block).name);
        return found == sounds.end() ? "" : found->second.item;
    }
    [[nodiscard]] bool isThin() const { return thin_ && nextBlock() != air && blocks_->find(current_)->kinds().isWhole(nextBlock()) && !blocks_->find(current_)->flat(); }

    bool digPanel(const Spot& spot, bool giving) {
        const BlockId block = blockIn(*blocks_->find(current_), spot);
        if (block == air || running_.players.empty()) return false;
        const std::string item = itemOf(block);
        const BlockSounds about = aboutBlock(spot);
        if (!about.dig.empty()) audio_->playAt(about.dig, current_, middleIn(spot));
        blocks_->setPanel(current_, spot.place, spot.panel, air);
        if (!giving || item.empty() || building_ == "free") return true;
        if (++quarters_[item] >= panelsOfBlock) {
            quarters_.erase(item);
            (void)commands_->run("give 1 " + item, Doer{current_, running_.players.front().id, 0, middleIn(spot)});
        }
        return true;
    }

    // Where the next panel goes: against what is pointed at, or up from there when that is near an edge. When it is
    // something small, such as a wire, or the inside of a wall, it is closed in from this side.
    [[nodiscard]] std::optional<Spot> panelSpot(double x, double y) const {
        if (!builds() || running_.players.empty() || !isThin()) return std::nullopt;
        const BlockGrid& grid = *blocks_->find(current_);
        const Scene& scene = *world_->findScene(current_);
        if (!scene.has(running_.players.front().id)) return std::nullopt;
        const Sight sight = rendering_->sightAt(x, y);
        const auto hit = firstBlock(grid, sight.from, sight.direction, 100);
        if (!hit || hit->side < 0) return std::nullopt;
        const auto isFree = [&](const Spot& spot) { return grid.canPanel(spot.place, spot.panel, nextBlock()) && blockIn(grid, spot) == air; };
        std::vector<Spot> wanted;
        const BlockId there = grid.at(hit->block);
        if (hit->panel >= 0 && hit->before == hit->block) wanted.push_back({hit->block, hit->side});
        else if (hit->panel < 0 && !grid.kinds().fills(there, hit->side, grid.turnAt(hit->block))) {
            // The side where one looks into its place.
            double last = -1;
            int into = -1;
            for (int d = 0; d < 3; ++d) {
                const double way = geometry::part(sight.direction, d), low = geometry::part(Vec3{hit->block.x - 0.5, static_cast<double>(hit->block.y), hit->block.z - 0.5}, d);
                if (way == 0) continue;
                if (const double at = ((way > 0 ? low : low + 1) - geometry::part(sight.from, d)) / way; at > last) {
                    last = at;
                    into = 2 * d + (way > 0 ? 0 : 1);
                }
            }
            if (into >= 0) wanted.push_back({hit->block, into});
        } else if (hit->before != hit->block) {
            const int against = hit->side ^ 1;
            const Vec3 in{hit->point.x - hit->before.x + 0.5, hit->point.y - hit->before.y, hit->point.z - hit->before.z + 0.5};
            double nearest = panelThick;
            int edge = -1;
            for (int side = 0; side < 6; ++side) {
                const double far = side % 2 == 0 ? geometry::part(in, side / 2) : 1 - geometry::part(in, side / 2);
                if (side / 2 == against / 2 || far >= nearest) continue;
                nearest = far;
                edge = side;
            }
            if (edge >= 0) wanted.push_back({hit->before, edge});
            wanted.push_back({hit->before, against});
        }
        const auto found = std::find_if(wanted.begin(), wanted.end(), isFree);
        if (found == wanted.end()) return std::nullopt;
        const Vec3 middle = middleIn(*found), size = panelBox(found->panel).size;
        const auto apart = geometry::minus(middle, scene.placement(running_.players.front().id).position);
        if (std::sqrt(geometry::dot(apart, apart)) > buildReach + (digger_ ? digger_->reach() : 0)) return std::nullopt;
        for (const auto* all : {&running_.players, &running_.npcs}) {
            for (const auto& other : *all) {
                if (!scene.has(other.id)) continue;
                const Vec3 at = scene.placement(other.id).position, own = physics_->body(current_, other.id).size;
                if (std::abs(at.x - middle.x) < (own.x + size.x) / 2 && std::abs(at.y - middle.y) < (own.y + size.y) / 2 && std::abs(at.z - middle.z) < (own.z + size.z) / 2) return std::nullopt; // someone is standing there
            }
        }
        return *found;
    }
    void buildPanel(const Spot& spot) {
        const BlockId building = nextBlock();
        const std::string item = itemOf(building);
        if (!item.empty() && building_ != "free") {
            const Doer doer{current_, running_.players.front().id, 0};
            if (const auto left = quarters_.find(item); left != quarters_.end()) {
                if (--left->second <= 0) quarters_.erase(left);
            } else {
                if (numberIn(commands_->read(item, doer).value_or("0")).value_or(0) < 1) return;
                (void)commands_->run("take 1 " + item, doer);
                quarters_[item] = panelsOfBlock - 1;
            }
        }
        const auto& sounds = game_.scenes.at(current_).landscape->sounds;
        const auto made = sounds.find(blocks_->find(current_)->kinds().kind(building).name);
        if (made != sounds.end() && !made->second.build.empty()) audio_->playAt(made->second.build, current_, middleIn(spot));
        blocks_->setPanel(current_, spot.place, spot.panel, building);
        lookAtCarried();
    }

    // Takes a block out of the ground. It can also give nothing.
    bool digOut(const BlockPlace& place, bool giving, bool quiet = false) {
        const BlockGrid* grid = blocks_->find(current_);
        if (!grid || running_.players.empty() || !builds() || place.y <= grid->landscape().lowest()) return false;
        const BlockId block = grid->at(place);
        if (block == air || !grid->kinds().kind(block).fluid.empty()) return false;
        const Doer doer{current_, running_.players.front().id, 0, middleOf(place)};
        const auto& sounds = game_.scenes.at(current_).landscape->sounds;
        const auto found = sounds.find(grid->kinds().kind(block).name);
        const BlockSounds made = found == sounds.end() ? BlockSounds{} : found->second; // a copy, because commands can change everything
        const bool natural = placedHere_.erase(place) == 0;
        if (!giving) {
            if (!made.dig.empty()) audio_->playAt(made.dig, current_, middleOf(place));
            blocks_->setBlock(current_, place, air);
            return true;
        }
        int gives = made.item.empty() ? 0 : 1;
        if (natural && gives > 0 && !made.bonus.empty()) {
            // With a bonus of 3 it is anything from nothing up to 3 more, and nothing more twice as often.
            const int bonus = static_cast<int>(std::clamp(numberIn(commands_->read(made.bonus, doer).value_or("0")).value_or(0), 0.0, 1000.0));
            gives += std::max(std::uniform_int_distribution<int>(0, bonus + 1)(random_) - 1, 0);
        }
        if (gives > 0) (void)commands_->run("give " + std::to_string(gives) + " " + made.item, doer);
        if (!made.dig.empty() && !quiet) audio_->playAt(made.dig, current_, middleOf(place));
        blocks_->setBlock(current_, place, air);
        if (natural && made.tree == "trunk") fell(place);
        if (!made.dug.empty()) (void)commands_->run(made.dug, doer);
        for (int i = 0; natural && i < std::max(gives, 1) && !made.found.empty(); ++i) (void)commands_->run(made.found, doer);
        return true;
    }
    void reload() override { reload_ = true; }

    void setStart(const Vec3& feet) override {
        starts_[current_] = feet;
        beginAtStart();
    }

    SaveData save() const override {
        SaveData data;
        sceneState(data);
        data["game"]["scene"] = current_;
        for (const auto& [scene, at] : starts_) data["game"][startOf + scene] = words({at});
        if (building_) data["game"]["building"] = *building_;
        if (seed_) data["game"]["seed"] = std::to_string(*seed_);
        for (const auto& [name, scene] : game_.scenes) {
            if (scene.landscape) data["land"][name] = std::to_string(scene.landscape->settings.version);
        }
        for (const auto& [name, parts] : land_) {
            for (const auto& [part, version] : parts) data["land"][name + "|" + std::to_string(part.first) + " " + std::to_string(part.second)] = std::to_string(version);
        }
        for (const auto& [name, state] : kept_) {
            if (name == current_) continue;
            for (const auto& [group, values] : state) data["kept " + name + "/" + group] = values;
        }
        saveQuarters(data);
        for (const auto* part : parts_->all()) part->save(data);
        return absent_ ? withoutPlayer(std::move(data)) : data;
    }

    SaveData savePlayer() const override {
        SaveData data;
        for (const auto* part : parts_->all()) part->save(data);
        const Scene* scene = world_->findScene(current_);
        for (const auto& object : running_.objects) {
            if (!object.data->player || !scene || !scene->has(object.id)) continue;
            const Placement& at = scene->placement(object.id);
            data["places"][object.name] = words({at.position, {at.turn.x, at.turn.y, at.turn.z}, {}});
        }
        data["character"]["scene"] = current_;
        for (const auto& [name, start] : starts_) data["character"][startOf + name] = words({start});
        if (building_) data["character"]["building"] = *building_;
        saveQuarters(data);
        return onlyPlayer(std::move(data));
    }
    SaveData onlyPlayer(SaveData data) const override {
        // The language and the music are of the computer, and helpers are objects of the world.
        static const std::set<std::string> others{"saved game", "interface", "music", "helpers"};
        std::erase_if(data, [](const auto& group) { return group.first != "places" && (ofWorld(group.first) || others.contains(group.first)); });
        if (const auto places = data.find("places"); places != data.end()) {
            std::erase_if(places->second, [&](const auto& place) {
                return std::none_of(running_.objects.begin(), running_.objects.end(), [&](const PlacedObject& object) { return object.data->player && object.name == place.first; });
            });
        }
        return data;
    }

    void restore(SaveData data) override {
        const auto game = data.find("game");
        if (game == data.end() || !game_.scenes.contains(game->second["scene"])) throw ProjectError("This saved game is about a scene that is no longer there");
        next_ = game->second["scene"];
        restoring_ = std::move(data);
    }

private:
    // Those that take part in the scene.
    [[nodiscard]] std::vector<GamePart*> parts() const {
        std::vector<GamePart*> all = parts_->all();
        if (still_) std::erase_if(all, [](const GamePart* part) { return !part->shows(); });
        return all;
    }

    // The world as it is now, with the player as they were when they left.
    [[nodiscard]] SaveData withoutPlayer(SaveData now) const {
        SaveData data = before_;
        std::erase_if(data, [](const auto& group) { return ofWorld(group.first); });
        for (auto& [name, group] : now) {
            if (ofWorld(name)) data[name] = std::move(group);
        }
        const auto places = before_.find("places");
        for (const auto& object : running_.objects) {
            if (!object.data->player) continue;
            data["places"].erase(object.name);
            if (places != before_.end() && places->second.contains(object.name)) data["places"][object.name] = places->second.at(object.name);
        }
        return data;
    }
    // Everything else in a saved game belongs to its player.
    static bool ofWorld(const std::string& group) {
        static const std::set<std::string> worlds{"game", "gone", "made", "places", "blocks", "panels", "placed", "spawned", "values of objects", "machines", "machines waiting", "stations", "looted", "world", "day", "land", "people", "people here", "hearts", "towns", "families", "graves", "builders", "birthdays", "raids", "bands", "lairs", "companions", "companions lost"};
        return worlds.contains(group) || group.starts_with("kept ") || group.starts_with("growing ") || group.starts_with("character ");
    }

    // Reads the files, and finds mistakes before anything of the running game changes.
    GameData read() {
        GameExtras extras = extras_ ? extras_() : GameExtras{};
        extras.assets = assets_;
        assets_->openGame(folder_);
        GameData game = loadGame(folder_, extras);
        struct Checking {
            const GameData*& now;
            ~Checking() { now = nullptr; }
        } checking{checking_ = &game};
        checkNames(game);
        for (auto* part : parts_->all()) part->load(game);
        for (auto* part : parts_->all()) part->check(game);
        for (const auto& [name, scene] : game.scenes) {
            for (const auto& object : scene.objects) {
                checkLine(object.touched, "'when touched'");
                checkLine(object.used, "'when used'");
                checkLine(object.hit, "'when hit'");
                if (!object.chasesWhen.text.empty()) checkLine({"if " + object.chasesWhen.text + ": pause", object.chasesWhen.file, object.chasesWhen.line}, "'chases when'");
            }
        }
        for (const auto& [name, scene] : game.scenes) {
            if (!scene.landscape) continue;
            for (const auto& [block, sounds] : scene.landscape->sounds) {
                for (const auto& [line, what] : {std::pair{sounds.used, "when used"}, {sounds.dug, "when dug"}}) {
                    if (line.empty()) continue;
                    try {
                        commands_->check(line);
                    } catch (const std::exception& error) {
                        throw ProjectError("[block " + block + "]: '" + what + "': " + error.what());
                    }
                }
                if (sounds.item.empty()) continue;
                try {
                    commands_->check("give 1 " + sounds.item);
                } catch (const std::exception&) {
                    throw ProjectError("[block " + block + "]: There is no [item " + sounds.item + "]");
                }
            }
        }
        checkScenes(game);
        return game;
    }

    void checkLine(const CommandLine& line, const std::string& what) const {
        if (line.text.empty()) return;
        try {
            commands_->check(line.text);
        } catch (const std::exception& error) {
            throw ProjectError(line.file, line.line, what + " should be a command such as disappear, restart, send back or go to <scene>. " + error.what());
        }
    }

    // Names that neither the engine nor any part knows are usually spelling mistakes.
    void checkNames(const GameData& game) const {
        std::set<std::string> sections, objects, scenes;
        for (const auto* part : parts_->all()) {
            for (const auto& name : part->sections()) sections.insert(name);
            for (const auto& name : part->objectSettings()) objects.insert(name);
            for (const auto& name : part->sceneSettings()) scenes.insert(name);
        }
        const auto listed = [](const std::set<std::string>& names) {
            std::string text;
            for (const auto& name : names) text += ", " + name;
            return text;
        };
        const auto check = [&](const std::vector<Setting>& settings, const std::set<std::string>& known, const std::string& usual) {
            for (const auto& setting : settings) {
                if (!known.contains(setting.key)) throw ProjectError(setting.file, setting.line, "There is no setting named '" + setting.key + "' here. The choices are: " + usual + listed(known));
            }
        };
        for (const auto& [scene, section] : game.others) {
            if (sections.contains(section.kind)) continue;
            throw ProjectError(section.file, section.line, "There is no [" + section.kind + "]. The choices are: " + (scene.empty() ? "modules, controls" : "object, light, landscape") + ", sound, template, block, tile" + listed(sections));
        }
        for (const auto& [name, scene] : game.scenes) {
            check(scene.others, scenes, usualSceneSettings());
            for (const auto& object : scene.objects) check(object.others, objects, usualObjectSettings());
        }
    }

    void updateParts(double seconds) {
        for (auto* part : parts()) part->tick(seconds);
    }

    // ---- Commands that every game has ----

    void addCommands() {
        const auto needsScene = [this](const std::string& name) {
            if (!game().scenes.contains(name)) throw CommandError("There is no scene named '" + name + "', but the scenes are: " + sceneNames(game()));
        };
        const auto needsObject = [this](const std::string& name) {
            for (const auto& [scene, data] : game().scenes) {
                for (const auto& object : data.objects) {
                    if (object.name == name) return;
                }
            }
            throw CommandError("There is no object named '" + name + "'");
        };
        const auto needsNothing = [](const std::string& rest) {
            if (!rest.empty()) throw CommandError("'" + rest + "' does not belong here");
        };
        commands_->add({"disappear", "disappear: takes away what was touched or used", [this](const std::string&, const Doer& doer) { takeAway(doer.object); }, needsNothing});
        commands_->add({"restart", "restart: starts the scene from the beginning", [this](const std::string&, const Doer&) {
            kept_.erase(current_);
            fresh_ = true;
            next_ = current_;
        }, needsNothing});
        commands_->add({"send back", "send back: puts the player back where they started", [this](const std::string&, const Doer& doer) {
            for (const auto& one : running_.players) {
                if (doer.player == 0 || one.id == doer.player) toStart(one);
            }
        }, needsNothing});
        commands_->add({"go to", "go to <scene>: starts another scene", [this](const std::string& rest, const Doer&) { goTo(rest); }, needsScene});
        commands_->add({"make", "make <object>: adds an object of this scene. Add 'here' to put it where the command is done", [this](const std::string& rest, const Doer& doer) {
            const auto [name, here] = nameAndHere(rest);
            const Scene& scene = *world_->findScene(current_);
            const ObjectId by = doer.object != 0 && scene.has(doer.object) ? doer.object : player();
            if (here && doer.at) (void)make(name, &*doer.at);
            else if (here && by != 0 && scene.has(by)) {
                const Vec3 at = scene.placement(by).position;
                (void)make(name, &at);
            } else (void)make(name, nullptr);
        }, [needsObject](const std::string& rest) { needsObject(nameAndHere(rest).first); }});
        commands_->add({"remove", "remove <object>: takes away an object, with all its copies", [this](const std::string& rest, const Doer&) {
            for (const auto& object : std::vector<PlacedObject>(running_.objects)) {
                if (object.data->name == rest || object.name == rest) takeAway(object.id);
            }
        }, needsObject});
        commands_->add({"build with", "build with <block>: the block that the player builds next", [this](const std::string& rest, const Doer&) {
            const BlockGrid* grid = blocks_->find(current_);
            const auto block = grid ? grid->kinds().find(rest) : std::nullopt;
            if (!block) throw CommandError("There is no block named '" + rest + "' in this scene");
            chosen_ = *block;
            emptyHand_ = false;
            lookAtCarried();
            if (builds()) showBlock();
        }, [](const std::string& rest) {
            if (rest.empty()) throw CommandError("Say which block, such as: build with stone");
        }});
        commands_->add({"building", "building <carried, free or usual>: with 'carried' players can only choose and build blocks that they carry, and with 'free' building needs nothing", [this](const std::string& rest, const Doer&) {
            if (rest != "carried" && rest != "free" && rest != "usual") throw CommandError("This should be 'building carried', 'building free' or 'building usual'");
            building_ = rest;
            lookAtCarried();
            if (builds()) showBlock();
        }, [](const std::string& rest) {
            if (rest != "carried" && rest != "free" && rest != "usual") throw CommandError("This should be 'building carried', 'building free' or 'building usual'");
        }});
        commands_->add({"zoom", "zoom <steps>: brings the camera closer, or further away with a number below 0. Past the closest is first person", [this](const std::string& rest, const Doer&) { zoomCamera(numberIn(rest).value_or(0)); }, [](const std::string& rest) {
            if (!numberIn(rest)) throw CommandError("This needs a number of steps, such as: zoom 3");
        }});
        commands_->add({"push", "push <x>, <y>, <z>: throws the player or an object that way, in meters per second. Such as 'push 0, 12'", [this](const std::string& rest, const Doer& doer) {
            const Vec3 speed = vectorIn(rest);
            const ObjectId who = doer.player != 0 ? doer.player : player();
            if (who != 0 && world_->findScene(current_)->has(who)) physics_->setVelocity(current_, who, speed);
        }, [](const std::string& rest) { (void)vectorIn(rest); }});
        commands_->add({"shake", "shake <object> <speed>: its soft parts get a blow from the side of the player, in meters per second. Also 'this' or 'player'", [this](const std::string& rest, const Doer& doer) {
            const auto [name, speed] = nameAndSpeed(rest);
            const PlacedObject* object = find(name);
            const Scene& scene = *world_->findScene(current_);
            const ObjectId by = doer.player != 0 ? doer.player : player(), other = doer.object;
            const ObjectId who = object ? object->id : name == "this" ? other : name == "player" ? by : 0;
            if (who == 0 || !scene.has(who)) throw CommandError("There is no object named '" + name + "'");
            // From the other one of the two, or from the front.
            const ObjectId from = who == by ? other : by;
            Vec3 way;
            if (from != 0 && from != who && scene.has(from)) way = geometry::minus(scene.placement(who).position, scene.placement(from).position);
            const double far_ = std::sqrt(geometry::dot(way, way));
            if (far_ > 1e-6) way = geometry::times(way, 1 / far_);
            else {
                const double angle = rigging_->rig(current_, who) ? rigging_->facing(current_, who).across * std::numbers::pi / 180 : 0;
                way = {std::sin(angle), 0, std::cos(angle)};
            }
            rigging_->push(current_, who, geometry::times(way, speed));
        }, [](const std::string& rest) { (void)nameAndSpeed(rest); }});
        commands_->add({"throw", "throw <object> <speed>: throws it away from the player, in meters per second. Also 'this'. The speed can be a value", [this](const std::string& rest, const Doer& doer) {
            const auto [name, speed] = nameAndWord(rest);
            const PlacedObject* object = find(name);
            const Scene& scene = *world_->findScene(current_);
            const ObjectId who = object ? object->id : name == "this" ? doer.object : 0, by = doer.player != 0 ? doer.player : player();
            // It may have been beaten a moment ago.
            if (who == 0 || !scene.has(who) || by == 0 || !scene.has(by) || physics_->body(current_, who).kind != BodyKind::moving) return;
            const double fast = std::clamp(std::strtod(commands_->read(speed, doer).value_or(speed).c_str(), nullptr), 0.0, 30.0);
            Vec3 way = geometry::minus(scene.placement(who).position, scene.placement(by).position);
            way.y = 0;
            const double far_ = std::sqrt(geometry::dot(way, way));
            if (!(fast > 0) || far_ < 1e-6) return;
            way = geometry::times(way, fast / far_);
            physics_->setVelocity(current_, who, {way.x, fast * 0.4, way.z});
        }, [](const std::string& rest) { (void)nameAndWord(rest); }});
        commands_->add({"play", "play <sound>: plays a sound", [this](const std::string& rest, const Doer& doer) {
            const Scene& scene = *world_->findScene(current_);
            if (doer.at) return (void)audio_->playAt(rest, current_, *doer.at);
            const ObjectId by = doer.object != 0 && scene.has(doer.object) ? doer.object : player();
            if (by != 0 && scene.has(by)) (void)audio_->play(rest, current_, by);
        }, [this](const std::string& rest) {
            const auto& sounds = game().sounds;
            if (std::none_of(sounds.begin(), sounds.end(), [&](const Sound& sound) { return sound.name == rest; })) throw CommandError("There is no sound named '" + rest + "'");
        }});
        commands_->add({"animate", "animate <object> <animation>: what it does while it stands still", [this](const std::string& rest, const Doer&) {
            const auto space = rest.rfind(' ');
            const std::string name = rest.substr(0, space), clip = space == std::string::npos ? "" : rest.substr(space + 1);
            const PlacedObject* object = find(name);
            if (!object || !object->data->rig) throw CommandError("There is no object named '" + name + "' that can be animated");
            animation_->play(current_, object->id, clip);
            for (auto* all : {&running_.players, &running_.npcs}) {
                for (auto& one : *all) {
                    if (one.id == object->id) one.animation = clip;
                }
            }
        }});
        commands_->add({"pause", "pause: stops everything until 'go on'", [this](const std::string&, const Doer&) { pause(true); }, needsNothing});
        commands_->add({"go on", "go on: ends a pause", [this](const std::string&, const Doer&) { pause(false); }, needsNothing});
        commands_->addReader([this](const std::string& name, const Doer&) -> std::optional<std::string> {
            if (name == "scene") return current_;
            if (name == "seed") return std::to_string(seed_.value_or(0));
            if (name == "building") return building_.value_or(onlyCarried() ? "carried" : "usual");
            if (name == "thin walls") return thin_ ? "yes" : "no";
            if (name == "building thin" && builds()) return isThin() ? "yes" : "no"; // when the chosen block can be one
            if (name == "next block" && builds()) return nextBlock() == air ? "nothing" : blocks_->find(current_)->kinds().kind(nextBlock()).name;
            if (name == "next block item" && builds()) {
                const auto& sounds = game_.scenes.at(current_).landscape->sounds;
                const auto found = nextBlock() == air ? sounds.end() : sounds.find(blocks_->find(current_)->kinds().kind(nextBlock()).name);
                return found == sounds.end() ? "" : found->second.item;
            }
            if ((name == "pointed block" || name == "pointed block item" || name == "pointed kind") && builds()) {
                const auto spot = pointer_ ? spotAt(pointer_->first, pointer_->second) : std::nullopt;
                const BlockGrid* grid = blocks_->find(current_);
                const BlockId block = spot && grid ? blockIn(*grid, *spot) : air;
                if (block == air) return "";
                if (name == "pointed kind") return grid->kinds().kind(block).name;
                const auto& sounds = game_.scenes.at(current_).landscape->sounds;
                const auto found = sounds.find(grid->kinds().kind(block).name);
                return found == sounds.end() ? "" : name == "pointed block" ? found->second.title : found->second.item;
            }
            if (name == "digging") return std::to_string(dug_ && dug_->seconds > 0 ? static_cast<int>(100 * std::min(dug_->done / dug_->seconds, 1.0)) : 0);
            // "left coins" is how many copies of an object there still are.
            if (!name.starts_with("left ") || current_.empty()) return std::nullopt;
            const std::string wanted = name.substr(5);
            const Scene& scene = *world_->findScene(current_);
            return std::to_string(std::count_if(running_.objects.begin(), running_.objects.end(), [&](const PlacedObject& object) { return object.data->name == wanted && scene.has(object.id); }));
        });
    }

    static std::pair<std::string, double> nameAndSpeed(const std::string& rest) {
        const auto space = rest.rfind(' ');
        double speed = 0;
        const char *begin = rest.data() + (space == std::string::npos ? rest.size() : space + 1), *end = rest.data() + rest.size();
        const auto read = std::from_chars(begin, end, speed);
        if (space == std::string::npos || read.ec != std::errc{} || read.ptr != end || !(speed >= 0 && speed <= 100)) throw CommandError("This needs an object and a speed from 0 to 100, such as 'shake brute 4'");
        return {rest.substr(0, space), speed};
    }

    static std::pair<std::string, std::string> nameAndWord(const std::string& rest) {
        const auto space = rest.rfind(' ');
        if (space == std::string::npos) throw CommandError("This needs an object and a speed, such as 'throw this 6'");
        return {trimmed(rest.substr(0, space)), rest.substr(space + 1)};
    }

    static std::pair<std::string, bool> nameAndHere(const std::string& rest) {
        const bool here = rest.size() > 5 && rest.ends_with(" here");
        return {here ? trimmed(rest.substr(0, rest.size() - 5)) : rest, here};
    }

    static Vec3 vectorIn(const std::string& text) {
        Section section{.settings = {{"push", text, "", 0}}};
        try {
            return Fields(section).vector("push", {});
        } catch (const ProjectError&) {
            throw CommandError("'" + text + "' should be two or three numbers, such as 0, 12");
        }
    }

    void takeAway(ObjectId object) {
        Scene* scene = world_->findScene(current_);
        if (object == 0 || !scene || !scene->has(object)) return;
        running_.touched.erase(object);
        running_.used.erase(object);
        running_.hit.erase(object);
        scene->remove(object);
    }

    // What was made while playing can come and go all day, so what is gone is not kept forever. The
    // short wait lets everything else notice first that it is gone, such as playing together.
    void forgetGone(double seconds) {
        if ((sinceForgot_ += seconds) < forgetAfter) return;
        sinceForgot_ = 0;
        const Scene& scene = *world_->findScene(current_);
        std::set<ObjectId> gone;
        for (const auto& object : running_.objects) {
            if (running_.made.contains(object.name) && !scene.has(object.id)) gone.insert(object.id);
        }
        for (const auto& object : std::vector<PlacedObject>(running_.objects)) {
            if (!wasGone_.contains(object.id) || !gone.contains(object.id)) continue;
            running_.made.erase(object.name);
            std::erase_if(running_.objects, [&](const PlacedObject& one) { return one.id == object.id; });
            std::erase_if(running_.npcs, [&](const Character& one) { return one.id == object.id; });
            std::erase_if(running_.noises, [&](const Noise& one) { return one.id == object.id; });
            running_.touchSounds.erase(object.id);
            for (auto* part : parts()) part->removed(object);
        }
        wasGone_ = std::move(gone);
    }

    // ---- Land that was there before the game changed ----

    // Parts of a saved world where players built, dug or are keep the version that they have, so that nothing
    // new grows into what somebody built. All others are of the version that the game has now.
    void rememberLand() {
        land_.clear();
        const auto group = [&](const std::string& name) {
            const auto found = restoring_->find(name);
            return found == restoring_->end() ? std::map<std::string, std::string>{} : found->second;
        };
        const auto saved = group("land");
        for (const auto& [key, version] : saved) {
            const auto line = key.rfind('|');
            const auto at = line == std::string::npos ? std::vector<double>{} : numbers(key.substr(line + 1));
            if (at.size() == 2) land_[key.substr(0, line)][{static_cast<int>(at[0]), static_cast<int>(at[1])}] = static_cast<int>(numberIn(version).value_or(1));
        }
        const std::string here = group("game")["scene"];
        for (const auto& [name, scene] : game_.scenes) {
            if (!scene.landscape) continue;
            const int before = saved.contains(name) ? static_cast<int>(numberIn(saved.at(name)).value_or(1)) : 1;
            if (before >= scene.landscape->settings.version) continue;
            auto& parts = land_[name];
            const std::string prefix = name == here ? "" : "kept " + name + "/";
            const auto keep = [&](const std::vector<double>& at) {
                if (at.size() < 3) return;
                const auto part = [](double one) { return static_cast<int>(std::floor(one / LandscapeSettings::partSize)); };
                for (int x = -1; x <= 1; ++x) {
                    for (int z = -1; z <= 1; ++z) parts.try_emplace({part(at[0]) + x, part(at[2]) + z}, before);
                }
            };
            for (const auto& [place, change] : group(prefix + "blocks")) keep(numbers(place));
            for (const auto& [place, change] : group(prefix + "panels")) keep(numbers(place));
            for (const auto& [object, place] : group(prefix + "places")) {
                // Creatures walk everywhere, so only those who play count.
                const auto found = std::find_if(scene.objects.begin(), scene.objects.end(), [&](const ObjectData& one) { return one.name == object; });
                if (found != scene.objects.end() && found->player) keep(numbers(place));
            }
        }
    }
    [[nodiscard]] std::shared_ptr<const std::map<std::pair<int, int>, int>> olderParts(const std::string& scene, const LandscapeSettings& settings) const {
        const auto found = land_.find(scene);
        if (found == land_.end() || std::all_of(found->second.begin(), found->second.end(), [&](const auto& part) { return part.second == settings.version; })) return nullptr;
        return std::make_shared<const std::map<std::pair<int, int>, int>>(found->second);
    }

    // ---- Saving ----

    void saveQuarters(SaveData& data) const {
        for (const auto& [item, left] : quarters_) data["quarters of blocks"][item] = std::to_string(left);
    }
    // Everything about the current scene that can be different from its file.
    void sceneState(SaveData& data) const {
        const Scene& scene = *world_->findScene(current_);
        for (const auto& place : placedHere_) data["placed"][words({{static_cast<double>(place.x), static_cast<double>(place.y), static_cast<double>(place.z)}})] = "yes";
        auto &gone = data["gone"], &made = data["made"], &places = data["places"], &blocks = data["blocks"];
        for (const auto& [name, from] : running_.made) made[name] = from.first + "|" + words({from.second});
        for (const auto& object : running_.objects) {
            if (!scene.has(object.id)) {
                gone[object.name] = "yes";
                continue;
            }
            if (!object.data->body || object.data->body->kind != BodyKind::moving) continue;
            const Placement& at = scene.placement(object.id);
            places[object.name] = words({at.position, {at.turn.x, at.turn.y, at.turn.z}, physics_->body(current_, object.id).velocity});
        }
        if (const BlockGrid* grid = blocks_->find(current_)) {
            for (const auto& [place, change] : grid->changes()) {
                const Turn turn = degreesOf(change.turn);
                blocks[words({{static_cast<double>(place.x), static_cast<double>(place.y), static_cast<double>(place.z)}})] = words({{turn.x, turn.y, turn.z}}) + "|" + (change.block == air ? "" : grid->kinds().kind(change.block).name);
            }
            for (const auto& [place, panels] : grid->panelChanges()) {
                std::string& line = data["panels"][words({{static_cast<double>(place.x), static_cast<double>(place.y), static_cast<double>(place.z)}})];
                for (std::size_t side = 0; side < panels.size(); ++side) line += (side == 0 ? "" : "|") + (panels[side] == air ? "" : grid->kinds().kind(panels[side]).name);
            }
        }
    }

    // Names that are no longer in the files are skipped, so a save still works after a small change.
    void restoreScene(const SaveData& data) {
        Scene& scene = *world_->findScene(current_);
        const auto group = [&](const std::string& name) -> const std::map<std::string, std::string>& {
            static const std::map<std::string, std::string> none;
            const auto found = data.find(name);
            return found == data.end() ? none : found->second;
        };
        for (const auto& [place, unused] : group("placed")) {
            if (const auto at = numbers(place); at.size() == 3) placedHere_.insert({static_cast<int>(at[0]), static_cast<int>(at[1]), static_cast<int>(at[2])});
        }
        const auto& all = game_.scenes.at(current_).objects;
        for (const auto& [name, from] : group("made")) {
            const auto line = from.find('|');
            const std::string source = from.substr(0, line);
            const auto at = numbers(line == std::string::npos ? "" : from.substr(line + 1));
            if (at.size() < 3 || std::none_of(all.begin(), all.end(), [&](const ObjectData& object) { return object.name == source; })) continue;
            const Vec3 place{at[0], at[1], at[2]};
            const ObjectId id = make(source, &place);
            // It keeps the name it had, because the rest of the save uses that.
            for (auto& object : running_.objects) {
                if (object.id != id || object.name == name) continue;
                running_.made.erase(object.name);
                object.name = name;
                running_.names.insert(name);
                running_.made[name] = {source, place};
            }
        }
        for (const auto& object : std::vector<PlacedObject>(running_.objects)) {
            if (group("gone").contains(object.name)) {
                takeAway(object.id);
                continue;
            }
            const auto found = group("places").find(object.name);
            if (found == group("places").end() || !object.data->body || object.data->body->kind != BodyKind::moving) continue;
            const auto n = numbers(found->second);
            if (n.size() < 9) continue;
            scene.place(object.id, {{n[0], n[1], n[2]}, {n[3], n[4], n[5]}});
            physics_->setVelocity(current_, object.id, {n[6], n[7], n[8]});
        }
        const BlockGrid* grid = blocks_->find(current_);
        if (!grid) return;
        for (const auto& [place, change] : group("blocks")) {
            const auto line = change.find('|');
            const auto at = numbers(place), turn = numbers(change.substr(0, line));
            if (line == std::string::npos || at.size() < 3 || turn.size() < 3) continue;
            const std::string name = change.substr(line + 1);
            const auto block = name.empty() ? std::optional(air) : grid->kinds().find(name);
            if (block) blocks_->setBlock(current_, {static_cast<int>(at[0]), static_cast<int>(at[1]), static_cast<int>(at[2])}, *block, blockTurn(Turn{turn[0], turn[1], turn[2]}));
        }
        for (const auto& [place, line] : group("panels")) {
            const auto at = numbers(place);
            if (at.size() < 3) continue;
            const BlockPlace there{static_cast<int>(at[0]), static_cast<int>(at[1]), static_cast<int>(at[2])};
            std::istringstream names(line);
            std::string name;
            for (int side = 0; side < 6; ++side, name.clear()) {
                (void)std::getline(names, name, '|');
                // One that is no longer in the files leaves what is there, as with blocks.
                if (const auto block = name.empty() ? std::optional(air) : grid->kinds().find(name)) blocks_->setPanel(current_, there, side, *block);
            }
        }
    }

    static std::string words(const std::vector<Vec3>& all) {
        std::string text;
        for (const auto& v : all) {
            for (const double number : {v.x, v.y, v.z}) text += (text.empty() ? "" : " ") + textOf(number);
        }
        return text;
    }
    static std::vector<double> numbers(const std::string& text) {
        std::vector<double> all;
        std::istringstream words(text);
        for (std::string word; words >> word;) {
            const auto number = numberIn(word);
            if (!number || std::abs(*number) > Scene::furthest) return {};
            all.push_back(*number);
        }
        return all;
    }

    [[nodiscard]] static bool tall(const Scene& scene) {
        const auto& style = scene.environment().style;
        return style && style->thirdDirection == "height";
    }
    // Builds every scene once, so a mistake is found now and not halfway through the game.
    void checkScenes(const GameData& game) {
        for (const auto& clip : game.clips) animation_->setClip(clip);
        for (const auto& [name, scene] : game.scenes) {
            if (still_ && name != game.start) continue; // it would only take longer
            const std::string trial = "checking " + name;
            try {
                (void)build(scene, trial);
                if (!scene.camera.empty() && !rendering_->cameras().has(scene.camera)) {
                    throw ProjectError(scene.file, 1, "There is no camera named '" + scene.camera + "'");
                }
            } catch (...) {
                if (world_->findScene(trial)) world_->removeScene(trial);
                throw;
            }
            world_->removeScene(trial);
        }
    }

    [[nodiscard]] const SceneData& areaOf(const SceneData& scene, const Vec3& at) const {
        if (!scene.landscape || scene.landscape->settings.regions.empty()) return scene;
        const int number = LandscapeSettings::regionAt(at.x);
        for (const auto& one : scene.landscape->settings.regions) {
            if (one.region == number) return game_.scenes.at(one.scene);
        }
        return scene;
    }

    // Whether two versions of a scene only differ in their objects, light and camera.
    bool sameGround(const GameData& a, const GameData& b, const std::string& name) const {
        std::set<std::string> quick;
        for (const auto* part : parts_->all()) {
            for (const auto& kind : part->quickSections()) quick.insert(kind);
        }
        if (!a.scenes.contains(name) || !b.scenes.contains(name)) return false;
        const SceneData &one = a.scenes.at(name), &two = b.scenes.at(name);
        const auto settings = [](const std::vector<Setting>& all) {
            std::string text;
            for (const auto& setting : all) text += setting.key + "=" + setting.value + "\n";
            return text;
        };
        const auto sections = [&](const GameData& game) {
            std::string text;
            for (const auto& [scene, section] : game.others) {
                const auto other = game.scenes.find(scene);
                const bool region = other != game.scenes.end() && other->second.regionOf == name;
                if ((scene.empty() || scene == name || region) && !quick.contains(section.kind)) text += "[" + section.kind + " " + section.name + "]\n" + settings(section.settings);
            }
            return text;
        };
        const auto &first = one.environment, &second = two.environment;
        if (first.environment != second.environment || first.style != second.style || first.space != second.space || first.layout != second.layout || first.regions != second.regions || first.lookup != second.lookup) return false;
        if (one.gravity != two.gravity || settings(one.others) != settings(two.others) || sections(a) != sections(b)) return false;
        if (one.landscape.has_value() != two.landscape.has_value()) return false;
        return !one.landscape || (one.landscape->settings == two.landscape->settings && one.landscape->view == two.landscape->view && one.landscape->kinds->count() == two.landscape->kinds->count());
    }

    // The objects go, and the ground stays. That is much quicker than starting over.
    void clear(Scene& scene) const {
        for (const auto& object : running_.objects) {
            if (scene.has(object.id)) scene.remove(object.id);
        }
    }

    Behaviours build(const SceneData& data, const std::string& name, bool again = false) {
        if (!again) try {
            EnvironmentChoice choice = data.environment;
            // "2d" is close enough to "2D".
            for (const auto& known : world_->environments().environmentNames()) {
                if (lowercase(known) == lowercase(choice.environment)) choice.environment = known;
            }
            world_->createScene(name, choice);
            if (data.gravity) physics_->setGravity(name, *data.gravity);
        } catch (const std::exception& error) {
            throw ProjectError(data.file, 1, error.what());
        }

        Scene& scene = *world_->findScene(name);
        const Landscape* landscape = nullptr;
        if (again && data.landscape) landscape = &blocks_->find(name)->landscape();
        else if (data.landscape) {
            try {
                LandscapeSettings settings = data.landscape->settings;
                settings.seed += seed_.value_or(0); // so that every scene still has one of its own
                settings.older = olderParts(name, settings);
                for (auto& region : settings.regions) {
                    region.seed += seed_.value_or(0);
                    region.older = settings.older;
                }
                if (std::any_of(game_.scenes.begin(), game_.scenes.end(), [&](const auto& one) { return one.second.regionOf == name && one.second.pull != 1; })) {
                    physics_->setPull(name, [this, name](const Vec3& at) {
                        const auto whole = game_.scenes.find(name);
                        return whole == game_.scenes.end() ? 1.0 : areaOf(whole->second, at).pull;
                    });
                }
                blocks_->addWorld(name, data.landscape->kinds, settings, data.landscape->view);
                landscape = &blocks_->find(name)->landscape();
            } catch (const std::exception& error) {
                throw ProjectError(data.landscape->file, data.landscape->line, error.what());
            }
        }
        Behaviours made;
        for (const auto& given : data.objects) {
            const auto object = std::make_shared<const ObjectData>(fitted(given, tall(scene)));
            if (!object->starts && name == data.name && !still_) continue; // while checking, it is built as well
            try {
                for (const auto& place : placesOf(*object, landscape)) (void)add(scene, object, place, made);
            } catch (const std::exception& error) {
                throw ProjectError(object->file, object->line, error.what());
            }
        }
        return made;
    }

    static std::string usualAnimation(const ObjectData& object) { return object.animation.empty() ? "stand" : object.animation; }

    // How it looks, without anything it does.
    void dress(const Scene& scene, ObjectId id, const ObjectData& object) {
        if (object.rig) {
            rigging_->setRig(scene.name(), id, *object.rig, *object.look);
            rigging_->face(scene.name(), id, object.facing);
            animation_->play(scene.name(), id, usualAnimation(object));
        } else {
            if (object.look) rendering_->setLook(scene.name(), id, *object.look);
            std::vector<Light> lights = object.glow;
            if (object.light) lights.push_back(*object.light);
            if (!lights.empty()) rendering_->setLights(scene.name(), id, std::move(lights));
        }
    }

    ObjectId add(Scene& scene, const std::shared_ptr<const ObjectData>& data, const Placement& placement, Behaviours& made) {
        const ObjectData& object = *data;
        const ObjectId id = scene.add(placement);
        const std::string animation = usualAnimation(object);
        dress(scene, id, object);
        if (object.body) {
            Body body = *object.body;
            body.oozes = object.squeezes;
            if (object.ethereal) {
                body.ghostly = true;
                body.gravity = 0;
            }
            physics_->setBody(scene.name(), id, body);
        }
        if (object.player || object.npc) {
            (object.player ? made.players : made.npcs).push_back({id, scene.placement(id), object.speed, object.jump, object.watches, object.sprint, animation, object.facing, object.rig != nullptr, object.wanders, object.chases, object.stepSound, object.jumpSound, object.chaseSound, 0,
                                                                           object.mind, object.group, object.needsToSee, object.chasesWhen.text});
            if (Character& one = object.player ? made.players.back() : made.npcs.back(); object.npc) {
                one.hops = object.hops;
                one.swims = object.swims;
                one.ethereal = object.ethereal;
                if (object.squeezes && object.body) one.fullSize = upright(object.body->size);
                one.keepsOff = object.touched.text.empty() && std::any_of(object.others.begin(), object.others.end(), [](const Setting& each) { return each.key == "attack"; });
                if (!one.mindName.empty() || one.wanders > 0 || one.chases > 0) one.mind = ai_->minds().make(one.mindName.empty() ? "roamer" : one.mindName);
            }
        }
        if (!object.touched.text.empty()) made.touched[id] = object.touched.text;
        if (!object.used.text.empty()) made.used[id] = object.used.text;
        if (!object.hit.text.empty()) made.hit[id] = object.hit.text;
        if (!object.touchSound.empty()) made.touchSounds[id] = object.touchSound;
        if (!object.sound.empty()) made.noises.push_back({id, object.sound, object.soundEvery});
        const std::string first = object.name.empty() ? "object" : object.name;
        std::string own = first;
        for (int number = 2; !made.names.insert(own).second; ++number) {
            // Straight to about the right number, because there can be many copies.
            if (number == 2) number = std::max(2, made.counts[first] + 1);
            made.counts[first] = number;
            own = first + " " + std::to_string(number);
        }
        made.objects.push_back({id, own, data});
        return id;
    }

    // Starts the scene from the beginning, unless it is kept or a saved game is opened.
    void enter(const std::string& name) {
        const bool opens = restoring_.has_value(), again = std::exchange(sameGround_, false) && name == current_;
        if (!current_.empty()) {
            if (!opens && !std::exchange(fresh_, false) && game_.scenes.contains(current_) && game_.scenes.at(current_).keeps && name != current_) {
                kept_[current_].clear();
                sceneState(kept_[current_]);
            }
            for (auto* part : parts()) part->leave();
            commands_->forget(current_);
            if (again) clear(*world_->findScene(current_));
            else world_->removeScene(current_);
        }
        current_.clear();
        sky_.reset();
        sample_ = cracks_ = outline_ = 0;
        holds_ = false;
        dug_.reset();
        const SceneData& data = game_.scenes.at(name);
        if (opens) {
            const auto game = restoring_->find("game");
            const auto number = game->second.contains("seed") ? numberIn(game->second.at("seed")) : std::nullopt;
            seed_ = number ? std::optional(static_cast<std::uint32_t>(std::clamp(*number, 0.0, 4294967295.0))) : std::nullopt;
            rememberLand();
            building_ = game->second.contains("building") ? std::optional(game->second.at("building")) : std::nullopt;
            quarters_.clear();
            if (const auto left = restoring_->find("quarters of blocks"); left != restoring_->end()) {
                for (const auto& [item, count] : left->second) quarters_[item] = std::clamp(static_cast<int>(numberIn(count).value_or(0)), 1, panelsOfBlock - 1);
            }
            starts_.clear();
            for (const auto& [key, value] : game->second) {
                const auto at = key.starts_with(startOf) ? numbers(value) : std::vector<double>{};
                if (at.size() == 3) starts_[key.substr(std::string(startOf).size())] = {at[0], at[1], at[2]};
            }
        }
        goal_.clear();
        others_.clear();
        falling_.clear();
        wasGone_.clear();
        paces_.clear();
        gaits_.clear();
        held_.clear();
        errands_.clear();
        placedHere_.clear();
        running_ = build(data, name, again);
        current_ = name;
        if (data.camera.empty()) rendering_->show(name);
        else rendering_->show(name, data.camera);
        rendering_->setBackground(data.background);
        rendering_->setDaylight(data.daylight);
        look(data.lookAt);
        if (!running_.players.empty()) look(running_.players.front().start.position);
        showTitle();
        pause(still_);
        const RunningScene scene{name, &data, running_.objects};
        for (auto* part : parts()) part->enter(*this, scene);
        beginAtStart();
        if (opens) {
            const SaveData from = *std::exchange(restoring_, std::nullopt);
            kept_.clear();
            for (const auto& [group, values] : from) {
                const auto slash = group.rfind('/');
                if (group.starts_with("kept ") && slash != std::string::npos) kept_[group.substr(5, slash - 5)][group.substr(slash + 1)] = values;
            }
            restoreScene(from);
            for (auto* part : parts()) part->restore(from);
        } else if (const auto kept = kept_.find(name); kept != kept_.end() && data.keeps) {
            SaveData from = kept->second;
            // The player comes in where they always start, instead of where they left.
            for (const auto& object : running_.objects) {
                if (object.data->player) from["places"].erase(object.name);
            }
            restoreScene(from);
        }
        messages_->publish(SceneEntered{name});
    }

    struct ToUse {
        Usable what;
        std::string line; // of commands
        std::optional<Vec3> at; // the middle of a block
    };

    [[nodiscard]] Vec3 sizeOf(ObjectId object) const { return physics_->hasBody(current_, object) ? physics_->body(current_, object).size : Vec3{}; }
    [[nodiscard]] ToUse useObject(ObjectId object) const {
        const auto placed = std::find_if(running_.objects.begin(), running_.objects.end(), [&](const PlacedObject& one) { return one.id == object; });
        Vec3 top = world_->findScene(current_)->placement(object).position;
        top.y += sizeOf(object).y / 2;
        return {{object, top, placed == running_.objects.end() ? "" : placed->data->name, "", ""}, running_.used.at(object), std::nullopt};
    }
    [[nodiscard]] std::optional<ToUse> useOfBlock(const BlockGrid& grid, const BlockPlace& place) const {
        const BlockId block = grid.at(place);
        const auto& landscape = game_.scenes.at(current_).landscape;
        if (block == air || !landscape) return std::nullopt;
        const std::string& name = grid.kinds().kind(block).name;
        const auto found = landscape->sounds.find(name);
        if (found == landscape->sounds.end() || found->second.used.empty()) return std::nullopt;
        const Vec3 middle = middleOf(place);
        return ToUse{{0, {middle.x, middle.y + 0.5, middle.z}, name, found->second.title, found->second.item}, found->second.used, middle};
    }

    // What the player points at, if it can be used and nothing is in front of it.
    [[nodiscard]] std::optional<ToUse> pointedToUse(ObjectId player) const {
        const auto pointer = input_->pointer();
        const Scene& scene = *world_->findScene(current_);
        if (!pointer) return std::nullopt;
        const Sight sight = rendering_->sightAt(pointer->x, pointer->y);
        const Vec3 at = scene.placement(player).position;
        const auto near = [&](const Vec3& middle, const Vec3& size) {
            const Vec3 way = geometry::minus(middle, at);
            return std::hypot(std::max(std::abs(way.x) - size.x / 2, 0.0), std::max(std::abs(way.y) - size.y / 2, 0.0), std::max(std::abs(way.z) - size.z / 2, 0.0)) <= usePointed;
        };
        const auto object = [&](ObjectId id) { return running_.used.contains(id) && scene.has(id) && near(scene.placement(id).position, sizeOf(id)) ? std::optional(useObject(id)) : std::nullopt; };
        const BlockGrid* grid = blocks_->find(current_);
        if (scene.environment().space->limit(Vec3{0, 0, 1}).z == 0) {
            for (const ObjectId id : physics_->bodiesIn(current_, {sight.from.x, sight.from.y, -0.1}, {sight.from.x, sight.from.y, 0.1})) {
                if (auto found = object(id)) return found;
            }
            const BlockPlace place = blockAt({sight.from.x, sight.from.y, 0});
            return grid && near(middleOf(place), {1, 1, 1}) ? useOfBlock(*grid, place) : std::nullopt;
        }
        const auto body = physics_->firstHit(current_, sight.from, sight.direction, 200, player);
        const auto block = grid ? firstBlock(*grid, sight.from, sight.direction, 100) : std::nullopt;
        // Blocks that are not solid can be used too, and those are not bodies.
        const bool blockFirst = block && (!body || body->object == 0 || geometry::dot(geometry::minus(middleOf(block->block), sight.from), sight.direction) < body->distance);
        if (blockFirst && block->panel >= 0) return std::nullopt;
        if (blockFirst) return near(middleOf(block->block), {1, 1, 1}) ? useOfBlock(*grid, block->block) : std::nullopt;
        return body && body->object != 0 ? object(body->object) : std::nullopt;
    }

    // The nearest object that can be used, or else the nearest block.
    [[nodiscard]] std::optional<ToUse> nearestToUse(ObjectId player) const {
        const Scene& scene = *world_->findScene(current_);
        const Vec3 at = scene.placement(player).position, half = geometry::times(physics_->body(current_, player).size, 0.5);
        double nearest = useReach;
        ObjectId best = 0;
        for (const auto& [object, line] : running_.used) {
            if (!scene.has(object)) continue;
            const Vec3 way = geometry::minus(scene.placement(object).position, at);
            const double distance = std::max(std::sqrt(geometry::dot(way, way)) - std::max({half.x, half.y, half.z}), 0.0);
            if (distance >= nearest) continue;
            nearest = distance;
            best = object;
        }
        if (best != 0) return useObject(best);
        const BlockGrid* grid = blocks_->find(current_);
        if (!grid) return std::nullopt;
        const BlockPlace middle = blockAt(at);
        const int reach = static_cast<int>(std::ceil(useReach));
        nearest = useReach + 0.5; // to its middle
        std::optional<ToUse> found;
        for (int x = middle.x - reach; x <= middle.x + reach; ++x) {
            for (int y = middle.y - reach; y <= middle.y + reach; ++y) {
                for (int z = middle.z - reach; z <= middle.z + reach; ++z) {
                    const Vec3 way = geometry::minus(middleOf({x, y, z}), at);
                    const double distance = std::sqrt(geometry::dot(way, way));
                    if (distance >= nearest) continue;
                    auto one = useOfBlock(*grid, {x, y, z});
                    if (!one) continue;
                    nearest = distance;
                    found = std::move(one);
                }
            }
        }
        return found;
    }

    [[nodiscard]] std::optional<ToUse> toUse(ObjectId player) const {
        auto found = player == running_.players.front().id ? pointedToUse(player) : std::nullopt;
        return found ? found : nearestToUse(player);
    }

    void use() {
        const Scene& scene = *world_->findScene(current_);
        if (const auto held = held_.find(player()); held != held_.end() && held->second.letGo) {
            const auto letGo = held->second.letGo; // it ends itself
            return letGo();
        }
        for (const auto& one : running_.players) {
            if (!scene.has(one.id)) continue;
            const ObjectId player = one.id;
            const auto found = toUse(player);
            if (!found) continue;
            (void)commands_->run(found->line, {current_, player, found->what.object, found->at});
            return;
        }
    }
    // False when there is nothing to use there. Creatures are left to the hands of a player who fights.
    bool usePointedAt() {
        if (running_.players.empty() || !world_->findScene(current_)->has(running_.players.front().id)) return false;
        const ObjectId player = running_.players.front().id;
        const auto found = pointedToUse(player);
        if (!found) return false;
        if (fighter_ && fighter_->fighting() && std::any_of(running_.npcs.begin(), running_.npcs.end(), [&](const Character& one) { return one.id == found->what.object; })) return false;
        (void)commands_->run(found->line, {current_, player, found->what.object, found->at});
        return true;
    }

    // How far the camera can be from a player before a wall or the ground is between them.
    [[nodiscard]] double cameraRoom(const Vec3& focus, ObjectId player) const {
        const WindowSize size = platform_->windowSize();
        const Vec3 back = geometry::times(rendering_->sightAt(size.width / 2.0, size.height / 2.0).direction, -1);
        double gone = 0;
        // Past anything that can move, so that the camera does not jump when a creature walks by.
        for (int i = 0; i < 8 && gone < cameraLine; ++i) {
            const auto hit = physics_->firstHit(current_, geometry::plus(focus, geometry::times(back, gone)), back, cameraLine - gone, player);
            if (!hit) break;
            gone += hit->distance;
            if (hit->object == 0 || physics_->body(current_, hit->object).kind == BodyKind::still) return std::max(gone - cameraGap, cameraGap);
            gone += 0.01;
        }
        return cameraLine;
    }

    void look(const Vec3& focus, double furthest = std::numeric_limits<double>::infinity()) {
        cameraFurthest_ = std::min(furthest, cameraLine);
        rendering_->lookAt(focus, furthest);
        if (!blocks_->find(current_)) return;
        blocks_->lookAt(current_, focus);
        // What is too far away to be drawn should not look like the sky in a cave.
        if (!game_.scenes.contains(current_)) return;
        const SceneData& area = areaAt(focus);
        if (!area.caveBackground) {
            rendering_->setBackground(sky_ ? *sky_ : area.background);
            return;
        }
        const BlockPlace at = blockAt(focus);
        const double under = blocks_->find(current_)->landscape().surface(at.x, at.z) - focus.y;
        const auto part = static_cast<float>(std::clamp((under - caveBegins) / caveFades, 0.0, 1.0));
        const Color &out = sky_ ? *sky_ : area.background, &in = *area.caveBackground;
        rendering_->setBackground({out.red + (in.red - out.red) * part, out.green + (in.green - out.green) * part, out.blue + (in.blue - out.blue) * part});
    }

    // What happens once, when a key goes down. Walking and jumping are in control().
    void act(const std::string& action) {
        if (action == "zoom in" || action == "zoom out") return zoomCamera(action == "zoom in" ? 1 : -1);
        if (action == "use") use();
        // The button for building uses what it points at, unless the key for sprinting is held down.
        if (action == "build" && !input_->held("sprint") && usePointedAt()) return;
        if (fighter_ && fighter_->fighting() && (action == "dig" || action == "build")) return fighter_->attack(action == "dig");
        if (action == "dig" && hit()) return;
        if (action == "dig" || action == "build") dig(action == "dig");
        if (!builds()) return;
        const int count = static_cast<int>(blocks_->find(current_)->kinds().count());
        if (onlyCarried() && (action.ends_with("block") || action.starts_with("block ")) && !action.starts_with("turn block")) {
            lookAtCarried();
            const auto now = std::find(carried_.begin(), carried_.end(), lastBlock());
            const std::size_t size = carried_.size(), at = static_cast<std::size_t>(now - carried_.begin());
            if (size == 0) return;
            // One place in the round is for nothing at all.
            const bool empty = std::exchange(emptyHand_, false);
            if (action == "no block") emptyHand_ = !empty;
            else if (action == "next block") {
                emptyHand_ = !empty && at + 1 >= size;
                chosen_ = carried_[empty ? 0 : std::min(at + 1, size - 1)];
            } else if (action == "previous block") {
                emptyHand_ = !empty && at == 0;
                chosen_ = carried_[empty ? size - 1 : at == 0 ? 0 : at - 1];
            } else if (action.size() == 7 && action[6] >= '1' && static_cast<std::size_t>(action[6] - '1') < size) chosen_ = carried_[static_cast<std::size_t>(action[6] - '1')];
            showBlock();
            return;
        }
        if (action == "no block") {
            emptyHand_ = !emptyHand_;
            return showBlock();
        }
        int chosen = lastBlock();
        if (action == "next block") chosen = chosen % count + 1;
        else if (action == "previous block") chosen = (chosen + count - 2) % count + 1;
        else if (action.starts_with("block ") && action.size() == 7) chosen = action[6] - '0';
        else if (action == "turn block") blockTurn_ = after(blockTurn_, blockTurn(Turn{0, 90, 0}));
        else if (action == "turn block forwards") blockTurn_ = after(blockTurn_, blockTurn(Turn{90, 0, 0}));
        else if (action == "thin walls") thin_ = !thin_;
        else if (action == "turn block sideways") blockTurn_ = after(blockTurn_, blockTurn(Turn{0, 0, 90}));
        else return;
        // Fluids are poured, not built.
        const auto isFluid = [&](int id) { return !blocks_->find(current_)->kinds().kind(static_cast<BlockId>(id)).fluid.empty(); };
        for (int i = 0; i < count && action.ends_with("block") && chosen >= 1 && chosen <= count && isFluid(chosen); ++i) chosen = action == "next block" ? chosen % count + 1 : (chosen + count - 2) % count + 1;
        if (chosen < 1 || chosen > count || isFluid(chosen)) return;
        chosen_ = static_cast<BlockId>(chosen);
        emptyHand_ = false;
        showBlock();
    }
    [[nodiscard]] bool builds() const {
        return !current_.empty() && game_.scenes.at(current_).landscape && game_.scenes.at(current_).landscape->build;
    }

    [[nodiscard]] BlockId nextBlock() const { return emptyHand_ ? air : lastBlock(); }
    // The one that was chosen, also while the hand is empty.
    [[nodiscard]] BlockId lastBlock() const {
        const BlockKinds& kinds = blocks_->find(current_)->kinds();
        if (onlyCarried()) return std::find(carried_.begin(), carried_.end(), chosen_) != carried_.end() ? chosen_ : carried_.empty() ? air : carried_.front();
        if (chosen_ <= kinds.count() && kinds.kind(chosen_).fluid.empty()) return chosen_;
        for (BlockId id = 1; id <= kinds.count(); ++id) {
            if (kinds.kind(id).fluid.empty()) return id;
        }
        return 1;
    }

    [[nodiscard]] bool onlyCarried() const { return building_ ? *building_ == "carried" : builds() && game_.scenes.at(current_).landscape->buildCarried; }
    // The blocks that the player has the item of, in the order of the files.
    void lookAtCarried() {
        nextLook_ = 1;
        found_.clear();
        lookAtMore(1000000);
    }
    // Looks at so many kinds of blocks, because a game can have a thousand of them.
    void lookAtMore(int most) {
        if (!onlyCarried() || !builds() || running_.players.empty()) {
            carried_.clear();
            untilCarried_ = 0.2;
            return;
        }
        const BlockKinds& kinds = blocks_->find(current_)->kinds();
        const auto& sounds = game_.scenes.at(current_).landscape->sounds;
        const Doer doer{current_, running_.players.front().id, 0};
        for (; nextLook_ <= kinds.count() && most > 0; ++nextLook_, --most) {
            const BlockId id = static_cast<BlockId>(nextLook_);
            const BlockKind& kind = kinds.kind(id);
            const auto found = kind.fluid.empty() ? sounds.find(kind.name) : sounds.end();
            if (found == sounds.end() || found->second.item.empty()) continue;
            // What is left of a block is enough for a panel.
            const bool left = thin_ && kinds.isWhole(id) && quarters_.contains(found->second.item);
            // Grass gives dirt, but dirt only builds dirt.
            if (found->second.item != kind.name && kinds.find(found->second.item)) continue;
            if (left || numberIn(commands_->read(found->second.item, doer).value_or("0")).value_or(0) >= 1) found_.push_back(id);
        }
        if (nextLook_ <= kinds.count()) return;
        carried_ = std::move(found_);
        found_.clear();
        nextLook_ = 1;
        untilCarried_ = 0.2;
    }

    void showBlock() {
        const Turn turn = degreesOf(blockTurn_);
        const auto whole = [](double degrees) { return std::to_string(static_cast<int>(degrees)); };
        std::string title = game_.title + (nextBlock() == air ? "" : " - building with " + blocks_->find(current_)->kinds().kind(nextBlock()).name);
        if (blockTurn_ != BlockTurn{}) title += ", turned " + whole(turn.x) + ", " + whole(turn.y) + ", " + whole(turn.z);
        platform_->setTitle(title);
    }

    // The place that a click there would dig up or build in, if it is close enough.
    [[nodiscard]] std::optional<Spot> spotAt(double x, double y) const {
        Spot spot;
        const auto place = placeAt(x, y, true, &spot.panel);
        if (!place) return std::nullopt;
        spot.place = *place;
        return spot;
    }
    [[nodiscard]] std::optional<BlockPlace> placeAt(double x, double y, bool digging, int* panel = nullptr) const {
        if (!builds() || running_.players.empty() || (!digging && nextBlock() == air)) return std::nullopt;
        const BlockGrid* grid = blocks_->find(current_);
        const Scene& scene = *world_->findScene(current_);
        if (!grid || !scene.has(running_.players.front().id)) return std::nullopt;
        const Sight sight = rendering_->sightAt(x, y);
        BlockPlace place;
        if (grid->flat()) {
            place = blockAt({sight.from.x, sight.from.y, 0});
            const auto filled = [&](int dx, int dy) {
                const BlockId id = grid->at({place.x + dx, place.y + dy, 0});
                return id != air && grid->kinds().kind(id).fluid.empty();
            };
            if (filled(0, 0) != digging) return std::nullopt;
            if (!digging && !filled(1, 0) && !filled(-1, 0) && !filled(0, 1) && !filled(0, -1)) return std::nullopt; // nothing to attach it to
        } else {
            const auto hit = firstBlock(*grid, sight.from, sight.direction, 100);
            // One can build between the panels of a wall, where the block that is hit is the free place itself.
            if (!hit || hit->side < 0 || (hit->panel < 0 && hit->block == hit->before) || (hit->panel >= 0 && !digging && grid->at(hit->before) != air && grid->kinds().kind(grid->at(hit->before)).fluid.empty())) return std::nullopt;
            place = digging ? hit->block : hit->before;
            if (panel) *panel = hit->panel;
        }
        const Vec3 middle = middleOf(place), player = scene.placement(running_.players.front().id).position;
        if (std::hypot(middle.x - player.x, middle.y - player.y, middle.z - player.z) > buildReach + (digger_ ? digger_->reach() : 0)) return std::nullopt;
        if (digging) {
            // The very bottom stays, so nobody can fall out of the world.
            return place.y > grid->landscape().lowest() ? std::optional(place) : std::nullopt;
        }
        // Between panels there is no room for something that reaches from side to side.
        if (const Panels panels = grid->panelsAt(place); panels != Panels{} && grid->kinds().kind(nextBlock()).solid) {
            for (int side = 0; side < 6; ++side) {
                if (panels[static_cast<std::size_t>(side)] != air && grid->kinds().fills(nextBlock(), side)) return std::nullopt;
            }
        }
        for (const auto* all : {&running_.players, &running_.npcs}) {
            for (const auto& other : *all) {
                if (!scene.has(other.id) || !grid->kinds().kind(nextBlock()).solid) continue;
                const Vec3 at = scene.placement(other.id).position, size = physics_->body(current_, other.id).size;
                if (std::abs(at.x - middle.x) < (size.x + 1) / 2 && std::abs(at.y - middle.y) < (size.y + 1) / 2 &&
                    (grid->flat() || std::abs(at.z - middle.z) < (size.z + 1) / 2)) return std::nullopt; // someone is standing there
            }
        }
        return place;
    }

    static Vec3 middleOf(const BlockPlace& place) { return {static_cast<double>(place.x), place.y + 0.5, static_cast<double>(place.z)}; }

    // The object at a place on the screen that can be hit, and whether the player is close enough for that.
    struct Target {
        ObjectId id = 0;
        Vec3 way; // from the player
        bool near = false;
    };
    [[nodiscard]] std::optional<Target> targetAt(double x, double y) const {
        const Scene& scene = *world_->findScene(current_);
        if (running_.hit.empty() || running_.players.empty() || !scene.has(running_.players.front().id)) return std::nullopt;
        const ObjectId by = running_.players.front().id;
        const Sight sight = rendering_->sightAt(x, y);
        ObjectId best = 0;
        if (scene.environment().space->limit(Vec3{0, 0, 1}).z == 0) {
            for (const ObjectId id : physics_->bodiesIn(current_, {sight.from.x, sight.from.y, -0.1}, {sight.from.x, sight.from.y, 0.1})) {
                if (running_.hit.contains(id)) best = id;
            }
        } else if (const auto first = physics_->firstHit(current_, sight.from, sight.direction, 200, by)) best = first->object;
        if (!running_.hit.contains(best) || !scene.has(best)) return std::nullopt;
        const Vec3 way = geometry::minus(scene.placement(best).position, scene.placement(by).position), half = geometry::times(physics_->body(current_, best).size, 0.5);
        const double away = std::hypot(std::max(std::abs(way.x) - half.x, 0.0), std::max(std::abs(way.y) - half.y, 0.0), std::max(std::abs(way.z) - half.z, 0.0));
        return Target{best, way, away <= hitReach + (fighter_ && fighter_->fighting() ? fighter_->reach() : 0)};
    }
    // Hits the object that is pointed at. False when there is none, so that it can be a block instead.
    bool hit() {
        const auto pointer = input_->pointer();
        const auto target = pointer ? targetAt(pointer->x, pointer->y) : std::nullopt;
        return target && target->near && hit(target->id, target->way);
    }
    bool hit(ObjectId object, const Vec3& way) {
        rigging_->push(current_, object, way);
        const std::string line = running_.hit.at(object); // a copy, because it may take the object away
        messages_->publish(Struck{running_.players.front().id, object});
        (void)commands_->run(line, {current_, running_.players.front().id, object});
        return true;
    }
    // Whether someone would come after the player.
    [[nodiscard]] bool isHostile(ObjectId object) const {
        const auto npc = std::find_if(running_.npcs.begin(), running_.npcs.end(), [&](const Character& one) { return one.id == object; });
        return npc != running_.npcs.end() && npc->chases > 0 && isSo(npc->chasesWhen, object);
    }

    // Digs up the block that is pointed at, or builds one there.
    void dig(bool digging) {
        const auto pointer = input_->pointer();
        if (!pointer) return;
        if (!digging && isThin()) {
            if (const auto spot = panelSpot(pointer->x, pointer->y)) buildPanel(*spot);
            return;
        }
        int panel = -1;
        const auto place = placeAt(pointer->x, pointer->y, digging, &panel);
        if (!place) return;
        if (digging) {
            // Those that take time are dug in keepDigging().
            if (aboutBlock(Spot{*place, panel}).hardness <= 0) (void)(panel >= 0 ? digPanel({*place, panel}, true) : digUp(*place));
            holds_ = hard();
            rest_ = betweenBlocks;
            return;
        }
        const BlockGrid& grid = *blocks_->find(current_);
        const BlockId building = nextBlock();
        for (auto* part : parts_->all()) {
            if (building != air && !part->canBuild(*place, grid.kinds().kind(building).name)) return;
        }
        const auto& sounds = game_.scenes.at(current_).landscape->sounds;
        bool facesBuilder = false, facesAway = false, facesTouched = false, paid = false;
        if (const auto made = sounds.find(grid.kinds().kind(building).name); made != sounds.end()) {
            if (const std::string& item = made->second.item; !item.empty() && building_ != "free") {
                const Doer doer{current_, running_.players.front().id, 0};
                if (numberIn(commands_->read(item, doer).value_or("0")).value_or(0) < 1) return;
                (void)commands_->run("take 1 " + item, doer);
                paid = true;
            }
            facesBuilder = made->second.facesBuilder;
            facesAway = made->second.facesAway;
            facesTouched = made->second.facesTouched;
            if (!made->second.build.empty()) audio_->playAt(made->second.build, current_, middleOf(*place));
            // Digging it up again finds nothing new.
            if (!made->second.found.empty() || !made->second.bonus.empty() || !made->second.tree.empty()) placedHere_.insert(*place);
        }
        const auto touched = facesTouched ? turnOnto(*place) : std::nullopt;
        blocks_->setBlock(current_, *place, building, touched ? *touched : turnToBuild(facesBuilder, facesAway, *place));
        lookAtCarried();
        if (paid && digger_) digger_->built(*place, sounds.at(grid.kinds().kind(building).name));
    }

    // Its back goes to the block that is pointed at. Beside another one of these it is turned the same, so that
    // cogwheels touch each other.
    [[nodiscard]] std::optional<BlockTurn> turnOnto(const BlockPlace& place) const {
        const auto hit = pointed(false);
        const BlockGrid& grid = *blocks_->find(current_);
        if (!hit || hit->before != place || grid.flat()) return std::nullopt;
        const Vec3 way{static_cast<double>(place.x - hit->block.x), static_cast<double>(place.y - hit->block.y), static_cast<double>(place.z - hit->block.z)};
        const auto frontOf = [](BlockTurn turn) { return geometry::minus(turned({0, 0.5, -0.5}, turn), {0, 0.5, 0}); };
        const auto& sounds = game_.scenes.at(current_).landscape->sounds;
        if (const BlockId block = grid.at(hit->block); block != air) {
            const auto about = sounds.find(grid.kinds().kind(block).name);
            const BlockTurn its = grid.turnAt(hit->block);
            if (about != sounds.end() && about->second.facesTouched && std::abs(geometry::dot(frontOf(its), way)) < 0.1) return after(its, blockTurn_);
        }
        for (const Turn& turn : {Turn{0, 0, 0}, Turn{0, 90, 0}, Turn{0, 180, 0}, Turn{0, 270, 0}, Turn{90, 0, 0}, Turn{270, 0, 0}}) {
            if (geometry::dot(frontOf(blockTurn(turn)), way) > 0.4) return after(blockTurn(turn), blockTurn_);
        }
        return std::nullopt;
    }

    // Its front goes to whoever builds it when it 'faces builder', or its back with 'away', and what the player turned it comes on top.
    [[nodiscard]] BlockTurn turnToBuild(bool facesBuilder, bool facesAway, const BlockPlace& place) const {
        const BlockGrid& grid = *blocks_->find(current_);
        if (!facesBuilder || grid.flat()) return blockTurn_;
        const Vec3 way = geometry::minus(world_->findScene(current_)->placement(running_.players.front().id).position, middleOf(place));
        BlockTurn best;
        double most = 0;
        for (const double degrees : {0.0, 90.0, 180.0, 270.0}) {
            const BlockTurn turn = blockTurn(Turn{0, degrees, 0});
            const Vec3 front = geometry::minus(turned({0, 0.5, -0.5}, turn), {0, 0.5, 0});
            if (const double same = geometry::dot(front, way) * (facesAway ? -1 : 1); same > most) {
                most = same;
                best = turn;
            }
        }
        return after(best, blockTurn_);
    }

    // ---- Trees ----

    // Whether the block there is the trunk or the leaves of a tree that grew by itself.
    [[nodiscard]] std::string treeAt(const BlockGrid& grid, const BlockPlace& place) const {
        const BlockId block = grid.at(place);
        if (block == air || placedHere_.contains(place)) return "";
        const auto& sounds = game_.scenes.at(current_).landscape->sounds;
        const auto found = sounds.find(grid.kinds().kind(block).name);
        return found == sounds.end() ? "" : found->second.tree;
    }
    // After a piece of a trunk is gone: everything above it that does not reach the ground any more comes down, with
    // the leaves that no other tree holds.
    void fell(const BlockPlace& from) {
        const BlockGrid& grid = *blocks_->find(current_);
        const std::set<BlockPlace> already(falling_.begin(), falling_.end());
        if (already.contains(from)) return; // it is a part of one that comes down
        const auto around = [](const BlockPlace& place, bool corners, const auto& each) {
            for (int x = -1; x <= 1; ++x) {
                for (int y = -1; y <= 1; ++y) {
                    for (int z = -1; z <= 1; ++z) {
                        if (corners ? x != 0 || y != 0 || z != 0 : std::abs(x) + std::abs(y) + std::abs(z) == 1) each(BlockPlace{place.x + x, place.y + y, place.z + z});
                    }
                }
            }
        };
        std::set<BlockPlace> trunk, looked;
        around(from, true, [&](const BlockPlace& begin) {
            if (looked.contains(begin) || treeAt(grid, begin) != "trunk") return;
            std::vector<BlockPlace> part{begin};
            looked.insert(begin);
            bool stands = false;
            for (std::size_t i = 0; i < part.size() && !stands; ++i) {
                const BlockPlace at = part[i], under{at.x, at.y - 1, at.z};
                const BlockId holds = grid.at(under);
                stands = part.size() > mostTrunk || (holds != air && grid.kinds().kind(holds).solid && grid.kinds().kind(holds).fluid.empty() && treeAt(grid, under).empty());
                around(at, true, [&](const BlockPlace& next) {
                    if (treeAt(grid, next) == "trunk" && looked.insert(next).second) part.push_back(next);
                });
            }
            if (!stands) trunk.insert(part.begin(), part.end());
        });
        trunk.insert(from); // its own leaves too, when it was the last piece
        // How far each leaf is from this tree, and from others.
        std::set<BlockPlace> others;
        const auto spread = [&](const std::set<BlockPlace>& start, const auto& allowed) {
            std::map<BlockPlace, int> far;
            std::vector<BlockPlace> edge(start.begin(), start.end());
            for (int steps = 1; steps <= leavesReach; ++steps) {
                std::vector<BlockPlace> next;
                for (const auto& at : edge) {
                    around(at, false, [&](const BlockPlace& place) {
                        if (!far.contains(place) && allowed(place)) {
                            far[place] = steps;
                            next.push_back(place);
                        }
                    });
                }
                edge = std::move(next);
            }
            return far;
        };
        const auto leaves = spread(trunk, [&](const BlockPlace& place) {
            const std::string what = treeAt(grid, place);
            if (what == "trunk" && !trunk.contains(place)) others.insert(place);
            return what == "leaves";
        });
        const auto held = spread(others, [&](const BlockPlace& place) { return leaves.contains(place); });
        trunk.erase(from);
        std::vector<BlockPlace> all;
        for (const auto& place : trunk) {
            if (!already.contains(place)) all.push_back(place);
        }
        for (const auto& [place, steps] : leaves) {
            const auto other = held.find(place);
            if ((other == held.end() || other->second > steps) && !already.contains(place)) all.push_back(place);
        }
        // The lowest one is last, and goes first.
        std::sort(all.begin(), all.end(), [](const BlockPlace& a, const BlockPlace& b) { return a.y > b.y; });
        falling_.insert(falling_.begin(), all.begin(), all.end());
        fallsAtOnce_ = std::max<std::size_t>(falling_.size() / 40, 3);
    }
    // A few pieces at a time, from the bottom up, so that a big tree takes most of a second.
    void comeDown() {
        for (std::size_t i = 0; i < fallsAtOnce_ && !falling_.empty() && !running_.players.empty(); ++i) {
            const BlockPlace place = falling_.back();
            const BlockGrid* grid = blocks_->find(current_);
            const std::string what = grid ? treeAt(*grid, place) : "";
            const BlockSounds about = aboutBlock(place);
            const std::string name = what.empty() ? "" : grid->kinds().kind(grid->at(place)).name;
            if (!what.empty() && digOut(place, true, i > 0) && what == "trunk" && about.hardness > 0 && digger_) digger_->dug(name, about);
            if (!falling_.empty()) falling_.pop_back(); // a command can have ended it all
        }
    }

    // What the files say about the block there.
    [[nodiscard]] BlockSounds aboutBlock(const BlockPlace& place) const { return aboutBlock(Spot{place}); }
    [[nodiscard]] BlockSounds aboutBlock(const Spot& spot) const {
        const BlockGrid* grid = blocks_->find(current_);
        const BlockId block = grid ? blockIn(*grid, spot) : air;
        if (block == air) return {};
        const auto& sounds = game_.scenes.at(current_).landscape->sounds;
        const auto found = sounds.find(grid->kinds().kind(block).name);
        BlockSounds about = found == sounds.end() ? BlockSounds{} : found->second;
        if (building_ == "free") about.hardness = 0;
        return about;
    }
    // Whether anything here takes time to dig. Otherwise each click digs one block, as always.
    [[nodiscard]] bool hard() const {
        const auto& sounds = game_.scenes.at(current_).landscape->sounds;
        return std::any_of(sounds.begin(), sounds.end(), [](const auto& one) { return one.second.hardness > 0; });
    }

    void letGo() {
        dug_.reset();
        showCracks();
    }
    // While the player holds the button, one block after the other.
    void keepDigging(double seconds) {
        if (!holds_) return;
        if (!input_->held("dig") || !builds()) {
            holds_ = false;
            letGo();
            return;
        }
        rest_ -= seconds;
        const auto pointer = input_->pointer();
        const auto spot = pointer ? spotAt(pointer->x, pointer->y) : std::nullopt;
        const BlockId block = spot ? blockIn(*blocks_->find(current_), *spot) : air;
        if (dug_ && (!spot || dug_->spot != *spot || dug_->block != block)) letGo();
        if (!spot || block == air) return;
        const BlockSounds about = aboutBlock(*spot);
        const std::string name = blocks_->find(current_)->kinds().kind(block).name; // a copy, because commands can change everything
        if (!dug_) {
            if (about.hardness <= 0 && rest_ > 0) return;
            const Digging how = about.hardness <= 0 ? Digging{} : digger_ ? digger_->digging(name, about) : Digging{about.hardness};
            dug_ = Dug{*spot, block, 0, how.seconds * (spot->panel >= 0 ? panelHardness : 1), how.gives};
        }
        const double before = dug_->done;
        dug_->done += seconds;
        if (!about.dig.empty() && std::floor(dug_->done / knockEvery) > std::floor(before / knockEvery)) audio_->playAt(about.dig, current_, middleIn(*spot));
        if (dug_->done < dug_->seconds) {
            showCracks();
            return;
        }
        const bool gives = dug_->gives;
        letGo();
        rest_ = betweenBlocks;
        if ((spot->panel >= 0 ? digPanel(*spot, gives) : digOut(spot->place, gives)) && about.hardness > 0 && digger_) digger_->dug(name, about);
    }
    // Dark lines on a whole block, more of them the further it is.
    void showCracks() {
        Scene* scene = current_.empty() ? nullptr : world_->findScene(current_);
        if (!scene) return;
        const BlockGrid* grid = blocks_->find(current_);
        int lines = 0;
        if (dug_ && grid && !grid->flat() && dug_->seconds > 0) {
            const BlockKinds& kinds = grid->kinds();
            bool whole = true;
            for (int side = 0; side < 6; ++side) whole = whole && (kinds.fills(dug_->block, side) || kinds.kind(dug_->block).round);
            if (whole && dug_->spot.panel < 0) lines = std::min(static_cast<int>(dug_->done / dug_->seconds * (crackLines.size() + 1)), static_cast<int>(crackLines.size()));
        }
        if (lines == 0) {
            if (cracks_ != 0 && scene->has(cracks_)) scene->remove(cracks_);
            cracks_ = 0;
            return;
        }
        const Placement at{middleOf(dug_->spot.place), {}};
        if (cracks_ == 0 || !scene->has(cracks_)) cracks_ = scene->add(at);
        else if (lines == crackCount_ && scene->placement(cracks_).position == at.position) return;
        else scene->place(cracks_, at);
        crackCount_ = lines;
        Look look{.size = {}, .layer = 1};
        for (int i = 0; i < lines; ++i) {
            const auto& [left, low, wide, high] = crackLines.at(static_cast<std::size_t>(i));
            const double u = (left + wide / 2.0) / 16 - 0.5, v = (low + high / 2.0) / 16 - 0.5, w = wide / 16.0, h = high / 16.0;
            constexpr double out = 0.502, thin = 0.004;
            for (const double side : {-out, out}) {
                look.parts.push_back({.position = {side, v, u}, .size = {thin, h, w}, .color = crackColor, .light = false});
                look.parts.push_back({.position = {u, side, v}, .size = {w, thin, h}, .color = crackColor, .light = false});
                look.parts.push_back({.position = {u, v, side}, .size = {w, h, thin}, .color = crackColor, .light = false});
            }
        }
        rendering_->setLook(current_, cracks_, look);
    }

    // Thin lines around the block that a click would dig up.
    void showOutline() {
        Scene& scene = *world_->findScene(current_);
        const BlockGrid* grid = blocks_->find(current_);
        const auto spot = pointer_ && grid && !grid->flat() && !paused_ && game_.scenes.at(current_).landscape->outline && !(fighter_ && fighter_->fighting()) ? spotAt(pointer_->first, pointer_->second) : std::nullopt;
        const BlockId block = spot ? blockIn(*grid, *spot) : air;
        if (block == air) {
            if (outline_ != 0 && scene.has(outline_)) scene.remove(outline_);
            outline_ = 0;
            return;
        }
        // Around what there is to see of it, because a flower is not a whole block, and a bookshelf can be turned.
        const SolidBox shape = spot->panel >= 0 ? panelBox(spot->panel) : grid->shapeAt(spot->place);
        const Vec3 size = geometry::plus(shape.size, {outlineOut, outlineOut, outlineOut});
        const Placement at{geometry::plus(geometry::minus(middleOf(spot->place), {0, 0.5, 0}), shape.middle), {}};
        if (outline_ == 0 || !scene.has(outline_)) outline_ = scene.add(at);
        else {
            if (scene.placement(outline_).position != at.position) scene.place(outline_, at);
            if (outlined_ == size) return;
        }
        outlined_ = size;
        Look look{.size = {}, .layer = 1};
        for (const double a : {-0.5, 0.5}) {
            for (const double b : {-0.5, 0.5}) {
                look.parts.push_back({.position = {0, size.y * a, size.z * b}, .size = {size.x + outlineThick, outlineThick, outlineThick}, .color = outlineColor, .light = false});
                look.parts.push_back({.position = {size.x * a, 0, size.z * b}, .size = {outlineThick, size.y + outlineThick, outlineThick}, .color = outlineColor, .light = false});
                look.parts.push_back({.position = {size.x * a, size.y * b, 0}, .size = {outlineThick, outlineThick, size.z + outlineThick}, .color = outlineColor, .light = false});
            }
        }
        rendering_->setLook(current_, outline_, look);
    }

    // A small block where the mouse is, turned like the one that would be built there.
    void showSample() {
        Scene& scene = *world_->findScene(current_);
        const bool points = pointer_ && !(fighter_ && fighter_->fighting());
        std::optional<Spot> place;
        if (points && isThin()) place = panelSpot(pointer_->first, pointer_->second);
        else if (const auto whole = points ? placeAt(pointer_->first, pointer_->second, false) : std::nullopt) place = Spot{*whole};
        if (!place) {
            if (sample_ != 0 && scene.has(sample_)) scene.remove(sample_);
            sample_ = 0;
            return;
        }
        const Placement at{middleIn(*place), {}};
        const std::tuple now{nextBlock(), blockTurn_, place->panel};
        if (sample_ == 0 || !scene.has(sample_)) sample_ = scene.add(at);
        else if (now == shownSample_) {
            if (scene.placement(sample_).position != at.position) scene.place(sample_, at);
            return;
        } else scene.place(sample_, at);
        shownSample_ = now;
        Look look{.size = {}, .layer = 1, .parts = turned(blocks_->find(current_)->kinds().kind(std::get<0>(now)), place->panel >= 0 ? BlockTurn{} : blockTurn_).parts};
        for (auto& part : look.parts) {
            part.position = geometry::times(geometry::minus(part.position, {0, 0.5, 0}), place->panel >= 0 ? thinSample : sampleSize);
            part.size = geometry::times(part.size, place->panel >= 0 ? thinSample : sampleSize);
            if (place->panel < 0) continue;
            geometry::part(part.position, place->panel / 2) *= panelThick;
            geometry::part(part.size, place->panel / 2) *= panelThick;
        }
        rendering_->setLook(current_, sample_, look);
    }
    void reloadIfSaved(const SaveTimes& now) {
        if (now == saved_ && !reload_) return;
        // While a scene is made, usually only its own file changes.
        const bool only = still_ && std::all_of(now.begin(), now.end(), [&](const auto& file) {
            const auto before = saved_.find(file.first);
            return (before != saved_.end() && before->second == file.second) || file.first.parent_path().filename() == "scenes";
        });
        saved_ = now;
        reload_ = false;
        try {
            GameData game = read();
            sameGround_ = only && sameGround(game_, game, current_);
            game_ = std::move(game);
            fresh_ = true;
            kept_.clear();
            for (const auto& action : game_.actions) input_->setAction(action);
            audio_->setSounds(game_.sounds);
            problem_.clear();
            // Stay in the scene being worked on, if it still exists.
            next_ = game_.scenes.contains(current_) && !still_ ? current_ : game_.start;
        } catch (const std::exception& error) {
            for (auto* part : parts_->all()) part->load(game_); // as it was
            problem_ = error.what();
            showTitle();
        }
    }

    void showTitle() { platform_->setTitle(problem_.empty() ? game_.title : "PROBLEM: " + problem_); }

    void onTouched(const Touched& message) {
        if (message.scene != current_) return;
        // Soft parts feel it when something runs into them. Their own speed they feel already.
        const auto solid = [&](ObjectId id) { return world_->findScene(current_)->has(id) && physics_->body(current_, id).kind != BodyKind::sensor; };
        if (solid(message.first) && solid(message.second)) {
            rigging_->push(current_, message.first, message.secondSpeed);
            rigging_->push(current_, message.second, message.firstSpeed);
        }
        react(message.first, message.second);
        react(message.second, message.first);
    }

    void react(ObjectId player, ObjectId object) {
        const auto action = running_.touched.find(object);
        const bool isPlayer = std::any_of(running_.players.begin(), running_.players.end(),
                                          [&](const Character& other) { return other.id == player; });
        if (!isPlayer) return;
        if (const auto sound = running_.touchSounds.find(object); sound != running_.touchSounds.end()) play(object, sound->second);
        if (action == running_.touched.end()) return;
        const std::string line = action->second; // a copy, because it may take the object away
        (void)commands_->run(line, {current_, player, object});
    }

    void beginAtStart() {
        const auto found = starts_.find(current_);
        if (found == starts_.end()) return;
        for (auto& one : running_.players) {
            if (!world_->findScene(current_)->has(one.id)) continue;
            one.start.position = found->second;
            one.start.position.y += sizeOf(one.id).y / 2 + 0.02;
            toStart(one);
            look(one.start.position);
        }
    }
    void toStart(const Character& one) {
        world_->findScene(current_)->place(one.id, one.start);
        physics_->setVelocity(current_, one.id, {});
    }

    // How far the player goes one way instead of the other, from -1 to 1.
    [[nodiscard]] double between(const char* less, const char* more) const { return input_->amount(more) - input_->amount(less); }

    [[nodiscard]] bool walksDeep() const {
        const Scene* scene = world_->findScene(current_);
        return scene && !scene->environment().style && scene->environment().space->limit(Vec3{0, 0, 1}).z == 1;
    }

    // From how the camera is by itself.
    void startOrbit() {
        if (orbit_) return;
        orbit_ = rendering_->orbit();
        away_ = std::clamp(orbit_->away, closestCamera, furthestCamera);
    }

    // Turns the camera. In first person the mouse does that all the time, and else while the button for it is held.
    void steer(double seconds) {
        const auto mouse = std::exchange(mouseTurned_, {});
        const bool turns = cameraTurns(), eyes = turns && throughEyes_;
        const bool now = turns && !paused_ && input_->givesActions() && (eyes || input_->held("turn camera"));
        const WindowSize size = platform_->windowSize();
        const Pointer middle{size.width / 2.0, size.height / 2.0};
        if (!now) input_->holdPointer(std::nullopt);
        else {
            input_->holdPointer(eyes ? middle : input_->pointer().value_or(middle));
            const double far_ = turnPerSecond * seconds;
            turnCamera(mouse.first + between("look left", "look right") * far_, mouse.second + between("look up", "look down") * far_);
        }
        steers_ = now;
        if (eyes && !now) rendering_->setPicture("pointer", nullptr, 0, 0); // a menu has a pointer of its own
        if (!turns || !orbit_) return rendering_->setOrbit(std::nullopt);
        if (eyes) orbit_->away = 0;
        else orbit_->away += (away_ - orbit_->away) * std::min(seconds * zoomSpeed, 1.0);
        rendering_->setOrbit(orbit_, eyes ? player() : 0);
    }

    // Follows the mouse, or moves the pointer with a controller. That one is drawn as a cross.
    void point(double seconds) {
        const WindowSize size = platform_->windowSize();
        if (firstPerson()) {
            pointer_ = {size.width / 2.0, size.height / 2.0};
            pointed_ = true;
            const auto& picture = reticleAt(size.width / 2.0, size.height / 2.0).value_or(reticle());
            const int half = picture->width / 2;
            if (steers_) rendering_->setPicture("pointer", picture, size.width / 2 - half, size.height / 2 - half);
            return;
        }
        const double x = steers_ ? 0 : between("look left", "look right"), y = steers_ ? 0 : between("look up", "look down");
        if ((x != 0 || y != 0) && size.height > 0) {
            const Pointer from = input_->pointer().value_or(Pointer{size.width / 2.0, size.height / 2.0});
            const double far_ = pointerSpeed * size.height * seconds;
            input_->setPointer({std::clamp(from.x + x * far_, 0.0, size.width - 1.0), std::clamp(from.y + y * far_, 0.0, size.height - 1.0), true});
        }
        const auto now = input_->pointer();
        if (now && (!pointer_ || *pointer_ != std::pair{now->x, now->y})) {
            pointer_ = {now->x, now->y};
            pointed_ = true;
        }
        const auto warns = now && cameraTurns() && !paused_ && input_->givesActions() ? reticleAt(now->x, now->y) : std::nullopt;
        if (now && (now->byController || warns)) {
            const auto& picture = warns.value_or(cross());
            const int half = picture->width / 2;
            rendering_->setPicture("pointer", picture, static_cast<int>(now->x) - half, static_cast<int>(now->y) - half);
        } else rendering_->setPicture("pointer", nullptr, 0, 0);
    }

    // Another reticle for someone hostile there: red, and with a box around it when they are close enough to hit.
    [[nodiscard]] std::optional<std::shared_ptr<const Image>> reticleAt(double x, double y) const {
        static const std::shared_ptr<const Image> far_ = drawnCross(21, 0, 3, hostileColor), near_ = drawnCross(21, 0, 3, hostileColor, 5);
        const auto target = targetAt(x, y);
        if (!target || !isHostile(target->id)) return std::nullopt;
        return target->near ? near_ : far_;
    }

    // White with a dark edge, so it can be seen on anything. The reticle is smaller, and open in the middle.
    static const std::shared_ptr<const Image>& cross() {
        static const std::shared_ptr<const Image> picture = drawnCross(23, 1, 0);
        return picture;
    }
    static const std::shared_ptr<const Image>& reticle() {
        static const std::shared_ptr<const Image> picture = drawnCross(21, 0, 3);
        return picture;
    }
    // With room, there is a box around it at that many pixels from its ends.
    static std::shared_ptr<const Image> drawnCross(int length, int thick, int open, std::array<std::uint8_t, 3> color = {255, 255, 255}, int room = 0) {
        const int size = length + (room > 0 ? 2 * (room + 1) : 0), middle = size / 2, end = length / 2, box = room > 0 ? middle - 1 : size;
        Image image{size, size, std::vector<std::uint8_t>(size * size * 4)};
        for (int y = 0; y < size; ++y) {
            for (int x = 0; x < size; ++x) {
                const int thin = std::min(std::abs(x - middle), std::abs(y - middle));
                const int out = std::max(std::abs(x - middle), std::abs(y - middle)); // from the middle
                const bool edge = std::abs(out - box) <= 1; // of the box
                if (!edge && (out > end || thin > thick + 1 || (out < open && out > 0))) continue;
                const auto at = static_cast<std::size_t>((y * size + x) * 4);
                const bool inside = edge ? out == box : thin <= thick && (out == 0 || out > open) && out < end;
                for (std::size_t i = 0; i < 3; ++i) image.pixels[at + i] = inside ? color[i] : 0;
                image.pixels[at + 3] = 255;
            }
        }
        return std::make_shared<const Image>(std::move(image));
    }

    void control() {
        Scene& scene = *world_->findScene(current_);
        const Environment& environment = scene.environment();
        // Which directions are walking and which is up depends on the environment.
        const bool zIsHeight = environment.style && environment.style->thirdDirection == "height";
        const bool deep = walksDeep();
        zIsHeight_ = zIsHeight;
        const double across = between("walk left", "walk right");
        const double along = between("walk down", "walk up");
        // In 3D, up walks away from the camera, whichever way it looks.
        if (absent_) {
            for (const auto& player : running_.players) {
                if (!scene.has(player.id)) continue;
                Placement at = player.start;
                (zIsHeight ? at.position.z : at.position.y) += outOfTheWay;
                scene.place(player.id, at);
                physics_->setVelocity(current_, player.id, {});
            }
            return;
        }
        const Vec3 away = deep ? awayFromCamera() : Vec3{0, 0, 1};
        const Vec3 walking{across * away.z + along * away.x, 0, along * away.z - across * away.x};

        for (const auto& player : running_.players) {
            if (!scene.has(player.id) || held_.contains(player.id)) continue;
            Vec3 velocity = physics_->body(current_, player.id).velocity;
            const double speed = player.speed * pace_ * stride_ * paceOf(player.id) * (sprints_ && !gaits_.contains(player.id) && input_->held("sprint") ? player.sprint : 1);
            velocity.x = (deep ? walking.x : across) * speed;
            if (zIsHeight) velocity.y = along * speed;
            if (deep) velocity.z = walking.z * speed;
            if (input_->held("jump") && physics_->onGround(current_, player.id)) {
                (zIsHeight ? velocity.z : velocity.y) = player.jump * leap_;
                play(player.id, player.jumpSound);
            }
            if (wings_ > 0) {
                double& up = zIsHeight ? velocity.z : velocity.y;
                up = input_->held("jump") ? wings_ : std::max(up, -glideSpeed);
            }
            const Vec3 position = scene.placement(player.id).position;
            if (!zIsHeight && swims(position, physics_->body(current_, player.id).size.y, velocity)) {
                velocity.x *= swimDrag;
                velocity.z *= swimDrag;
                if (input_->held("jump")) velocity.y = std::max(velocity.y, inFluid(position) ? swimSpeed : player.jump);
            }
            if ((zIsHeight ? position.z : position.y) < areaAt(position).fallLimit) {
                scene.place(player.id, player.start);
                velocity = {};
            }
            physics_->setVelocity(current_, player.id, velocity);
            if (player.rigged) lookAround(player, deep ? walking : Vec3{across, 0, zIsHeight ? along : 0.0});
        }
        if (!running_.players.empty() && scene.has(running_.players.front().id)) {
            const Character& first = running_.players.front();
            const Vec3 focus = scene.placement(first.id).position;
            // Nearer at once, so that it is never inside a wall, and back again slowly.
            if (firstPerson()) look(eyesOf(first));
            else if (deep) look(focus, std::min(cameraRoom(focus, first.id), cameraFurthest_ + cameraBack));
            else look(focus);
        }
    }

    [[nodiscard]] bool inFluid(const Vec3& at) const {
        const BlockGrid* grid = blocks_->find(current_);
        if (!grid) return false;
        const BlockPlace place = aboveWeeds(*grid, blockAt(at));
        const BlockId block = grid->at(place);
        if (block == air) return false;
        const BlockKind& kind = grid->kinds().kind(block);
        return !kind.fluid.empty() && at.y < place.y + static_cast<double>(kind.amount) / mostFluid;
    }
    // Whether someone is in a fluid, up to the knees at least. They sink slowly in it.
    [[nodiscard]] bool swims(const Vec3& middle, double tall, Vec3& velocity) const {
        if (!inFluid({middle.x, middle.y - tall * kneesBelow, middle.z})) return false;
        velocity.y = std::max(velocity.y, -sinkSpeed);
        return true;
    }

    // The same for creatures, which keep their heads up by themselves.
    bool floats(const Vec3& middle, double tall, Vec3& velocity) const {
        if (zIsHeight_ || !swims(middle, tall, velocity)) return false;
        if (inFluid(middle)) velocity.y = std::max(velocity.y, swimSpeed);
        return true;
    }

    // Along the ground, with length 1.
    [[nodiscard]] Vec3 awayFromCamera() const {
        const WindowSize size = platform_->windowSize();
        const Vec3 way = rendering_->sightAt(size.width / 2.0, size.height / 2.0).direction;
        const double length = std::hypot(way.x, way.z);
        return length > 1e-6 ? Vec3{way.x / length, 0, way.z / length} : Vec3{0, 0, 1};
    }

    // ---- Turning and moving models. Directions here are the model's own: y is up. ----

    [[nodiscard]] Vec3 upright(const Vec3& v) const { return zIsHeight_ ? geometry::swapUp(v) : v; }

    [[nodiscard]] Vec3 eyesOf(const Character& one) const {
        Vec3 eyes = upright(world_->findScene(current_)->placement(one.id).position);
        eyes.y += upright(physics_->body(current_, one.id).size).y * eyeHeight;
        return eyes;
    }

    // Players face the way they walk, and look at what the mouse points at.
    void lookAround(const Character& player, const Vec3& walking) {
        Facing wanted = rigging_->facing(current_, player.id);
        if (orbit_ && player.id == this->player() && firstPerson()) {
            // Others see where this player looks. The camera counts from larger z, and models from smaller z.
            wanted.across = goal_[player.id] = orbit_->across + 180;
            wanted.up = -orbit_->down;
            return rigging_->turnTo(current_, player.id, wanted);
        }
        const bool walks = walking != Vec3{};
        if (walks) wanted = towards(walking, wanted);
        wanted.up = player.facing.up;
        if (pointer_) {
            const Facing there = towards(geometry::minus(pointedAt(player), eyesOf(player)), wanted);
            wanted.up = there.up;
            if (walks) pointed_ = false;
            else if (pointed_) wanted.across = there.across;
        }
        if (!walks && !pointed_) wanted.across = goal_.contains(player.id) ? goal_.at(player.id) : player.facing.across;
        goal_[player.id] = wanted.across;
        rigging_->turnTo(current_, player.id, wanted);
    }

    // The place in the world under the mouse.
    [[nodiscard]] Vec3 pointedAt(const Character& player) const {
        const Sight sight = rendering_->sightAt(pointer_->first, pointer_->second);
        const Vec3 at = world_->findScene(current_)->placement(player.id).position;
        const BlockGrid* grid = blocks_->find(current_);
        if (grid && !grid->flat()) {
            if (const auto hit = firstBlock(*grid, sight.from, sight.direction, 100)) return middleOf(hit->block);
        }
        // On the ground the player stands on, or in a side view as deep as the player.
        const Environment& environment = world_->findScene(current_)->environment();
        const bool side = environment.style ? !zIsHeight_ : environment.space->limit(Vec3{0, 0, 1}).z == 0;
        const int d = side || zIsHeight_ ? 2 : 1;
        const double half = side ? 0 : geometry::part(physics_->body(current_, player.id).size, d) / 2;
        const double speed = geometry::part(sight.direction, d), far_ = geometry::part(at, d) - half - geometry::part(sight.from, d);
        const double distance = std::abs(speed) > 1e-6 && far_ / speed > 0 ? std::min(far_ / speed, 100.0) : 100.0;
        return upright(geometry::plus(sight.from, geometry::times(sight.direction, distance)));
    }

    // ---- NPCs that walk ----

    double chance(double from, double to) { return std::uniform_real_distribution<double>(from, to)(random_); }

    // Does what the minds of the NPCs want.
    void roam(double seconds) {
        Scene& scene = *world_->findScene(current_);
        const Environment& environment = scene.environment();
        const bool deep = zIsHeight_ || (!environment.style && environment.space->limit(Vec3{0, 0, 1}).z == 1);
        for (auto& npc : running_.npcs) {
            if (!scene.has(npc.id) || held_.contains(npc.id)) continue;
            const Body& body = physics_->body(current_, npc.id);
            if (body.kind != BodyKind::moving) continue;
            const Vec3 at = upright(scene.placement(npc.id).position);
            if (!npc.mind && !errands_.contains(npc.id)) {
                Vec3 floating = body.velocity;
                if (floats(at, body.size.y, floating)) physics_->setVelocity(current_, npc.id, floating);
                continue;
            }
            if (const auto sent = errands_.find(npc.id); sent != errands_.end() && sent->second.flies) {
                fly(npc, at, body, sent->second, seconds);
                continue;
            }
            if (npc.weight != 0) { // it lands
                Body landing = body;
                landing.gravity = std::exchange(npc.weight, 0.0);
                physics_->setBody(current_, npc.id, landing);
            }
            if (at.y < areaAt(at).fallLimit) {
                toStart(npc);
                npc.hunting = false;
                continue;
            }
            MindView view{.position = at, .home = upright(npc.start.position), .seconds = seconds, .wanders = npc.wanders, .chases = npc.chases, .deep = deep, .arrived = npc.arrived, .stuck = npc.stuck};
            view.chance = [this](double from, double to) { return chance(from, to); };
            if (!isSo(npc.chasesWhen, npc.id)) view.chases = 0;
            const auto noticed = [&](ObjectId who) {
                if (const auto found = noticer_->notices(npc.id, who, view.chases, seconds)) view.players.push_back({who, upright(found->place), found->distance});
            };
            for (const auto& player : running_.players) {
                if (noticer_ && scene.has(player.id)) {
                    noticed(player.id);
                    continue;
                }
                if (!scene.has(player.id) || (npc.needsToSee && !sees(npc, player))) continue;
                const Vec3 there = upright(scene.placement(player.id).position), way = geometry::minus(there, at);
                view.players.push_back({player.id, there, std::sqrt(geometry::dot(way, way))});
            }
            for (const ObjectId other : others_) {
                if (!scene.has(other)) continue;
                if (noticer_) {
                    noticed(other);
                    continue;
                }
                const Vec3 there = upright(scene.placement(other).position), way = geometry::minus(there, at);
                if (npc.needsToSee && !sees(npc, geometry::plus(there, {0, upright(body.size).y * eyeHeight, 0}), other)) continue;
                view.players.push_back({other, there, std::sqrt(geometry::dot(way, way))});
            }
            std::sort(view.players.begin(), view.players.end(), [](const SeenCharacter& a, const SeenCharacter& b) { return a.distance < b.distance; });
            for (const auto& other : running_.npcs) {
                if (npc.group.empty() || &other == &npc || other.group != npc.group || !other.hunting || !scene.has(other.id)) continue;
                const Vec3 way = geometry::minus(upright(scene.placement(other.id).position), at);
                if (std::sqrt(geometry::dot(way, way)) < callReach) view.called = other.goal;
            }

            const auto errand = errands_.find(npc.id);
            Thought thought = errand == errands_.end() ? npc.mind->think(view) : Thought{.goal = errand->second.goal, .speed = errand->second.speed};
            if (thought.hunting && !npc.hunting) play(npc.id, npc.chaseSound);
            npc.hunting = thought.hunting;
            if (npc.ethereal) {
                npc.goal = thought.goal;
                haunt(npc, at, body, thought, seconds);
                continue;
            }
            if (warner_ && !npc.swims) {
                flee(npc, at, upright(body.size), seconds);
                if (npc.refuge) thought = {npc.refuge, std::max(thought.speed, 1.0), false};
            }
            npc.goal = thought.goal;
            npc.arrived = npc.stuck = false;

            Vec3 velocity = upright(body.velocity);
            velocity.x = velocity.z = 0;
            // One that hops lies still for a moment after each hop, and only moves through the air.
            const bool grounded = physics_->onGround(current_, npc.id);
            if (npc.hops > 0 && grounded) npc.hopLeft -= seconds;
            if (thought.goal) {
                const Vec3 goal = npc.refuge ? *npc.refuge : nextPlace(npc, at, upright(body.size), deep, seconds);
                const Vec3 way{goal.x - at.x, 0, deep ? goal.z - at.z : 0};
                const double distance = std::hypot(way.x, way.z);
                const double near_ = npc.path.empty() ? 0.25 : 0.05;
                const Vec3 step = distance > near_ ? geometry::times(way, 1 / distance) : Vec3{};
                if (npc.fullSize.y > 0 && squeeze(npc, at, step, seconds)) continue; // from its new size on
                Going going = distance > near_ ? goingTo(npc, at, upright(body.size), step) : Going::arrived;
                double speed = npc.speed * paceOf(npc.id) * std::clamp(thought.speed, 0.0, 10.0);
                if (!npc.path.empty()) speed = std::min(speed, std::max(distance * 15, 1.0)); // not past a corner
                // It also has to be able to land where the hop ends.
                if (npc.hops > 0 && going == Going::walk && goingTo(npc, at, upright(body.size), step, speed * npc.hops * hopReach) == Going::stuck) going = Going::stuck;
                npc.arrived = going == Going::arrived;
                npc.stuck = going == Going::stuck;
                const bool rests = npc.hops > 0 && grounded && npc.hopLeft > 0;
                const bool close = npc.keepsOff && thought.hunting && std::abs(thought.goal->y - at.y) < 1.5 && std::hypot(thought.goal->x - at.x, thought.goal->z - at.z) < std::max(body.size.x, body.size.z) / 2 + fightingRoom;
                if (!rests && !close && (going == Going::walk || going == Going::jump)) {
                    velocity.x = step.x * speed;
                    velocity.z = step.z * speed;
                    if (going == Going::jump || (npc.hops > 0 && grounded)) {
                        velocity.y = going == Going::jump ? npc.jump : npc.hops;
                        npc.hopLeft = hopRest;
                        play(npc.id, npc.jumpSound);
                    }
                }
            }
            if (npc.swims) swim(npc, at, upright(body.size), thought, seconds, velocity);
            else floats(at, body.size.y, velocity);
            physics_->setVelocity(current_, npc.id, upright(velocity));
        }
    }
    // Straight to its goal through the air. Over what is in the way, when there is room above it.
    void fly(Character& npc, const Vec3& at, const Body& body, const Errand& errand, double seconds) {
        const Vec3 now = upright(body.velocity), size = upright(body.size);
        const double most = npc.speed * std::clamp(errand.speed, 0.0, 10.0);
        Vec3 wanted;
        npc.arrived = npc.stuck = false;
        if (errand.goal) {
            const Vec3 way = geometry::minus(*errand.goal, at);
            const double distance = std::sqrt(geometry::dot(way, way));
            npc.arrived = distance < 0.5;
            if (!npc.arrived) wanted = geometry::times(way, std::min(most, distance * 2) / distance);
            const double along = std::hypot(wanted.x, wanted.z);
            if (along > 0.2) {
                const Vec3 ahead{at.x + wanted.x / along * (std::max(size.x, size.z) / 2 + 1.2), at.y, at.z + wanted.z / along * (std::max(size.x, size.z) / 2 + 1.2)};
                const Vec3 half{size.x / 2 - 0.1, size.y / 2 - 0.05, size.z / 2 - 0.1};
                npc.stuck = physics_->solidIn(current_, upright(geometry::minus(ahead, half)), upright(geometry::plus(ahead, half)));
                if (npc.stuck) wanted = {wanted.x * 0.3, std::max(most, 1.0) * 0.8, wanted.z * 0.3};
            }
        }
        // Something this heavy does not turn at once.
        const double part = std::min(seconds * flightTurns, 1.0);
        const Vec3 velocity = upright(geometry::plus(geometry::times(now, 1 - part), geometry::times(wanted, part)));
        if (body.gravity != 0) { // its wings carry it
            Body winged = body;
            npc.weight = std::exchange(winged.gravity, 0.0);
            physics_->setBody(current_, npc.id, winged);
        }
        physics_->setVelocity(current_, npc.id, velocity);
    }
    [[nodiscard]] bool isBad(const Character& npc, const Vec3& middle, const Vec3& size) const {
        const Vec3 half = geometry::times(size, 0.5); // also what it stands on
        return warner_ && warner_->isBad(npc.id, upright(geometry::minus(middle, half)), upright(geometry::plus(middle, half)));
    }
    // Looks for the nearest good place when it is in a bad one.
    void flee(Character& npc, const Vec3& at, const Vec3& size, double seconds) {
        if ((npc.fleeLeft -= seconds) > 0) return;
        npc.fleeLeft = chance(0.7, 1.3) * fleesEvery;
        npc.refuge.reset();
        if (!isBad(npc, at, size)) return;
        const Vec3 half{size.x / 2 - 0.05, size.y / 2 - 0.05, size.z / 2 - 0.05};
        const auto solid = [&](const Vec3& low, const Vec3& high) { return physics_->solidIn(current_, upright(low), upright(high), npc.fullSize.y > 0); };
        const auto fits = [&](const Vec3& place) {
            if (isBad(npc, place, size)) return false;
            if (npc.ethereal) return true;
            const Vec3 low = geometry::minus(place, half), high = geometry::plus(place, half);
            return !solid(low, high) && solid({low.x, low.y - 1, low.z}, {high.x, low.y - 0.1, high.z});
        };
        for (int away = 1; away <= fleesTo && !npc.refuge; ++away) {
            for (const double up : npc.ethereal ? std::vector<double>{0, -1, -2, -4, 2} : std::vector<double>{0, 1, -1, -2}) {
                for (int i = 0; i < 8 && !npc.refuge; ++i) {
                    const double angle = (i + away * 0.5) * std::numbers::pi / 4;
                    const Vec3 place = geometry::plus(at, {std::cos(angle) * away, up, std::sin(angle) * away});
                    if (fits(place)) npc.refuge = place;
                }
            }
        }
        // There is always some shade below.
        if (!npc.refuge && npc.ethereal) npc.refuge = geometry::plus(at, {0, -4, 0});
    }
    // An ethereal one floats straight to its goal, through everything. Nothing gets it to go where it is bad.
    void haunt(Character& npc, const Vec3& at, const Body& body, const Thought& thought, double seconds) {
        const Vec3 size = upright(body.size);
        const bool looks = npc.fleeLeft - seconds <= 0;
        flee(npc, at, size, seconds);
        npc.drift += seconds;
        npc.arrived = npc.stuck = false;
        const double most = npc.speed * std::clamp(thought.speed, 0.0, 10.0);
        Vec3 wanted;
        if (npc.refuge) {
            const Vec3 way = geometry::minus(*npc.refuge, at);
            wanted = geometry::times(way, npc.speed / std::max(std::sqrt(geometry::dot(way, way)), 1.0));
        } else {
            const auto solid = [&](double from, double to) { return physics_->solidIn(current_, upright({at.x - 0.1, from, at.z - 0.1}), upright({at.x + 0.1, to, at.z + 0.1})); };
            const double feet = at.y - size.y / 2;
            if (thought.goal) {
                const Vec3 way{thought.goal->x - at.x, 0, thought.goal->z - at.z};
                const double distance = std::hypot(way.x, way.z);
                npc.arrived = distance < 0.5;
                if (!npc.arrived) wanted = geometry::times(way, std::min(most, distance * 2) / distance);
            }
            // To the height of whom it is after. Otherwise it hovers over the ground, and comes out of what it is in.
            if (thought.hunting && thought.goal) wanted.y = std::clamp((thought.goal->y - at.y) * 2, -most, most);
            else if (solid(feet + 0.1, feet + size.y)) wanted.y = std::clamp((upright(npc.start.position).y - at.y) * 2, -hoverRises, hoverRises);
            else if (!solid(feet - 0.5, feet)) wanted.y = -hoverRises;
            wanted.y += std::sin(npc.drift * 1.6 + static_cast<double>(npc.id)) * 0.25;
            const double along = std::hypot(wanted.x, wanted.z);
            const auto turned = [&](double degrees) {
                const double c = std::cos(degrees * std::numbers::pi / 180), s = std::sin(degrees * std::numbers::pi / 180);
                return Vec3{wanted.x * c - wanted.z * s, 0, wanted.x * s + wanted.z * c};
            };
            if (looks) {
                npc.turnsAside = 0;
                if (along > 0.05 && warner_) {
                    npc.turnsAside.reset();
                    for (const double degrees : {0.0, 45.0, -45.0, 90.0, -90.0}) {
                        if (isBad(npc, geometry::plus(at, geometry::times(turned(degrees), (size.x / 2 + 1) / along)), size)) continue;
                        npc.turnsAside = degrees;
                        break;
                    }
                }
                npc.turnsUp = !isBad(npc, {at.x, at.y + std::copysign(1.0, wanted.y), at.z}, size);
            }
            npc.stuck = !npc.turnsAside && along > 0.05;
            const Vec3 flat = npc.turnsAside ? turned(*npc.turnsAside) : Vec3{};
            wanted = {flat.x, npc.turnsUp ? wanted.y : 0, flat.z};
        }
        const double part = std::min(seconds * hoverTurns, 1.0);
        physics_->setVelocity(current_, npc.id, upright(geometry::plus(geometry::times(upright(body.velocity), 1 - part), geometry::times(wanted, part))));
    }
    // Makes itself small where it does not fit otherwise, and large again behind that. True when its size changed.
    bool squeeze(Character& npc, const Vec3& at, const Vec3& step, double seconds) {
        Body body = physics_->body(current_, npc.id);
        const Vec3 now = upright(body.size), full = npc.fullSize, small{std::min(full.x, squeezedTo), std::min(full.y, squeezedTo), std::min(full.z, squeezedTo)};
        const double feet = at.y - now.y / 2;
        const auto fits = [&](const Vec3& size, double ahead) {
            const Vec3 place = geometry::plus(at, geometry::times(step, ahead));
            return !physics_->solidIn(current_, upright({place.x - size.x / 2 + 0.02, feet + 0.05, place.z - size.z / 2 + 0.02}), upright({place.x + size.x / 2 - 0.02, feet + size.y - 0.02, place.z + size.z / 2 - 0.02}), true);
        };
        const bool isSmall = now.y < full.y - 1e-6 || now.x < full.x - 1e-6;
        npc.smallLeft -= seconds;
        const bool wants = !fits(full, 0) || (!fits(full, 0.5) && fits(small, 0.5));
        if (wants) npc.smallLeft = squeezedFor;
        if (wants == isSmall || (isSmall && npc.smallLeft > 0)) return false;
        const Vec3 next = wants ? small : full;
        body.size = upright(next);
        Placement placement = world_->findScene(current_)->placement(npc.id);
        placement.position = upright({at.x, feet + next.y / 2, at.z});
        world_->findScene(current_)->place(npc.id, placement);
        physics_->setBody(current_, npc.id, body);
        if (npc.rigged) rigging_->squash(current_, npc.id, {next.x / full.x, next.y / full.y, next.z / full.z});
        return true;
    }

    // One that lives in the water goes up and down in it, and turns around at its edges.
    void swim(Character& npc, const Vec3& at, const Vec3& size, const Thought& thought, double seconds, Vec3& velocity) const {
        if (!inFluid(at)) { // on land it can not go anywhere
            velocity.x = velocity.z = 0;
            return;
        }
        npc.drift += seconds;
        const double speed = npc.speed * std::clamp(thought.speed, 0.0, 10.0), half = std::max(size.x, size.z) / 2 + 0.3;
        if (thought.goal && !npc.arrived) {
            const Vec3 way{thought.goal->x - at.x, 0, thought.goal->z - at.z};
            const double distance = std::hypot(way.x, way.z);
            const Vec3 step = distance > 0.25 ? geometry::times(way, speed / distance) : Vec3{};
            npc.stuck = distance > 0.25 && !inFluid(geometry::plus(at, geometry::times(way, half / distance)));
            velocity.x = npc.stuck ? 0 : step.x;
            velocity.z = npc.stuck ? 0 : step.z;
        }
        velocity.y = thought.hunting && thought.goal ? std::clamp(thought.goal->y - at.y, -1.0, 1.0) * speed : std::sin(npc.drift * 0.5 + static_cast<double>(npc.id)) * speed * 0.25;
        if (velocity.y > -0.2 && !inFluid({at.x, at.y + size.y / 2 + 0.2, at.z})) velocity.y = -0.2;
    }

    // An empty condition is always so, and one about something that is not there never is.
    [[nodiscard]] bool isSo(const std::string& condition, ObjectId object = 0) const {
        try {
            return condition.empty() || commands_->isSo(condition, {current_, player(), object});
        } catch (const std::exception&) {
            return false;
        }
    }

    // Whether nothing solid stands between their eyes.
    [[nodiscard]] bool sees(const Character& one, const Character& other) const { return sees(one, eyesOf(other), other.id); }
    [[nodiscard]] bool sees(const Character& one, const Vec3& eyes, ObjectId other) const {
        const Vec3 from = eyesOf(one), way = geometry::minus(eyes, from);
        const double distance = std::sqrt(geometry::dot(way, way));
        if (distance < 0.01) return true;
        const auto hit = physics_->firstHit(current_, upright(from), upright(way), distance, one.id);
        return !hit || hit->object == other;
    }

    // Straight to the goal, or to the next place on the way around what is in between.
    [[nodiscard]] Vec3 nextPlace(Character& npc, const Vec3& at, const Vec3& size, bool deep, double seconds) {
        if (!deep) return *npc.goal;
        npc.pathLeft -= seconds;
        if (npc.pathLeft <= 0 && physics_->onGround(current_, npc.id)) {
            npc.pathLeft = chance(0.7, 1.3) * pathEvery; // not all of them at the same moment
            npc.path.clear();
            const bool squeezes = npc.fullSize.y > 0;
            const auto solid = [&](const Vec3& low, const Vec3& high) { return physics_->solidIn(current_, upright(low), upright(high), squeezes); };
            // Looking for a way is a lot of work, so only when something is in between.
            const Vec3 way = geometry::minus(*npc.goal, at);
            const double distance = std::hypot(way.x, way.z);
            bool blocked = false;
            double feet = at.y - size.y / 2; // where it would be by then
            for (double along = 0.5; along < distance && !blocked; along += 0.5) {
                const Vec3 there = geometry::plus(at, geometry::times({way.x, 0, way.z}, along / distance));
                blocked = solid({there.x - size.x / 2, at.y - size.y / 2 + 1.05, there.z - size.z / 2}, {there.x + size.x / 2, at.y - size.y / 2 + std::max(size.y, 1.5), there.z + size.z / 2});
                if (blocked || !blocks_->find(current_)) continue;
                const auto column = [&](double from, double to) { return solid({there.x - 0.1, from, there.z - 0.1}, {there.x + 0.1, to, there.z + 0.1}); };
                if (column(feet + 0.05, feet + 0.95)) feet += 1;
                double drop = 0;
                while (drop <= deepestDrop && !column(feet - drop - 0.5, feet - drop - 0.02)) drop += 0.5;
                feet -= drop;
                const Vec3 before = geometry::minus(there, geometry::times({way.x, 0, way.z}, 0.25 / distance));
                blocked = drop > deepestDrop || isBad(npc, {there.x, feet + size.y / 2, there.z}, size) || isBad(npc, {before.x, feet + size.y / 2, before.z}, size);
            }
            const auto errand = errands_.find(npc.id);
            const bool determined = errand != errands_.end() && errand->second.determined;
            if (blocked) {
                PathAsk ask{.from = at, .to = *npc.goal, .size = size, .jumps = npc.jump > 0, .deepestDrop = deepestDrop, .solid = solid, .determined = determined};
                if (warner_) ask.hurts = [&](const Vec3& low, const Vec3& high) { return warner_->isBad(npc.id, upright(low), upright(high)); };
                if (squeezes) {
                    ask.size = {std::min(size.x, squeezedTo), std::min(size.y, squeezedTo), std::min(size.z, squeezedTo)};
                    ask.from.y = at.y - size.y / 2 + ask.size.y / 2;
                }
                // From the middle of its block, so that it finds gaps of one block.
                const Vec3 half{ask.size.x / 2 - 0.05, ask.size.y / 2 - 0.05, ask.size.z / 2 - 0.05};
                const Vec3 own = ask.from, middle{std::round(own.x), own.y, std::round(own.z)};
                const bool centred = blocks_->find(current_) && !solid(geometry::minus(middle, half), geometry::plus(middle, half)) && !isBad(npc, middle, ask.size);
                if (centred) ask.from = middle;
                npc.path = ai_->findPath(ask);
                // First to that middle, when the way from here would go around a corner.
                if (centred && !npc.path.empty()) {
                    if (!isOpen(npc, own, {npc.path.front().x, own.y, npc.path.front().z}, ask.size)) npc.path.insert(npc.path.begin(), middle);
                }
            }
            if (determined && blocked) npc.pathLeft *= determinedRests;
        }
        while (!npc.path.empty()) {
            const Vec3 next = npc.path.front();
            const double left = std::hypot(next.x - at.x, next.z - at.z);
            if (left >= 0.35) break;
            // Around a corner it first has to be all the way there.
            if (left > 0.06 && npc.path.size() > 1 && !isOpen(npc, at, npc.path[1], size)) break;
            npc.path.erase(npc.path.begin());
        }
        return npc.path.empty() ? *npc.goal : npc.path.front();
    }
    // Whether it can go straight to a place close by, on the same height.
    [[nodiscard]] bool isOpen(const Character& npc, const Vec3& from, const Vec3& to, const Vec3& size) const {
        if (std::abs(to.y - from.y) > 0.3) return true;
        const Vec3 half{size.x / 2 - 0.05, size.y / 2 - 0.05, size.z / 2 - 0.05};
        const int pieces = static_cast<int>(std::ceil(std::hypot(to.x - from.x, to.z - from.z) / 0.12));
        for (int i = 1; i < pieces; ++i) {
            const double part = static_cast<double>(i) / pieces;
            const Vec3 there{from.x + (to.x - from.x) * part, from.y, from.z + (to.z - from.z) * part};
            if (physics_->solidIn(current_, upright(geometry::minus(there, half)), upright(geometry::plus(there, half)), npc.fullSize.y > 0) || isBad(npc, there, size)) return false;
        }
        return true;
    }
    enum class Going { walk, jump, stuck, arrived };

    // Whether an NPC can take its next step. It jumps onto a block, and stops at walls and deep drops.
    [[nodiscard]] Going goingTo(const Character& npc, const Vec3& at, const Vec3& size, const Vec3& step, double further = 0) const {
        if (!physics_->onGround(current_, npc.id)) return Going::walk; // in the air, so it is too late to choose
        const Vec3 ahead = geometry::plus(at, geometry::times(step, std::max(size.x, size.z) / 2 + 0.25 + further));
        const double feet = at.y - size.y / 2;
        const auto solid = [&](double from, double to) {
            return physics_->solidIn(current_, upright({ahead.x - 0.1, from, ahead.z - 0.1}), upright({ahead.x + 0.1, to, ahead.z + 0.1}), npc.fullSize.y > 0);
        };
        const bool careful = warner_ && !npc.refuge;
        if (solid(feet + 0.05, feet + size.y - 0.05)) return solid(feet + 1.05, feet + 1 + size.y) || (careful && isBad(npc, {ahead.x, at.y + 1, ahead.z}, {0.3, size.y, 0.3})) ? Going::stuck : Going::jump;
        if (careful) {
            if (isBad(npc, geometry::plus(at, geometry::times(step, std::max(0.12, npc.speed * 0.02) + further)), size)) return Going::stuck;
            // What it would fall into.
            for (double down = 0; down < deepestDrop && !solid(feet - down - 0.5, feet - down - 0.02); down += 0.5) {
                if (isBad(npc, {ahead.x, at.y - down - 0.5, ahead.z}, {0.3, size.y, 0.3})) return Going::stuck;
            }
        }
        if (solid(feet - deepestDrop - 0.1, feet + 0.05)) return Going::walk;
        // Some environments have a floor of their own.
        const Vec3 below{ahead.x, feet - deepestDrop, ahead.z};
        return upright(world_->findScene(current_)->environment().space->limit(upright(below))).y > below.y ? Going::walk : Going::stuck;
    }

    // NPCs face the way they walk. Otherwise they turn to a player who is near, and back again afterwards.
    void watch() {
        const Scene& scene = *world_->findScene(current_);
        for (const auto& npc : running_.npcs) {
            if (held_.contains(npc.id)) continue;
            if (!scene.has(npc.id) || !npc.rigged) continue;
            const Vec3 eyes = eyesOf(npc);
            const Vec3 velocity = upright(physics_->body(current_, npc.id).velocity);
            const bool walks = std::hypot(velocity.x, velocity.z) > 0.1;
            // One that has walked keeps facing the way it went.
            Facing wanted = npc.facing;
            if (npc.mind) wanted.across = rigging_->facing(current_, npc.id).across;
            if (walks) wanted = towards({velocity.x, 0, velocity.z}, wanted);
            if (const auto sent = errands_.find(npc.id); sent != errands_.end() && sent->second.looks) {
                rigging_->turnTo(current_, npc.id, towards(geometry::minus(*sent->second.looks, eyes), wanted), npcTurnSpeed);
                continue;
            }
            // It looks for them where it thinks that they are.
            const bool searches = noticer_ && npc.hunting && npc.goal;
            if (searches) wanted = towards(geometry::minus(geometry::plus(*npc.goal, {0, 0.6, 0}), eyes), npc.facing);
            double nearest = searches || (noticer_ && npc.mind && !walks && npc.chases > 0) ? 0 : npc.hunting ? 1000 : walks ? 0 : npc.watches;
            for (const auto& player : running_.players) {
                if (!scene.has(player.id)) continue;
                const Vec3 way = geometry::minus(eyesOf(player), eyes);
                const double distance = std::sqrt(geometry::dot(way, way));
                if (distance >= nearest) continue;
                nearest = distance;
                wanted = towards(way, npc.facing);
            }
            rigging_->turnTo(current_, npc.id, wanted, npc.hops > 0 ? hopTurnSpeed : npcTurnSpeed);
        }
    }

    // Chooses the animation that fits what a player or NPC is doing.
    void animate(const Character& one) {
        if (!one.rigged || !world_->findScene(current_)->has(one.id)) return;
        if (const auto held = held_.find(one.id); held != held_.end() && !held->second.clip.empty()) return animation_->play(current_, one.id, held->second.clip);
        if (const auto sent = errands_.find(one.id); sent != errands_.end() && !sent->second.clip.empty()) return animation_->play(current_, one.id, sent->second.clip);
        const Vec3 velocity = upright(physics_->body(current_, one.id).velocity);
        const double along = std::hypot(velocity.x, velocity.z);
        const bool ground = physics_->onGround(current_, one.id);
        const auto gait = gaits_.find(one.id);
        if (ground && gait != gaits_.end()) {
            const std::string& clip = along > 0.3 ? gait->second.walks : gait->second.still;
            if (!clip.empty()) return animation_->play(current_, one.id, clip, along > 0.3 ? std::clamp(along / walkSpeed * 1.6, 0.4, 2.0) : 1);
        }
        if (one.ethereal) animation_->play(current_, one.id, along > 0.3 ? "walk" : one.animation, along > 0.3 ? 0.6 : 1);
        else if (!ground && velocity.y > 0.5) animation_->play(current_, one.id, "jump");
        else if (!ground && velocity.y < -3) animation_->play(current_, one.id, "fall"); // not for one small step down
        else if (ground && along > 0.3) animation_->play(current_, one.id, "walk", std::clamp(along / walkSpeed, 0.4, 2.0));
        else if (ground) animation_->play(current_, one.id, one.animation);
    }

    // ---- Sounds ----

    void play(ObjectId object, const std::string& sound) {
        if (!sound.empty() && world_->findScene(current_)->has(object)) audio_->play(sound, current_, object);
    }

    // A footstep for every so many meters on the ground.
    void step(Character& one, double seconds) {
        if (one.stepSound.empty() || !world_->findScene(current_)->has(one.id)) return;
        const Vec3 velocity = upright(physics_->body(current_, one.id).velocity);
        const double speed = std::hypot(velocity.x, velocity.z);
        if (speed < 0.3 || !physics_->onGround(current_, one.id)) return;
        one.walked += speed * seconds;
        if (one.walked < stepLength) return;
        one.walked = std::fmod(one.walked, stepLength);
        play(one.id, one.stepSound);
    }

    void makeNoises(double seconds) {
        std::erase_if(running_.noises, [&](Noise& noise) {
            if (!world_->findScene(current_)->has(noise.id)) return true;
            if (noise.every <= 0) {
                audio_->play(noise.sound, current_, noise.id, true); // goes on by itself from now on
                return true;
            }
            noise.left -= seconds;
            if (noise.left <= 0) {
                play(noise.id, noise.sound);
                noise.left = noise.every;
            }
            return false;
        });
    }

    // The first player hears everything, and left and right are those of the picture.
    void hear() {
        const Scene& scene = *world_->findScene(current_);
        const bool deep = !scene.environment().style && scene.environment().space->limit(Vec3{0, 0, 1}).z == 1;
        const Vec3 away = deep ? awayFromCamera() : Vec3{0, 0, 1};
        const bool player = !running_.players.empty() && scene.has(running_.players.front().id);
        audio_->setListener({current_, player ? scene.placement(running_.players.front().id).position : game_.scenes.at(current_).lookAt, {away.z, 0, -away.x}});
    }

    std::filesystem::path folder_;
    std::function<GameExtras()> extras_;
    GameData game_;
    SaveTimes saved_;
    std::future<SaveTimes> looking_; // how they are now, from next to the game
    double sinceCheck_ = 0, sinceForgot_ = 0;
    std::set<ObjectId> wasGone_; // the last time that forgetGone looked
    std::string problem_;
    std::string current_, next_;
    Behaviours running_;
    Platform* platform_ = nullptr;
    World* world_ = nullptr;
    Physics* physics_ = nullptr;
    Rendering* rendering_ = nullptr;
    double cameraFurthest_ = cameraLine;
    Rigging* rigging_ = nullptr;
    Animation* animation_ = nullptr;
    Blocks* blocks_ = nullptr;
    Audio* audio_ = nullptr;
    Input* input_ = nullptr;
    Assets* assets_ = nullptr;
    Ai* ai_ = nullptr;
    Commands* commands_ = nullptr;
    GameParts* parts_ = nullptr;
    MessageBus* messages_ = nullptr;
    const GameData* checking_ = nullptr;      // files that were just read, while they are checked
    bool still_ = false;
    bool reload_ = false;                     // look at the files now
    bool sameGround_ = false;                 // the next scene is the same one, and only its objects changed
    std::map<std::string, std::map<std::pair<int, int>, int>> land_; // by scene and part: the version of what grows there
    std::optional<std::uint32_t> seed_;       // of this world, on top of those of the landscapes
    bool paused_ = false;
    [[nodiscard]] double paceOf(ObjectId object) const {
        const auto found = paces_.find(object);
        const auto gait = gaits_.find(object);
        return (found == paces_.end() ? 1 : found->second) * (gait == gaits_.end() ? 1 : gait->second.pace);
    }
    std::map<ObjectId, Errand> errands_;      // of NPCs that somebody sent
    std::map<ObjectId, Held> held_;           // those that another part moves
    std::map<ObjectId, Gait> gaits_;
    std::map<ObjectId, double> paces_;        // of those that are not as fast as usual
    std::set<BlockPlace> placedHere_;         // ore and such that a player put there
    double stride_ = 1, leap_ = 1;            // on top of that, from attributes
    double wings_ = 0;                        // meters each second up while jumping, or 0 without flying
    double pace_ = 1;                         // how fast players walk, compared to their own speed
    bool sprints_ = true;
    std::optional<std::string> building_;     // carried, free or usual, when a command chose that
    std::vector<BlockId> carried_;            // the blocks they can build now, when only those count
    std::vector<BlockId> found_;              // those of the round that is not done yet
    std::size_t nextLook_ = 1;                // the block to look at next
    double untilCarried_ = 0;                 // seconds until that is looked at again
    bool fresh_ = false;                      // the next scene starts from the beginning, also when it is kept
    std::map<std::string, SaveData> kept_;    // how the player left scenes with 'keeps = yes'
    std::map<std::string, Vec3> starts_;      // of scenes where it is not what the file says. See setStart
    std::optional<SaveData> restoring_;       // a saved game to open with the next scene
    struct Dug {
        Spot spot;
        BlockId block = air;
        double done = 0, seconds = 0;
        bool gives = true;
    };
    std::optional<Dug> dug_;                  // the block that is being dug now
    bool thin_ = false;                       // whether the player builds panels
    std::map<std::string, int> quarters_;     // of blocks that panels were made of, by their item
    bool holds_ = false;                      // whether the button that digs is still down
    double rest_ = 0;                         // seconds until the next block that takes no time
    Digger* digger_ = nullptr;
    Fighter* fighter_ = nullptr;
    Noticer* noticer_ = nullptr;
    Warner* warner_ = nullptr;
    ObjectId cracks_ = 0;                     // shows how far that is, or 0
    int crackCount_ = 0;
    ObjectId outline_ = 0;                    // around the block that is pointed at, or 0
    Vec3 outlined_;                           // how big that is
    std::vector<BlockPlace> falling_;         // of trees that come down, the next one last
    std::size_t fallsAtOnce_ = 0;
    bool emptyHand_ = false;
    BlockId chosen_ = 1;
    BlockTurn blockTurn_; // of the next block
    ObjectId sample_ = 0; // shows that block where the mouse is, or 0
    std::tuple<BlockId, BlockTurn, int> shownSample_{air, BlockTurn{}, -1};
    std::vector<ObjectId> others_; // that NPCs notice as well
    bool guided_ = false, absent_ = false;
    SaveData before_; // the game when its player left
    bool zIsHeight_ = false;
    std::optional<std::pair<double, double>> pointer_; // the mouse or the cross, once it has moved
    std::optional<Color> sky_;                         // instead of the scene's own background
    std::optional<CameraOrbit> orbit_;                 // once the player has turned the camera or zoomed
    double downBefore_ = 0;                            // degrees, before first person
    double away_ = 0;                                  // meters that the camera goes to
    bool throughEyes_ = false, steers_ = false;        // whether it is first person, and whether the mouse turns the camera now
    std::pair<double, double> mouseTurned_;            // degrees, since the last time
    bool pointed_ = false;                             // whether it moved since the player last walked
    std::map<ObjectId, double> goal_;                  // the way each player was last turning to
    std::minstd_rand random_{7}; // the same every time, so a game can be tested
    Subscription doings_, turns_, touches_, failures_;
};

} // namespace

std::unique_ptr<Module> makeProject(std::filesystem::path folder, std::function<GameExtras()> extras, bool still) {
    return std::make_unique<ProjectModule>(std::move(folder), std::move(extras), still);
}

} // namespace accursed
