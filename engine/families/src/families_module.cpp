// Made by AI
#include "accursed/families/families.hpp"

#include <algorithm>
#include <cmath>
#include <map>
#include <random>
#include <set>
#include <utility>

#include "accursed/commands/commands.hpp"
#include "accursed/gameplay/gameplay.hpp"
#include "accursed/interface/interface.hpp"
#include "accursed/kernel/kernel.hpp"
#include "accursed/looks/looks.hpp"
#include "accursed/network/network.hpp"
#include "accursed/people/people.hpp"
#include "accursed/project/project.hpp"
#include "accursed/towns/towns.hpp"
#include "accursed/world/world_module.hpp"
#include "family_files.hpp"

namespace accursed {

namespace {

// ---- Numbers worth changing ----
constexpr double looksEvery = 1;       // seconds between two looks for new villages and days
constexpr int firstChild = 5000;       // the number of the first child in a village. Travelers begin at 100000
constexpr int firstTraveler = 100000;
constexpr int grownUp = 18;            // years
constexpr int olderThan = 18;          // years between parents and children, in families that were always there
constexpr int closeInAge = 15;         // years between two who marry by themselves
constexpr int partnersWithin = 25;     // years between two of a couple who always lived there
constexpr double sameHouse = 12;       // blocks between beds
constexpr double hearsWithin = 120;    // blocks at which players hear of a wedding or a birth
constexpr double villageReach = 90;    // blocks around a village that belong to it
constexpr double partingCosts = 50;    // hearts
constexpr int mostFinds = 8;           // that a child keeps until somebody asks
constexpr int adoptedAt = 4;           // years
constexpr std::size_t longestName = 24;
constexpr const char* channel = "families";
constexpr const char* menuName = "AI_family";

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
std::string villageOf(const std::string& person) { return person.substr(0, person.rfind(' ')); }
int numberOf(const std::string& person) { return static_cast<int>(numberIn(person.substr(person.rfind(' ') + 1)).value_or(0)); }
bool isPlayer(const std::string& who) { return who.starts_with("@"); }
// Texts keep their parts apart with these.
std::string withoutMarks(std::string text) {
    std::erase_if(text, [](char c) { return c == ';' || c == '|' || c == '^' || c == '/' || c == '~' || c == ',' || static_cast<unsigned char>(c) < 32; });
    return trimmed(text);
}

struct Bond {
    std::string step, with; // courting, promised or married, and who
};
struct Child {
    double born = 0;        // the day
    int from = 0;           // years on that day
    bool woman = false;
    std::string first, family, looks, job, parent, other;
    BlockPlace bed;
};

class FamiliesModule final : public Module, public Families, public GamePart, public TalkPart {
public:
    ModuleInfo info() const override {
        return {"AI_accursed-families", {0, 1}, {{"families", {1, 2}}},
                {{"world", {1, 0}}, {"commands", {1, 0}}, {"interface", {1, 0}}, {"gameplay", {1, 0}}, {"looks", {1, 1}}, {"network", {1, 3}}, {"people", {1, 1}}, {"towns", {1, 0}}, {"game parts", {1, 2}}}};
    }

    void start(Kernel& kernel) override {
        world_ = &kernel.get<World>();
        commands_ = &kernel.get<Commands>();
        interface_ = &kernel.get<Interface>();
        gameplay_ = &kernel.get<Gameplay>();
        looks_ = &kernel.get<Looks>();
        network_ = &kernel.get<Network>();
        people_ = &kernel.get<People>();
        towns_ = &kernel.get<Towns>();
        parts_ = &kernel.get<GameParts>();
        parts_->add(*this);
        people_->addPart(*this);
        heard_ = kernel.messages().subscribe<ChannelHeard>([this](const ChannelHeard& message) {
            if (message.channel == channel && project_ && files_.there) guest() ? fromHost(message.text) : fromGuest(message.from, message.text);
        });
        arrived_ = kernel.messages().subscribe<GuestArrived>([this](const GuestArrived& guest) {
            for (const auto& [key, value] : lines()) {
                if (isShared(key)) network_->send(channel, "set;" + key + ";" + value, guest.number);
            }
        });
        const auto alone = [](const std::string& rest) {
            if (!rest.empty()) throw CommandError("'" + rest + "' does not belong here");
        };
        commands_->add({"family", "family: shows the family of the player, and those of the village", [this](const std::string&, const Doer&) { open(); }, alone});
        commands_->add({"adopt", "adopt: a child without a home comes to live where the player stands, near a village", [this](const std::string&, const Doer&) {
            if (!files_.there || !project_) return;
            if (guest()) network_->send(channel, "adopt");
            else adopt("");
        }, alone});
        commands_->add({"call family", "call family: the partner and the children of the player come along", [this](const std::string&, const Doer&) {
            if (!files_.there || !project_) return;
            if (guest()) network_->send(channel, "call");
            else call("");
        }, alone});
        commands_->addReader([this](const std::string& name, const Doer& doer) -> std::optional<std::string> {
            if (!files_.there || (name != "partner" && name != "bond" && name != "married")) return std::nullopt;
            if (name == "married") return bondOf(me()).step == "married" ? "yes" : "no";
            const auto person = people_->who(doer.object);
            const Bond bond = person ? bondOf(person->id) : Bond{};
            if (name == "partner") return bond.with == me() ? "yes" : "no";
            if (person && (children_.contains(person->id) || isKin(person->id, me()))) return "family";
            return bond.with == me() ? bond.step : "none";
        });
        kernel.provide<Families>(*this);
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

    Relatives of(const std::string& person) const override {
        const Bond bond = bondOf(person);
        Relatives made{.partner = bond.with, .bond = bond.step, .parents = {}, .children = {}};
        const auto [a, b] = parentsOf(person);
        for (const auto& one : {a, b}) {
            if (!one.empty()) made.parents.push_back(one);
        }
        for (const auto& [id, both] : parents_) {
            if (both.first == person || both.second == person) made.children.push_back(id);
        }
        for (const auto& [id, child] : children_) {
            if (child.parent == person || child.other == person) made.children.push_back(id);
        }
        return made;
    }
    std::string born(const std::string& parent, const std::string& other) override {
        const auto first = people_->person(parent);
        if (!files_.there || guest() || !first) return "";
        const bool woman = roll() < 0.5;
        Child made = somebodyNew(woman, 0);
        made.parent = parent;
        made.other = other;
        made.family = first->family;
        made.bed = first->home;
        std::vector<std::string> faces{first->looks};
        if (const auto second = isPlayer(other) ? std::nullopt : people_->person(other)) faces.push_back(second->looks);
        else if (other == me()) {
            // A player has a race when the game lets them choose one.
            const std::string race = commands_->read("race", {}).value_or("");
            faces.push_back(looks_->chosen() + (race.empty() ? "" : ";race=" + race));
        }
        made.looks = mixed(made.looks, faces);
        const std::string id = add(villageOf(parent), std::move(made));
        if (first->moved) people_->setHome(id, first->home);
        return id;
    }
    void open() override {
        if (!files_.there || !project_) return;
        MenuData menu{.title = interface_->translate("Family"), .text = "", .choices = {}, .name = menuName};
        menu.tabs = {interface_->translate("My family"), interface_->translate("The village")};
        menu.refill = [this](MenuData& data) { data.choices.clear(); data.tab == 0 ? fillOwn(data) : fillVillage(data); };
        interface_->open(std::move(menu));
    }

    // ---- As a part of the game ----

    std::vector<std::string> sections() const override { return {"families", "chore"}; }
    void load(const GameData& game) override {
        FamilyFiles files = readFamilies(game);
        const auto all = looks_->choices();
        for (const auto& look : files.families.inherits) {
            if (std::none_of(all.begin(), all.end(), [&](const auto& one) { return one.first == look; })) throw ProjectError(files.families.file, files.families.line, "There is no [look " + look + "]");
        }
        files_ = std::move(files);
    }
    void check(const GameData&) override {
        if (!files_.there) return;
        const auto checked = [&](const std::string& line, const std::string& file, int at) {
            try {
                if (!line.empty()) commands_->check(line);
            } catch (const std::exception& problem) {
                throw ProjectError(file, at, problem.what());
            }
        };
        const FamilyKind& kind = files_.families;
        checked(kind.whenMarried, kind.file, kind.line);
        for (const auto& chore : files_.chores) {
            for (const auto& gives : chore.gives) checked(gives, chore.file, chore.line);
        }
        for (const auto* list : {&kind.courts.gifts, &kind.promises.gifts, &kind.weds.gifts, &kind.partsWith, &kind.pairsWith}) {
            for (const auto& name : *list) {
                if (!gameplay_->items().contains(name)) throw ProjectError(kind.file, kind.line, "There is no [item " + name + "]");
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
        if (guest()) return;
        for (const auto& [key, value] : lines()) to["families"][key] = value;
    }
    void restore(const SaveData& from) override {
        forget();
        const auto found = from.find("families");
        if (found == from.end()) return;
        for (const auto& [key, value] : found->second) read(key, value);
    }
    void tick(double seconds) override {
        if (!files_.there || !project_ || scene_.empty() || project_->paused()) return;
        time_ += seconds;
        if (!guest()) {
            for (auto& [id, chore] : chores_) chore.second += seconds;
        }
        if ((untilLook_ -= seconds) > 0) return;
        untilLook_ = looksEvery;
        if (!guest()) {
            for (const auto& village : people_->villages()) {
                if (seen_.insert(village).second) findFamilies(village);
            }
        }
        bringUp();
        if (guest()) return;
        const long long now = today();
        if (day_ < 0 || day_ > now) day_ = now;
        // Nobody marries while nobody plays, so days that went by at once are only one here.
        if (day_ != now) countDay(now);
        day_ = now;
    }

    // ---- Taking part in talking ----

    std::optional<Answer> given(const Person& person, const std::string& player, const std::string& item) override {
        if (!files_.there) return std::nullopt;
        const FamilyKind& kind = files_.families;
        const std::string who = "@" + player;
        if (isOneOf(item, kind.partsWith)) {
            if (bondOf(person.id).with != who) return std::nullopt;
            part(person, player);
            return Answer{pick(kind.parted), true};
        }
        if (isOneOf(item, kind.pairsWith)) return pairs(person, player);
        const FamilyStep* step = isOneOf(item, kind.weds.gifts) ? &kind.weds : isOneOf(item, kind.promises.gifts) ? &kind.promises : isOneOf(item, kind.courts.gifts) ? &kind.courts : nullptr;
        if (!step) return std::nullopt;
        const Bond has = bondOf(person.id), own = bondOf(who);
        // Never with children, with anybody of the family, or with somebody who grew up here.
        if (person.age < grownUp || children_.contains(person.id) || isKin(person.id, who)) return Answer{pick(kind.tooSoon)};
        if ((!has.with.empty() && has.with != who) || (!own.with.empty() && own.with != person.id) || numberOf(person.id) >= firstTraveler) return Answer{pick(kind.taken)};
        // A second bunch of flowers is a gift like any other.
        if (step == &kind.courts && !has.step.empty()) return std::nullopt;
        const bool ready = step == &kind.courts || (step == &kind.promises && (has.step == "courting" || kind.courts.gifts.empty())) || (step == &kind.weds && (has.step == "promised" || (kind.promises.gifts.empty() && (has.step == "courting" || kind.courts.gifts.empty()))));
        if (has.step == "married" || !ready || people_->heartsFor(person.id, player) < step->needs) return Answer{pick(kind.tooSoon)};
        bind(person.id, who, step == &kind.courts ? "courting" : step == &kind.promises ? "promised" : "married");
        if (step == &kind.weds) {
            runFor(player, "married");
            announce(nameOf(person.id, "") + " " + interface_->translate("and") + " " + (player.empty() ? interface_->translate("you") : player) + " " + interface_->translate("are married now"), person.home);
        }
        return Answer{pick(step->says), true};
    }

    std::optional<Answer> asked(const Person& person, const std::string& player, const std::string& what) override {
        if (!files_.there) return std::nullopt;
        const std::string who = "@" + player;
        const bool wed = bondOf(person.id).with == who && bondOf(person.id).step == "married", child = isChildOf(person.id, who);
        if (what == "live here" && (wed || child)) {
            const ObjectId figure = figureOf(player);
            if (figure == 0) return Answer{};
            const Vec3 at = scene()->placement(figure).position;
            people_->setHome(person.id, {static_cast<int>(std::lround(at.x)), static_cast<int>(std::lround(at.y - 0.4)), static_cast<int>(std::lround(at.z))});
            people_->setOrder(person.id, "", "");
            return Answer{interface_->translate("So this is home now.")};
        }
        if (what == "child" && wed) {
            if (expecting_.contains(person.id) || !canHaveMore(person.id)) return Answer{pick(files_.families.tooSoon)};
            expecting_[person.id] = {who, today() + 1};
            tell("expects/" + person.id);
            return Answer{pick(files_.families.expecting)};
        }
        if (what == "part" && wed) {
            part(person, player);
            return Answer{pick(files_.families.parted)};
        }
        if (!child || person.age >= grownUp) return std::nullopt;
        if (what == "come" || what == "go home") {
            people_->setOrder(person.id, what == "come" ? "follow" : "", what == "come" ? player : "");
            return Answer{interface_->translate(what == "come" ? "Where are we going?" : "Do I have to?")};
        }
        if (what.starts_with("chore ")) {
            const auto* chore = choreNamed(what.substr(6));
            if (!chore || person.age < chore->from) return Answer{interface_->translate("I am too small for that.")};
            chores_[person.id] = {chore->name, 0};
            tell("chore/" + person.id);
            return Answer{interface_->translate("I will do my best!")};
        }
        if (what == "bring" || what == "rest") {
            const auto works = chores_.find(person.id);
            if (works == chores_.end()) return Answer{};
            const auto* chore = choreNamed(works->second.first);
            const int finds = chore ? std::min(static_cast<int>(works->second.second / chore->every), mostFinds) : 0;
            for (int i = 0; i < finds; ++i) runFor(player, "chore;" + chore->name + ";" + std::to_string(std::uniform_int_distribution<std::size_t>(0, chore->gives.size() - 1)(random_)));
            if (what == "rest" || !chore) chores_.erase(works);
            else works->second.second = finds == mostFinds ? 0 : works->second.second - finds * chore->every;
            tell("chore/" + person.id);
            return Answer{interface_->translate(finds > 0 ? "Look what I found!" : what == "rest" ? "Finally!" : "Nothing yet. I only just began.")};
        }
        return std::nullopt;
    }

    std::vector<std::string> greets(const Person& person, const std::string& player) override {
        if (!files_.there) return {};
        if (isChildOf(person.id, "@" + player)) return files_.families.child;
        const Bond bond = bondOf(person.id);
        return bond.with == "@" + player && bond.step == "married" ? files_.families.partner : std::vector<std::string>{};
    }

    std::vector<Choice> choices(const Person& person) override {
        std::vector<Choice> all;
        if (!files_.there) return all;
        const auto t = [this](const std::string& text) { return interface_->translate(text); };
        const Bond bond = bondOf(person.id);
        if (bond.with == me() && bond.step == "married") {
            all.push_back({t("Have a child"), "child", !expecting_.contains(person.id) && canHaveMore(person.id)});
            all.push_back({t("Live here"), "live here"});
            all.push_back({t("End the marriage"), "part"});
        }
        if (!isChildOf(person.id, me())) return all;
        all.push_back({t("Live here"), "live here"});
        if (person.age >= grownUp) return all;
        if (person.order == "follow") all.push_back({t("Go home"), "go home"});
        else all.push_back({t("Come with me"), "come"});
        if (chores_.contains(person.id)) {
            all.push_back({t("What did you find?"), "bring"});
            all.push_back({t("You can stop working"), "rest"});
        } else {
            for (const auto& chore : files_.chores) all.push_back({t(chore.title) + (person.age < chore.from ? " (" + std::to_string(chore.from) + " " + t("years") + ")" : ""), "chore " + chore.name, person.age >= chore.from});
        }
        return all;
    }

    std::string about(const Person& person) override {
        if (!files_.there) return "";
        const auto t = [this](const std::string& text) { return interface_->translate(text); };
        const Bond bond = bondOf(person.id);
        std::string line;
        if (isChildOf(person.id, me())) line = t(person.woman ? "Your daughter" : "Your son");
        else if (bond.with == me()) line = t(bond.step == "courting" ? "You two are courting" : bond.step == "promised" ? "You are promised to each other" : person.woman ? "Your wife" : "Your husband");
        else if (bond.step == "married") line = t("Married to") + " " + nameOf(bond.with, person.family);
        if (const auto [a, b] = parentsOf(person.id); line.empty() && !a.empty()) line = t("Child of") + " " + nameOf(a, person.family) + (b.empty() ? "" : " " + t("and") + " " + nameOf(b, person.family));
        if (expecting_.contains(person.id)) line += (line.empty() ? "" : ". ") + t("Expecting a child");
        if (const auto works = chores_.find(person.id); works != chores_.end()) {
            if (const auto* chore = choreNamed(works->second.first)) line += (line.empty() ? "" : ". ") + t("Works") + ": " + t(chore->title);
        }
        return line;
    }

private:
    [[nodiscard]] bool guest() const { return network_->role() == NetworkRole::guest; }
    [[nodiscard]] const Scene* scene() const { return world_->findScene(scene_); }
    [[nodiscard]] std::string playerNumbered(int number) const {
        for (const auto& one : network_->players()) {
            if (one.number == number) return number == network_->number() && !guest() ? "" : one.name;
        }
        return "";
    }
    [[nodiscard]] std::string me() const { return "@" + (guest() ? playerNumbered(network_->number()) : ""); }
    [[nodiscard]] ObjectId figureOf(const std::string& player) const {
        ObjectId figure = 0;
        if ("@" + player == me()) figure = project_->player();
        else {
            for (const auto& one : network_->players()) {
                if (one.name == player && one.number != network_->number()) figure = network_->figure(one.number);
            }
        }
        return figure != 0 && scene() && scene()->has(figure) ? figure : 0;
    }
    std::string pick(const std::vector<std::string>& all) { return all.empty() ? "" : all[std::uniform_int_distribution<std::size_t>(0, all.size() - 1)(random_)]; }
    double roll() { return std::uniform_real_distribution<double>(0, 1)(random_); }
    [[nodiscard]] long long today() const {
        const auto told = commands_->read("day number", {});
        const auto number = told ? numberIn(*told) : std::nullopt;
        return static_cast<long long>(number ? *number : time_ / 1200);
    }
    [[nodiscard]] bool isOneOf(const std::string& item, const std::vector<std::string>& names) const {
        const auto kind = gameplay_->items().find(item);
        if (kind == gameplay_->items().end()) return false;
        return std::any_of(names.begin(), names.end(), [&](const std::string& name) { return name == item || std::find(kind->second.counts.begin(), kind->second.counts.end(), name) != kind->second.counts.end(); });
    }
    [[nodiscard]] const ChoreKind* choreNamed(const std::string& name) const {
        const auto found = std::find_if(files_.chores.begin(), files_.chores.end(), [&](const ChoreKind& one) { return one.name == name; });
        return found == files_.chores.end() ? nullptr : &*found;
    }
    void forget() {
        bonds_.clear();
        parents_.clear();
        children_.clear();
        expecting_.clear();
        chores_.clear();
        known_.clear();
        gone_.clear();
        seen_.clear();
        pairing_.clear();
        day_ = -1;
        untilLook_ = 0;
    }

    // ---- Who is who ----

    // Also of a player.
    [[nodiscard]] Bond bondOf(const std::string& who) const {
        if (const auto found = bonds_.find(who); found != bonds_.end()) return found->second;
        if (isPlayer(who)) {
            for (const auto& [id, bond] : bonds_) {
                if (bond.with == who) return {bond.step, id};
            }
        }
        return {};
    }
    [[nodiscard]] std::pair<std::string, std::string> parentsOf(const std::string& person) const {
        if (const auto child = children_.find(person); child != children_.end()) return {child->second.parent, child->second.other};
        const auto found = parents_.find(person);
        return found == parents_.end() ? std::pair<std::string, std::string>{} : found->second;
    }
    [[nodiscard]] bool isChildOf(const std::string& person, const std::string& parent) const {
        const auto [a, b] = parentsOf(person);
        return a == parent || b == parent;
    }
    [[nodiscard]] bool isKin(const std::string& one, const std::string& other) const {
        if (isChildOf(one, other) || isChildOf(other, one)) return true;
        const auto [a, b] = parentsOf(one);
        return (!a.empty() && isChildOf(other, a)) || (!b.empty() && isChildOf(other, b));
    }
    [[nodiscard]] std::size_t childrenOf(const std::string& person) const { return of(person).children.size(); }
    [[nodiscard]] bool canHaveMore(const std::string& person) const { return childrenOf(person) < static_cast<std::size_t>(files_.families.mostChildren); }

    // The family name is left out when it is the same as 'family'.
    [[nodiscard]] std::string nameOf(const std::string& who, const std::string& family) const {
        if (who == me()) return interface_->translate("you");
        if (isPlayer(who)) return who.size() > 1 ? who.substr(1) : interface_->translate("the host");
        std::string first, last;
        if (const auto person = people_->person(who)) {
            first = person->first;
            last = person->family;
        } else if (const auto child = children_.find(who); child != children_.end()) {
            first = child->second.first;
            last = child->second.family;
        } else if (const auto known = known_.find(who); known != known_.end()) return known->second;
        else return interface_->translate("somebody far away");
        return last.empty() || last == family ? first : first + " " + last;
    }

    // Those who always lived in a village: in each house with a family, two grown-ups are a couple, and the young are theirs.
    void findFamilies(const std::string& id) {
        const auto village = people_->village(id);
        if (!village) return;
        std::set<std::string> done;
        for (const auto& first : village->people) {
            if (first.age < grownUp || numberOf(first.id) >= firstChild || first.family.empty() || !done.insert(first.id).second) continue;
            const auto together = [&](const Person& one) {
                return one.id != first.id && one.family == first.family && numberOf(one.id) < firstChild && std::hypot(one.home.x - first.home.x, one.home.z - first.home.z) <= sameHouse;
            };
            const Person* partner = nullptr;
            for (const auto& one : village->people) {
                if (one.age < grownUp || done.contains(one.id) || !together(one) || std::abs(one.age - first.age) > partnersWithin) continue;
                partner = &one;
                break;
            }
            if (partner) {
                done.insert(partner->id);
                bind(first.id, partner->id, "married");
            }
            const int youngest = partner ? std::min(first.age, partner->age) : first.age;
            for (const auto& one : village->people) {
                if (!together(one) || (partner && one.id == partner->id) || youngest - one.age < olderThan || parents_.contains(one.id)) continue;
                parents_[one.id] = {first.id, partner ? partner->id : ""};
                done.insert(one.id);
                tell("kin/" + one.id);
            }
        }
        tell("seen/" + id);
    }

    void bind(const std::string& person, const std::string& with, const std::string& step) {
        bonds_[person] = {step, with};
        tell("bond/" + person);
        if (isPlayer(with)) {
            known_[person] = nameOf(person, "");
            tell("name/" + person);
            return;
        }
        bonds_[with] = {step, person};
        tell("bond/" + with);
    }
    void part(const Person& person, const std::string& player) {
        bonds_.erase(person.id);
        expecting_.erase(person.id);
        tell("bond/" + person.id);
        tell("expects/" + person.id);
        people_->setOrder(person.id, "", "");
        if (player.empty()) people_->addHearts(person.id, -partingCosts);
        else people_->addHeartsFor(person.id, player, -partingCosts);
    }
    // The ring of a matchmaker goes to one, and then to the other.
    Answer pairs(const Person& person, const std::string& player) {
        const FamilyKind& kind = files_.families;
        const auto free = [&](const Person& one) { return one.age >= grownUp && bondOf(one.id).step.empty() && numberOf(one.id) < firstTraveler; };
        const auto first = people_->person(pairing_[player]);
        if (!free(person)) return {pick(kind.taken)};
        if (!first || !free(*first) || villageOf(first->id) != villageOf(person.id)) {
            pairing_[player] = person.id;
            return {interface_->translate("For me? And who has the other one?")};
        }
        if (first->id == person.id || isKin(first->id, person.id)) return {pick(kind.tooSoon)};
        pairing_.erase(player);
        marry(*first, person);
        return {pick(kind.paired), true};
    }
    void marry(const Person& one, const Person& other) {
        bind(one.id, other.id, "married");
        announce(nameOf(one.id, "") + " " + interface_->translate("and") + " " + nameOf(other.id, "") + " " + interface_->translate("are married now"), one.home);
    }

    // ---- Children ----

    Child somebodyNew(bool woman, int age) {
        const Settler somebody = people_->somebody(woman, age);
        return {.born = static_cast<double>(today()), .from = age, .woman = woman, .first = somebody.first, .looks = somebody.looks};
    }
    // The looks of a family come from one parent or the other.
    std::string mixed(const std::string& own, const std::vector<std::string>& faces) {
        const auto read = [](const std::string& looks) {
            std::map<std::string, std::string> all;
            for (const auto& one : split(looks, ';')) {
                if (const auto is = one.find('='); is != std::string::npos) all[one.substr(0, is)] = one.substr(is + 1);
            }
            return all;
        };
        auto made = read(own);
        auto looks = files_.families.inherits;
        looks.push_back("race"); // see Person::looks
        looks.push_back("kin");
        for (const auto& look : looks) {
            const auto from = read(faces[std::uniform_int_distribution<std::size_t>(0, faces.size() - 1)(random_)]);
            if (const auto found = from.find(look); found != from.end()) made[look] = found->second;
        }
        std::string line;
        for (const auto& [look, title] : made) line += (line.empty() ? "" : ";") + look + "=" + title;
        return line;
    }
    std::string add(const std::string& village, Child child) {
        int number = firstChild;
        while (children_.contains(village + " " + std::to_string(number)) && number < firstTraveler - 1) ++number;
        const std::string id = village + " " + std::to_string(number);
        for (const auto& parent : {child.parent, child.other}) {
            if (isPlayer(parent)) people_->addHeartsFor(id, parent.substr(1), files_.families.childHearts);
        }
        children_[id] = std::move(child);
        tell("child/" + id);
        bringUp();
        return id;
    }
    void setGone(const std::string& person, bool gone) override {
        if (!gone) return (void)gone_.erase(person);
        if (!gone_.insert(person).second) return;
        if (const std::string name = nameOf(person, ""); people_->person(person)) known_[person] = name;
        tell("name/" + person);
        const Bond bond = bondOf(person);
        bonds_.erase(person);
        expecting_.erase(person);
        chores_.erase(person);
        for (const auto* key : {"bond/", "expects/", "chore/"}) tell(key + person);
        if (bond.with.empty() || isPlayer(bond.with)) return;
        bonds_.erase(bond.with);
        expecting_.erase(bond.with);
        for (const auto* key : {"bond/", "expects/"}) tell(key + bond.with);
    }
    [[nodiscard]] int ageOf(const Child& child) const {
        const FamilyKind& kind = files_.families;
        const double years = std::max(static_cast<double>(today()) - child.born, 0.0) * kind.yearsEachDay, young = std::max(grownUp - child.from, 0);
        // They are not children for long, but grown up for a long time.
        return child.from + static_cast<int>(std::floor(years <= young || kind.grownYearsEachDay < 0 ? years : young + (years - young) / kind.yearsEachDay * kind.grownYearsEachDay));
    }
    bool raises(const std::string& person) const override { return children_.contains(person); }

    // Children live in their villages, and get older.
    void bringUp() {
        for (auto& [id, child] : children_) {
            if (gone_.contains(id)) continue;
            const int age = std::min(ageOf(child), 110);
            if (guest() && age >= grownUp && child.job.empty()) continue; // the host tells which job
            if (!people_->person(id)) people_->settleIn(villageOf(id), numberOf(id), {.bed = child.bed, .job = child.job, .first = child.first, .family = child.family, .looks = child.looks, .woman = child.woman, .age = std::min(age, grownUp - 1)});
            const auto person = people_->person(id);
            if (!person || (person->age == age && (age < grownUp || !child.job.empty()))) continue;
            const std::string job = people_->setAge(id, age, child.job);
            if (guest() || job == child.job || age < grownUp) continue;
            child.job = job;
            if (chores_.erase(id) > 0) tell("chore/" + id);
            tell("child/" + id);
        }
    }

    void adopt(const std::string& player) {
        const ObjectId figure = figureOf(player);
        const auto village = figure == 0 ? std::nullopt : people_->villageAt(scene()->placement(figure).position, villageReach);
        if (!village) return sayTo(player, "There is no village here");
        Child made = somebodyNew(roll() < 0.5, adoptedAt);
        const Vec3 at = scene()->placement(figure).position;
        made.bed = {static_cast<int>(std::lround(at.x)), static_cast<int>(std::lround(at.y - 0.4)), static_cast<int>(std::lround(at.z))};
        made.parent = "@" + player;
        const std::string name = made.first;
        add(village->id, std::move(made));
        sayTo(player, name + " " + interface_->translate("lives with you now"));
    }

    void call(const std::string& player) {
        const Relatives own = of("@" + player);
        int come = 0;
        const auto calls = [&](const std::string& id) {
            const auto person = people_->person(id);
            if (!person || person->age < 3) return;
            people_->setOrder(id, "follow", player);
            ++come;
        };
        if (own.bond == "married") calls(own.partner);
        for (const auto& id : own.children) calls(id);
        sayTo(player, come > 0 ? "Your family is on the way" : "Nobody hears you");
    }

    // ---- Days ----

    void countDay(long long now) {
        for (const auto& [id, next] : std::map(expecting_)) {
            if (next.second > now) continue;
            const auto person = people_->person(id);
            if (!person) continue; // when somebody is there again
            expecting_.erase(id);
            tell("expects/" + id);
            const int babies = roll() < files_.families.twins ? 2 : 1;
            for (int i = 0; i < babies; ++i) {
                const std::string child = born(id, next.first);
                const auto made = children_.find(child);
                if (made == children_.end()) continue;
                const std::string both = nameOf(id, "") + " " + interface_->translate("and") + " " + nameOf(next.first, person->family);
                announce(both + " " + interface_->translate(made->second.woman ? "have a daughter" : "have a son") + ": " + made->second.first, person->home);
            }
        }
        for (const auto& id : people_->villages()) {
            const auto village = people_->village(id);
            if (!village) continue;
            std::vector<const Person*> free;
            for (const auto& one : village->people) {
                const Bond bond = bondOf(one.id);
                if (one.age >= grownUp && bond.step.empty() && numberOf(one.id) < firstTraveler) free.push_back(&one);
                // Of each couple, only one is counted.
                if (bond.step == "married" && !isPlayer(bond.with) && one.id < bond.with && one.age < 50 && canHaveMore(one.id) && !expecting_.contains(one.id) && roll() < files_.families.births * towns_->rate(id, "births")) {
                    expecting_[one.id] = {bond.with, now + 1};
                    tell("expects/" + one.id);
                }
            }
            if (free.size() < 2 || roll() >= files_.families.weddings * towns_->rate(id, "weddings")) continue;
            std::shuffle(free.begin(), free.end(), random_);
            for (std::size_t i = 1; i < free.size(); ++i) {
                if (std::abs(free[0]->age - free[i]->age) > closeInAge || isKin(free[0]->id, free[i]->id) || free[0]->family == free[i]->family) continue;
                marry(*free[0], *free[i]);
                break;
            }
        }
    }

    // ---- As text, for saved games and other computers ----

    [[nodiscard]] static bool isShared(const std::string& key) { return key != "day" && !key.starts_with("seen/"); }
    [[nodiscard]] std::map<std::string, std::string> lines() const {
        std::map<std::string, std::string> all;
        for (const auto& [id, bond] : bonds_) all["bond/" + id] = bond.step + "|" + bond.with;
        for (const auto& [id, both] : parents_) all["kin/" + id] = both.first + "|" + both.second;
        for (const auto& [id, next] : expecting_) all["expects/" + id] = next.first + "|" + std::to_string(next.second);
        for (const auto& [id, chore] : chores_) all["chore/" + id] = chore.first + "|" + textOf(std::floor(chore.second));
        for (const auto& [id, name] : known_) all["name/" + id] = name;
        for (const auto& [id, one] : children_) {
            std::string looks = one.looks;
            std::replace(looks.begin(), looks.end(), ';', '~');
            all["child/" + id] = textOf(one.born) + "|" + std::to_string(one.from) + "|" + (one.woman ? "woman" : "man") + "|" + one.first + "|" + one.family + "|" + std::to_string(one.bed.x) + "|" + std::to_string(one.bed.y) + "|" + std::to_string(one.bed.z) + "|" + one.job + "|" + one.parent + "|" + one.other + "|" + looks;
        }
        for (const auto& id : seen_) all["seen/" + id] = "yes";
        all["day"] = std::to_string(day_);
        // What goes to other computers cannot have a | in it.
        for (auto& [key, value] : all) std::replace(value.begin(), value.end(), '|', '^');
        return all;
    }
    // An empty value takes it away.
    void read(const std::string& key, const std::string& value) {
        const auto slash = key.find('/');
        const std::string what = key.substr(0, slash), id = slash == std::string::npos ? "" : key.substr(slash + 1);
        const auto parts = split(value, '^');
        const bool gone = value.empty();
        if (what == "day") day_ = static_cast<long long>(std::clamp(numberIn(value).value_or(-1), -1.0, 1e12));
        else if (what == "seen") seen_.insert(id);
        else if (what == "bond") {
            if (gone) bonds_.erase(id);
            else if (parts[0] == "courting" || parts[0] == "promised" || parts[0] == "married") bonds_[id] = {parts[0], partOf(parts, 1)};
        } else if (what == "kin") parents_[id] = {parts[0], partOf(parts, 1)};
        else if (what == "expects") {
            if (gone) expecting_.erase(id);
            else expecting_[id] = {parts[0], static_cast<long long>(std::clamp(numberIn(partOf(parts, 1)).value_or(0), 0.0, 1e12))};
        } else if (what == "chore") {
            if (gone) chores_.erase(id);
            else chores_[id] = {parts[0], std::clamp(numberIn(partOf(parts, 1)).value_or(0), 0.0, 1e9)};
        } else if (what == "name") known_[id] = value;
        else if (what == "child" && parts.size() == 12) {
            const auto number = [&](std::size_t i, double most) { return std::clamp(numberIn(parts[i]).value_or(0), -most, most); };
            Child made{.born = number(0, 1e12), .from = static_cast<int>(std::max(number(1, 110), 0.0)), .woman = parts[2] == "woman", .first = parts[3], .family = parts[4], .looks = parts[11], .job = people_->isJob(parts[8]) ? parts[8] : "", .parent = parts[9], .other = parts[10]};
            made.bed = {static_cast<int>(number(5, 1e6)), static_cast<int>(number(6, 1e6)), static_cast<int>(number(7, 1e6))};
            std::replace(made.looks.begin(), made.looks.end(), '~', ';');
            const auto before = children_.find(id);
            if (before != children_.end() && before->second.first != made.first) people_->rename(id, made.first);
            children_[id] = std::move(made);
        }
    }
    // The host tells: "set;key;value", with an empty value for what is gone, "gets;married", "gets;chore;name;number"
    // and "said;text". Guests ask: "adopt", "call" and "name;child;name".
    void tell(const std::string& key) {
        if (network_->role() != NetworkRole::host || !isShared(key)) return;
        const auto all = lines();
        const auto found = all.find(key);
        network_->send(channel, "set;" + key + ";" + (found == all.end() ? "" : found->second));
    }
    void fromHost(const std::string& text) {
        const auto parts = split(text, ';', 3);
        if (parts.front() == "set" && parts.size() == 3) read(parts[1], parts[2]);
        else if (parts.front() == "said") interface_->say(text.substr(5));
        else if (parts.front() == "gets") run(text.substr(5));
    }
    void fromGuest(int number, const std::string& text) {
        const std::string player = playerNumbered(number);
        if (player.empty()) return;
        const auto parts = split(text, ';', 3);
        if (parts.front() == "adopt") adopt(player);
        else if (parts.front() == "call") call(player);
        else if (parts.front() == "name" && parts.size() == 3) rename(parts[1], parts[2], player);
    }
    void rename(const std::string& id, const std::string& name, const std::string& player) {
        const std::string first = withoutMarks(name).substr(0, longestName);
        const auto child = children_.find(id);
        if (first.empty() || child == children_.end() || !isChildOf(id, "@" + player)) return;
        child->second.first = first;
        people_->rename(id, first);
        tell("child/" + id);
    }

    [[nodiscard]] int numberOfPlayer(const std::string& player) const {
        for (const auto& one : network_->players()) {
            if (one.name == player && one.number != network_->number()) return one.number;
        }
        return 0;
    }
    void sayTo(const std::string& player, const std::string& text) {
        if (player.empty()) interface_->say(interface_->translate(text));
        else if (const int number = numberOfPlayer(player); number != 0) network_->send(channel, "said;" + text, number);
    }
    // To everybody who is near enough.
    void announce(const std::string& text, const BlockPlace& at) {
        const auto near = [&](ObjectId figure) {
            if (figure == 0 || !scene() || !scene()->has(figure)) return false;
            const Vec3 place = scene()->placement(figure).position;
            return std::hypot(place.x - at.x, place.z - at.z) <= hearsWithin;
        };
        if (near(project_->player())) interface_->say(text);
        if (network_->role() != NetworkRole::host) return;
        for (const auto& one : network_->players()) {
            if (one.number != network_->number() && near(network_->figure(one.number))) network_->send(channel, "said;" + text, one.number);
        }
    }
    // What a player gets happens on their own computer, with the files of the game there.
    void runFor(const std::string& player, const std::string& what) {
        if (player.empty()) run(what);
        else if (const int number = numberOfPlayer(player); number != 0) network_->send(channel, "gets;" + what, number);
    }
    void run(const std::string& what) {
        const auto parts = split(what, ';', 3);
        std::string commands;
        if (parts.front() == "married") commands = files_.families.whenMarried;
        else if (const auto* chore = choreNamed(partOf(parts, 1)); parts.front() == "chore" && chore) {
            const auto which = numberIn(partOf(parts, 2));
            if (which && *which >= 0 && *which < static_cast<double>(chore->gives.size())) commands = chore->gives[static_cast<std::size_t>(*which)];
        }
        if (!commands.empty()) (void)commands_->run(commands, {scene_, project_->player(), 0});
    }

    // ---- The menu ----

    std::vector<MenuDetail> detailsOf(const std::string& id) const {
        const auto t = [this](const std::string& text) { return interface_->translate(text); };
        const auto person = people_->person(id);
        const std::string family = person ? person->family : "";
        std::vector<MenuDetail> all{{MenuDetail::Look::title, nameOf(id, "")}};
        const auto line = [&](const std::string& what, const std::string& text) { all.push_back({MenuDetail::Look::usual, t(what) + ": " + text}); };
        if (person) line("Age", std::to_string(person->age));
        const Relatives own = of(id);
        const auto names = [&](const std::vector<std::string>& who) {
            std::string text;
            for (const auto& one : who) text += (text.empty() ? "" : ", ") + nameOf(one, family);
            return text;
        };
        if (!own.partner.empty()) line(own.bond == "married" ? "Married to" : own.bond == "promised" ? "Promised to" : "Courting", nameOf(own.partner, family));
        if (!own.parents.empty()) line("Parents", names(own.parents));
        if (!own.children.empty()) line("Children", names(own.children));
        std::set<std::string> beside;
        for (const auto& parent : own.parents) {
            for (const auto& one : of(parent).children) {
                if (one != id) beside.insert(one);
            }
        }
        if (!beside.empty()) line("Brothers and sisters", names({beside.begin(), beside.end()}));
        if (expecting_.contains(id)) all.push_back({MenuDetail::Look::good, t("Expecting a child")});
        if (!person) all.push_back({MenuDetail::Look::usual, t("Far away from here")});
        return all;
    }
    void fillOwn(MenuData& menu) {
        const Relatives own = of(me());
        std::vector<std::string> all;
        if (!own.partner.empty()) all.push_back(own.partner);
        all.insert(all.end(), own.children.begin(), own.children.end());
        menu.text = all.empty() ? interface_->translate("You have no family yet") : "";
        for (const auto& id : all) {
            MenuChoice choice{nameOf(id, ""), {}, false};
            if (children_.contains(id)) choice.chosen = [this, id] { openName(id); };
            choice.details = [this, id] {
                auto lines = detailsOf(id);
                if (children_.contains(id)) lines.push_back({MenuDetail::Look::good, interface_->translate("Choose this to give another name")});
                return lines;
            };
            menu.choices.push_back(std::move(choice));
        }
        menu.choices.push_back({"Close", {}});
    }
    void fillVillage(MenuData& menu) {
        const ObjectId player = project_->player();
        const auto village = player == 0 || !scene()->has(player) ? std::nullopt : people_->villageAt(scene()->placement(player).position, villageReach);
        menu.text = village ? "" : interface_->translate("There is no village here");
        if (village) {
            std::vector<std::pair<std::string, std::string>> all;
            for (const auto& one : village->people) all.push_back({one.family + " " + one.first, one.id});
            std::sort(all.begin(), all.end());
            for (const auto& [name, id] : all) {
                menu.choices.push_back({nameOf(id, ""), {}, false});
                menu.choices.back().details = [this, person = id] { return detailsOf(person); };
            }
        }
        menu.choices.push_back({"Close", {}});
    }
    void openName(const std::string& id) {
        const auto child = children_.find(id);
        if (child == children_.end()) return;
        naming_ = child->second.first;
        MenuData menu{.title = interface_->translate("Name"), .text = "", .choices = {}, .name = menuName};
        MenuChoice box{interface_->translate("Name"), {}, false};
        box.value = [this] { return naming_; };
        box.typed = [this](const std::string& text) { naming_ = text; };
        box.longest = longestName;
        menu.choices.push_back(std::move(box));
        menu.choices.push_back({"Keep this name", [this, id] {
            if (guest()) network_->send(channel, "name;" + id + ";" + withoutMarks(naming_));
            else rename(id, naming_, "");
        }});
        menu.choices.push_back({"Back", {}});
        interface_->open(std::move(menu));
    }

    World* world_ = nullptr;
    Commands* commands_ = nullptr;
    Interface* interface_ = nullptr;
    Gameplay* gameplay_ = nullptr;
    Looks* looks_ = nullptr;
    Network* network_ = nullptr;
    People* people_ = nullptr;
    Towns* towns_ = nullptr;
    GameParts* parts_ = nullptr;
    Project* project_ = nullptr;
    Subscription heard_, arrived_;

    FamilyFiles files_;
    std::string scene_;
    std::map<std::string, Bond> bonds_;                                 // of people. Those of players are found with 'bondOf'
    std::map<std::string, std::pair<std::string, std::string>> parents_; // of those who always lived in a village
    std::map<std::string, Child> children_;                             // who were born or adopted, also when they are grown up
    std::map<std::string, std::pair<std::string, long long>> expecting_; // the other parent, and the day
    std::map<std::string, std::pair<std::string, double>> chores_;      // of a child, and for how many seconds
    std::set<std::string> gone_;                                        // see setGone
    std::map<std::string, std::string> known_;                          // names of partners of players, for when they are far away
    std::map<std::string, std::string> pairing_;                        // by the player, who has the first ring of a matchmaker
    std::set<std::string> seen_;                                        // villages whose families are found
    long long day_ = -1;
    double time_ = 0, untilLook_ = 0;
    std::string naming_;
    std::mt19937 random_{std::random_device{}()};
};

} // namespace

std::unique_ptr<Module> makeFamilies() { return std::make_unique<FamiliesModule>(); }

} // namespace accursed
