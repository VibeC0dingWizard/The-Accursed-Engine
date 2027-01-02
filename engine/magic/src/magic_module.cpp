// Made by AI
#include "accursed/magic/magic.hpp"

#include <algorithm>
#include <cmath>
#include <map>
#include <numbers>
#include <optional>
#include <random>
#include <set>
#include <sstream>
#include <tuple>
#include <utility>

#include "accursed/audio/audio.hpp"
#include "accursed/blocks/blocks.hpp"
#include "accursed/commands/commands.hpp"
#include "accursed/creatures/creatures.hpp"
#include "accursed/effects/effects.hpp"
#include "accursed/gameplay/gameplay.hpp"
#include "accursed/input/input.hpp"
#include "accursed/interface/interface.hpp"
#include "accursed/kernel/kernel.hpp"
#include "accursed/physics/physics.hpp"
#include "accursed/platform/platform.hpp"
#include "accursed/project/project.hpp"
#include "accursed/rendering/rendering.hpp"
#include "accursed/skills/skills.hpp"
#include "accursed/world/geometry.hpp"
#include "accursed/world/world_module.hpp"
#include "spell_files.hpp"

namespace accursed {

namespace {

using geometry::dot;
using geometry::minus;
using geometry::plus;
using geometry::times;

// ---- Numbers worth changing ----
constexpr double furthestAim = 150;      // meters away that the player can point at
constexpr double jumpReach = 9;          // from one creature to the next, for a spell that goes on
constexpr double homingReach = 16, homingTurn = 6; // meters, and how quickly a bolt turns
constexpr double besideChest = 0.4;      // meters that a hand is to the side of the chest
constexpr double rainFrom = 22;          // meters above the place where it falls
constexpr double beamLasts = 0.14, beamWide = 0.09;
constexpr double weakPart = 1.5, resistPart = 0.5;
constexpr std::size_t mostFlying = 300, mostFields = 60, mostOwn = 40, mostRecent = 6;
constexpr int mostChanged = 4000;        // blocks that one spell looks at
constexpr double followsAt = 2.5;        // meters that a helper stays from the player

double lengthOf(const Vec3& v) { return std::sqrt(dot(v, v)); }

struct Aim {
    Vec3 from, to, way; // way has length 1
    ObjectId object = 0;
    std::optional<Vec3> facing; // of what is there, or empty for nothing but air
};
struct Bolt {
    std::shared_ptr<const SpellKind> spell;
    double factor = 1;
    ObjectId object = 0;
    Vec3 at, speed;
    double left = 0; // meters
    int pierces = 0;
    std::set<ObjectId> hit;
};
// A place where a spell still works.
struct Field {
    std::shared_ptr<const SpellKind> spell;
    double factor = 1;
    Vec3 at;
    double left = 0, next = 0;
};
struct Beam {
    ObjectId object = 0;
    double left = 0;
};
struct Lasting {
    double left = 0, next = 0;
};
struct Helper {
    std::string object;
    double left = 0, rests = 0;
};

class MagicModule final : public Module, public Magic, public GamePart {
public:
    ModuleInfo info() const override {
        return {"AI_accursed-magic", {0, 1}, {{"magic", {1, 2}}}, {{"platform", {1, 0}}, {"world", {1, 0}}, {"physics", {1, 5}}, {"rendering", {1, 7}}, {"blocks", {1, 1}}, {"audio", {1, 0}}, {"input", {1, 0}}, {"effects", {1, 0}}, {"commands", {1, 0}}, {"game parts", {1, 2}}, {"interface", {1, 5}}, {"gameplay", {1, 0}}, {"skills", {1, 0}}}};
    }

    void start(Kernel& kernel) override {
        platform_ = &kernel.get<Platform>();
        world_ = &kernel.get<World>();
        physics_ = &kernel.get<Physics>();
        rendering_ = &kernel.get<Rendering>();
        blocks_ = &kernel.get<Blocks>();
        audio_ = &kernel.get<Audio>();
        input_ = &kernel.get<Input>();
        effects_ = &kernel.get<Effects>();
        commands_ = &kernel.get<Commands>();
        interface_ = &kernel.get<Interface>();
        gameplay_ = &kernel.get<Gameplay>();
        skills_ = &kernel.get<Skills>();
        parts_ = &kernel.get<GameParts>();
        parts_->add(*this);
        messages_ = &kernel.messages();
        rays_ = kernel.messages().subscribe<ObjectAttacks>([this](const ObjectAttacks& attack) {
            const PlacedObject* by = !attack.ray.empty() && here() ? project_->find(attack.object) : nullptr;
            if (!by || !scene().has(by->id) || !scene().has(attack.target) || !files_.schools.contains(attack.ray)) return;
            Vec3 from = scene().placement(by->id).position;
            from.y += physics_->body(scene_, by->id).size.y * 0.2;
            line(from, scene().placement(attack.target).position, files_.schools.at(attack.ray).color);
        });
        changes_ = kernel.messages().subscribe<ValueChanged>([this](const ValueChanged& change) { onValue(change); });
        addCommands();
        kernel.provide<Magic>(*this);
    }

    void stop() noexcept override {
        parts_->remove(*this);
        changes_.reset();
        rays_.reset();
        forgetScene();
        forgetPlayer();
        files_ = {};
        project_ = nullptr;
        scene_.clear();
    }

    // ---- The contract ----

    bool knows(const std::string& name) const override {
        if (own_.contains(name) || known_.contains(name)) return true;
        const auto rune = files_.runes.find(name);
        return spellKind(name, true).known || (rune != files_.runes.end() && rune->second.known);
    }
    void learn(const std::string& name) override {
        if (knows(name)) return;
        known_.insert(name);
        if (files_.spells.contains(name) && !spellKind(name).book) makeReady(name);
        interface_->say(interface_->translate("You learned") + " " + interface_->translate(spellKind(name, true).title));
    }
    std::vector<std::string> known() const override {
        std::vector<std::string> all;
        for (const auto& [name, kind] : files_.spells) {
            if (kind.known || known_.contains(name)) all.push_back(name);
        }
        for (const auto& [name, made] : own_) all.push_back(name);
        return all;
    }
    const std::string& ready() const override { return ready_; }
    void makeReady(const std::string& name) override {
        if (spellKind(name).book) throw CommandError("'" + name + "' has 'by = book', so nobody can cast it by hand");
        ready_ = name;
        // The other hand has to be free for one that takes both, and cannot keep one like that.
        if (spellKind(name).hands == 2 || (!off_.empty() && spellKind(off_).hands == 2)) off_.clear();
        std::erase(recent_, name);
        recent_.insert(recent_.begin(), name);
        if (recent_.size() > mostRecent) recent_.pop_back();
    }

    std::string inHand(bool main) const override {
        if (const std::string page = onPage(); !page.empty() && spellKind(page).hands == 2) return page;
        return main || (!ready_.empty() && spellKind(ready_).hands == 2) ? ready_ : off_;
    }
    std::string onPage() const override {
        const auto open = openPages();
        return std::find(open.begin(), open.end(), page_) == open.end() ? "" : page_;
    }
    void putInHand(const std::string& name, bool main) override {
        if (name.empty()) (main ? ready_ : off_).clear();
        else if (main || spellKind(name).hands == 2) makeReady(name);
        else {
            if (spellKind(name).book) throw CommandError("'" + name + "' has 'by = book', so nobody can cast it by hand");
            if (!ready_.empty() && spellKind(ready_).hands == 2) ready_.clear();
            off_ = name;
            if (std::find(recent_.begin(), recent_.end(), name) == recent_.end()) recent_.push_back(name);
        }
    }
    bool castHand(bool main) override {
        const std::string name = inHand(main);
        if (name.empty()) {
            interface_->say(interface_->translate("Choose a spell first"));
            return false;
        }
        return spellKind(name).book ? castPage() : castBy(name, main || spellKind(name).hands == 2 ? "main" : "off");
    }
    SpellLook lookOf(const std::string& name) const override {
        if (!isSpell(name)) return {};
        const SpellKind& spell = spellKind(name);
        const SchoolKind* school = schoolOf(spell);
        return {name, school ? school->name : "", spell.color ? *spell.color : school ? school->color : Color{0.7f, 0.8f, 1}};
    }

    bool cast(const std::string& name) override { return castBy(name, "main"); }
    bool castBy(const std::string& name, const std::string& from) {
        SpellKind spell = spellKind(name);
        spell.from = from;
        if (const auto now = streams_.find(from); now != streams_.end() && now->second.spell->name == name) {
            streams_.erase(now); // the same again ends it
            return false;
        }
        if (spell.book) {
            interface_->say(interface_->translate("This is too much for bare hands. Cast it from a grimoire or a scroll"));
            return false;
        }
        spell.boost = std::max(1 + numberOf(files_.magic.handPower) / 100, 0.0);
        return begin(spell);
    }
    // Both at once. The same spell in both hands can become one that is much stronger, and more so with a grimoire.
    bool castBoth() {
        if (const std::string page = onPage(); !page.empty() && spellKind(page).hands == 2) return castPage();
        const std::string main = inHand(true), off = inHand(false);
        if (main.empty() || main != off || spellKind(main).hands == 2) {
            if (main.empty() && off.empty()) return castHand(true); // says why
            const bool one = !main.empty() && castHand(true);
            if (off.empty() || spellKind(off).hands == 2) return one;
            return castHand(false) || one;
        }
        const double dual = numberOf(files_.magic.dualPower), enhanced = numberOf(files_.magic.enhancedPower);
        if (dual <= 0) {
            const bool one = castHand(true);
            return castHand(false) || one;
        }
        SpellKind spell = spellKind(main);
        spell.from = "both";
        if (const auto now = streams_.find("both"); now != streams_.end() && now->second.spell->name == main) {
            streams_.erase(now);
            return false;
        }
        const bool book = enhanced > 0 && numberOf(files_.magic.pages) >= 1;
        spell.boost = std::max(1 + numberOf(files_.magic.handPower) / 100, 0.0) * (1 + (book ? enhanced : dual) / 100);
        for (auto& cost : spell.costs) cost.count *= book ? 3 : 2;
        return begin(spell);
    }
    // From a page of the grimoire: stronger, and without a skill for it.
    bool castPage() {
        const auto open = openPages();
        const auto found = std::find(open.begin(), open.end(), page_);
        if (found == open.end()) {
            interface_->say(interface_->translate(numberOf(files_.magic.pages) < 1 ? "You hold no grimoire" : "There is no scroll in the grimoire"));
            return false;
        }
        if (streams_.contains("page") && streams_.at("page").spell->name == page_) {
            streams_.erase("page");
            return false;
        }
        SpellKind spell = spellKind(page_);
        spell.from = "page";
        spell.boost = std::max(1 + numberOf(files_.magic.bookPower) / 100, 0.0);
        spell.level = 0;
        return begin(spell);
    }
    // A scroll that burns: as strong as a page, and it costs nothing else.
    bool burn(const std::string& name) {
        SpellKind spell = spellKind(name);
        spell.boost = std::max(1 + numberOf(files_.magic.bookPower) / 100, 0.0);
        spell.level = 0;
        spell.costs.clear();
        return begin(spell);
    }
    bool begin(const SpellKind& kind) {
        const auto spell = std::make_shared<const SpellKind>(kind);
        if (!playing() || rests_.contains(restOf(*spell)) || busy(*spell)) return false;
        for (auto at = streams_.begin(); at != streams_.end();) at = sameHand(at->first, *spell) ? streams_.erase(at) : std::next(at);
        if (const std::string problem = missing(*spell); !problem.empty()) {
            interface_->say(problem);
            return false;
        }
        if (spell->castTime > 0) {
            casting_[spell->from] = {spell, spell->castTime / std::max(1 + numberOf(files_.magic.castsFaster) / 100, 0.1)};
            if (!spell->castFlash.empty()) effects_->burst(spell->castFlash, chest());
        } else release(spell);
        return true;
    }

    bool make(const std::string& title, const std::vector<std::string>& runes) override {
        const std::string name = trimmed(title);
        if (name.empty() || name.find('|') != std::string::npos || files_.spells.contains(name) || files_.runes.contains(name) || (!own_.contains(name) && own_.size() >= mostOwn)) return false;
        const auto spell = together(name, runes);
        if (!spell) return false;
        for (const auto& cost : files_.magic.writing) {
            if (gameplay_->count(cost.name) < static_cast<int>(cost.count)) return false;
        }
        for (const auto& cost : files_.magic.writing) (void)gameplay_->give(cost.name, -static_cast<int>(cost.count));
        own_[name] = {runes, *spell};
        if (spell->book) (void)putIn(name);
        else makeReady(name);
        return true;
    }

    double most(const std::string& pool) const override {
        const auto found = files_.pools.find(pool);
        if (found == files_.pools.end()) throw CommandError("There is no [pool " + pool + "]");
        const PoolKind& kind = found->second;
        return std::max(kind.most + kind.eachLevel * levelOf(kind.skill) + valueOf(kind.more), 0.0);
    }

    void afflict(const std::string& status, const std::string& object, double seconds) override {
        const StatusKind kind = statusKind(status);
        const auto key = std::pair{object, status};
        const bool fresh = !lasting_.contains(key);
        Lasting& one = lasting_[key];
        one.left = std::max(one.left, seconds > 0 ? seconds : kind.lasts);
        if (!fresh) return;
        one.next = kind.every;
        setPaces(object);
        run(kind.whenStarts, object);
    }
    void cure(const std::string& status, const std::string& object) override {
        const StatusKind kind = statusKind(status);
        if (lasting_.erase({object, status}) == 0) return;
        setPaces(object);
        run(kind.whenEnds, object);
    }
    bool has(const std::string& status, const std::string& object) const override {
        (void)statusKind(status);
        return lasting_.contains({object, status});
    }

    std::size_t flying() const override { return bolts_.size() + fields_.size(); }
    std::size_t helpers() const override { return helpers_.size(); }

    // ---- As a part of the game ----

    std::vector<std::string> sections() const override { return {"spell", "rune", "school", "pool", "status", "magic"}; }
    std::vector<std::string> objectSettings() const override { return {"weak to", "resists", "friendly", "helps", "helper reach", "helper every", "helper speed", "helper sees", "helper height"}; }

    void load(const GameData& game) override {
        files_ = readMagic(game);
        std::erase_if(known_, [&](const std::string& name) { return !files_.spells.contains(name) && !files_.runes.contains(name); });
        remake();
        std::erase_if(lasting_, [&](const auto& one) { return !files_.statuses.contains(one.first.second); });
        std::erase_if(recent_, [&](const std::string& name) { return !byHand(name); });
        if (!byHand(ready_)) ready_.clear();
        if (!byHand(off_)) off_.clear();
        std::erase_if(pages_, [&](const std::string& name) { return !isSpell(name); });
    }

    void check(const GameData&) override {
        const auto line = [&](const std::string& text, const std::string& file, int at) {
            if (text.empty()) return;
            try {
                commands_->check(text);
            } catch (const std::exception& error) {
                throw ProjectError(file, at, error.what());
            }
        };
        for (const auto* all : {&files_.spells, &files_.runes}) {
            for (const auto& [name, spell] : *all) {
                if (!spell.when.empty()) line("if " + spell.when + ": pause", spell.file, spell.line);
                for (const auto* text : {&spell.whenCast, &spell.whenHit, &spell.whenLanded}) line(*text, spell.file, spell.line);
            }
        }
        for (const auto& [name, status] : files_.statuses) {
            for (const auto* text : {&status.whenStarts, &status.whenEnds, &status.commands}) line(*text, status.file, status.line);
        }
        for (const auto& [name, creature] : files_.creatures) line(creature.helps, creature.file, creature.line);
    }

    void enter(Project& project, const RunningScene& scene) override {
        project_ = &project;
        scene_ = scene.name;
        setPaces("");
        readyFirst();
    }
    // Something is ready from the start: the last of these is an easy one, that does damage if there is one.
    void readyFirst() {
        if (!ready_.empty() || !off_.empty()) return;
        std::vector<std::tuple<double, double, std::string>> order;
        for (const auto& name : known()) if (byHand(name)) order.push_back({-spellKind(name).level, spellKind(name).damage, name});
        std::sort(order.begin(), order.end());
        for (const auto& [level, damage, name] : order) makeReady(name);
    }
    void leave() override {
        forgetScene();
        scene_.clear();
    }
    void removed(const PlacedObject& object) override {
        std::erase_if(lasting_, [&](const auto& one) { return one.first.first == object.name && !object.name.empty(); });
        std::erase_if(helpers_, [&](const Helper& one) { return one.object == object.name; });
    }

    void save(SaveData& to) const override {
        for (const auto& name : known_) to["magic known"][name] = "yes";
        if (!ready_.empty()) to["magic"]["ready"] = ready_;
        if (!off_.empty()) to["magic"]["off"] = off_;
        for (const auto& name : recent_) to["magic"]["recent"] += (to["magic"]["recent"].empty() ? "" : "|") + name;
        for (const auto& name : pages_) to["magic"]["pages"] += (to["magic"]["pages"].empty() ? "" : "|") + name;
        if (!page_.empty()) to["magic"]["page"] = page_;
        for (const auto& [name, made] : own_) {
            for (const auto& rune : made.runes) to["magic made"][name] += (to["magic made"][name].empty() ? "" : "|") + rune;
        }
        for (const auto& [key, one] : lasting_) to["statuses"][key.first + "|" + key.second] = textOf(one.left);
        for (const auto& one : helpers_) to["helpers"][one.object] = textOf(one.left);
        if (marked_) to["magic"]["marked"] = marked_->first + "|" + textOf(marked_->second.x) + "|" + textOf(marked_->second.y) + "|" + textOf(marked_->second.z);
    }
    void restore(const SaveData& from) override {
        forgetPlayer();
        const auto each = [&](const std::string& group, const auto& take) {
            if (const auto found = from.find(group); found != from.end()) {
                for (const auto& [name, text] : found->second) take(name, text);
            }
        };
        each("magic known", [&](const std::string& name, const std::string&) {
            if (files_.spells.contains(name) || files_.runes.contains(name)) known_.insert(name);
        });
        each("magic made", [&](const std::string& name, const std::string& text) { own_[name].runes = split(text); });
        remake();
        each("magic", [&](const std::string& name, const std::string& text) {
            if (name == "ready" && byHand(text)) ready_ = text;
            if (name == "off" && byHand(text)) off_ = text;
            if (name == "page" && isSpell(text)) page_ = text;
            if (name == "pages") {
                for (const auto& one : split(text)) {
                    if (isSpell(one)) pages_.push_back(one);
                }
            }
            if (name == "recent") {
                for (const auto& one : split(text)) {
                    if (byHand(one)) recent_.push_back(one);
                }
            }
            if (name == "marked") {
                const auto parts = split(text);
                if (parts.size() == 4) marked_ = {parts[0], Vec3{numberIn(parts[1]).value_or(0), numberIn(parts[2]).value_or(0), numberIn(parts[3]).value_or(0)}};
            }
        });
        each("statuses", [&](const std::string& key, const std::string& text) {
            const auto line = key.find('|');
            const std::string status = line == std::string::npos ? "" : key.substr(line + 1);
            if (files_.statuses.contains(status)) lasting_[{key.substr(0, line), status}] = {numberIn(text).value_or(0), files_.statuses.at(status).every};
        });
        std::set<std::string> about;
        for (const auto& [key, one] : lasting_) about.insert(key.first);
        for (const auto& object : about) setPaces(object);
        each("helpers", [&](const std::string& name, const std::string& text) { helpers_.push_back({name, numberIn(text).value_or(0), 1}); });
        readyFirst(); // also for a guest who comes into a world for the first time
    }

    void tick(double seconds) override {
        if (!project_ || scene_.empty()) return;
        fillPools(project_->paused() ? 0 : seconds);
        if (!playing()) return;
        if (!burning_.empty()) burnNow();
        for (auto& [name, left] : rests_) left -= seconds;
        std::erase_if(rests_, [](const auto& one) { return one.second <= 0; });
        for (const auto& [from, waiting] : std::map(casting_)) {
            if ((casting_.at(from).second -= seconds) > 0) continue;
            casting_.erase(from);
            if (const std::string problem = missing(*waiting.first); !problem.empty()) interface_->say(problem);
            else release(waiting.first);
            if (!here()) return;
        }
        flow(seconds);
        fly(seconds);
        work(seconds);
        fade(seconds);
        last(seconds);
        help(seconds);
    }

private:
    struct Stream {
        std::shared_ptr<const SpellKind> spell;
        double left = 0, next = 0;
    };
    struct Own {
        std::vector<std::string> runes;
        SpellKind spell;
    };

    // ---- Hands: each casts by itself, and so does the grimoire ----

    [[nodiscard]] static std::string restOf(const SpellKind& spell) { return (spell.from == "off" ? "off|" : spell.from == "page" ? "page|" : "main|") + spell.name; }
    // Whether a spell from there uses a hand that this one needs too.
    [[nodiscard]] static bool sameHand(const std::string& from, const SpellKind& spell) {
        if (from == spell.from) return true;
        const bool takesBoth = spell.from == "both" || spell.hands == 2;
        return from != "page" && spell.from != "page" ? takesBoth || from == "both" : takesBoth && spell.hands == 2 && from != "page";
    }
    [[nodiscard]] bool busy(const SpellKind& spell) const {
        return std::any_of(casting_.begin(), casting_.end(), [&](const auto& one) {
            return sameHand(one.first, spell) || (one.second.first->hands == 2 && (spell.from == "main" || spell.from == "off" || spell.from == "both"));
        });
    }

    // ---- Looking things up ----

    [[nodiscard]] bool isSpell(const std::string& name) const { return files_.spells.contains(name) || own_.contains(name); }
    [[nodiscard]] bool byHand(const std::string& name) const { return isSpell(name) && !spellKind(name).book; }
    // Those that the grimoire in the hand has room for. A smaller one keeps the others closed.
    [[nodiscard]] std::vector<std::string> openPages() const {
        const auto room = static_cast<std::size_t>(std::max(numberOf(files_.magic.pages), 0.0));
        return {pages_.begin(), pages_.begin() + static_cast<std::ptrdiff_t>(std::min(room, pages_.size()))};
    }
    [[nodiscard]] bool roomFor(const std::string& name) const { return static_cast<double>(pages_.size()) < std::floor(numberOf(files_.magic.pages)) && std::find(pages_.begin(), pages_.end(), name) == pages_.end(); }
    // Into the grimoire. A scroll that is an item is used up.
    bool putIn(const std::string& name) {
        const SpellKind& spell = spellKind(name);
        if (!roomFor(name) || (!own_.contains(name) && gameplay_->count(spell.scroll) < 1)) return false;
        if (!own_.contains(name)) (void)gameplay_->give(spell.scroll, -1);
        pages_.push_back(name);
        page_ = name;
        return true;
    }
    void takeOut(const std::string& name) {
        if (std::erase(pages_, name) == 0) return;
        if (!own_.contains(name)) (void)gameplay_->give(spellKind(name).scroll, 1);
        if (page_ == name) page_ = pages_.empty() ? "" : pages_.front();
    }
    [[nodiscard]] const SpellKind& spellKind(const std::string& name, bool orRune = false) const {
        if (const auto found = files_.spells.find(name); found != files_.spells.end()) return found->second;
        if (const auto found = own_.find(name); found != own_.end()) return found->second.spell;
        if (const auto found = files_.runes.find(name); orRune && found != files_.runes.end()) return found->second;
        throw CommandError("There is no [spell " + name + "]");
    }
    [[nodiscard]] const StatusKind& statusKind(const std::string& name) const {
        const auto found = files_.statuses.find(name);
        if (found == files_.statuses.end()) throw CommandError("There is no [status " + name + "]");
        return found->second;
    }
    [[nodiscard]] double levelOf(const std::string& skill) const { return skill.empty() ? 0 : skills_->level(skill); }
    [[nodiscard]] double valueOf(const std::string& name) const { return name.empty() ? 0 : gameplay_->value(name); }
    [[nodiscard]] double numberOf(const std::string& text) const {
        const auto number = numberIn(text);
        return number ? *number : valueOf(text);
    }
    [[nodiscard]] const SchoolKind* schoolOf(const SpellKind& spell) const {
        const auto found = files_.schools.find(spell.school);
        return found == files_.schools.end() ? nullptr : &found->second;
    }
    [[nodiscard]] Color colorOf(const SpellKind& spell) const {
        const SchoolKind* school = schoolOf(spell);
        return spell.color ? *spell.color : school ? school->color : SchoolKind{}.color;
    }
    // How many times as strong as it says.
    [[nodiscard]] double factorOf(const SpellKind& spell) const {
        const SchoolKind* school = schoolOf(spell);
        if (!school) return spell.boost;
        double percent = levelOf(school->skill) * school->eachLevel;
        for (const auto& name : school->power) percent += valueOf(name);
        return std::max(1 + percent / 100, 0.0) * spell.boost;
    }
    // What it costs now. Only what comes from a pool can become less, and health.
    [[nodiscard]] double costNow(const SpellKind& spell, const Cost& cost) const {
        const SchoolKind* school = schoolOf(spell);
        const bool blood = cost.name == files_.magic.health;
        if (!blood && !files_.pools.contains(cost.name)) return cost.count;
        double percent = blood ? numberOf(files_.magic.savesHealth) : 0;
        if (school) {
            for (const auto& name : school->saving) percent += valueOf(name);
        }
        return cost.count * std::clamp(1 - percent / 100, 0.1, 10.0);
    }
    [[nodiscard]] bool isItem(const std::string& name) const { return gameplay_->items().contains(name); }
    [[nodiscard]] std::string titleOf(const std::string& name) const { return interface_->translate(isItem(name) ? gameplay_->items().at(name).title : gameplay_->values().at(name).title); }

    // Why a spell cannot be cast now, or empty.
    [[nodiscard]] std::string missing(const SpellKind& spell) const {
        const auto say = [this](const std::string& text) { return interface_->translate(text); };
        const SchoolKind* school = schoolOf(spell);
        if (!spell.when.empty() && !commands_->isSo(spell.when, {scene_, project_->player(), 0})) return say(spell.whenNot);
        if (school && !school->skill.empty() && levelOf(school->skill) < spell.level) return say("This needs") + " " + say(school->title) + " " + textOf(spell.level);
        for (const auto& cost : spell.costs) {
            const double need = costNow(spell, cost), have = isItem(cost.name) ? gameplay_->count(cost.name) : gameplay_->value(cost.name);
            // Nobody can pay with their last bit of health.
            if (have < need || (cost.name == files_.magic.health && have <= need)) return say("Not enough") + " " + titleOf(cost.name);
        }
        return "";
    }

    [[nodiscard]] bool playing() const { return here() && !project_->paused(); }
    // Also while a menu is open, such as one that a ritual was started from.
    [[nodiscard]] bool here() const { return project_ && !scene_.empty() && project_->player() != 0 && scene().has(project_->player()); }
    [[nodiscard]] Scene& scene() const { return *world_->findScene(scene_); }
    [[nodiscard]] bool flat() const { return scene().environment().space->limit(Vec3{0, 0, 1}).z == 0; }
    [[nodiscard]] Vec3 chest() const {
        Vec3 at = scene().placement(project_->player()).position;
        at.y += physics_->body(scene_, project_->player()).size.y * 0.2;
        return at;
    }
    [[nodiscard]] const PlacedObject* objectOf(ObjectId id) const {
        for (const auto& object : project_->objects()) {
            if (object.id == id) return id == 0 ? nullptr : &object;
        }
        return nullptr;
    }
    [[nodiscard]] const CreatureMagic& creature(const PlacedObject& object) const {
        static const CreatureMagic usual;
        const auto found = files_.creatures.find({scene_, object.data->name});
        return found == files_.creatures.end() ? usual : found->second;
    }
    // Whether spells hit it.
    [[nodiscard]] const PlacedObject* target(ObjectId id) const {
        const PlacedObject* object = id != 0 && scene().has(id) ? objectOf(id) : nullptr;
        return object && object->data->npc && (!creature(*object).friendly || angry(*object)) ? object : nullptr;
    }
    // A friendly one can come after the player for a reason, and then spells hit it.
    [[nodiscard]] bool angry(const PlacedObject& object) const {
        const std::string& when = object.data->chasesWhen.text;
        if (object.data->chases <= 0 || when.empty()) return false;
        try {
            return commands_->isSo(when, {scene_, project_->player(), object.id});
        } catch (const std::exception&) {
            return false;
        }
    }
    [[nodiscard]] std::vector<ObjectId> targetsNear(const Vec3& at, double radius) const {
        std::vector<ObjectId> all;
        const Vec3 half{radius, radius, flat() ? 0.5 : radius};
        for (const ObjectId id : physics_->bodiesIn(scene_, minus(at, half), plus(at, half))) {
            if (!target(id)) continue;
            // Up to its side, so that a big one does not have to be in the middle.
            const Vec3 way = minus(scene().placement(id).position, at), size = physics_->body(scene_, id).size;
            const Vec3 gap{std::max(std::abs(way.x) - size.x / 2, 0.0), std::max(std::abs(way.y) - size.y / 2, 0.0), std::max(std::abs(way.z) - size.z / 2, 0.0)};
            if (lengthOf(gap) <= radius) all.push_back(id);
        }
        return all;
    }
    [[nodiscard]] ObjectId nearestTarget(const Vec3& at, double radius, const std::set<ObjectId>& skip = {}) const {
        ObjectId best = 0;
        double nearest = 1e18;
        for (const ObjectId id : targetsNear(at, radius)) {
            const double away = lengthOf(minus(scene().placement(id).position, at));
            if (skip.contains(id) || away >= nearest) continue;
            nearest = away;
            best = id;
        }
        return best;
    }

    [[nodiscard]] Doer doer(const std::string& object = "", std::optional<Vec3> at = {}) const {
        const PlacedObject* about = object.empty() || !project_ ? nullptr : project_->find(object);
        return {scene_, project_ ? project_->player() : 0, about ? about->id : 0, at};
    }
    void run(const std::string& line, const std::string& object = "", std::optional<Vec3> at = {}) {
        if (!line.empty()) (void)commands_->run(line, doer(object, at));
    }

    // ---- Pools ----

    void onValue(const ValueChanged& change) {
        if (filling_ || !change.object.empty() || change.now >= change.before) return;
        const auto found = files_.pools.find(change.name);
        if (found == files_.pools.end()) return;
        const PoolKind kind = found->second;
        pauses_[change.name] = kind.pause;
        if (!kind.skill.empty() && kind.training > 0) skills_->train(kind.skill, (change.before - change.now) * kind.training);
    }
    void fillPools(double seconds) {
        for (const auto& [name, kind] : std::map(files_.pools)) {
            const double most = this->most(name), now = gameplay_->value(name);
            double wanted = std::min(now, most);
            if (double& pause = pauses_[name]; pause > 0) pause -= seconds;
            else if (now < most) wanted = std::min(now + (kind.returns + kind.returnsEachLevel * levelOf(kind.skill)) * std::max(1 + valueOf(kind.faster) / 100, 0.0) * seconds, most);
            if (wanted == now) continue;
            filling_ = true;
            gameplay_->setValue(name, wanted);
            filling_ = false;
        }
    }

    // ---- Casting ----

    // The place that the player points at, from the player.
    [[nodiscard]] Aim aim() const {
        const ObjectId player = project_->player();
        const auto pointer = input_->pointer();
        const WindowSize window = platform_->windowSize();
        const Sight sight = pointer ? rendering_->sightAt(pointer->x, pointer->y) : rendering_->sightAt(window.width / 2.0, window.height / 2.0);
        Aim made{.from = chest()};
        if (flat()) {
            made.to = {sight.from.x, sight.from.y, made.from.z};
            for (const ObjectId id : physics_->bodiesIn(scene_, minus(made.to, {0.1, 0.1, 0.5}), plus(made.to, {0.1, 0.1, 0.5}))) {
                if (target(id)) made.object = id;
            }
        } else {
            // Not what is between the camera and the player.
            const double skipped = std::max(dot(minus(made.from, sight.from), sight.direction), 0.0);
            const Vec3 start = plus(sight.from, times(sight.direction, skipped));
            made.to = plus(start, times(sight.direction, furthestAim));
            if (const auto hit = physics_->firstHit(scene_, start, sight.direction, furthestAim, player)) {
                made.to = hit->position;
                made.object = hit->object;
                made.facing = hit->facing;
            }
        }
        const Vec3 way = minus(made.to, made.from);
        made.way = lengthOf(way) > 0.01 ? geometry::unit(way) : Vec3{0, 1, 0};
        return made;
    }
    // Out of the hand that casts it, at the same thing.
    [[nodiscard]] Aim aimFrom(const std::string& hand) const {
        Aim made = aim();
        if (flat() || (hand != "main" && hand != "off")) return made;
        const Vec3 ahead{made.way.x, 0, made.way.z};
        if (lengthOf(ahead) < 0.01) return made;
        const Vec3 side = geometry::unit(Vec3{ahead.z, 0, -ahead.x}); // to the right, because z goes away from the camera
        const Vec3 from = plus(made.from, times(side, hand == "main" ? besideChest : -besideChest)), way = minus(made.to, from);
        // Not from inside a wall next to the player, and not at something that is closer than the hand.
        if (lengthOf(way) < 1.5 || physics_->firstHit(scene_, made.from, minus(from, made.from), 1, project_->player())) return made;
        made.from = from;
        made.way = geometry::unit(way);
        return made;
    }
    [[nodiscard]] static double reachOf(const SpellKind& spell) { return spell.reach > 0 ? spell.reach : usualReach(spell.shape); }

    // One that goes on by itself, such as a flame out of the hand. Each part of it costs what the spell costs.
    void flow(double seconds) {
        for (auto [from, one] : std::map(streams_)) {
            one.left -= seconds;
            one.next -= seconds;
            if (one.next <= 0) {
                const auto spell = one.spell;
                if (one.left <= 0 || !missing(*spell).empty()) {
                    streams_.erase(from);
                    continue;
                }
                one.next += spell->streamEvery;
                release(spell);
                if (!here()) return;
            }
            streams_[from] = one;
        }
    }
    void release(const std::shared_ptr<const SpellKind>& spell) {
        double paid = 0;
        for (const auto& cost : spell->costs) {
            const double now = costNow(*spell, cost);
            if (isItem(cost.name)) {
                int used = 0;
                for (int i = 0; i < static_cast<int>(now); ++i) used += between(0, 100) >= numberOf(files_.magic.savesItems);
                (void)gameplay_->give(cost.name, -used);
            }
            else gameplay_->setValue(cost.name, gameplay_->value(cost.name) - now);
            if (files_.pools.contains(cost.name)) paid += cost.count;
        }
        if (spell->wait > 0) rests_[restOf(*spell)] = spell->wait * std::clamp(1 - numberOf(files_.magic.waitsLess) / 100, 0.1, 10.0);
        if (spell->streams > 0) streams_[spell->from] = Stream{spell, spell->streams, spell->streamEvery};
        const double factor = factorOf(*spell);
        const std::string skill = schoolOf(*spell) ? schoolOf(*spell)->skill : "";
        if (!skill.empty()) skills_->train(skill, std::max(paid, spell->streams > 0 ? 0.0 : 5.0) * files_.magic.training);
        if (!here()) return; // paying for it was too much
        if (!spell->castFlash.empty() && spell->castTime == 0) effects_->burst(spell->castFlash, chest());
        if (!spell->sound.empty()) audio_->playAt(spell->sound, scene_, chest());
        tell(factor);
        messages_->publish(SpellCast{spell->name, spell->from == "page" ? SpellCast::By::book : spell->from == "both" || spell->hands == 2 ? SpellCast::By::both : spell->from == "off" ? SpellCast::By::offHand : SpellCast::By::mainHand, spell->shape == SpellShape::touch});
        run(spell->whenCast, "", chest());
        if (!here()) return;
        const Aim to = aimFrom(spell->from);
        const double reach = reachOf(*spell);
        switch (spell->shape) {
        case SpellShape::self: {
            for (const auto& [status, seconds] : spell->statuses) afflictFor(status, "", seconds);
            heal(spell->heals * factor);
            if (spell->pushes != 0) {
                const ObjectId player = project_->player();
                physics_->setVelocity(scene_, player, plus(physics_->body(scene_, player).velocity, times(to.way, spell->pushes)));
            }
            Vec3 at = scene().placement(project_->player()).position;
            if (spell->blinks > 0) {
                const double far_ = std::min(lengthOf(minus(to.to, to.from)), spell->blinks);
                blink(plus(to.from, times(to.way, far_)), to.facing && far_ < spell->blinks ? *to.facing : Vec3{});
                at = scene().placement(project_->player()).position;
            }
            if (!spell->flash.empty()) effects_->burst(spell->flash, at);
            around(*spell, at);
            break;
        }
        case SpellShape::burst: {
            const Vec3 at = scene().placement(project_->player()).position;
            heal(spell->heals * factor);
            SpellKind wide = *spell;
            wide.heals = 0;
            wide.radius = spell->radius > 0 ? spell->radius : reach;
            land(std::make_shared<const SpellKind>(wide), factor, at, {}, {});
            break;
        }
        case SpellShape::touch: {
            const bool near = lengthOf(minus(to.to, to.from)) <= reach + 0.5;
            ObjectId one = near && target(to.object) ? to.object : 0;
            if (one == 0 && !(near && to.facing && to.object == 0)) one = nearestTarget(plus(to.from, times(to.way, reach / 2)), reach / 2 + 0.3);
            if (one != 0) strike(spell, factor, one, to.from, {});
            else land(spell, factor, near ? to.to : plus(to.from, times(to.way, reach)), near && to.facing ? *to.facing : Vec3{}, {});
            break;
        }
        case SpellShape::beam:
            for (int i = 0; i < spell->count; ++i) beam(spell, factor, to.from, spreadOut(to.way, *spell, i), reach);
            break;
        case SpellShape::bolt:
            for (int i = 0; i < spell->count; ++i) {
                const Vec3 way = spreadOut(to.way, *spell, i);
                shoot(spell, factor, plus(to.from, times(way, 0.5)), times(way, spell->speed), reach);
            }
            break;
        case SpellShape::rain: {
            const double far_ = std::min(lengthOf(minus(to.to, to.from)), reach);
            const Vec3 middle = plus(to.from, times(to.way, far_));
            for (int i = 0; i < spell->count; ++i) {
                const double angle = between(0, 2 * std::numbers::pi), away = i == 0 ? 0 : spell->spread * std::sqrt(between(0, 1));
                const Vec3 over{middle.x + std::cos(angle) * away, middle.y + 0.6, middle.z + (flat() ? 0 : std::sin(angle) * away)};
                const auto roof = physics_->firstHit(scene_, over, {0, 1, 0}, rainFrom, project_->player());
                const double high = std::max((roof ? roof->distance : rainFrom) - 1, 0.2);
                shoot(spell, factor, plus(over, {0, roof ? high : high + i * 1.5, 0}), {0, -spell->speed, 0}, 80);
            }
            break;
        }
        }
        if (!spell->summons.empty()) (void)summon(spell->summons, spell->stays);
    }

    // The way of one of several bolts. They are next to each other, and those of a wide spray also differ in height.
    [[nodiscard]] Vec3 spreadOut(const Vec3& way, const SpellKind& spell, int which) {
        if (spell.count < 2 || spell.spread <= 0) return way;
        const double turn = (which - (spell.count - 1) / 2.0) * spell.spread / (spell.spread * spell.count > 360 ? spell.spread * spell.count / 360 : 1) * std::numbers::pi / 180;
        if (flat()) return {way.x * std::cos(turn) - way.y * std::sin(turn), way.x * std::sin(turn) + way.y * std::cos(turn), 0};
        return {way.x * std::cos(turn) + way.z * std::sin(turn), way.y, way.z * std::cos(turn) - way.x * std::sin(turn)};
    }

    void shoot(const std::shared_ptr<const SpellKind>& spell, double factor, const Vec3& from, const Vec3& speed, double reach) {
        if (bolts_.size() >= mostFlying) return;
        Bolt one{spell, factor, scene().add({from, {}}), from, speed, reach, spell->pierces, {}};
        const Color color = colorOf(*spell);
        rendering_->setLook(scene_, one.object, {.color = color, .size = {spell->size, spell->size, spell->size}, .glow = true});
        if (bolts_.size() < 12) rendering_->setLights(scene_, one.object, {{.color = color, .reach = 6, .strength = 1}});
        if (!spell->trail.empty()) effects_->attach(one.object, spell->trail);
        bolts_.push_back(std::move(one));
    }

    void fly(double seconds) {
        std::vector<Bolt> now = std::move(bolts_); // what they do can cast more
        bolts_.clear();
        std::vector<Bolt> still;
        for (auto& one : now) {
            if (!here()) break;
            const SpellKind& spell = *one.spell;
            one.speed.y -= spell.gravity * seconds;
            if (spell.homes) {
                if (const ObjectId there = nearestTarget(one.at, homingReach, one.hit); there != 0) {
                    const double fast = lengthOf(one.speed);
                    const Vec3 wanted = minus(scene().placement(there).position, one.at);
                    if (lengthOf(wanted) > 0.01) {
                        const Vec3 turned = plus(one.speed, times(minus(times(geometry::unit(wanted), fast), one.speed), std::min(homingTurn * seconds, 1.0)));
                        if (lengthOf(turned) > 0.01) one.speed = times(geometry::unit(turned), fast);
                    }
                }
            }
            const double fast = lengthOf(one.speed);
            bool ends = fast < 0.01;
            double step = std::min(fast * seconds, one.left);
            const Vec3 way = ends ? Vec3{0, -1, 0} : times(one.speed, 1 / fast);
            Vec3 facing;
            // Everything on the way of this moment, one after the other.
            for (int i = 0; i < 12 && !ends && step > 1e-6; ++i) {
                ObjectId touched = 0;
                for (const ObjectId id : targetsNear(one.at, spell.size / 2)) {
                    if (!one.hit.contains(id)) touched = id;
                }
                if (touched == 0) {
                    const auto hit = physics_->firstHit(scene_, one.at, way, step, project_->player());
                    const double gone = hit ? hit->distance : step;
                    one.at = plus(one.at, times(way, hit ? std::max(gone - 0.02, 0.0) : gone));
                    one.left -= gone;
                    step -= gone;
                    if (!hit) continue;
                    if (hit->object != 0 && one.hit.contains(hit->object)) {
                        one.at = plus(one.at, times(way, 0.1)); // it was hit already, so this goes through it
                        continue;
                    }
                    if (!target(hit->object)) {
                        // Others that move, such as a friend, are not in the way.
                        if (hit->object != 0 && physics_->body(scene_, hit->object).kind == BodyKind::moving) {
                            one.hit.insert(hit->object);
                            continue;
                        }
                        facing = hit->facing;
                        ends = true;
                        break;
                    }
                    touched = hit->object;
                }
                one.hit.insert(touched);
                if (one.pierces-- > 0) {
                    affect(spell, one.factor, touched, minus(one.at, times(way, 1)));
                    if (!here()) break;
                    continue;
                }
                strike(one.spell, one.factor, touched, minus(one.at, times(way, 1)), one.hit);
                one.left = -1;
                break;
            }
            if (!here()) break;
            if (one.left >= 0 && (ends || one.left <= 1e-6)) {
                land(one.spell, one.factor, one.at, facing, one.hit);
                one.left = -1;
            }
            if (one.left < 0) {
                if (scene().has(one.object)) scene().remove(one.object);
                one.object = 0;
            } else {
                scene().place(one.object, {one.at, {}});
                still.push_back(std::move(one));
                one.object = 0;
            }
        }
        // The game can have ended in the middle.
        for (const auto& one : now) {
            if (one.object != 0 && world_->findScene(scene_) && scene().has(one.object)) scene().remove(one.object);
        }
        still.insert(still.end(), std::make_move_iterator(bolts_.begin()), std::make_move_iterator(bolts_.end()));
        bolts_ = std::move(still);
    }

    // At once, through as many as it pierces.
    void beam(const std::shared_ptr<const SpellKind>& spell, double factor, const Vec3& from, const Vec3& way, double reach) {
        std::set<ObjectId> hit;
        int pierces = spell->pierces;
        Vec3 at = from;
        double left = reach;
        for (int i = 0; i < 40 && left > 0.01; ++i) {
            const auto next = physics_->firstHit(scene_, at, way, left, project_->player());
            if (!next) {
                at = plus(at, times(way, left));
                break;
            }
            at = next->position;
            left -= next->distance;
            if (!target(next->object) || hit.contains(next->object)) {
                if (next->object != 0 && (hit.contains(next->object) || physics_->body(scene_, next->object).kind == BodyKind::moving)) {
                    at = plus(at, times(way, 0.1));
                    left -= 0.1;
                    continue;
                }
                line(from, at, colorOf(*spell));
                land(spell, factor, at, next->facing, hit);
                return;
            }
            hit.insert(next->object);
            if (pierces-- > 0) {
                affect(*spell, factor, next->object, from);
                if (!here()) return;
                at = plus(at, times(way, 0.1));
                continue;
            }
            line(from, at, colorOf(*spell));
            strike(spell, factor, next->object, from, hit);
            return;
        }
        line(from, at, colorOf(*spell));
        land(spell, factor, at, {}, hit);
    }
    void line(const Vec3& from, const Vec3& to, const Color& color) {
        const Vec3 way = minus(to, from);
        const double far_ = lengthOf(way);
        if (far_ < 0.05 || beams_.size() > 100) return;
        const Vec3 z = times(way, 1 / far_), side = geometry::cross(std::abs(z.y) > 0.99 ? Vec3{1, 0, 0} : Vec3{0, 1, 0}, z), x = geometry::unit(side);
        const ObjectId object = scene().add({times(plus(from, to), 0.5), geometry::turnOf({x, geometry::cross(z, x), z})});
        rendering_->setLook(scene_, object, {.color = color, .size = {beamWide, beamWide, far_}, .glow = true});
        beams_.push_back({object, beamLasts});
    }

    // ---- What a spell does ----

    // Lets the commands of a game know how strong it is.
    void tell(double factor) {
        if (!files_.magic.power.empty()) gameplay_->setValue(files_.magic.power, std::round(factor * 100) / 100);
    }
    void heal(double amount) {
        if (amount > 0) gameplay_->setValue(files_.magic.health, gameplay_->value(files_.magic.health) + amount);
    }
    void afflictFor(const std::string& status, const std::string& object, double seconds) { afflict(status, object, seconds < 0 ? -seconds * statusKind(status).lasts : seconds); }

    // One creature, and those that it goes on to.
    void strike(const std::shared_ptr<const SpellKind>& spell, double factor, ObjectId first, const Vec3& from, std::set<ObjectId> hit) {
        const Vec3 at = scene().placement(first).position;
        hit.insert(first);
        affect(*spell, factor, first, from);
        if (!here()) return;
        Vec3 last = at;
        for (int i = 0; i < spell->jumps; ++i) {
            const ObjectId next = nearestTarget(last, jumpReach, hit);
            if (next == 0) break;
            const Vec3 there = scene().placement(next).position;
            line(last, there, colorOf(*spell));
            hit.insert(next);
            affect(*spell, factor, next, last);
            if (!here()) return;
            last = there;
        }
        land(spell, factor, at, {}, hit);
    }

    void affect(const SpellKind& spell, double factor, ObjectId id, const Vec3& from) {
        const PlacedObject* object = target(id);
        if (!object) return;
        const std::string name = object->name; // a copy, because it may be gone after this
        const CreatureMagic& own = creature(*object);
        const auto among = [&](const std::vector<std::string>& schools) { return std::find(schools.begin(), schools.end(), spell.school) != schools.end(); };
        const double pierced = std::clamp(numberOf(files_.magic.pierces) / 100, 0.0, 1.0);
        const bool critical = spell.damage > 0 && std::uniform_real_distribution<double>(0, 100)(random_) < numberOf(files_.magic.criticalChance);
        const double part = (among(own.weak) ? weakPart : among(own.resists) ? resistPart + (1 - resistPart) * pierced : 1) * (critical ? std::max(1 + numberOf(files_.magic.criticalDamage) / 100, 1.0) : 1);
        const Vec3 at = scene().placement(id).position;
        if (spell.pushes != 0 && physics_->body(scene_, id).kind == BodyKind::moving) {
            Vec3 way = minus(at, from);
            way.y = 0;
            const Vec3 push = lengthOf(way) > 0.01 ? times(geometry::unit(way), spell.pushes) : Vec3{};
            physics_->setVelocity(scene_, id, {push.x, std::abs(spell.pushes) * 0.4, push.z});
        }
        tell(factor * part);
        for (const auto& [status, seconds] : spell.statuses) afflictFor(status, name, seconds);
        if (!spell.flash.empty() && spell.radius == 0) effects_->burst(spell.flash, at);
        run(spell.whenHit, name, at);
        if (spell.damage <= 0 || !here() || !target(id)) return;
        const double before = gameplay_->value(files_.magic.life, name), damage = std::min(spell.damage * factor * part, std::max(before, 0.0));
        gameplay_->setValue(files_.magic.life, before - damage, name);
        heal(damage * spell.drains);
    }

    // Where it ends. hit are those that it did something to on the way.
    void land(const std::shared_ptr<const SpellKind>& spell, double factor, const Vec3& at, const Vec3& facing, const std::set<ObjectId>& hit) {
        if (!spell->flash.empty()) effects_->burst(spell->flash, at);
        if (spell->radius > 0) reachAll(*spell, factor, at, hit);
        if (!here()) return;
        around(*spell, minus(at, times(facing, 0.3)));
        if (spell->blinks > 0 && spell->shape != SpellShape::burst) blink(at, facing);
        tell(factor);
        run(spell->whenLanded, "", at);
        if (spell->lasts > 0 && fields_.size() < mostFields) fields_.push_back({spell, factor, at, spell->lasts, spell->every});
    }
    void reachAll(const SpellKind& spell, double factor, const Vec3& at, const std::set<ObjectId>& hit) {
        if (spell.heals > 0 && here() && lengthOf(minus(scene().placement(project_->player()).position, at)) <= spell.radius + 1) heal(spell.heals * factor);
        for (const ObjectId id : targetsNear(at, spell.radius)) {
            if (hit.contains(id)) continue;
            affect(spell, factor, id, at);
            if (!here()) return;
        }
    }

    // Blocks: digging them up, and changing them into others.
    void around(const SpellKind& spell, const Vec3& at) {
        const BlockGrid* grid = blocks_->find(scene_);
        if (!grid || (spell.digs <= 0 && spell.changes.empty())) return;
        const BlockPlace middle = blockAt(at);
        const auto each = [&](double radius, const auto& what) {
            const int reach = static_cast<int>(std::floor(radius));
            int looked = 0;
            for (int dy = reach; dy >= -reach; --dy) {
                for (int dx = -reach; dx <= reach; ++dx) {
                    for (int dz = grid->flat() ? 0 : -reach; dz <= (grid->flat() ? 0 : reach); ++dz) {
                        if (std::sqrt(dx * dx + dy * dy + dz * dz) > radius + 0.1 || ++looked > mostChanged) continue;
                        what(BlockPlace{middle.x + dx, middle.y + dy, middle.z + dz});
                    }
                }
            }
        };
        if (spell.digs > 0) each(spell.digs - 1, [&](const BlockPlace& place) { (void)project_->digUp(place); });
        if (spell.changes.empty()) return;
        std::map<BlockId, BlockId> turns;
        for (const auto& [from, to] : spell.changes) {
            const BlockId made = to == "nothing" ? air : blocksNamed(grid->kinds(), to).front();
            if (from == "nothing") turns[air] = made;
            else for (const BlockId block : blocksNamed(grid->kinds(), from)) turns[block] = made;
        }
        const Vec3 player = scene().placement(project_->player()).position, half = times(physics_->body(scene_, project_->player()).size, 0.5);
        each(std::max(spell.radius, 1.0), [&](const BlockPlace& place) {
            const auto found = turns.find(grid->at(place));
            if (found == turns.end() || place.y <= grid->landscape().lowest()) return;
            // Not where the player stands.
            if (found->second != air && grid->kinds().kind(found->second).solid && std::abs(place.x - player.x) < half.x + 0.5 && std::abs(place.z - player.z) < half.z + 0.5 && std::abs(place.y + 0.5 - player.y) < half.y + 0.5) return;
            blocks_->setBlock(scene_, place, found->second);
        });
    }

    // Brings the player there, or as near as there is room.
    void blink(Vec3 to, const Vec3& facing) {
        const ObjectId player = project_->player();
        const Vec3 half = times(physics_->body(scene_, player).size, 0.5), from = scene().placement(player).position;
        to = plus(to, {facing.x * (half.x + 0.05), facing.y > 0 ? half.y + 0.05 : facing.y < 0 ? -half.y - 0.05 : 0, facing.z * (half.z + 0.05)});
        const Vec3 way = minus(to, from);
        const double far_ = lengthOf(way);
        for (double back = 0; back < far_; back += 0.25) {
            for (const double up : {0.0, 0.5, 1.0}) {
                Vec3 at = plus(from, times(way, (far_ - back) / far_));
                at.y += up;
                if (physics_->solidIn(scene_, minus(at, half), plus(at, half))) continue;
                scene().place(player, {at, scene().placement(player).turn});
                physics_->setVelocity(scene_, player, {});
                return;
            }
        }
    }

    // ---- What goes on for a while ----

    void work(double seconds) {
        std::vector<Field> now = std::move(fields_);
        fields_.clear();
        for (auto& one : now) {
            one.left -= seconds;
            if ((one.next -= seconds) <= 0 && here()) {
                one.next += one.spell->every;
                SpellKind wide = *one.spell;
                wide.radius = std::max(wide.radius, 2.0);
                if (!wide.flash.empty()) effects_->burst(wide.flash, one.at);
                reachAll(wide, one.factor, one.at, {});
            }
            if (one.left > 0) fields_.push_back(one);
        }
        if (scene_.empty()) fields_.clear();
    }
    void fade(double seconds) {
        for (auto& one : beams_) {
            if ((one.left -= seconds) <= 0 && scene().has(one.object)) scene().remove(one.object);
        }
        std::erase_if(beams_, [](const Beam& one) { return one.left <= 0; });
    }

    // Statuses. object is empty for the player.
    void last(double seconds) {
        for (const auto& [key, unused] : std::map(lasting_)) {
            const auto found = lasting_.find(key);
            if (found == lasting_.end() || !files_.statuses.contains(key.second)) continue;
            const auto& [object, status] = key;
            const PlacedObject* about = object.empty() ? nullptr : project_->find(object);
            if (!object.empty() && (!about || !scene().has(about->id))) {
                lasting_.erase(found);
                continue;
            }
            const StatusKind kind = files_.statuses.at(status);
            if ((found->second.next -= seconds) <= 0) {
                found->second.next += kind.every;
                if (!kind.effect.empty()) effects_->burst(kind.effect, scene().placement(about ? about->id : project_->player()).position);
                run(kind.commands, object);
                if (!here()) return;
            }
            const auto again = lasting_.find(key);
            if (again != lasting_.end() && (again->second.left -= seconds) <= 0) cure(status, object);
            if (!here()) return;
        }
    }
    // All that slows it down or makes it faster, together.
    void setPaces(const std::string& object) {
        if (!project_ || scene_.empty()) return;
        double pace = 1;
        for (const auto& [key, one] : lasting_) {
            if (key.first == object && files_.statuses.contains(key.second)) pace *= files_.statuses.at(key.second).pace;
        }
        const PlacedObject* about = object.empty() ? nullptr : project_->find(object);
        const ObjectId id = about ? about->id : object.empty() ? project_->player() : 0;
        if (id != 0) project_->setPaceOf(id, pace);
    }

    // ---- Helpers ----

    bool summon(const std::string& object, double seconds) {
        if (!here()) return false;
        const auto most = static_cast<std::size_t>(std::clamp(numberOf(files_.magic.helpers), 1.0, 50.0));
        while (helpers_.size() >= most) {
            const std::string first = helpers_.front().object;
            helpers_.erase(helpers_.begin());
            sendAway(first);
        }
        const double angle = between(0, 2 * std::numbers::pi);
        const Vec3 at = plus(chest(), {std::cos(angle) * followsAt, 0.5, flat() ? 0 : std::sin(angle) * followsAt});
        const ObjectId id = project_->make(object, &at);
        if (const PlacedObject* made = objectOf(id)) helpers_.push_back({made->name, seconds, 0.5});
        return true;
    }
    void sendAway(const std::string& name) {
        if (const PlacedObject* object = project_->find(name); object && scene().has(object->id)) (void)commands_->run("disappear", {scene_, project_->player(), object->id});
    }

    // They glide to what they are after, past everything in between.
    void help(double seconds) {
        std::vector<Helper> now = std::move(helpers_);
        helpers_.clear();
        double place = 0;
        for (auto& one : now) {
            one.left -= seconds;
            one.rests -= seconds;
            const PlacedObject* object = project_->find(one.object);
            if (!object || !scene().has(object->id)) continue;
            if (one.left <= 0) {
                sendAway(one.object);
                continue;
            }
            const CreatureMagic own = creature(*object);
            const ObjectId id = object->id, enemy = own.helps.empty() ? 0 : nearestTarget(scene().placement(project_->player()).position, own.sees);
            const Placement was = scene().placement(id);
            const double angle = clock_ * 0.6 + 2 * std::numbers::pi * place++ / static_cast<double>(now.size());
            Vec3 goal = enemy != 0 ? scene().placement(enemy).position : plus(chest(), {std::cos(angle) * followsAt, 0, flat() ? 0 : std::sin(angle) * followsAt});
            goal.y += own.height + std::sin(clock_ * 2.4 + place) * 0.15;
            const Vec3 way = minus(goal, was.position);
            const double far_ = lengthOf(way), stop = enemy != 0 ? own.reach * 0.7 : 0.05;
            // One that is left far behind catches up at once.
            Vec3 at = far_ > 40 ? goal : far_ > stop ? plus(was.position, times(way, std::min(own.speed * seconds, far_ - stop) / far_)) : was.position;
            Turn turn = was.turn;
            if (!flat() && std::hypot(way.x, way.z) > 0.3) turn = {0, std::atan2(way.x, way.z) * 180 / std::numbers::pi, 0};
            scene().place(id, {at, turn});
            helpers_.push_back(one);
            if (enemy == 0 || one.rests > 0 || far_ > own.reach + own.height + 0.5) continue;
            helpers_.back().rests = own.every;
            line(at, scene().placement(enemy).position, {0.85f, 0.9f, 1});
            run(own.helps, objectOf(enemy)->name, at);
            if (!here()) return;
        }
        clock_ += seconds;
    }

    // ---- Commands ----

    static std::vector<std::string> split(const std::string& text) {
        std::vector<std::string> all;
        std::istringstream pieces(text);
        for (std::string piece; std::getline(pieces, piece, '|');) all.push_back(piece);
        return all;
    }
    struct Affliction {
        std::string status, object;
        double seconds = 0;
    };
    // "burning to this for 5"
    static Affliction afflictionIn(const std::string& rest) {
        const auto to = rest.find(" to ");
        if (to == std::string::npos) throw CommandError("This needs a status and who gets it, such as 'afflict burning to this'");
        Affliction made{trimmed(rest.substr(0, to)), trimmed(rest.substr(to + 4))};
        if (const auto time = made.object.rfind(" for "); time != std::string::npos) {
            const auto seconds = numberIn(trimmed(made.object.substr(time + 5)));
            if (!seconds || *seconds <= 0) throw CommandError("This needs a number of seconds after 'for'");
            made.seconds = *seconds;
            made.object = trimmed(made.object.substr(0, time));
        }
        return made;
    }
    // The name of the object, or empty for the player. Nothing when nobody is near enough.
    [[nodiscard]] std::optional<std::string> whoIs(const std::string& text, const Doer& who) const {
        if (text == "player" || !project_) return "";
        if (text == "nearest") {
            const ObjectId id = here() ? nearestTarget(chest(), 5) : 0;
            return id == 0 ? std::nullopt : std::optional(objectOf(id)->name);
        }
        if (text == "this") {
            const PlacedObject* object = objectOf(who.object);
            return object ? std::optional(object->name) : std::nullopt;
        }
        if (!project_->find(text)) throw CommandError("There is no object named '" + text + "' here");
        return text;
    }

    void addCommands() {
        const auto needsSpell = [this](const std::string& rest) { (void)spellKind(rest); };
        const auto needsAny = [this](const std::string& rest) { (void)spellKind(rest, true); };
        commands_->add({"cast", "cast <spell>: casts it where the player points. Without a name, the one that is ready", [this](const std::string& rest, const Doer&) {
            if (rest.empty()) (void)castHand(true);
            else (void)cast(rest);
        }, [this](const std::string& rest) {
            if (!rest.empty()) (void)spellKind(rest);
        }});
        commands_->add({"ready", "ready <spell>: the one that 'cast' does next", [this](const std::string& rest, const Doer&) { makeReady(rest); }, needsSpell});
        commands_->add({"cast off hand", "cast off hand: casts the spell in the other hand", [this](const std::string&, const Doer&) { (void)castHand(false); }, {}});
        commands_->add({"cast both", "cast both: casts with both hands at once. The same spell in both can become a stronger one", [this](const std::string&, const Doer&) {
            if (numberOf(files_.magic.bothHands) > 0 || (!inHand(true).empty() && spellKind(inHand(true)).hands == 2)) (void)castBoth();
            else interface_->say(interface_->translate("You cannot cast with both hands at once yet"));
        }, {}});
        commands_->add({"ready off hand", "ready off hand <spell>: puts a spell into the other hand. Without one, that hand is empty again", [this](const std::string& rest, const Doer&) { putInHand(rest, false); }, [this](const std::string& rest) {
            if (!rest.empty()) (void)spellKind(rest);
        }});
        commands_->add({"next off spell", "next off spell: puts another spell into the other hand, of those that were ready before", [this](const std::string&, const Doer&) { nextOff(); }, {}});
        commands_->add({"next spell", "next spell: makes another one ready, of those that were ready before", [this](const std::string&, const Doer&) {
            if (recent_.size() < 2) return;
            std::rotate(recent_.begin(), recent_.begin() + 1, recent_.end());
            makeReady(recent_.front());
        }, {}});
        commands_->add({"cast page", "cast page: casts the scroll in the grimoire that is open", [this](const std::string&, const Doer&) { (void)castPage(); }, {}});
        commands_->add({"next page", "next page: opens the grimoire at another scroll", [this](const std::string&, const Doer&) {
            const auto open = openPages();
            if (open.empty()) return;
            const auto found = std::find(open.begin(), open.end(), page_);
            page_ = found == open.end() || found + 1 == open.end() ? open.front() : *(found + 1);
        }, {}});
        commands_->add({"grimoire", "grimoire: shows the scrolls in it, and those that can go in", [this](const std::string&, const Doer&) { showGrimoire(); }, {}});
        commands_->add({"read scroll", "read scroll <spell>: into the grimoire, or cast at once", [this](const std::string& rest, const Doer&) { showScroll(rest); }, [this](const std::string& rest) {
            if (spellKind(rest).scroll.empty()) throw CommandError("[spell " + rest + "] has no 'scroll'");
        }});
        commands_->add({"ray", "ray <school>: shows a ray from this creature to the player, such as for a wizard who attacks", [this](const std::string& rest, const Doer& who) {
            if (!here() || !scene().has(who.object)) return;
            Vec3 from = scene().placement(who.object).position;
            from.y += physics_->body(scene_, who.object).size.y * 0.2;
            line(from, chest(), files_.schools.at(rest).color);
        }, [this](const std::string& rest) {
            if (!files_.schools.contains(rest)) throw CommandError("There is no [school " + rest + "]");
        }});
        commands_->add({"learn", "learn <spell>: the player knows it from now on. Also for a [rune]", [this](const std::string& rest, const Doer&) { learn(rest); }, needsAny});
        commands_->add({"forget spell", "forget spell <name>: takes away one that the player made or learned", [this](const std::string& rest, const Doer&) { forget(rest); }, {}});
        commands_->add({"spells", "spells: shows the spells that the player knows", [this](const std::string&, const Doer&) { showSpells(); }, {}});
        commands_->add({"make spell", "make spell: opens the menu where runes become a spell", [this](const std::string&, const Doer&) { showMaking(); }, {}});
        commands_->add({"afflict", "afflict <status> to <this, player, nearest or an object>: starts a [status]. Add 'for 5' for so many seconds", [this](const std::string& rest, const Doer& who) {
            const Affliction made = afflictionIn(rest);
            if (const auto object = whoIs(made.object, who)) afflict(made.status, *object, made.seconds);
        }, [this](const std::string& rest) { (void)statusKind(afflictionIn(rest).status); }});
        commands_->add({"cure", "cure <status>: ends a [status] of the player. 'cure all' ends every one", [this](const std::string& rest, const Doer&) {
            for (const auto& [name, kind] : std::map(files_.statuses)) {
                if (rest == "all" || rest == name) cure(name, "");
            }
        }, [this](const std::string& rest) {
            if (rest != "all") (void)statusKind(rest);
        }});
        commands_->add({"summon", "summon <object> for <seconds>: a helper that stays with the player", [this](const std::string& rest, const Doer&) {
            const auto [object, seconds] = helperIn(rest);
            (void)summon(object, seconds);
        }, [](const std::string& rest) { (void)helperIn(rest); }});
        commands_->add({"mark", "mark: remembers this place for 'recall'", [this](const std::string&, const Doer&) {
            if (here()) marked_ = {scene_, scene().placement(project_->player()).position};
        }, {}});
        commands_->add({"recall", "recall: back to the place of 'mark'", [this](const std::string&, const Doer&) {
            if (!here()) return;
            if (!marked_ || marked_->first != scene_) return interface_->say(interface_->translate("You have not marked a place here"));
            scene().place(project_->player(), {marked_->second, scene().placement(project_->player()).turn});
            physics_->setVelocity(scene_, project_->player(), {});
        }, {}});
        commands_->addReader([this](const std::string& name, const Doer& who) -> std::optional<std::string> {
            if (files_.spells.empty() && files_.runes.empty() && files_.pools.empty() && files_.statuses.empty()) return std::nullopt;
            if (name == "spell") return interface_->translate(inHand(true).empty() ? "None" : spellKind(inHand(true)).title);
            if (name == "page") {
                const std::string open = onPage();
                return interface_->translate(open.empty() ? "None" : spellKind(open).title);
            }
            if (name == "off spell") return interface_->translate(inHand(false).empty() ? "None" : spellKind(inHand(false)).title);
            if (name == "off spell cost") return inHand(false).empty() ? "" : costsOf(spellKind(inHand(false)));
            if (name == "page cost") return isSpell(page_) ? costsOf(spellKind(page_)) : "";
            if (name == "scrolls in grimoire") return std::to_string(openPages().size());
            if (name == "spell wait") return textOf(std::ceil(rests_.contains("main|" + ready_) ? rests_.at("main|" + ready_) : 0));
            if (name == "spell cost") return inHand(true).empty() ? "" : costsOf(spellKind(inHand(true)));
            if (name == "helpers") return std::to_string(helpers_.size());
            if (name == "statuses") {
                std::string all;
                for (const auto& [key, one] : lasting_) {
                    if (key.first.empty()) all += (all.empty() ? "" : ", ") + interface_->translate(statusKind(key.second).title) + " " + textOf(std::ceil(one.left));
                }
                return all;
            }
            if (name.starts_with("most ") && files_.pools.contains(name.substr(5))) return textOf(std::round(most(name.substr(5))));
            if (name.starts_with("knows ") && (isSpell(name.substr(6)) || files_.runes.contains(name.substr(6)))) return knows(name.substr(6)) ? "yes" : "no";
            if (name.starts_with("status ")) {
                const std::string status = name.substr(7);
                const auto of = status.find(" of this");
                if (!files_.statuses.contains(status.substr(0, of))) return std::nullopt;
                const PlacedObject* object = of == std::string::npos ? nullptr : objectOf(who.object);
                return has(status.substr(0, of), object ? object->name : "") ? "yes" : "no";
            }
            return std::nullopt;
        });
    }
    static std::pair<std::string, double> helperIn(const std::string& rest) {
        const auto time = rest.rfind(" for ");
        const auto seconds = time == std::string::npos ? std::nullopt : numberIn(trimmed(rest.substr(time + 5)));
        if (!seconds || *seconds <= 0) throw CommandError("This needs an object and seconds, such as 'summon wisp for 60'");
        return {trimmed(rest.substr(0, time)), *seconds};
    }

    // ---- Menus ----

    [[nodiscard]] std::string costsOf(const SpellKind& spell) const {
        std::string all;
        for (const auto& cost : spell.costs) all += (all.empty() ? "" : ", ") + textOf(std::round(costNow(spell, cost) * 10) / 10) + " " + titleOf(cost.name);
        return all;
    }
    // What it does, in words.
    [[nodiscard]] std::vector<MenuDetail> about(const SpellKind& spell) const {
        using Look = MenuDetail::Look;
        const auto say = [this](const std::string& text) { return interface_->translate(text); };
        const auto round = [](double number) { return textOf(std::round(number * 10) / 10); };
        const double factor = factorOf(spell);
        std::vector<MenuDetail> all{{Look::title, say(spell.title)}};
        const auto add = [&](const std::string& text) { all.push_back({Look::usual, text}); };
        if (!spell.text.empty()) add(say(spell.text));
        all.push_back({});
        if (spell.part != SpellKind::Part::change && spell.part != SpellKind::Part::act) {
            const std::map<SpellShape, std::string> shapes{{SpellShape::self, "On yourself"}, {SpellShape::touch, "By touch"}, {SpellShape::bolt, "Flies"}, {SpellShape::beam, "Hits at once"}, {SpellShape::burst, "All around you"}, {SpellShape::rain, "Falls from above"}};
            add(say(shapes.at(spell.shape)) + (spell.count > 1 ? ", " + std::to_string(spell.count) + " " + say("times") : ""));
        }
        if (spell.damage > 0) add(round(spell.damage * factor) + " " + say("damage"));
        if (spell.heals > 0) add(say("Heals") + " " + round(spell.heals * factor));
        if (spell.drains > 0) add(say("Gives you") + " " + round(spell.drains * 100) + "% " + say("of the damage as health"));
        if (spell.radius > 0) add(round(spell.radius) + " " + say("meters wide"));
        if (spell.lasts > 0) add(say("Stays for") + " " + round(spell.lasts) + " " + say("seconds"));
        if (spell.jumps > 0) add(say("Goes on to more creatures") + ": " + std::to_string(spell.jumps));
        if (spell.pierces > 0) add(say("Goes through creatures") + ": " + std::to_string(spell.pierces));
        if (spell.homes) add(say("Finds its target"));
        if (spell.blinks > 0) add(say("Brings you up to") + " " + round(spell.blinks) + " " + say("meters"));
        if (spell.digs > 0) add(say("Digs"));
        if (!spell.summons.empty()) add(say("Helps you for") + " " + round(spell.stays) + " " + say("seconds"));
        for (const auto& [status, seconds] : spell.statuses) {
            const StatusKind& kind = statusKind(status);
            add(say(kind.title) + ", " + round(seconds > 0 ? seconds : seconds < 0 ? -seconds * kind.lasts : kind.lasts) + " " + say("seconds"));
        }
        if (spell.part == SpellKind::Part::change || spell.part == SpellKind::Part::form) {
            const auto times = [&](double number, const std::string& what) {
                if (number != 1) add(say(what) + " x" + round(number));
            };
            times(spell.stronger, "Strength");
            times(spell.wider, "Width");
            times(spell.longer, "Time");
            times(spell.further, "Reach");
            times(spell.dearer, "Costs");
            if (spell.more > 0) add("+" + std::to_string(spell.more) + " " + say("at once"));
        }
        all.push_back({});
        for (const auto& cost : spell.costs) {
            const double need = costNow(spell, cost), have = isItem(cost.name) ? gameplay_->count(cost.name) : gameplay_->value(cost.name);
            all.push_back({have >= need ? Look::good : Look::bad, titleOf(cost.name) + "   " + round(need) + "   (" + say("you have") + " " + textOf(std::floor(have)) + ")"});
        }
        if (const SchoolKind* school = schoolOf(spell); school && !school->skill.empty() && spell.level > 0) all.push_back({levelOf(school->skill) >= spell.level ? Look::good : Look::bad, say("Needs level") + " " + textOf(spell.level) + "   (" + say("you have") + " " + textOf(levelOf(school->skill)) + ")"});
        if (spell.hands == 2) add(say(spell.book ? "Needs both hands and a grimoire" : "Needs both hands"));
        if (spell.castTime > 0) add(say("Takes") + " " + round(spell.castTime) + " " + say("seconds"));
        if (spell.wait > 0) add(say("Rests for") + " " + round(spell.wait) + " " + say("seconds"));
        return all;
    }

    void showSpells() {
        MenuData menu{.title = interface_->translate("Spells")};
        menu.refill = [this](MenuData& data) {
            data.choices.clear();
            std::vector<std::tuple<std::string, double, std::string>> order;
            for (const auto& name : known()) {
                if (!byHand(name)) continue;
                const SpellKind& spell = spellKind(name);
                const SchoolKind* school = schoolOf(spell);
                order.push_back({own_.contains(name) ? "Your own" : school ? school->title : "Other", spell.level, name});
            }
            std::sort(order.begin(), order.end());
            for (const auto& [school, level, name] : order) {
                MenuChoice line{interface_->translate(spellKind(name).title), [this, name] {
                    if (spellKind(name).hands == 2) makeReady(name);
                    else showHands(name);
                }, true, {school}};
                line.details = [this, name] { return isSpell(name) ? about(spellKind(name)) : std::vector<MenuDetail>{}; };
                line.value = [this, name] { 
                    const bool main = name == ready_, off = name == inHand(false);
                    return main && off ? interface_->translate("Both hands") : main ? interface_->translate("Main hand") : off ? interface_->translate("Off hand") : "";
                };
                // It can be made ready before there is enough for it.
                line.dim = schoolOf(spellKind(name)) && levelOf(schoolOf(spellKind(name))->skill) < spellKind(name).level;
                data.choices.push_back(std::move(line));
            }
            data.text = data.choices.empty() ? interface_->translate("You know no spells yet") : interface_->translate("Ready") + ": " + (ready_.empty() ? interface_->translate("None") : interface_->translate(spellKind(ready_).title));
            if (!files_.runes.empty()) {
                MenuChoice making{interface_->translate("Make a spell"), [this] { showMaking(); }, true};
                making.details = [this] { return std::vector<MenuDetail>{{MenuDetail::Look::title, interface_->translate("Make a spell")}, {MenuDetail::Look::usual, interface_->translate(files_.magic.writing.empty() ? "Put runes together to a spell of your own" : "Put glyphs together, and write the spell on a scroll")}}; };
                making.last = true;
                data.choices.push_back(std::move(making));
            }
            if (numberOf(files_.magic.pages) >= 1 || !pages_.empty()) {
                MenuChoice book{interface_->translate("Grimoire"), [this] { showGrimoire(); }, true};
                book.last = true;
                data.choices.push_back(std::move(book));
            }
        };
        interface_->open(std::move(menu));
    }

    // Which hand a spell goes into.
    void showHands(const std::string& name) {
        MenuData menu{.title = interface_->translate(spellKind(name).title)};
        menu.choices.push_back({interface_->translate("Main hand"), [this, name] { putInHand(name, true); }});
        menu.choices.push_back({interface_->translate("Off hand"), [this, name] { putInHand(name, false); }});
        menu.choices.push_back({interface_->translate("Both hands"), [this, name] {
            putInHand(name, true);
            putInHand(name, false);
        }});
        interface_->open(std::move(menu));
    }
    void nextOff() {
        std::vector<std::string> all;
        for (const auto& name : known()) if (byHand(name) && spellKind(name).hands == 1) all.push_back(name);
        if (all.empty()) return;
        const auto found = std::find(all.begin(), all.end(), off_);
        putInHand(found == all.end() || found + 1 == all.end() ? all.front() : *(found + 1), false);
    }

    // One scroll: into the grimoire, or gone in a single cast.
    void showScroll(const std::string& name) {
        const SpellKind& spell = spellKind(name);
        MenuData menu{.title = interface_->translate(spell.title)};
        for (const auto& detail : about(spell)) {
            if (detail.look != MenuDetail::Look::title) menu.text += (menu.text.empty() ? "" : "\n") + detail.text;
        }
        MenuChoice in{interface_->translate("Put it into the grimoire"), [this, name] {
            if (!putIn(name)) interface_->say(interface_->translate("There is no free page"));
        }, true};
        in.dim = !roomFor(name);
        menu.choices.push_back(std::move(in));
        menu.choices.push_back({interface_->translate("Cast it now. The scroll burns"), [this, name] { burning_ = name; }, true});
        interface_->open(std::move(menu));
    }
    void showGrimoire() {
        MenuData menu{.title = interface_->translate("Grimoire"), .tabs = {"Pages", "Scrolls"}};
        menu.refill = [this](MenuData& data) {
            data.choices.clear();
            const double room = std::floor(numberOf(files_.magic.pages));
            data.text = room < 1 ? interface_->translate("You hold no grimoire") : std::to_string(openPages().size()) + " / " + textOf(room);
            const auto line = [&](const std::string& name, std::function<void()> chosen, bool closes) {
                MenuChoice made{interface_->translate(spellKind(name).title), std::move(chosen), closes};
                made.details = [this, name] { return isSpell(name) ? about(spellKind(name)) : std::vector<MenuDetail>{}; };
                return made;
            };
            if (data.tab == 0) {
                for (const auto& name : openPages()) {
                    MenuChoice made = line(name, [this, name] { page_ = name; }, false);
                    made.value = [this, name] { return name == page_ ? "\xE2\x97\x8F" : ""; };
                    data.choices.push_back(std::move(made));
                }
                if (std::find(pages_.begin(), pages_.end(), page_) != pages_.end()) {
                    MenuChoice out{interface_->translate("Take out") + ": " + interface_->translate(spellKind(page_).title), [this] { takeOut(page_); }, false};
                    out.last = true;
                    data.choices.push_back(std::move(out));
                }
                return;
            }
            for (const auto& [name, spell] : files_.spells) {
                if (const int count = spell.scroll.empty() ? 0 : gameplay_->count(spell.scroll); count > 0) {
                    MenuChoice made = line(name, [this, name] { showScroll(name); }, true);
                    made.value = [count] { return "x" + std::to_string(count); };
                    data.choices.push_back(std::move(made));
                }
            }
            for (const auto& [name, made] : own_) {
                if (made.spell.book && std::find(pages_.begin(), pages_.end(), name) == pages_.end()) data.choices.push_back(line(name, [this, name] { showScroll(name); }, true));
            }
        };
        interface_->open(std::move(menu));
    }
    // After the menu is closed, because spells need the game to go on.
    void burnNow() {
        const std::string name = std::exchange(burning_, "");
        if (!isSpell(name)) return;
        const bool own = own_.contains(name);
        if ((!own && gameplay_->count(spellKind(name).scroll) < 1) || !burn(name)) return;
        if (own) forget(name);
        else (void)gameplay_->give(spellKind(name).scroll, -1);
    }

    [[nodiscard]] std::optional<SpellKind> together(const std::string& title, const std::vector<std::string>& runes) const {
        std::vector<const SpellKind*> all;
        for (const auto& name : runes) {
            const auto found = files_.runes.find(name);
            if (found == files_.runes.end()) return std::nullopt;
            all.push_back(&found->second);
        }
        std::stable_sort(all.begin(), all.end(), [](const SpellKind* a, const SpellKind* b) { return a->part < b->part; });
        const double most = std::max(numberOf(files_.magic.parts), 1.0);
        for (const auto part : {SpellKind::Part::act, SpellKind::Part::change}) {
            if (std::count_if(all.begin(), all.end(), [&](const SpellKind* one) { return one->part == part; }) > most) return std::nullopt;
        }
        auto made = joined(title, all);
        if (made) made->book = !files_.magic.writing.empty();
        return made;
    }
    // Their runes can say something else after the files changed.
    void remake() {
        for (auto& [name, made] : own_) {
            std::vector<const SpellKind*> all;
            for (const auto& rune : made.runes) {
                if (const auto found = files_.runes.find(rune); found != files_.runes.end()) all.push_back(&found->second);
            }
            std::stable_sort(all.begin(), all.end(), [](const SpellKind* a, const SpellKind* b) { return a->part < b->part; });
            const auto spell = all.size() == made.runes.size() ? joined(name, all) : std::nullopt;
            made.spell = spell.value_or(SpellKind{});
            made.spell.book = !files_.magic.writing.empty();
        }
        std::erase_if(own_, [](const auto& one) { return one.second.spell.name.empty(); });
        std::erase_if(own_, [&](const auto& one) { return files_.spells.contains(one.first); });
    }

    void showMaking() {
        making_ = {};
        making_.title = interface_->translate("My spell") + (own_.empty() ? "" : " " + std::to_string(own_.size() + 1));
        MenuData menu{.title = interface_->translate("Make a spell")};
        menu.refill = [this](MenuData& data) {
            using Part = SpellKind::Part;
            data.choices.clear();
            const int most = static_cast<int>(std::max(numberOf(files_.magic.parts), 1.0));
            const auto spell = together(making_.title, making_.runes);
            std::string written;
            for (const auto& cost : files_.magic.writing) written += (written.empty() ? "\n" + interface_->translate("Writing it needs") + " " : ", ") + textOf(cost.count) + " " + titleOf(cost.name);
            data.text = spell ? costsOf(*spell) + written : interface_->translate("Pick how it goes, and what it does");
            const auto count = [this](Part part) { return std::count_if(making_.runes.begin(), making_.runes.end(), [&](const std::string& name) { return files_.runes.at(name).part == part; }); };
            for (const auto& [part, path] : {std::pair{Part::form, "How it goes"}, {Part::act, "What it does"}, {Part::change, "Changes"}}) {
                std::vector<std::pair<double, std::string>> order;
                for (const auto& [name, rune] : files_.runes) {
                    if (rune.part == part && knows(name)) order.push_back({rune.level, name});
                }
                std::sort(order.begin(), order.end());
                for (const auto& [level, name] : order) {
                    const bool in = std::find(making_.runes.begin(), making_.runes.end(), name) != making_.runes.end();
                    MenuChoice line{interface_->translate(files_.runes.at(name).title), [this, name, in, part = part] {
                        if (in) return (void)std::erase(making_.runes, name);
                        // There is only one way that it goes.
                        if (part == Part::form) std::erase_if(making_.runes, [&](const std::string& one) { return files_.runes.at(one).part == Part::form; });
                        making_.runes.push_back(name);
                    }, false, {path}};
                    line.value = [in] { return in ? "\xE2\x9C\x93" : ""; };
                    line.details = [this, name] { return files_.runes.contains(name) ? about(files_.runes.at(name)) : std::vector<MenuDetail>{}; };
                    line.dim = !in && part != Part::form && count(part) >= most;
                    data.choices.push_back(std::move(line));
                }
            }
            MenuChoice name{interface_->translate("Name"), {}, false};
            name.value = [this] { return making_.title; };
            name.typed = [this](const std::string& text) {
                making_.title = text;
                std::erase(making_.title, '|');
            };
            name.longest = 24;
            name.last = true;
            data.choices.push_back(std::move(name));
            MenuChoice done{interface_->translate("Make it"), [this] {
                if (make(making_.title, making_.runes)) {
                    interface_->close();
                    interface_->say(interface_->translate(files_.magic.writing.empty() ? "Ready" : "Written") + ": " + trimmed(making_.title));
                } else {
                    const bool enough = std::all_of(files_.magic.writing.begin(), files_.magic.writing.end(), [this](const Cost& cost) { return gameplay_->count(cost.name) >= static_cast<int>(cost.count); });
                    interface_->say(interface_->translate(enough ? "Give it another name" : "You have too little to write it with"));
                }
            }, false};
            done.dim = !spell;
            done.last = true;
            done.details = [this] {
                const auto made = together(making_.title, making_.runes);
                return made ? about(*made) : std::vector<MenuDetail>{{MenuDetail::Look::bad, interface_->translate("Pick how it goes, and what it does")}};
            };
            data.choices.push_back(std::move(done));
        };
        interface_->open(std::move(menu));
    }
    void forget(const std::string& name) {
        if (own_.erase(name) == 0 && !files_.spells.contains(name)) throw CommandError("There is no spell named '" + name + "'");
        known_.erase(name);
        std::erase(recent_, name);
        std::erase(pages_, name);
        if (page_ == name) page_ = pages_.empty() ? "" : pages_.front();
        if (off_ == name) off_.clear();
        if (ready_ == name) ready_ = recent_.empty() ? "" : recent_.front();
    }

    // ---- The end ----

    double between(double low, double high) { return std::uniform_real_distribution<double>(low, high)(random_); }

    void forgetScene() {
        if (!scene_.empty()) {
            if (Scene* now = world_->findScene(scene_)) {
                for (const auto& one : bolts_) {
                    if (now->has(one.object)) now->remove(one.object);
                }
                for (const auto& one : beams_) {
                    if (now->has(one.object)) now->remove(one.object);
                }
            }
        }
        bolts_.clear();
        fields_.clear();
        beams_.clear();
        helpers_.clear();
        casting_.clear();
        streams_.clear();
        std::erase_if(lasting_, [](const auto& one) { return !one.first.first.empty(); });
    }
    void forgetPlayer() {
        known_.clear();
        own_.clear();
        ready_.clear();
        off_.clear();
        recent_.clear();
        pages_.clear();
        page_.clear();
        burning_.clear();
        rests_.clear();
        lasting_.clear();
        helpers_.clear();
        pauses_.clear();
        marked_.reset();
        making_ = {};
    }

    MagicFiles files_;
    std::set<std::string> known_;              // that were learned
    std::map<std::string, Own> own_;           // spells the player made, by title
    std::string ready_, off_;                  // in the main hand, and in the other one
    std::vector<std::string> recent_;          // that were ready, the last one first
    std::vector<std::string> pages_;           // spells of the scrolls in the grimoire
    std::string page_;                         // the one that is open
    std::string burning_;                      // a scroll to cast when the menu is closed
    std::map<std::string, Stream> streams_;    // by where they come from: main, off, both or page
    std::map<std::string, double> rests_;      // seconds until a spell can be cast again, by hand and spell
    std::map<std::string, double> pauses_;     // of pools, before they fill again
    std::map<std::string, std::pair<std::shared_ptr<const SpellKind>, double>> casting_; // by where it comes from, and the seconds left
    std::vector<Bolt> bolts_;
    std::vector<Field> fields_;
    std::vector<Beam> beams_;
    std::map<std::pair<std::string, std::string>, Lasting> lasting_; // by object and status
    std::vector<Helper> helpers_;
    std::optional<std::pair<std::string, Vec3>> marked_; // a scene, and a place in it
    struct {
        std::string title;
        std::vector<std::string> runes;
    } making_;
    bool filling_ = false;
    double clock_ = 0;
    std::string scene_;
    std::mt19937 random_{std::random_device{}()};
    Platform* platform_ = nullptr;
    World* world_ = nullptr;
    Physics* physics_ = nullptr;
    Rendering* rendering_ = nullptr;
    Blocks* blocks_ = nullptr;
    Audio* audio_ = nullptr;
    Input* input_ = nullptr;
    Effects* effects_ = nullptr;
    Commands* commands_ = nullptr;
    Interface* interface_ = nullptr;
    Gameplay* gameplay_ = nullptr;
    Skills* skills_ = nullptr;
    GameParts* parts_ = nullptr;
    Project* project_ = nullptr;
    MessageBus* messages_ = nullptr;
    Subscription changes_, rays_;
};

} // namespace

std::unique_ptr<Module> makeMagic() { return std::make_unique<MagicModule>(); }

} // namespace accursed
