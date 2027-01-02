// Made by AI
#include "accursed/shooting/shooting.hpp"

#include <algorithm>
#include <cmath>
#include <map>
#include <random>
#include <set>
#include <utility>
#include <vector>

#include "accursed/assembly/assembly.hpp"
#include "accursed/commands/commands.hpp"
#include "accursed/equipment/equipment.hpp"
#include "accursed/gameplay/gameplay.hpp"
#include "accursed/input/input.hpp"
#include "accursed/interface/interface.hpp"
#include "accursed/kernel/kernel.hpp"
#include "accursed/physics/physics.hpp"
#include "accursed/platform/platform.hpp"
#include "accursed/project/assets.hpp"
#include "accursed/project/project.hpp"
#include "accursed/rendering/rendering.hpp"
#include "accursed/world/geometry.hpp"
#include "accursed/world/world_module.hpp"

namespace accursed {

namespace {

using geometry::minus;
using geometry::plus;
using geometry::times;

// ---- Numbers worth changing ----
constexpr std::size_t mostFlying = 100, mostLying = 80;
constexpr double furthest = 120;     // meters that something flies at most
constexpr double furthestAim = 200;
constexpr double thick = 0.12;       // of what flies, for what it hits
constexpr double liesFor = 180;      // seconds
constexpr double pickedUpFrom = 1.7; // meters

double lengthOf(const Vec3& way) { return std::sqrt(geometry::dot(way, way)); }

// One [shooter], with the name of its gear.
struct ShooterKind {
    std::vector<std::string> ammo; // items, or what they are assemblies of
    double speed = 30;
    std::string faster; // the value with percent that it flies faster
    std::string whenShot;
};
// One [ammo], with the name of its item.
struct AmmoKind {
    double hits = 0;      // on top of the shooter, and of what its [gear] says
    double falls = 9;     // meters a second, each second
    double comesBack = 0; // percent
    std::vector<LookPart> parts;
};
struct Flying {
    std::string shooter, ammo;
    double damage = 0, falls = 0, left = furthest;
    ObjectId object = 0;
    Vec3 at, speed;
};
struct Lying {
    std::string ammo;
    ObjectId object = 0;
    double left = liesFor;
};

class ShootingModule final : public Module, public Shooting, public GamePart, public Archer {
public:
    ModuleInfo info() const override {
        return {"AI_accursed-shooting", {0, 1}, {{"shooting", {1, 0}}},
                {{"platform", {1, 0}}, {"world", {1, 0}}, {"physics", {1, 5}}, {"rendering", {1, 7}}, {"input", {1, 0}}, {"commands", {1, 0}}, {"game parts", {1, 0}}, {"interface", {1, 4}}, {"gameplay", {1, 7}}, {"equipment", {1, 2}}, {"assembly", {1, 0}}, {"assets", {1, 0}}}};
    }

    void start(Kernel& kernel) override {
        platform_ = &kernel.get<Platform>();
        world_ = &kernel.get<World>();
        physics_ = &kernel.get<Physics>();
        rendering_ = &kernel.get<Rendering>();
        input_ = &kernel.get<Input>();
        commands_ = &kernel.get<Commands>();
        interface_ = &kernel.get<Interface>();
        gameplay_ = &kernel.get<Gameplay>();
        equipment_ = &kernel.get<Equipment>();
        assembly_ = &kernel.get<Assembly>();
        assets_ = &kernel.get<Assets>();
        parts_ = &kernel.get<GameParts>();
        parts_->add(*this);
        equipment_->useArcher(this);
        kernel.provide<Shooting>(*this);
    }
    void stop() noexcept override {
        equipment_->useArcher(nullptr);
        parts_->remove(*this);
        project_ = nullptr;
        shooters_.clear();
        ammo_.clear();
        flying_.clear();
        lying_.clear();
    }

    // ---- The contract ----

    std::string ammoFor(const std::string& item) const override {
        const auto kind = shooters_.find(itemBase(item));
        if (kind == shooters_.end()) return "";
        const auto fits = [&](const std::string& one) { return !one.empty() && std::find(kind->second.ammo.begin(), kind->second.ammo.end(), itemBase(one)) != kind->second.ammo.end() && gameplay_->count(one) > 0; };
        for (const auto& place : equipment_->places()) {
            if (const std::string one = equipment_->worn(place); fits(one)) return one;
        }
        for (const auto& base : kind->second.ammo) {
            for (const auto& one : gameplay_->carriedOf(base)) {
                if (fits(one)) return one;
            }
        }
        return "";
    }
    std::size_t flying() const override { return flying_.size(); }
    std::size_t lying() const override { return lying_.size(); }

    // ---- For the hands of the player ----

    bool shoots(const std::string& item) const override { return shooters_.contains(itemBase(item)); }
    bool shoot(const std::string& item, double damage) override {
        const ShooterKind kind = shooters_.at(itemBase(item));
        if (!project_ || !here() || flying_.size() >= mostFlying) return false;
        const std::string ammo = ammoFor(item);
        if (ammo.empty()) {
            // Clicking on and on says it once.
            if (const std::string text = interface_->translate("Needs") + ": " + interface_->translate(gameplay_->items().at(kind.ammo.front()).title); interface_->said() != text) interface_->say(text);
            return false;
        }
        const AmmoKind& about = ammo_.at(itemBase(ammo));
        const GearKind* gear = equipment_->gear(ammo);
        const auto [from, way] = aim();
        Flying one{.shooter = item, .ammo = ammo, .damage = damage + about.hits + (gear ? gear->hits : 0), .falls = about.falls, .at = plus(from, times(way, 0.6)), .speed = times(way, kind.speed * (kind.faster.empty() ? 1 : std::max(1 + gameplay_->value(kind.faster) / 100, 0.1)))};
        // Not through a wall that is right in front.
        if (physics_->firstHit(scene_, from, way, 0.6, project_->player())) one.at = from;
        one.object = show(ammo, one.at, way);
        (void)gameplay_->give(ammo, -1);
        flying_.push_back(std::move(one));
        if (!kind.whenShot.empty()) (void)commands_->run(std::string(kind.whenShot), {scene_, project_->player(), 0});
        return true;
    }

    // ---- As a part of the game ----

    std::vector<std::string> sections() const override { return {"shooter", "ammo"}; }
    void load(const GameData& game) override {
        std::map<std::string, ShooterKind> shooters;
        std::map<std::string, AmmoKind> ammo;
        std::vector<Line> lines;
        for (const std::string wanted : {"ammo", "shooter"}) {
            for (const auto& [scene, section] : game.others) {
                if (section.kind != wanted) continue;
                const auto wrong = [&section = section](const std::string& problem) { throw ProjectError(section.file, section.line, problem); };
                Fields fields(section);
                if (!gameplay_->items().contains(section.name)) wrong("There is no [item " + section.name + "]");
                const auto number = [&](const std::string& key, double usual, double least, double most) {
                    const double value = fields.number(key, usual);
                    if (!(value >= least && value <= most)) wrong("'" + key + "' should be from " + textOf(least) + " to " + textOf(most));
                    return value;
                };
                if (wanted == "ammo") {
                    AmmoKind made;
                    made.hits = number("hits", 0, 0, 1e6);
                    made.falls = number("falls", made.falls, 0, 100);
                    made.comesBack = number("comes back", 0, 0, 100);
                    if (const std::string model = fields.text("model", ""); !model.empty()) {
                        try {
                            made.parts = lookOf(*assets_->model(model), {}).parts;
                        } catch (const std::exception& error) {
                            wrong(error.what());
                        }
                    }
                    if (!ammo.emplace(section.name, std::move(made)).second) wrong("There are two of these named '" + section.name + "'");
                } else {
                    if (!equipment_->allGear().contains(section.name)) wrong("There is no [gear " + section.name + "], which says where it is held");
                    ShooterKind made;
                    std::string names = fields.text("ammo", "");
                    while (!names.empty()) {
                        const auto comma = names.find(',');
                        const std::string one = trimmed(names.substr(0, comma));
                        if (!ammo.contains(one)) wrong("There is no [ammo " + one + "]");
                        made.ammo.push_back(one);
                        names = comma == std::string::npos ? "" : names.substr(comma + 1);
                    }
                    if (made.ammo.empty()) wrong("Say what it shoots, such as: ammo = arrow");
                    made.speed = number("speed", made.speed, 1, 200);
                    made.faster = fields.text("faster", "");
                    if (!made.faster.empty() && !gameplay_->values().contains(made.faster)) wrong("There is no [value " + made.faster + "]");
                    made.whenShot = fields.text("when shot", "");
                    if (!made.whenShot.empty()) lines.push_back({made.whenShot, section.file, section.line});
                    if (!shooters.emplace(section.name, std::move(made)).second) wrong("There are two of these named '" + section.name + "'");
                }
                fields.finish();
            }
        }
        shooters_ = std::move(shooters);
        ammo_ = std::move(ammo);
        lines_ = std::move(lines);
    }
    void check(const GameData&) override {
        for (const auto& [text, file, line] : lines_) {
            try {
                commands_->check(text);
            } catch (const std::exception& error) {
                throw ProjectError(file, line, error.what());
            }
        }
    }
    void enter(Project& project, const RunningScene&) override {
        project_ = &project;
        scene_ = project.currentScene();
    }
    void leave() override {
        if (Scene* now = world_->findScene(scene_)) {
            for (const auto& one : flying_) remove(*now, one.object);
            for (const auto& one : lying_) remove(*now, one.object);
        }
        flying_.clear();
        lying_.clear();
        project_ = nullptr;
    }
    void tick(double seconds) override {
        if (!here()) return;
        fly(seconds);
        if (here()) pickUp(seconds);
    }

private:
    struct Line {
        std::string text, file;
        int line = 0;
    };

    [[nodiscard]] Scene& scene() const { return *world_->findScene(scene_); }
    [[nodiscard]] bool here() const { return project_ && project_->currentScene() == scene_ && world_->findScene(scene_) && scene().has(project_->player()); }
    [[nodiscard]] bool flat() const { return scene().environment().space->limit(Vec3{0, 0, 1}).z == 0; }
    static void remove(Scene& scene, ObjectId object) {
        if (scene.has(object)) scene.remove(object);
    }

    // From the chest of the player to what is pointed at, a little higher when that is far away.
    [[nodiscard]] std::pair<Vec3, Vec3> aim() const {
        const ObjectId player = project_->player();
        const auto pointer = input_->pointer();
        const WindowSize window = platform_->windowSize();
        const Sight sight = pointer ? rendering_->sightAt(pointer->x, pointer->y) : rendering_->sightAt(window.width / 2.0, window.height / 2.0);
        Vec3 from = scene().placement(player).position, to;
        from.y += physics_->body(scene_, player).size.y * 0.25;
        if (flat()) to = {sight.from.x, sight.from.y, from.z};
        else {
            // Not what is between the camera and the player.
            const Vec3 start = plus(sight.from, times(sight.direction, std::max(geometry::dot(minus(from, sight.from), sight.direction), 0.0)));
            const auto hit = physics_->firstHit(scene_, start, sight.direction, furthestAim, player);
            to = hit ? hit->position : plus(start, times(sight.direction, furthestAim));
        }
        const Vec3 way = minus(to, from);
        return {from, lengthOf(way) > 0.01 ? geometry::unit(way) : Vec3{0, 1, 0}};
    }

    [[nodiscard]] ObjectId show(const std::string& ammo, const Vec3& at, const Vec3& way) {
        const ObjectId object = scene().add({at, turned(way)});
        Look look{.size = {}};
        look.parts = assembly_->look(ammo);
        if (look.parts.empty()) look.parts = ammo_.at(itemBase(ammo)).parts;
        if (look.parts.empty()) look.parts.push_back({.size = {0.04, 0.6, 0.04}, .color = {0.6f, 0.45f, 0.3f}});
        rendering_->setLook(scene_, object, look);
        return object;
    }
    // Models of ammunition stand on their end, with the point up.
    [[nodiscard]] static Turn turned(const Vec3& way) {
        const Vec3 y = way, side = std::abs(y.z) > 0.99 ? Vec3{1, 0, 0} : Vec3{0, 0, 1}, x = geometry::unit(geometry::cross(y, side));
        return geometry::turnOf({x, y, geometry::cross(x, y)});
    }

    void fly(double seconds) {
        std::vector<Flying> now = std::exchange(flying_, {}), still;
        for (auto& one : now) {
            if (!here()) break; // leave() did not know of these, but the scene is gone
            one.speed.y -= one.falls * seconds;
            const double fast = lengthOf(one.speed), step = fast * seconds;
            const Vec3 way = fast > 0.01 ? times(one.speed, 1 / fast) : Vec3{0, -1, 0};
            const auto [creature, wall, gone] = next(one.at, way, step);
            one.at = plus(one.at, times(way, gone));
            one.left -= gone;
            if (creature != 0) {
                remove(scene(), one.object);
                const Vec3 place = scene().placement(creature).position;
                const double half = physics_->body(scene_, creature).size.y / 2;
                equipment_->strikeWith(one.shooter, one.ammo, one.damage, [&] { (void)project_->strike(creature, way); });
                if (here()) fall(one.ammo, minus(place, {0, half, 0}), {0, -1, 0});
                continue;
            }
            if (wall || one.left <= 0) {
                remove(scene(), one.object);
                if (wall) fall(one.ammo, minus(one.at, times(way, 0.25)), way);
                continue;
            }
            scene().place(one.object, {one.at, turned(way)});
            still.push_back(std::move(one));
        }
        still.insert(still.end(), std::make_move_iterator(flying_.begin()), std::make_move_iterator(flying_.end()));
        flying_ = std::move(still);
    }
    // What is in the way for so many meters: a creature that can be hit, or a wall. And how far away that is.
    struct Found {
        ObjectId creature = 0;
        bool wall = false;
        double gone = 0;
    };
    [[nodiscard]] Found next(const Vec3& from, const Vec3& way, double step) const {
        const Vec3 half{thick, thick, flat() ? 0.5 : thick};
        double gone = 0;
        for (int i = 0; i < 12; ++i) {
            const Vec3 at = plus(from, times(way, gone));
            for (const ObjectId id : physics_->bodiesIn(scene_, minus(at, half), plus(at, half))) {
                if (id != project_->player() && project_->canStrike(id)) return {id, false, gone};
            }
            const auto hit = physics_->firstHit(scene_, at, way, step - gone, project_->player());
            if (!hit) return {0, false, step};
            gone += hit->distance;
            if (hit->object != 0 && project_->canStrike(hit->object)) return {hit->object, false, gone};
            // A friend who walks there is not in the way.
            if (hit->object == 0 || physics_->body(scene_, hit->object).kind != BodyKind::moving) return {0, true, gone};
            gone += 0.2;
            if (gone >= step) return {0, false, step};
        }
        return {0, false, step};
    }

    void fall(const std::string& ammo, const Vec3& at, const Vec3& way) {
        if (std::uniform_real_distribution<double>(0, 100)(random_) >= ammo_.at(itemBase(ammo)).comesBack) return;
        if (lying_.size() >= mostLying) {
            remove(scene(), lying_.front().object);
            lying_.erase(lying_.begin());
        }
        lying_.push_back({ammo, show(ammo, at, way)});
    }
    void pickUp(double seconds) {
        const Vec3 player = scene().placement(project_->player()).position;
        std::erase_if(lying_, [&](Lying& one) {
            one.left -= seconds;
            if (!scene().has(one.object)) return true;
            const bool taken = one.left < liesFor - 0.5 && lengthOf(minus(scene().placement(one.object).position, player)) <= pickedUpFrom && gameplay_->give(one.ammo, 1) > 0;
            if (taken || one.left <= 0) remove(scene(), one.object);
            return taken || one.left <= 0;
        });
    }

    std::map<std::string, ShooterKind> shooters_;
    std::map<std::string, AmmoKind> ammo_;
    std::vector<Line> lines_;
    std::vector<Flying> flying_;
    std::vector<Lying> lying_;
    std::mt19937 random_{std::random_device{}()};
    std::string scene_;
    Platform* platform_ = nullptr;
    World* world_ = nullptr;
    Physics* physics_ = nullptr;
    Rendering* rendering_ = nullptr;
    Input* input_ = nullptr;
    Commands* commands_ = nullptr;
    Interface* interface_ = nullptr;
    Gameplay* gameplay_ = nullptr;
    Equipment* equipment_ = nullptr;
    Assembly* assembly_ = nullptr;
    Assets* assets_ = nullptr;
    GameParts* parts_ = nullptr;
    Project* project_ = nullptr;
};

} // namespace

std::unique_ptr<Module> makeShooting() { return std::make_unique<ShootingModule>(); }

} // namespace accursed
