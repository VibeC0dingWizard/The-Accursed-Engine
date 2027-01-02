// Made by AI
#include "accursed/attributes/attributes.hpp"

#include <algorithm>
#include <cmath>
#include <utility>

#include "accursed/commands/commands.hpp"
#include "accursed/gameplay/gameplay.hpp"
#include "accursed/interface/interface.hpp"
#include "accursed/kernel/kernel.hpp"
#include "accursed/physics/physics.hpp"
#include "accursed/project/project.hpp"

namespace accursed {

namespace {

// ---- Numbers worth changing ----
constexpr double slowest = 0.1, fastest = 10; // times the usual speed or jump, whatever the attributes say
constexpr double usualPull = 25;               // meters per second each second, for how high a fall was
constexpr double startsAfter = 2;              // seconds in a scene before a fall counts

// One [movement]: values with percent that players walk faster, or jump off the ground faster.
struct MovementKind {
    std::string faster, jumps;
    double safeFall = 5;    // meters, with the usual jump
    std::string whenFallen; // commands for falls from higher up, or empty
};

class AttributesModule final : public Module, public Attributes, public GamePart {
public:
    ModuleInfo info() const override {
        return {"AI_accursed-attributes", {0, 1}, {{"attributes", {1, 0}}},
                {{"commands", {1, 0}}, {"game parts", {1, 0}}, {"interface", {1, 2}}, {"gameplay", {1, 4}}}};
    }

    void start(Kernel& kernel) override {
        interface_ = &kernel.get<Interface>();
        commands_ = &kernel.get<Commands>();
        gameplay_ = &kernel.get<Gameplay>();
        parts_ = &kernel.get<GameParts>();
        parts_->add(*this);
        physics_ = &kernel.get<Physics>();
        commands_->addReader([this](const std::string& name, const Doer&) { return name == "fallen" ? std::optional(textOf(std::round(fallen_ * 100) / 100)) : std::nullopt; });
        commands_->add({"attributes", "attributes: shows what the player can do, in numbers", [this](const std::string&, const Doer&) { open(); }, [](const std::string& rest) {
            if (!rest.empty()) throw CommandError("This stands alone");
        }});
        kernel.provide<Attributes>(*this);
    }
    void stop() noexcept override {
        parts_->remove(*this);
        project_ = nullptr;
        all_.clear();
        movement_ = {};
    }

    // ---- The contract ----

    const std::vector<AttributeKind>& all() const override { return all_; }
    std::string shown(const AttributeKind& kind) const override {
        if (!kind.shows.empty()) return commands_->fill(kind.shows, doer());
        const double number = std::round(gameplay_->value(kind.name) * 100) / 100;
        return (kind.adds && number >= 0 ? "+" : "") + textOf(number) + interface_->translate(kind.unit);
    }

    void open() override {
        if (all_.empty()) throw CommandError("This game has no [attribute]");
        MenuData menu{.title = interface_->translate("Attributes")};
        for (const auto& kind : all_) {
            MenuChoice line{interface_->translate(kind.title), {}, false};
            line.path = {interface_->translate(kind.group)};
            line.value = [this, kind] { return shown(kind); };
            line.details = [this, kind] {
                std::vector<MenuDetail> lines{{MenuDetail::Look::title, interface_->translate(kind.title)}, {MenuDetail::Look::good, shown(kind)}};
                if (!kind.text.empty()) lines.push_back({MenuDetail::Look::usual, interface_->translate(kind.text)});
                return lines;
            };
            menu.choices.push_back(std::move(line));
        }
        interface_->open(std::move(menu));
    }

    // ---- As a part of the game ----

    std::vector<std::string> sections() const override { return {"attribute", "movement"}; }

    void load(const GameData& game) override {
        std::vector<AttributeKind> all;
        std::optional<MovementKind> movement;
        const auto& values = gameplay_->values();
        for (const auto& [scene, section] : game.others) {
            if (section.kind != "attribute" && section.kind != "movement") continue;
            const auto wrong = [&section = section](const std::string& problem) { throw ProjectError(section.file, section.line, problem); };
            Fields fields(section);
            if (section.kind == "movement") {
                if (movement) wrong("There can only be one [movement]");
                movement = MovementKind{.faster = fields.text("faster", ""), .jumps = fields.text("jumps", ""), .safeFall = fields.number("safe fall", 5), .whenFallen = fields.text("when fallen", "")};
                if (!(movement->safeFall >= 0)) wrong("'safe fall' should be meters, 0 or more");
                where_ = {section.file, section.line};
                for (const auto& name : {movement->faster, movement->jumps}) {
                    if (!name.empty() && !values.contains(name)) wrong("There is no [value " + name + "]");
                }
            } else {
                if (section.name.empty()) wrong("This needs the name of a value, such as [attribute strength]");
                AttributeKind made{.name = section.name, .title = fields.text("title", section.name), .text = fields.text("text", ""), .group = fields.text("group", "Other"),
                                   .unit = fields.text("unit", ""), .shows = fields.text("shows", "")};
                if (made.shows.empty()) {
                    if (!values.contains(made.name)) wrong("There is no [value " + made.name + "]. Add one, or say what it 'shows', such as: shows = {most health}");
                    made.adds = values.at(made.name).start == 0;
                }
                if (std::any_of(all.begin(), all.end(), [&](const AttributeKind& one) { return one.name == made.name; })) wrong("There are two of these named '" + made.name + "'");
                all.push_back(std::move(made));
            }
            fields.finish();
        }
        all_ = std::move(all);
        movement_ = movement.value_or(MovementKind{});
    }
    void check(const GameData&) override {
        if (movement_.whenFallen.empty()) return;
        try {
            commands_->check(movement_.whenFallen);
        } catch (const std::exception& error) {
            throw ProjectError(where_.first, where_.second, error.what());
        }
    }

    void enter(Project& project, const RunningScene&) override {
        project_ = &project;
        down_ = here_ = 0;
    }
    void leave() override {
        if (project_) project_->setStride(1, 1);
        project_ = nullptr;
    }
    void tick(double seconds) override {
        if (!project_) return;
        const auto times = [this](const std::string& name) { return name.empty() ? 1.0 : std::clamp(1 + gameplay_->value(name) / 100, slowest, fastest); };
        project_->setStride(times(movement_.faster), times(movement_.jumps));
        land(seconds, times(movement_.jumps));
    }

private:
    // A fall is as high as the speed that it ends with, so water, wings and weak gravity make it softer.
    void land(double seconds, double jumps) {
        const std::string scene = project_->currentScene();
        const ObjectId player = project_->player();
        here_ += seconds;
        if (movement_.whenFallen.empty() || player == 0 || !physics_->hasBody(scene, player)) return;
        const double before = std::exchange(down_, std::max(-physics_->body(scene, player).velocity.y, 0.0));
        if (here_ < startsAfter || before <= 0 || !physics_->onGround(scene, player)) return;
        down_ = 0;
        // Who jumps higher can also fall from higher up.
        const double over = before * before / (2 * usualPull) - movement_.safeFall * std::max(jumps * jumps, 1.0);
        if (over <= 0) return;
        fallen_ = over;
        (void)commands_->run(std::string(movement_.whenFallen), doer());
    }
    [[nodiscard]] Doer doer() const { return {project_ ? project_->currentScene() : "", project_ ? project_->player() : 0, 0}; }

    Interface* interface_ = nullptr;
    Commands* commands_ = nullptr;
    Gameplay* gameplay_ = nullptr;
    GameParts* parts_ = nullptr;
    Project* project_ = nullptr;
    std::vector<AttributeKind> all_;
    MovementKind movement_;
    Physics* physics_ = nullptr;
    std::pair<std::string, int> where_; // of [movement]
    double down_ = 0;   // meters per second that the player falls
    double here_ = 0;   // seconds in this scene
    double fallen_ = 0; // meters too far, the last time
};

} // namespace

std::unique_ptr<Module> makeAttributes() { return std::make_unique<AttributesModule>(); }

} // namespace accursed
