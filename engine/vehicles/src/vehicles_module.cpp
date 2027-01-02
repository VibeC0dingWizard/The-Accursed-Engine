// Made by AI
#include "accursed/vehicles/vehicles.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <map>
#include <numbers>
#include <memory>
#include <optional>
#include <random>
#include <set>
#include <sstream>
#include <utility>
#include <vector>

#include "accursed/blocks/blocks.hpp"
#include "accursed/commands/commands.hpp"
#include "accursed/creatures/creatures.hpp"
#include "accursed/gameplay/gameplay.hpp"
#include "accursed/input/input.hpp"
#include "accursed/kernel/kernel.hpp"
#include "accursed/network/network.hpp"
#include "accursed/physics/physics.hpp"
#include "accursed/processing/processing.hpp"
#include "accursed/project/project.hpp"
#include "accursed/rendering/rendering.hpp"
#include "accursed/rotation/rotation.hpp"
#include "accursed/rigging/rigging.hpp"
#include "accursed/world/geometry.hpp"
#include "accursed/world/world_module.hpp"
#include "ship.hpp"

namespace accursed {

namespace {

// ---- Numbers worth changing ----
constexpr double reach = 7;              // meters to a vehicle that somebody gets on
constexpr double backwards = 0.35;       // of the full speed
constexpr double brakes = 2.5;           // times as quick as it gets faster
constexpr double offItsPlace = 0.25;     // of the full speed, for a boat on land or a car in water
constexpr double liftsFrom = 0.35, liftsAll = 0.6; // of the full speed, where a plane starts to fly, and where it flies well
constexpr double sinks = 14;             // meters each second that a plane without any speed falls
constexpr double throttle = 0.7;         // of the full power each second, for a plane
constexpr double tilts = 14, tiltSpeed = 5; // degrees in a curve, and how quickly
constexpr double bobs = 6;               // how quickly a boat comes up to the surface
constexpr double tellsEvery = 0.1;       // seconds
constexpr double bucks = 3;              // seconds on a wild animal before it decides
constexpr double hits = 1.5;             // meters each second slower than wanted, when something is in the way
constexpr double shipBody = 0.2;         // meters. What a ship runs into is looked up block by block instead
constexpr std::size_t mostShipText = 200 * 1024; // bytes
constexpr double deepIn = 0.3;           // of its height that a ship is under water, but at most a meter
constexpr std::size_t shipLine = 600;    // bytes about a ship in one message
constexpr double heavy = 20;             // the push of a ship counts fully when it has far fewer blocks than this
const std::string channel = "vehicles";

enum class Moves { land, water, dives, flies, floats, walks };
const std::map<std::string, Moves> movesNames{{"land", Moves::land}, {"water", Moves::water}, {"under water", Moves::dives}, {"plane", Moves::flies}, {"balloon", Moves::floats}, {"animal", Moves::walks}};

struct Fuel {
    std::string item;
    double seconds = 0;
};
struct VehicleKind {
    std::string object, item; // that it is, and that it becomes when somebody takes it along
    Moves moves = Moves::land;
    double speed = 8, turns = 90, gains = 6, climbs = 4, jump = 9, wide = 0;
    std::vector<Vec3> seats;  // of feet, from the middle of its underside. The front is at -z
    std::vector<Fuel> fuel;
    double wild = 0;          // how often it throws off a rider, from 0 to 1, before it is tame
    std::string faster;       // the value with percent that an animal is faster with this rider
    std::string clip = "sit", whenOn, whenTamed, whenThrown;
    std::string file;
    int line = 0;
};
// The block that a ship is steered from.
struct HelmKind {
    std::string block, object, glue;
    double speed = 30, turns = 45, gains = 4, climbs = 4;
    std::size_t most = 600;
    std::vector<Fuel> fuel;
    std::string whenOn, tooHeavy;
};
constexpr double mostFaster = 3;   // times the speed of an animal, whatever its rider can do
constexpr double turnSteps = 3;    // degrees, so that not every move of the mouse is sent to others
constexpr double turnsToLook = 2; // times as fast as its 'turns' when an animal goes where its rider looks

struct Controls {
    double along = 0, across = 0, rise = 0;
    std::optional<double> toward = {}; // degrees. An animal turns there by itself, where its rider looks and walks
    bool operator==(const Controls&) const = default;
};
struct Vehicle {
    const VehicleKind* kind = nullptr;
    ObjectId id = 0;
    double heading = 0, up = 0, lean = 0; // degrees
    double speed = 0, power = 0, fuel = 0; // fuel in seconds
    bool tame = false;
    double bucking = 0;                   // seconds on a wild one
    std::vector<int> riders;              // numbers of players, or -1. The first one steers
    Controls controls;
    double low = 0;                       // meters from the object down to its underside
    std::shared_ptr<const VehicleKind> own; // of a ship, because every one is different
    ships::Ship ship;
    std::vector<BlockPlace> outside;
};

class VehiclesModule final : public Module, public Vehicles, public GamePart {
public:
    ModuleInfo info() const override {
        return {"AI_accursed-vehicles", {0, 1}, {{"vehicles", {1, 0}}},
                {{"world", {1, 0}}, {"physics", {1, 4}}, {"processing", {1, 3}}, {"rendering", {1, 7}}, {"rigging", {1, 0}}, {"rotation", {1, 0}}, {"blocks", {1, 4}}, {"input", {1, 0}}, {"network", {1, 3}}, {"creatures", {1, 1}}, {"gameplay", {1, 4}}, {"commands", {1, 1}}, {"game parts", {1, 2}}}};
    }

    void start(Kernel& kernel) override {
        world_ = &kernel.get<World>();
        physics_ = &kernel.get<Physics>();
        processing_ = &kernel.get<Processing>();
        rendering_ = &kernel.get<Rendering>();
        rigging_ = &kernel.get<Rigging>();
        rotation_ = &kernel.get<Rotation>();
        blocks_ = &kernel.get<Blocks>();
        input_ = &kernel.get<Input>();
        network_ = &kernel.get<Network>();
        creatures_ = &kernel.get<Creatures>();
        gameplay_ = &kernel.get<Gameplay>();
        commands_ = &kernel.get<Commands>();
        parts_ = &kernel.get<GameParts>();
        parts_->add(*this);
        // Answered in the next frame, because what happens while a message comes in is not told to others.
        heard_ = kernel.messages().subscribe<ChannelHeard>([this](const ChannelHeard& message) {
            if (message.channel == channel && project_) letters_.push_back(message);
        });
        const auto nothing = [](const std::string& rest) {
            if (!rest.empty()) throw CommandError("'" + rest + "' does not belong here");
        };
        commands_->add({"ride", "ride: gets on the vehicle or animal that is used, and off again", [this](const std::string&, const Doer& doer) {
            const std::string name = nameOf(doer.object);
            if (!vehicles_.contains(name)) throw CommandError("This is no [vehicle]");
            (void)ride(name);
        }, nothing});
        commands_->add({"get off", "get off: leaves the vehicle or animal that the player rides", [this](const std::string&, const Doer&) { getOff(); }, nothing});
        commands_->add({"pack up", "pack up: takes along the vehicle that is used or hit, when nobody is in it", [this](const std::string&, const Doer& doer) { packUp(nameOf(doer.object)); }, nothing});
        commands_->add({"launch", "launch <vehicle>: puts it where the player points, for one of its item", [this](const std::string& rest, const Doer&) { launch(rest); }, [this](const std::string& rest) {
            if (std::none_of(kinds_.begin(), kinds_.end(), [&](const auto& one) { return one.object == rest; })) throw CommandError("There is no [vehicle " + rest + "]");
        }});
        commands_->add({"cast off", "cast off: makes everything that is joined to the helm that is used one ship, and steers it", [this](const std::string&, const Doer& doer) {
            if (!doer.at || !grid()) throw CommandError("This belongs to a block, in its 'when used'");
            const BlockPlace at = blockAt(*doer.at);
            if (guest()) tellHost("sail " + std::to_string(at.x) + " " + std::to_string(at.y) + " " + std::to_string(at.z));
            else castOff(at, network_->number());
        }, nothing});
        commands_->addReader([this](const std::string& name, const Doer&) -> std::optional<std::string> {
            if (name == "ship blocks" || name == "ship lift" || name == "ship wings") return textOf(std::round(tried_[name == "ship blocks" ? 0 : name == "ship lift" ? 1 : 2]));
            if ((kinds_.empty() && helms_.empty()) || !name.starts_with("rid")) return std::nullopt;
            const auto found = vehicles_.find(own_);
            const Vehicle* on = found == vehicles_.end() ? nullptr : &found->second;
            if (name == "riding") return on ? on->kind->object : "None";
            if (name == "ride speed") return std::to_string(on ? std::lround(std::abs(on->speed) * 3.6) : 0);
            if (name == "ride fuel") return on && !on->kind->fuel.empty() ? std::to_string(std::lround(std::ceil(on->fuel))) : "None";
            return std::nullopt;
        });
        kernel.provide<Vehicles>(*this);
    }
    void stop() noexcept override {
        parts_->remove(*this);
        heard_.reset();
        forget();
        project_ = nullptr;
        kinds_.clear();
        helms_.clear();
    }

    // ---- The contract ----

    std::string riding() const override { return own_; }
    bool ride(const std::string& name) override {
        if (own_ == name) {
            getOff();
            return true;
        }
        const auto found = vehicles_.find(name);
        if (found == vehicles_.end() || !project_ || project_->player() == 0) return false;
        if (guest()) {
            tellHost("on " + network_->nameThere(name));
            return true;
        }
        return board(name, network_->number());
    }
    void getOff() override {
        if (own_.empty()) return;
        if (guest()) tellHost("off");
        else stepOff(network_->number());
    }

    // ---- As a part of the game ----

    std::vector<std::string> sections() const override { return {"vehicle", "helm", "ship"}; }

    void load(const GameData& game) override {
        std::vector<VehicleKind> kinds;
        for (const auto& [scene, section] : game.others) {
            if (section.kind != "vehicle") continue;
            const auto wrong = [&section = section](const std::string& what) { throw ProjectError(section.file, section.line, what); };
            const auto hasItem = [&](const std::string& name) {
                return std::any_of(game.others.begin(), game.others.end(), [&](const OtherSection& one) { return one.section.kind == "item" && one.section.name == name; });
            };
            VehicleKind made{.object = section.name, .file = section.file, .line = section.line};
            if (made.object.empty()) wrong("This needs the name of an object, such as [vehicle boat]");
            if (std::any_of(kinds.begin(), kinds.end(), [&](const auto& one) { return one.object == made.object; })) wrong("There is already a [vehicle " + made.object + "]");
            const ObjectData* object = nullptr;
            for (const auto& [name, data] : game.scenes) {
                for (const auto& one : data.objects) {
                    if (one.name == made.object) object = &one;
                }
            }
            if (!object) wrong("There is no [object " + made.object + "]");
            if (object->player || !object->body || object->body->kind != BodyKind::moving) wrong("[object " + made.object + "] needs 'body = moving'");
            Fields fields(section);
            const auto within = [&](const std::string& key, double usual, double low, double high) {
                const double number = fields.number(key, usual);
                if (!(number >= low && number <= high)) wrong("'" + key + "' should be from " + textOf(low) + " to " + textOf(high));
                return number;
            };
            const auto moves = movesNames.find(fields.text("moves", "land"));
            if (moves == movesNames.end()) wrong("'moves' should be land, water, under water, plane, balloon or animal");
            made.moves = moves->second;
            if ((made.moves == Moves::walks) != object->npc) wrong(object->npc ? "An object with 'controls = npc' needs 'moves = animal'" : "An animal needs 'controls = npc' in its [object]");
            made.item = fields.text("item", "");
            if (!made.item.empty() && !hasItem(made.item)) wrong("There is no [item " + made.item + "]");
            made.speed = within("speed", made.speed, 0.5, 60);
            made.turns = within("turns", made.turns, 5, 720);
            made.gains = within("gains", made.gains, 0.2, 100);
            made.climbs = within("climbs", made.climbs, 0, 40);
            made.jump = within("jump", made.jump, 0, 30);
            made.wide = within("wide", 0, 0, 10);
            made.wild = within("throws off", 0, 0, 0.95);
            made.faster = fields.text("faster", "");
            if (!made.faster.empty() && made.moves != Moves::walks) wrong("'faster' is for animals");
            if (!made.faster.empty() && !gameplay_->values().contains(made.faster)) wrong("There is no [value " + made.faster + "]");
            made.clip = fields.text("rider", made.moves == Moves::walks ? "ride" : "sit");
            made.whenOn = fields.text("when on", "");
            made.whenTamed = fields.text("when tamed", "");
            made.whenThrown = fields.text("when thrown", "");
            std::istringstream seats(fields.text("seats", "0, 0, 0"));
            for (std::string one; std::getline(seats, one, '|');) {
                const Section seat{.file = section.file, .line = section.line, .settings = {{"seats", trimmed(one), section.file, section.line}}};
                made.seats.push_back(Fields(seat).vector("seats", {}));
            }
            if (made.seats.empty() || made.seats.size() > 16) wrong("'seats' should be 1 to 16 places, such as: seats = 0, 0.3, -0.4 | 0, 0.3, 0.6");
            std::istringstream fuels(fields.text("fuel", ""));
            for (std::string one; std::getline(fuels, one, ',');) {
                const auto [seconds, item] = firstWord(trimmed(one));
                const auto many = numberIn(seconds);
                if (!many || *many <= 0 || !hasItem(item)) wrong("'fuel' should be seconds and items, such as: fuel = 60 coal, 240 oil");
                made.fuel.push_back({item, *many});
            }
            fields.finish();
            for (const auto* line : {&made.whenOn, &made.whenTamed, &made.whenThrown}) {
                try {
                    if (!line->empty()) commands_->check(*line);
                } catch (const CommandError& error) {
                    wrong(error.what());
                }
            }
            kinds.push_back(std::move(made));
        }
        forget();
        loadShips(game);
        kinds_ = std::move(kinds);
    }

    void enter(Project& project, const RunningScene& scene) override {
        project_ = &project;
        forget();
        scene_ = scene.name;
        findAll();
    }
    void leave() override {
        forget();
        scene_.clear();
    }

    void save(SaveData& to) const override {
        for (const auto& [name, one] : vehicles_) {
            if (one.own) {
                const Vec3 at = scene().placement(one.id).position;
                to["ships"][name] = textOf(at.x) + " " + textOf(at.y) + " " + textOf(at.z) + " " + textOf(one.heading) + ";" + ships::cargoOf(one.ship) + ";" + ships::textOfShip(*grid(), one.ship);
                continue;
            }
            if (one.fuel > 0 || one.tame || one.kind->moves == Moves::walks) to["vehicles"][name] = textOf(one.fuel) + " " + (one.tame ? "tame" : "wild") + " " + textOf(one.heading);
        }
    }
    void restore(const SaveData& from) override {
        letGo();
        vehicles_.clear();
        findAll();
        // A ship that was on its way is put down where it was, as blocks.
        if (const auto all = from.find("ships"); all != from.end() && grid() && !guest()) {
            for (const auto& [name, text] : all->second) {
                const auto line = text.find(';');
                std::istringstream words(text.substr(0, line));
                std::array<double, 4> numbers{};
                for (double& number : numbers) {
                    std::string word;
                    words >> word;
                    number = numberIn(word).value_or(0);
                }
                const auto next = line == std::string::npos ? line : text.find(';', line + 1);
                if (next == std::string::npos) continue;
                ships::Ship ship = ships::shipOf(*grid(), text.substr(next + 1));
                ships::load(ship, text.substr(line + 1, next - line - 1));
                (void)putDown(ship, {numbers[0], numbers[1], numbers[2]}, numbers[3], 60);
                if (const auto* object = project_->find(name); object && scene().has(object->id)) scene().remove(object->id);
            }
        }
        const auto group = from.find("vehicles");
        if (group == from.end()) return;
        for (const auto& [name, text] : group->second) {
            const auto found = vehicles_.find(name);
            if (found == vehicles_.end()) continue;
            std::istringstream words(text);
            std::string fuel, tame, heading;
            words >> fuel >> tame >> heading;
            found->second.fuel = numberIn(fuel).value_or(0);
            if (found->second.kind->moves == Moves::walks) found->second.heading = numberIn(heading).value_or(0);
            if (tame == "tame") becomeTame(name, found->second);
        }
    }

    void tick(double seconds) override {
        if (!project_ || scene_.empty() || (kinds_.empty() && helms_.empty())) return;
        if (project_->paused()) return;
        if (project_->objects().size() != known_ || (untilLook_ -= seconds) <= 0) {
            untilLook_ = 1;
            findAll();
        }
        std::erase_if(vehicles_, [&](const auto& one) {
            const bool gone = !scene().has(one.second.id);
            if (gone && own_ == one.first) letGo();
            return gone;
        });
        for (const auto& letter : std::exchange(letters_, {})) guest() ? fromHost(letter.text) : fromGuest(letter);
        if (guest()) shipsArrive();
        steer();
        if (!guest()) {
            const auto players = network_->players();
            for (auto& [name, one] : vehicles_) {
                // Somebody who left the game no longer sits there.
                for (int& rider : one.riders) {
                    if (rider >= 0 && rider != network_->number() && std::none_of(players.begin(), players.end(), [&](const auto& player) { return player.number == rider && network_->figure(rider) != 0; })) rider = -1;
                }
                if (std::all_of(one.riders.begin(), one.riders.end(), [](int rider) { return rider < 0; })) one.controls = {};
            }
            for (auto& [name, one] : vehicles_) move(one, seconds);
            // Nobody is on it any more, such as after its captain left the game.
            for (const auto& [name, one] : vehicles_) {
                if (!one.own || std::any_of(one.riders.begin(), one.riders.end(), [](int rider) { return rider >= 0; })) continue;
                (void)dock(name);
                break;
            }
            buck(seconds);
            if (network_->role() == NetworkRole::host && (untilTell_ -= seconds) <= 0) {
                untilTell_ = tellsEvery;
                tellGuests();
            }
        }
        sitDown();
    }

private:
    [[nodiscard]] bool guest() const { return network_->role() == NetworkRole::guest; }
    [[nodiscard]] Scene& scene() const { return *world_->findScene(scene_); }
    void tellHost(const std::string& text) const { network_->send(channel, text); }
    [[nodiscard]] const BlockGrid* grid() const { return blocks_->find(scene_); }

    [[nodiscard]] std::string nameOf(ObjectId id) const {
        if (!project_ || id == 0) return "";
        for (const auto& [name, one] : vehicles_) {
            if (one.id == id) return name;
        }
        return "";
    }

    void forget() {
        letGo();
        vehicles_.clear();
        letters_.clear();
        coming_.clear();
        known_ = 0;
        sent_.clear();
    }
    // Objects come and go while the game runs, such as animals.
    void findAll() {
        if ((kinds_.empty() && helms_.empty()) || !world_->findScene(scene_)) return;
        known_ = project_->objects().size();
        for (const auto& object : project_->objects()) {
            if (vehicles_.contains(object.name) || !scene().has(object.id)) continue;
            const auto kind = std::find_if(kinds_.begin(), kinds_.end(), [&](const auto& one) { return one.object == object.data->name; });
            if (kind == kinds_.end()) continue;
            Vehicle made{.kind = &*kind, .id = object.id, .heading = scene().placement(object.id).turn.y, .riders = std::vector<int>(kind->seats.size(), -1)};
            Body body = physics_->body(scene_, object.id);
            made.low = body.size.y / 2;
            if (kind->wide > 0) body.size.x = body.size.z = kind->wide;
            if (kind->moves != Moves::walks) {
                body.passes = true; // nobody gets stuck under it, and it does not push its own riders
                body.friction = 0;
                if (kind->moves == Moves::land || kind->moves == Moves::flies) body.climbs = std::max(body.climbs, 1.05);
            }
            physics_->setBody(scene_, object.id, body);
            vehicles_[object.name] = std::move(made);
        }
    }

    // ---- Getting on and off ----

    // For the host. False when there is no free seat, or they are too far away.
    bool board(const std::string& name, int who) {
        const auto found = vehicles_.find(name);
        const ObjectId person = who == network_->number() ? project_->player() : network_->figure(who);
        if (found == vehicles_.end() || person == 0 || !scene().has(person)) return false;
        Vehicle& one = found->second;
        const Vec3 way = geometry::minus(scene().placement(person).position, scene().placement(one.id).position);
        if (std::hypot(way.x, way.y, way.z) > reach) return false;
        const auto seat = std::find(one.riders.begin(), one.riders.end(), -1);
        if (seat == one.riders.end()) return false;
        leaveAll(who);
        *seat = who;
        if (seat == one.riders.begin()) {
            one.controls = {};
            one.bucking = 0;
            if (one.kind->moves == Moves::walks) {
                project_->hold(one.id, Project::Held{});
                creatures_->keep(name);
                one.heading = rigging_->facing(scene_, one.id).across;
            }
        }
        untilTell_ = 0;
        if (who == network_->number()) sit(name);
        return true;
    }
    void leaveAll(int who) {
        for (auto& [name, one] : vehicles_) {
            for (int& rider : one.riders) {
                if (rider != who) continue;
                rider = -1;
                untilTell_ = 0;
            }
            if (one.riders.front() < 0) {
                one.controls = {};
                if (one.kind->moves == Moves::walks) project_->hold(one.id, std::nullopt);
            }
        }
        if (who == network_->number()) letGo();
    }

    // ---- Ships ----

    void loadShips(const GameData& game) {
        std::map<std::string, ships::PartKind> shipParts;
        std::vector<HelmKind> helms;
        for (const auto& [scene, section] : game.others) {
            const bool helm = section.kind == "helm";
            if (!helm && section.kind != "ship") continue;
            const auto wrong = [&section = section](const std::string& what) { throw ProjectError(section.file, section.line, what); };
            const auto isBlock = [&](const std::string& name) {
                if (std::none_of(game.scenes.begin(), game.scenes.end(), [&](const auto& one) { return one.second.landscape && one.second.landscape->kinds->find(name); })) wrong("There is no [block " + name + "]");
            };
            Fields fields(section);
            const auto within = [&](const std::string& key, double usual, double low, double high) {
                const double number = fields.number(key, usual);
                if (!(number >= low && number <= high)) wrong("'" + key + "' should be from " + textOf(low) + " to " + textOf(high));
                return number;
            };
            isBlock(section.name);
            if (!helm) {
                shipParts[section.name] = {within("lifts", 0, 0, 1000), within("wings", 0, 0, 1000), within("pushes", 0, 0, 1000), within("turning pushes", 0, 0, 1000)};
                fields.finish();
                continue;
            }
            HelmKind made{.block = section.name, .object = fields.text("object", ""), .glue = fields.text("glue", "")};
            isBlock(made.glue);
            const bool fits = std::any_of(game.scenes.begin(), game.scenes.end(), [&](const auto& one) {
                return std::any_of(one.second.objects.begin(), one.second.objects.end(), [&](const ObjectData& object) { return object.name == made.object && !object.player && !object.npc && object.body && object.body->kind == BodyKind::moving; });
            });
            if (!fits) wrong("This needs an 'object' with 'body = moving' and 'starts = no', which the ship is while it moves");
            made.speed = within("speed", made.speed, 0.5, 60);
            made.turns = within("turns", made.turns, 5, 720);
            made.gains = within("gains", made.gains, 0.2, 100);
            made.climbs = within("climbs", made.climbs, 0, 40);
            made.most = static_cast<std::size_t>(within("most", static_cast<double>(made.most), 2, 3000));
            made.whenOn = fields.text("when on", "");
            made.tooHeavy = fields.text("when too heavy", "");
            std::istringstream fuels(fields.text("fuel", ""));
            for (std::string one; std::getline(fuels, one, ',');) {
                const auto [seconds, item] = firstWord(trimmed(one));
                const auto many = numberIn(seconds);
                if (!many || *many <= 0 || std::none_of(game.others.begin(), game.others.end(), [&item = item](const OtherSection& other) { return other.section.kind == "item" && other.section.name == item; })) wrong("'fuel' should be seconds and items, such as: fuel = 60 coal, 240 oil");
                made.fuel.push_back({item, *many});
            }
            fields.finish();
            for (const auto* line : {&made.whenOn, &made.tooHeavy}) {
                try {
                    if (!line->empty()) commands_->check(*line);
                } catch (const CommandError& error) {
                    wrong(error.what());
                }
            }
            helms.push_back(std::move(made));
        }
        // What is in chests comes along. Fluids cannot be taken out, so stations with those stay where they are.
        stays_.clear();
        for (const auto& [scene, section] : game.others) {
            if (section.kind != "station" || std::none_of(section.settings.begin(), section.settings.end(), [](const auto& one) { return one.key == "holds melted"; })) continue;
            const auto block = std::find_if(section.settings.begin(), section.settings.end(), [](const auto& one) { return one.key == "block"; });
            stays_.insert(block == section.settings.end() ? section.name : block->value);
        }
        helms_ = std::move(helms);
        shipParts_ = std::move(shipParts);
    }

    // For the host.
    void castOff(const BlockPlace& helm, int who) {
        const BlockGrid& all = *grid();
        const BlockId block = all.at(helm);
        const auto kind = std::find_if(helms_.begin(), helms_.end(), [&](const auto& one) { return block != air && one.block == all.kinds().kind(block).name; });
        const ObjectId person = who == network_->number() ? project_->player() : network_->figure(who);
        if (kind == helms_.end() || person == 0 || !scene().has(person)) return;
        const Vec3 way = geometry::minus(scene().placement(person).position, {static_cast<double>(helm.x), static_cast<double>(helm.y), static_cast<double>(helm.z)});
        if (std::hypot(way.x, way.y, way.z) > reach) return;
        std::set<BlockId> stays;
        for (const auto& name : stays_) {
            if (const auto one = all.kinds().find(name)) stays.insert(*one);
        }
        std::set<BlockId> joins;
        if (const auto glue = all.kinds().find(kind->glue)) joins.insert(*glue);
        for (const auto& [name, part] : shipParts_) {
            if (const auto one = all.kinds().find(name)) joins.insert(*one);
        }
        const auto places = ships::partsOf(all, helm, joins, stays, kind->most);

        ships::Ship ship;
        BlockPlace low = helm, high = helm;
        for (const auto& at : places.value_or(std::vector<BlockPlace>{})) {
            const auto part = shipParts_.find(all.kinds().kind(all.at(at)).name);
            if (part != shipParts_.end()) {
                ship.lifts += part->second.lifts;
                ship.wings += part->second.wings;
                ship.pushes += part->second.pushes;
                if (part->second.turning > 0) ship.pushes += part->second.turning * std::abs(rotation_->speedAt(at)) / 64;
            }
            low = {std::min(low.x, at.x), std::min(low.y, at.y), std::min(low.z, at.z)};
            high = {std::max(high.x, at.x), std::max(high.y, at.y), std::max(high.z, at.z)};
        }
        const double blocks = places ? static_cast<double>(places->size()) : static_cast<double>(kind->most) + 1;
        const auto wet = [&] {
            for (int x = low.x - 1; x <= high.x + 1; ++x) {
                for (int z = low.z - 1; z <= high.z + 1; ++z) {
                    const BlockId at = all.at({x, low.y, z});
                    if (at != air && !all.kinds().kind(at).fluid.empty()) return true;
                }
            }
            return false;
        };
        std::optional<Moves> moves;
        if (places && ship.lifts >= blocks) moves = Moves::floats;
        else if (places && ship.pushes > 0 && ship.lifts + ship.wings >= blocks) moves = Moves::flies;
        else if (places && ship.pushes > 0 && wet()) moves = Moves::water;
        tried_ = {blocks, ship.lifts, ship.wings};
        if (!moves) {
            if (who == network_->number()) run(kind->tooHeavy);
            else network_->send(channel, "heavy " + kind->block + ";" + textOf(blocks) + " " + textOf(ship.lifts) + " " + textOf(ship.wings), who);
            return;
        }

        // Its front is where the helm looks.
        const Vec3 front = geometry::apply(rotationOf(all.turnAt(helm)), {0, 0, -1});
        const double heading = std::abs(front.y) > 0.5 ? 0 : std::round(towards(front).across / 90) * 90;
        const BlockPlace middle{(low.x + high.x) / 2, low.y, (low.z + high.z) / 2};
        for (const auto& at : *places) ship.pieces.push_back({ships::around({at.x - middle.x, at.y - middle.y, at.z - middle.z}, -heading), all.at(at), after(all.turnAt(at), blockTurn(Turn{0, -heading, 0}))});
        const auto seatOf = [&](const Vec3& feet) {
            return geometry::apply(geometry::rotation({0, -heading, 0}), {feet.x - middle.x, feet.y - middle.y, feet.z - middle.z});
        };
        // Everybody who stands on it comes along, and stays where they are.
        const std::set<BlockPlace> own(places->begin(), places->end());
        const auto standsOnIt = [&](const Vec3& feet) {
            for (const double x : {-0.25, 0.25}) {
                for (const double z : {-0.25, 0.25}) {
                    if (own.contains(blockAt({feet.x + x, feet.y - 0.3, feet.z + z}))) return true;
                }
            }
            return false;
        };
        const auto feetOf = [&](ObjectId id) {
            Vec3 feet = scene().placement(id).position;
            const Vec3 size = physics_->hasBody(scene_, id) ? physics_->body(scene_, id).size : Vec3{0.5, 2, 0.5};
            feet.y -= size.y / 2;
            return feet;
        };
        std::vector<std::pair<int, Vec3>> people;
        Vec3 captain = feetOf(person);
        if (!standsOnIt(captain)) {
            // Behind the helm, or on top of it.
            const BlockPlace behind{helm.x - static_cast<int>(std::lround(front.x)), helm.y, helm.z - static_cast<int>(std::lround(front.z))};
            const bool room = std::abs(front.y) < 0.5 && ships::isFree(all, behind) && ships::isFree(all, {behind.x, behind.y + 1, behind.z});
            captain = room ? Vec3{static_cast<double>(behind.x), static_cast<double>(behind.y), static_cast<double>(behind.z)} : Vec3{static_cast<double>(helm.x), helm.y + 1.0, static_cast<double>(helm.z)};
        }
        people.emplace_back(who, seatOf(captain));
        const auto others = network_->players();
        for (const auto& player : others) {
            const ObjectId id = player.number == network_->number() ? project_->player() : network_->figure(player.number);
            if (player.number == who || id == 0 || !scene().has(id)) continue;
            if (const Vec3 feet = feetOf(id); standsOnIt(feet)) people.emplace_back(player.number, seatOf(feet));
        }

        const Vec3 at{static_cast<double>(middle.x), middle.y + 0.5, static_cast<double>(middle.z)};
        const ObjectId id = project_->make(kind->object, &at);
        std::string name;
        for (const auto& object : project_->objects()) {
            if (object.id == id) name = object.name;
        }
        for (std::size_t i = 0; i < places->size(); ++i) {
            ship.pieces[i].kept = processing_->state((*places)[i]).kept;
            ship.pieces[i].inside = processing_->emptied((*places)[i]);
        }
        for (auto piece = places->rbegin(); piece != places->rend(); ++piece) blocks_->setBlock(scene_, *piece, air);
        VehicleKind made{.object = kind->object, .moves = *moves, .speed = std::clamp(ship.pushes * heavy / (blocks + heavy), 0.01, kind->speed), .turns = kind->turns, .gains = kind->gains, .climbs = kind->climbs, .fuel = kind->fuel, .clip = "stand", .whenOn = kind->whenOn};
        for (const auto& [number, seat] : people) made.seats.push_back(seat);
        becomeShip(name, id, std::move(ship), std::move(made), heading);
        for (std::size_t i = 0; i < people.size(); ++i) {
            leaveAll(people[i].first);
            vehicles_.at(name).riders[i] = people[i].first;
        }
        untilTell_ = 0;
        if (std::any_of(people.begin(), people.end(), [&](const auto& one) { return one.first == network_->number(); })) sit(name);
    }

    void becomeShip(const std::string& name, ObjectId id, ships::Ship ship, VehicleKind kind, double heading) {
        Vehicle made{.id = id, .heading = heading, .riders = std::vector<int>(kind.seats.size(), -1), .low = 0.5};
        made.own = std::make_shared<const VehicleKind>(std::move(kind));
        made.kind = made.own.get();
        made.outside = ships::outsideOf(ship);
        auto [look, lights] = ships::lookOf(*grid(), ship);
        made.ship = std::move(ship);
        rendering_->setLook(scene_, id, std::move(look));
        rendering_->setLights(scene_, id, std::move(lights));
        Body body = physics_->body(scene_, id);
        body.size = {shipBody, shipBody, shipBody};
        body.passes = true;
        body.friction = body.gravity = 0;
        physics_->setBody(scene_, id, body);
        show(made);
        vehicles_[name] = std::move(made);
    }

    // As blocks again, up to so many meters higher when there is no room. The place and the heading they got.
    std::optional<std::pair<Vec3, double>> putDown(const ships::Ship& ship, const Vec3& from, double heading, int higher) {
        const double quarter = std::round(heading / 90) * 90;
        BlockPlace at{static_cast<int>(std::lround(from.x)), static_cast<int>(std::lround(from.y - 0.5)), static_cast<int>(std::lround(from.z))};
        std::vector<BlockPlace> places;
        for (const auto& piece : ship.pieces) places.push_back(ships::around(piece.at, quarter));
        for (int up = 0; up <= higher; ++up, ++at.y) {
            if (!std::all_of(places.begin(), places.end(), [&](const BlockPlace& place) { return ships::isFree(*grid(), ships::sum(at, place)); })) continue;
            for (std::size_t i = 0; i < places.size(); ++i) blocks_->setBlock(scene_, ships::sum(at, places[i]), ship.pieces[i].block, after(ship.pieces[i].turn, blockTurn(Turn{0, quarter, 0})));
            for (std::size_t i = 0; i < places.size(); ++i) {
                const auto& piece = ship.pieces[i];
                const BlockPlace there = ships::sum(at, places[i]);
                for (const auto& [item, count] : piece.inside) {
                    if (const int left = count - processing_->put(there, item, count); left > 0) (void)gameplay_->give(item, left);
                }
                if (!piece.kept.empty()) (void)processing_->keep(there, piece.kept);
            }
            for (const auto& place : ships::hullOf(ship)) {
                const BlockPlace there = ships::sum(at, ships::around(place, quarter));
                if (const BlockId block = grid()->at(there); block != air && !grid()->kinds().kind(block).fluid.empty()) blocks_->setBlock(scene_, there, air);
            }
            return std::pair{Vec3{static_cast<double>(at.x), at.y + 0.5, static_cast<double>(at.z)}, quarter};
        }
        return std::nullopt;
    }
    // False when there is no room for it here. Then everybody stays on it.
    bool dock(const std::string& name) {
        Vehicle& one = vehicles_.at(name);
        const auto place = putDown(one.ship, scene().placement(one.id).position, one.heading, 3);
        if (!place) return false;
        const auto& [at, heading] = *place;
        network_->role() == NetworkRole::host ? network_->send(channel, "docked " + name + ";" + textOf(at.x) + " " + textOf(at.y) + " " + textOf(at.z) + " " + textOf(heading)) : void();
        const ObjectId id = one.id;
        settle(name, at, heading);
        vehicles_.erase(name);
        sent_.erase(name);
        if (scene().has(id)) scene().remove(id);
        return true;
    }
    // Whoever is on it stands on its blocks now.
    void settle(const std::string& name, const Vec3& at, double heading) {
        Vehicle& one = vehicles_.at(name);
        Placement placement = scene().placement(one.id);
        placement.position = at;
        scene().place(one.id, placement);
        one.heading = heading;
        one.up = one.lean = one.speed = 0;
        physics_->setVelocity(scene_, one.id, {});
        show(one);
        if (own_ != name) return;
        sitDown();
        letGo();
    }
    // The one who steers a ship makes it stop. Others only leave their place.
    void stepOff(int who) {
        for (const auto& [name, one] : vehicles_) {
            if (one.own && one.riders.front() == who) {
                (void)dock(name);
                return;
            }
        }
        leaveAll(who);
    }

    // For the player of this computer.
    void sit(const std::string& name) {
        if (own_ == name) return;
        letGo();
        own_ = name;
        const Vehicle& one = vehicles_.at(name);
        const ObjectId me = project_->player();
        before_ = physics_->body(scene_, me);
        Body body = before_;
        body.passes = true;
        body.gravity = 0;
        physics_->setBody(scene_, me, body);
        project_->hold(me, Project::Held{one.kind->clip, [this] { getOff(); }});
        lastHeading_ = one.heading;
        // From behind, so that left is left.
        if (one.kind->moves != Moves::walks && project_->cameraTurns()) project_->turnCamera(std::remainder(one.heading - lookHeading(), 360), 0);
        said_ = {};
        saidAgain_ = 0;
        run(one.kind->whenOn);
    }
    void letGo() {
        if (own_.empty()) return;
        const auto found = vehicles_.find(own_);
        own_.clear();
        const ObjectId me = project_ ? project_->player() : 0;
        Scene* now = world_->findScene(scene_);
        if (!now || me == 0 || !now->has(me) || !physics_->hasBody(scene_, me)) return;
        project_->hold(me, std::nullopt);
        Body body = physics_->body(scene_, me);
        body.passes = before_.passes;
        body.gravity = before_.gravity;
        body.velocity = {};
        physics_->setBody(scene_, me, body);
        if (found == vehicles_.end() || !now->has(found->second.id)) return;
        if (found->second.own) {
            // Where they are on it, or on top of what is there.
            Placement placement = now->placement(me);
            for (double rise = 0.02; rise < 6; rise += 0.25) {
                const Vec3 at = geometry::plus(placement.position, {0, rise, 0});
                if (!isFree(at, body.size)) continue;
                placement.position = at;
                now->place(me, placement);
                return;
            }
            return;
        }
        // Next to it, where there is room: at its sides first, then behind and in front, and on top of it.
        const Vehicle& one = found->second;
        const Vec3 middle = now->placement(one.id).position, size = physics_->body(scene_, one.id).size;
        const double low = middle.y - size.y / 2, away = size.x / 2 + body.size.x / 2 + 0.3;
        for (const double rise : {0.05, 1.05, size.y + 0.1}) {
            for (const double turn : {90.0, -90.0, 180.0, 0.0}) {
                const Vec3 way = ahead(one.heading + turn);
                const Vec3 at{middle.x + way.x * away, low + rise + body.size.y / 2, middle.z + way.z * away};
                if (!isFree(at, body.size)) continue;
                Placement placement = now->placement(me);
                placement.position = at;
                now->place(me, placement);
                return;
            }
        }
    }
    [[nodiscard]] bool isFree(const Vec3& at, const Vec3& size) const {
        const Vec3 half{size.x / 2 - 0.02, size.y / 2 - 0.02, size.z / 2 - 0.02};
        return !physics_->solidIn(scene_, geometry::minus(at, half), geometry::plus(at, half));
    }
    // Which way the camera looks, as a heading. Those of the camera begin at the other side.
    [[nodiscard]] double lookHeading() const {
        const auto orbit = rendering_->orbit();
        return orbit ? orbit->across + 180 : 0;
    }
    static Vec3 ahead(double heading) {
        const double a = heading * std::numbers::pi / 180;
        return {-std::sin(a), 0, -std::cos(a)};
    }
    void run(const std::string& line) const {
        if (!line.empty()) (void)commands_->run(line, {scene_, project_->player(), 0});
    }

    // Every frame, because it moves.
    void sitDown() {
        const auto found = vehicles_.find(own_);
        if (found == vehicles_.end()) return;
        const Vehicle& one = found->second;
        const auto rider = std::find(one.riders.begin(), one.riders.end(), network_->number());
        const ObjectId me = project_->player();
        if (rider == one.riders.end() || !scene().has(me)) return letGo();
        const Placement& vehicle = scene().placement(one.id);
        Vec3 seat = one.kind->seats[static_cast<std::size_t>(rider - one.riders.begin())];
        seat.y -= one.low;
        const bool animal = one.kind->moves == Moves::walks;
        const Vec3 from = geometry::apply(geometry::rotation(animal ? Turn{0, one.heading, 0} : vehicle.turn), seat);
        Placement at = scene().placement(me);
        at.position = geometry::plus(vehicle.position, from);
        at.position.y += physics_->body(scene_, me).size.y / 2;
        scene().place(me, at);
        physics_->setVelocity(scene_, me, physics_->body(scene_, one.id).velocity);
        if (rigging_->rig(scene_, me)) rigging_->turnTo(scene_, me, {.across = one.heading, .up = 0});
        // The camera turns along, but an animal goes where the camera looks.
        double turn = std::remainder(one.heading - lastHeading_, 360);
        lastHeading_ = one.heading;
        if (std::abs(turn) > 1e-9 && !(animal && project_->cameraTurns())) project_->turnCamera(turn, 0);
    }

    // What the player of this computer does in the first seat.
    void steer() {
        const auto found = vehicles_.find(own_);
        if (found == vehicles_.end() || found->second.riders.front() != network_->number()) return;
        Vehicle& one = found->second;
        const auto between = [&](const char* less, const char* more) { return input_->amount(more) - input_->amount(less); };
        Controls now{std::clamp(between("walk down", "walk up"), -1.0, 1.0), std::clamp(between("walk left", "walk right"), -1.0, 1.0), std::clamp(between("sprint", "jump"), -1.0, 1.0)};
        // Animals go where one would walk oneself, whichever way the camera looks. Back is slow, with the head in front.
        if (one.kind->moves == Moves::walks && project_->cameraTurns()) {
            const bool back = now.along < 0;
            if (now.along != 0 || now.across != 0) now.toward = std::remainder(std::round((lookHeading() + std::atan2(back ? -now.across : now.across, std::abs(now.along)) * 180 / std::numbers::pi) / turnSteps) * turnSteps, 360);
            now.along = std::min(std::hypot(now.along, now.across), 1.0) * (back ? -1 : 1);
            now.across = 0;
        }
        if (!one.kind->faster.empty()) now.along *= std::clamp(1 + gameplay_->value(one.kind->faster) / 100, 0.1, mostFaster);
        if (guest()) {
            // Again now and then, because the host lets go of the ones it does not hear.
            if (!(now == said_) || ++saidAgain_ > 30) {
                said_ = now;
                saidAgain_ = 0;
                tellHost("drive " + textOf(now.along) + " " + textOf(now.across) + " " + textOf(now.rise) + (now.toward ? " " + textOf(*now.toward) : ""));
            }
        } else one.controls = now;
        // One more piece of what it burns.
        if (one.kind->fuel.empty() || one.fuel > 0 || (now.along == 0 && now.rise == 0 && one.power == 0)) return;
        for (const auto& fuel : one.kind->fuel) {
            if (gameplay_->take(fuel.item, 1) != 1) continue;
            one.fuel += fuel.seconds;
            if (guest()) tellHost("fuel " + fuel.item);
            return;
        }
    }

    // ---- Moving, on the computer of the host ----

    // How high the fluid is that this place is in, or nothing.
    [[nodiscard]] std::optional<double> surfaceAt(const Vec3& at) const {
        const BlockGrid* grid = blocks_->find(scene_);
        if (!grid) return std::nullopt;
        BlockPlace place = blockAt(at);
        std::optional<double> top;
        for (int i = 0; i < 6; ++i, ++place.y) {
            const BlockId block = grid->at(place);
            const BlockKind* kind = block == air ? nullptr : &grid->kinds().kind(block);
            if (!kind || kind->fluid.empty()) break;
            top = place.y + static_cast<double>(kind->amount) / mostFluid;
        }
        return top;
    }
    static double near_(double now, double wanted, double most) { return now + std::clamp(wanted - now, -most, most); }

    void move(Vehicle& one, double seconds) {
        const VehicleKind& kind = *one.kind;
        const bool ridden = one.riders.front() >= 0;
        if (kind.moves == Moves::walks && !ridden) return;
        Placement at = scene().placement(one.id);
        const Body& body = physics_->body(scene_, one.id);
        Vec3 velocity = body.velocity;
        const bool ground = one.own ? ships::hits(*grid(), one.outside, geometry::minus(at.position, {0, 0.08, 0}), one.heading) : physics_->onGround(scene_, one.id);
        const Vec3 feet{at.position.x, at.position.y - one.low, at.position.z};
        auto surface = surfaceAt({feet.x, feet.y + 0.05, feet.z});
        double deep = 0.3;
        if (one.own) {
            // Water that is only next to it counts too, because there is none inside.
            int wide = 1, tall = 0;
            for (const auto& piece : one.outside) {
                wide = std::max({wide, std::abs(piece.x), std::abs(piece.z)});
                tall = std::max(tall, piece.y);
            }
            deep = std::min(1.0, (tall + 1) * deepIn);
            for (const double x : {-1.0, 0.0, 1.0}) {
                for (const double z : {-1.0, 0.0, 1.0}) {
                    const auto other = surfaceAt({feet.x + x * (wide + 1), feet.y + 0.05, feet.z + z * (wide + 1)});
                    if (other && (!surface || *other > *surface)) surface = other;
                }
            }
        }
        if (!ridden && ground && !surface && std::abs(one.speed) < 0.05 && std::abs(one.up) + std::abs(one.lean) < 0.1) {
            if (velocity.x != 0 || velocity.z != 0) physics_->setVelocity(scene_, one.id, {0, velocity.y, 0});
            one.speed = one.power = 0;
            return;
        }
        // Something was in the way.
        const Vec3 old = ahead(one.heading);
        const double real = velocity.x * old.x + velocity.z * old.z;
        if (std::abs(real) + hits < std::abs(one.speed)) one.speed = real;

        Controls go = one.controls;
        if (!kind.fuel.empty()) {
            if (one.fuel <= 0) go = {.along = 0, .across = go.across, .rise = std::min(go.rise, 0.0)};
            else if (go.along != 0 || go.rise > 0 || one.power > 0) one.fuel = std::max(0.0, one.fuel - seconds);
            if (one.fuel <= 0) one.power = 0;
        }
        const bool wet = surface.has_value(), home = kind.moves == Moves::water || kind.moves == Moves::dives ? wet : kind.moves != Moves::land || !wet;
        double wanted = go.along >= 0 ? go.along : go.along * backwards;
        if (kind.moves == Moves::flies) {
            // Its power stays as it is, so that nobody has to hold a key all the time. On the ground it can also go back.
            one.power = ridden ? std::clamp(one.power + go.along * throttle * seconds, 0.0, 1.0) : 0;
            wanted = one.power > 0 || !ground ? one.power : std::min(wanted, 0.0) * 0.4;
        }
        const double still = go.toward ? std::remainder(*go.toward - one.heading, 360) : 0;
        if (go.toward) wanted *= std::max(std::cos(still * std::numbers::pi / 180), 0.15); // it turns first
        wanted *= kind.speed * (home ? 1 : offItsPlace);
        const bool slower = std::abs(wanted) < std::abs(one.speed) || wanted * one.speed < 0;
        one.speed = near_(one.speed, wanted, kind.gains * (!home || (slower && kind.moves != Moves::flies) ? brakes : 1) * seconds);

        const double share = std::abs(one.speed) / kind.speed;
        const bool rolls = kind.moves == Moves::land || kind.moves == Moves::water || (kind.moves == Moves::flies);
        const double grip = rolls ? std::min(1.0, share * 4) * (one.speed < -0.01 ? -1 : 1) : 1;
        const double headingBefore = one.heading;
        if (go.toward) one.heading = std::remainder(near_(one.heading, one.heading + still, kind.turns * turnsToLook * seconds), 360);
        else one.heading = std::remainder(one.heading + go.across * kind.turns * grip * seconds, 360);
        if (one.own && one.heading != headingBefore && ships::hits(*grid(), one.outside, at.position, one.heading)) one.heading = headingBefore;
        const Vec3 way = ahead(one.heading);
        velocity.x = way.x * one.speed;
        velocity.z = way.z * one.speed;

        double gravity = 1, nose = 0;
        switch (kind.moves) {
        case Moves::land:
        case Moves::walks:
            if (wet && surface > feet.y + body.size.y * 0.5) velocity.y = std::max(velocity.y, -2.0);
            if (kind.moves == Moves::walks) {
                if (wet && surface > feet.y + body.size.y * 0.6) velocity.y = std::max(velocity.y, 2.5); // animals swim
                if (go.rise > 0 && ground) velocity.y = kind.jump;
            }
            break;
        case Moves::water:
            if (wet) {
                gravity = 0;
                velocity.y = std::clamp((*surface - deep - feet.y) * bobs, -4.0, 4.0);
            }
            break;
        case Moves::dives:
            if (wet) {
                gravity = 0;
                // Up to where a third of it looks out.
                const double left = *surface - body.size.y * 0.66 - feet.y;
                velocity.y = near_(velocity.y, std::min(go.rise * kind.climbs, left * bobs), kind.gains * 2 * seconds);
                nose = go.rise * 12 * share;
            }
            break;
        case Moves::floats:
            gravity = 0;
            velocity.y = near_(velocity.y, ridden ? (one.fuel > 0 || kind.fuel.empty() ? go.rise * kind.climbs : std::min(go.rise, -0.4) * kind.climbs) : ground ? 0 : -1.5, kind.gains * seconds);
            break;
        case Moves::flies: {
            const double lift = std::clamp((share - liftsFrom) / (liftsAll - liftsFrom), 0.0, 1.0);
            if (ground && (lift == 0 || go.rise <= 0)) break;
            gravity = 0;
            velocity.y = near_(velocity.y, go.rise * kind.climbs * lift - (1 - lift) * sinks, 12 * seconds);
            nose = std::clamp(velocity.y / std::max(kind.climbs, 1.0), -1.0, 1.0) * 18;
            break;
        }
        }
        if (body.gravity != gravity && kind.moves != Moves::walks && !one.own) {
            Body other = body;
            other.gravity = gravity;
            physics_->setBody(scene_, one.id, other);
        }
        if (one.own) {
            // Each way for itself, so that it slides along a wall.
            if (gravity > 0) velocity.y = std::max(velocity.y - 25 * seconds, -20.0);
            Vec3 next = at.position;
            for (double Vec3::*side : {&Vec3::y, &Vec3::x, &Vec3::z}) {
                Vec3 there = next;
                there.*side += velocity.*side * seconds;
                if (velocity.*side != 0 && ships::hits(*grid(), one.outside, there, one.heading)) velocity.*side = 0;
                else next = there;
            }
        }
        physics_->setVelocity(scene_, one.id, velocity);

        const bool leans = kind.moves == Moves::water || kind.moves == Moves::dives || (kind.moves == Moves::flies && !ground);
        const double most = one.own ? tilts * 0.3 : kind.moves == Moves::flies ? 2 * tilts : tilts * 0.6;
        one.up += (nose - one.up) * std::min(1.0, tiltSpeed * seconds);
        one.lean += ((leans ? go.across * most * std::min(1.0, share * 1.5) : 0) - one.lean) * std::min(1.0, tiltSpeed * seconds);
        show(one);
    }
    // How it is turned. Its nose goes up and it leans before it turns around.
    void show(const Vehicle& one) {
        if (one.kind->moves == Moves::walks) {
            rigging_->turnTo(scene_, one.id, {.across = one.heading, .up = 0});
            return;
        }
        Placement at = scene().placement(one.id);
        const Turn turn = geometry::turnOf(geometry::combine(geometry::rotation({0, one.heading, 0}), geometry::combine(geometry::rotation({one.up, 0, 0}), geometry::rotation({0, 0, one.lean}))));
        if (turn.x == at.turn.x && turn.y == at.turn.y && turn.z == at.turn.z) return;
        at.turn = turn;
        scene().place(one.id, at);
    }

    // ---- Animals ----

    void becomeTame(const std::string& name, Vehicle& one) {
        one.tame = true;
        creatures_->keep(name);
        project_->setPaceOf(one.id, 0); // it waits where it was left
    }
    void buck(double seconds) {
        for (auto& [name, one] : vehicles_) {
            if (one.kind->moves != Moves::walks || one.tame || one.riders.front() < 0) continue;
            if ((one.bucking += seconds) < bucks) continue;
            one.bucking = 0;
            const int who = one.riders.front();
            const bool thrown = std::uniform_real_distribution<double>(0, 1)(random_) < one.kind->wild;
            if (thrown) {
                for (const int rider : std::vector<int>(one.riders)) {
                    if (rider >= 0) leaveAll(rider);
                }
            } else becomeTame(name, one);
            if (who == network_->number()) run(thrown ? one.kind->whenThrown : one.kind->whenTamed);
            else network_->send(channel, std::string(thrown ? "thrown " : "tamed ") + name, who);
            return; // the list may be another one now
        }
    }

    // ---- As an item ----

    void launch(const std::string& object) {
        const auto kind = std::find_if(kinds_.begin(), kinds_.end(), [&](const auto& one) { return one.object == object; });
        if (kind == kinds_.end() || !project_) return;
        const bool swims = kind->moves == Moves::water || kind->moves == Moves::dives;
        const auto hit = project_->pointed(swims);
        if (!hit || (!kind->item.empty() && gameplay_->count(kind->item) < 1)) return;
        const BlockGrid* grid = blocks_->find(scene_);
        const ObjectData* data = nullptr;
        for (const auto& one : project_->game().scenes.at(scene_).objects) {
            if (one.name == object) data = &one;
        }
        if (!data || !grid) return;
        const Vec3 size{kind->wide > 0 ? kind->wide : data->body->size.x, data->body->size.y, kind->wide > 0 ? kind->wide : data->body->size.z};
        // On top of what they point at, and a little higher when there is a bump.
        for (const double rise : {0.05, 0.55, 1.05, 2.05}) {
            const Vec3 at{static_cast<double>(hit->before.x), hit->before.y + rise + size.y / 2, static_cast<double>(hit->before.z)};
            if (!isFree(at, size)) continue;
            if (!kind->item.empty() && gameplay_->take(kind->item, 1) != 1) return;
            const ObjectId made = project_->make(object, &at);
            // Its front is away from the player.
            if (scene().has(made)) {
                const Vec3 way = geometry::minus(at, scene().placement(project_->player()).position);
                Placement placement = scene().placement(made);
                placement.turn.y = towards(Vec3{way.x, 0, way.z}).across;
                scene().place(made, placement);
            }
            return;
        }
    }
    void packUp(const std::string& name) {
        const auto found = vehicles_.find(name);
        if (found == vehicles_.end() || found->second.kind->item.empty()) return;
        if (std::any_of(found->second.riders.begin(), found->second.riders.end(), [](int rider) { return rider >= 0; })) return;
        (void)gameplay_->give(found->second.kind->item, 1);
        scene().remove(found->second.id);
    }

    // ---- Playing together ----

    void fromGuest(const ChannelHeard& letter) {
        const auto [what, rest] = firstWord(letter.text);
        if (what == "on") {
            (void)board(rest, letter.from);
            return;
        }
        if (what == "off") return stepOff(letter.from);
        if (what == "sail") {
            std::istringstream words(rest);
            BlockPlace at;
            if (grid() && words >> at.x >> at.y >> at.z) castOff(at, letter.from);
            return;
        }
        const auto one = std::find_if(vehicles_.begin(), vehicles_.end(), [&](const auto& each) { return each.second.riders.front() == letter.from; });
        if (one == vehicles_.end()) return;
        if (what == "drive") {
            std::istringstream words(rest);
            std::string along, across, rise, toward;
            words >> along >> across >> rise >> toward;
            const auto part = [](const std::string& text, double most = 1) { return std::clamp(numberIn(text).value_or(0), -most, most); };
            one->second.controls = {part(along, one->second.kind->faster.empty() ? 1 : mostFaster), part(across), part(rise), numberIn(toward)};
            if (auto& way = one->second.controls.toward) way = std::remainder(std::clamp(*way, -360.0, 360.0), 360);
        } else if (what == "fuel") {
            for (const auto& fuel : one->second.kind->fuel) {
                if (fuel.item == rest) one->second.fuel = std::max(0.0, one->second.fuel) + fuel.seconds;
            }
        }
    }
    // "at;name;heading up lean speed power fuel;riders", only about what changed.
    void tellGuests() {
        for (const auto& [name, one] : vehicles_) {
            const auto short_ = [](double number) { return textOf(std::round(number * 100) / 100); };
            std::string text = "at;" + name + ";" + short_(one.heading) + " " + short_(one.up) + " " + short_(one.lean) + " " + short_(one.speed) + " " + short_(one.power) + " " + short_(one.fuel) + ";";
            for (const int rider : one.riders) text += std::to_string(rider) + " ";
            std::string& sent = sent_[name];
            if (sent == text) continue;
            if (sent.empty() && one.own) {
                std::string seats;
                for (const auto& seat : one.kind->seats) seats += textOf(seat.x) + " " + textOf(seat.y) + " " + textOf(seat.z) + " ";
                // In pieces, because one line cannot be long.
                const std::string whole = one.kind->object + ";" + seats + ";" + ships::textOfShip(*grid(), one.ship);
                for (std::size_t from = 0; from < whole.size(); from += shipLine) {
                    network_->send(channel, "ship;" + name + ";" + (from == 0 ? "first" : "more") + ";" + (from + shipLine >= whole.size() ? "last" : "more") + ";" + whole.substr(from, shipLine));
                }
            }
            sent = text;
            network_->send(channel, text);
        }
        // Everything again for those who have just come in.
        if (const std::size_t many = network_->players().size(); many != told_) {
            told_ = many;
            sent_.clear();
        }
    }
    void fromHost(const std::string& text) {
        if (text.starts_with("ship;")) return hearShip(text.substr(5));
        if (text.starts_with("docked ") || text.starts_with("heavy ")) {
            const bool docked = text.starts_with("docked ");
            const auto line = text.find(';');
            const std::string who = text.substr(docked ? 7 : 6, line - (docked ? 7 : 6));
            std::istringstream words(text.substr(line == std::string::npos ? text.size() : line + 1));
            std::array<double, 4> numbers{};
            for (double& number : numbers) {
                std::string word;
                words >> word;
                number = numberIn(word).value_or(0);
            }
            if (docked) {
                const std::string own = network_->nameHere(who);
                coming_.erase(who);
                if (vehicles_.contains(own) && vehicles_.at(own).own) settle(own, {numbers[0], numbers[1], numbers[2]}, numbers[3]);
                vehicles_.erase(own);
                return;
            }
            tried_ = {numbers[0], numbers[1], numbers[2]};
            for (const auto& helm : helms_) {
                if (helm.block == who) run(helm.tooHeavy);
            }
            return;
        }
        if (!text.starts_with("at;")) {
            const auto [what, name] = firstWord(text);
            const auto found = vehicles_.find(network_->nameHere(name));
            if (found == vehicles_.end()) return;
            if (what == "thrown") run(found->second.kind->whenThrown);
            else if (what == "tamed") run(found->second.kind->whenTamed);
            return;
        }
        std::istringstream parts(text.substr(3));
        std::string name, numbers, riders;
        std::getline(parts, name, ';');
        std::getline(parts, numbers, ';');
        std::getline(parts, riders);
        const auto found = vehicles_.find(network_->nameHere(name));
        if (found == vehicles_.end()) {
            if (const auto ship = coming_.find(name); ship != coming_.end()) ship->second.at = text;
            return;
        }
        Vehicle& one = found->second;
        std::istringstream words(numbers), seats(riders);
        for (double* to : {&one.heading, &one.up, &one.lean, &one.speed, &one.power, &one.fuel}) {
            std::string word;
            words >> word;
            const double number = numberIn(word).value_or(0);
            *to = std::isfinite(number) ? number : 0;
        }
        for (int& rider : one.riders) {
            if (!(seats >> rider)) rider = -1;
        }
        show(one);
        const bool mine = std::find(one.riders.begin(), one.riders.end(), network_->number()) != one.riders.end();
        if (mine) sit(found->first);
        else if (own_ == found->first) letGo();
    }

    // "name;first or more;last or more;a part of it"
    void hearShip(const std::string& text) {
        std::istringstream parts(text);
        std::string name, first, last, some;
        std::getline(parts, name, ';');
        std::getline(parts, first, ';');
        std::getline(parts, last, ';');
        std::getline(parts, some, '\0');
        if (first == "first") coming_[name] = {};
        const auto one = coming_.find(name);
        if (one == coming_.end() || one->second.whole) return;
        one->second.text += some;
        one->second.whole = last == "last";
        if (one->second.text.size() > mostShipText) coming_.erase(one);
    }
    // Its object can come a moment later than what the host tells about it.
    void shipsArrive() {
        for (auto one = coming_.begin(); one != coming_.end();) {
            const std::string own = network_->nameHere(one->first);
            const PlacedObject* placed = one->second.whole ? project_->find(own) : nullptr;
            if (!placed || !grid() || !scene().has(placed->id)) {
                ++one;
                continue;
            }
            const Coming ship = one->second;
            const std::string name = one->first;
            one = coming_.erase(one);
            if (!vehicles_.contains(own)) shipFromHost(name, ship.text);
            if (!ship.at.empty()) fromHost(ship.at);
        }
    }
    void shipFromHost(const std::string& name, const std::string& text) {
        std::istringstream all(text);
        std::string object, seats, blocks;
        std::getline(all, object, ';');
        std::getline(all, seats, ';');
        std::getline(all, blocks);
        const auto helm = std::find_if(helms_.begin(), helms_.end(), [&](const auto& one) { return one.object == object; });
        const PlacedObject* placed = project_->find(network_->nameHere(name));
        if (helm == helms_.end() || !placed || !grid() || !scene().has(placed->id) || vehicles_.contains(placed->name)) return;
        VehicleKind made{.object = object, .moves = Moves::floats, .fuel = helm->fuel, .clip = "stand", .whenOn = helm->whenOn};
        std::istringstream words(seats);
        for (std::string x, y, z; words >> x >> y >> z && made.seats.size() < 64;) made.seats.push_back({numberIn(x).value_or(0), numberIn(y).value_or(0), numberIn(z).value_or(0)});
        if (made.seats.empty()) return;
        becomeShip(placed->name, placed->id, ships::shipOf(*grid(), blocks), std::move(made), 0);
    }

    World* world_ = nullptr;
    Physics* physics_ = nullptr;
    Processing* processing_ = nullptr;
    Rendering* rendering_ = nullptr;
    Rigging* rigging_ = nullptr;
    Rotation* rotation_ = nullptr;
    Blocks* blocks_ = nullptr;
    Input* input_ = nullptr;
    Network* network_ = nullptr;
    Creatures* creatures_ = nullptr;
    Gameplay* gameplay_ = nullptr;
    Commands* commands_ = nullptr;
    GameParts* parts_ = nullptr;
    Project* project_ = nullptr;
    std::string scene_;
    std::vector<VehicleKind> kinds_;
    std::vector<HelmKind> helms_;
    std::map<std::string, ships::PartKind> shipParts_; // by block
    std::set<std::string> stays_;             // blocks of stations
    std::array<double, 3> tried_{};           // blocks, lift and wings of the last ship that should start
    std::map<std::string, Vehicle> vehicles_; // by the name of the object
    std::size_t known_ = 0;                   // objects of the scene when they were looked for
    std::string own_;                         // that the player of this computer rides
    Body before_;                             // of the player
    double lastHeading_ = 0;
    Controls said_;
    int saidAgain_ = 0;
    std::vector<ChannelHeard> letters_;
    struct Coming {
        std::string text, at; // all about the ship, and the last news of where it is
        bool whole = false;
    };
    std::map<std::string, Coming> coming_;    // ships that a guest heard of, by the name that the host uses
    std::map<std::string, std::string> sent_; // what guests know
    std::size_t told_ = 0;
    double untilTell_ = 0, untilLook_ = 0;
    std::mt19937 random_{std::random_device{}()};
    Subscription heard_;
};

} // namespace

std::unique_ptr<Module> makeVehicles() { return std::make_unique<VehiclesModule>(); }

} // namespace accursed
