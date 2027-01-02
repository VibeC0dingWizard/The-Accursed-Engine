// Made by AI
#include "accursed/prices/prices.hpp"

#include <algorithm>
#include <cmath>
#include <map>
#include <optional>
#include <set>
#include <sstream>
#include <vector>

#include "accursed/alchemy/alchemy.hpp"
#include "accursed/assembly/assembly.hpp"
#include "accursed/commands/commands.hpp"
#include "accursed/equipment/equipment.hpp"
#include "accursed/gameplay/gameplay.hpp"
#include "accursed/interface/interface.hpp"
#include "accursed/kernel/kernel.hpp"
#include "accursed/project/project.hpp"
#include "accursed/workmanship/workmanship.hpp"

namespace accursed {

namespace {

constexpr int mostDeep = 5; // abilities and statuses inside of each other
constexpr double greatestWorth = 1e7;
constexpr std::size_t mostMade = 6; // things that are made of things that are made of things

// The [prices] of a game.
struct PricesKind {
    std::string coins, more, less, purse, market; // a value for the coins, and sums for haggling when selling, when buying, and for what traders spend in a day: on what players made, and on everything else
    std::set<std::string> also; // items that traders buy like gear, such as potions with a recipe
    std::string whenSold, whenBought, file;
    int line = 0;
    double mostMore = 40, mostLess = 20; // percent that haggling changes at most
    double asks = 1.8, pays = 0.55;      // times the worth
    double plain = 0.3;                  // how much of what a plain thing made of parts can do counts
    double craft = 1.05;                 // something made is worth this much more than what went into it
    double growth = 1.15;                // above 1, twice as strong is worth more than twice as much
    double hits = 1.6;                   // coins for each point of damage
    double point = 4, full = 90;         // for one of a value, or for as much of it as a usual enchantment gives
    double blows = 10;                   // what something does with each hit counts this many times
    double forever = 300;                // seconds after which something that ends counts like something that stays
    double pace = 0.5;                   // for each second that something cannot move
    double quality = 12;                 // percent for each step of a part
};
struct Offer {
    std::string item, when;
};
using Names = std::map<std::string, double>;

std::vector<std::string> piecesOf(const std::string& text, char sign) {
    std::vector<std::string> all;
    std::istringstream pieces(text);
    for (std::string piece; std::getline(pieces, piece, sign);) all.push_back(trimmed(piece));
    return all;
}

class PricesModule final : public Module, public Prices, public GamePart {
public:
    ModuleInfo info() const override {
        return {"AI_accursed-prices", {0, 1}, {{"prices", {1, 0}}},
                {{"commands", {1, 0}}, {"game parts", {1, 0}}, {"interface", {1, 4}}, {"gameplay", {1, 8}}, {"equipment", {1, 2}}, {"assembly", {1, 1}}, {"workmanship", {1, 0}}, {"alchemy", {1, 0}}}};
    }
    void start(Kernel& kernel) override {
        interface_ = &kernel.get<Interface>();
        commands_ = &kernel.get<Commands>();
        gameplay_ = &kernel.get<Gameplay>();
        equipment_ = &kernel.get<Equipment>();
        assembly_ = &kernel.get<Assembly>();
        alchemy_ = &kernel.get<Alchemy>();
        parts_ = &kernel.get<GameParts>();
        parts_->add(*this);
        addCommands();
        commands_->addReader([this](const std::string& name, const Doer&) { return read(name); });
        kernel.provide<Prices>(*this);
    }
    void stop() noexcept override {
        parts_->remove(*this);
        project_ = nullptr;
        prices_.reset();
        clearFiles();
        spent_ = marketSpent_ = 0;
    }

    // ---- The contract ----

    double worth(const std::string& item) const override {
        if (!prices_) return 0;
        if (const auto known = worths_.find(item); known != worths_.end()) return known->second;
        std::set<std::string> busy;
        const double now = worthOf(item, busy);
        if (worths_.size() > 20000) worths_.clear();
        return worths_[item] = now;
    }
    double asks(const std::string& item) const override { return prices_ ? std::max(std::ceil(worth(item) * prices_->asks), 1.0) : 0; }
    double pays(const std::string& item) const override { return prices_ ? std::floor(worth(item) * prices_->pays) : 0; }
    int earned(double price) const override {
        const double more = prices_ ? std::clamp(sumOf(prices_->more, 0), 0.0, price * prices_->mostMore / 100) : 0;
        return static_cast<int>(std::floor(price + more + 1e-9));
    }
    int paid(double price) const override {
        const double less = prices_ ? std::clamp(sumOf(prices_->less, 0), 0.0, price * prices_->mostLess / 100) : 0;
        return static_cast<int>(std::ceil(price - less - 1e-9));
    }
    double purse() const override {
        if (!prices_ || prices_->purse.empty()) return 1e9;
        return std::max(sumOf(prices_->purse, 0) - (day() == day_ ? spent_ : 0), 0.0);
    }
    // The same for 'earn'.
    [[nodiscard]] double market() const {
        if (!prices_ || prices_->market.empty()) return 1e9;
        return std::max(sumOf(prices_->market, 0) - (day() == day_ ? marketSpent_ : 0), 0.0);
    }
    void newDay() {
        if (day() == day_) return;
        day_ = day();
        spent_ = marketSpent_ = 0;
    }
    void sell(const std::string& item) override {
        if (!prices_) throw CommandError("This game has no [prices]");
        if (free(item) < 1) throw CommandError(say("You do not have it"));
        if (!made(item)) throw CommandError(say("Nobody buys this here"));
        const int price = earned(pays(item));
        if (price < 1) throw CommandError(say("Nobody buys this here"));
        if (purse() <= 0) throw CommandError(say("The traders have spent all they had for such things today"));
        (void)gameplay_->give(item, -1);
        newDay();
        spent_ += price;
        change(price);
        interface_->say(say("Sold") + ": " + titleOf(item) + " (" + std::to_string(price) + ")");
        run(prices_->whenSold);
    }
    void buy(const std::string& item) override {
        if (!prices_) throw CommandError("This game has no [prices]");
        const int price = paid(asks(item));
        if (gameplay_->value(prices_->coins) < price) throw CommandError(say("You do not have enough"));
        if (gameplay_->give(item, 1) < 1) throw CommandError(say("You cannot carry more of it"));
        change(-price);
        interface_->say(say("Bought") + ": " + titleOf(item) + " (" + std::to_string(price) + ")");
        run(prices_->whenBought);
    }

    // ---- As a part of the game ----

    std::vector<std::string> sections() const override { return {"prices", "worth", "offer"}; }

    void load(const GameData& game) override {
        std::optional<PricesKind> prices;
        std::map<std::string, double> coins;
        std::map<std::string, std::pair<std::string, int>> lines;
        std::vector<Offer> offers;
        clearFiles();
        for (const auto& [scene, section] : game.others) {
            const auto wrong = [&section = section](const std::string& problem) { throw ProjectError(section.file, section.line, problem); };
            if (section.kind == "prices") {
                if (prices) wrong("There can only be one [prices]");
                Fields fields(section);
                PricesKind made{.coins = fields.text("coins", ""), .more = fields.text("haggle", ""), .less = fields.text("bargain", ""), .purse = fields.text("purse", ""), .market = fields.text("market purse", ""), .whenSold = fields.text("when sold", ""), .whenBought = fields.text("when bought", ""), .file = section.file, .line = section.line};
                const auto number = [&](const std::string& key, double& value, double least, double most) {
                    value = fields.number(key, value);
                    if (!(value >= least && value <= most)) wrong("'" + key + "' should be from " + textOf(least) + " to " + textOf(most));
                };
                number("most more", made.mostMore, 0, 1000), number("most less", made.mostLess, 0, 90), number("asks", made.asks, 0.01, 100), number("pays", made.pays, 0, 100), number("plain", made.plain, 0, 10), number("craft", made.craft, 1, 10), number("growth", made.growth, 0.1, 3);
                number("hits", made.hits, 0, 1e4), number("point", made.point, 0, 1e4), number("full", made.full, 0, 1e6), number("blows", made.blows, 0, 1e4), number("forever", made.forever, 1, 1e6), number("pace", made.pace, 0, 1e4), number("quality", made.quality, 0, 1000);
                for (const auto& name : piecesOf(fields.text("also buys", ""), ',')) {
                    if (!gameplay_->items().contains(name)) wrong("There is no [item " + name + "]");
                    made.also.insert(name);
                }
                fields.finish();
                if (!gameplay_->values().contains(made.coins)) wrong("Say which [value] is the coins, such as: coins = coins");
                if (made.asks * (1 - made.mostLess / 100) <= made.pays * (1 + made.mostMore / 100)) wrong("With the most haggling, traders would pay more than they ask. Make 'asks' higher, or 'pays', 'most more' or 'most less' lower");
                prices = std::move(made);
            } else if (section.kind == "worth") {
                Fields fields(section);
                const double number = fields.number("coins", -1);
                fields.finish();
                if (section.name.empty() || number < 0) wrong("This needs the name of an item, a value, a status, an enchantment or an ability, and its worth, such as: coins = 12");
                if (!coins.emplace(section.name, number).second) wrong("There are two of these named '" + section.name + "'");
                lines[section.name] = {section.file, section.line};
            } else if (section.kind == "offer") {
                Fields fields(section);
                offers.push_back({section.name, fields.text("when", "")});
                fields.finish();
                lines["offer " + section.name] = {section.file, section.line};
            } else if (section.kind == "status" || section.kind == "ability" || section.kind == "enchantment" || section.kind == "enchanting" || section.kind == "alchemy") {
                auto& about = others_[section.kind][section.name];
                for (const auto& setting : section.settings) about[setting.key] = setting.value;
            }
        }
        prices_ = std::move(prices);
        coins_ = std::move(coins);
        offers_ = std::move(offers);
        lines_ = std::move(lines);
        for (const auto& [name, about] : others_["enchantment"]) {
            const auto gives = about.find("gives"), strength = about.find("strength");
            if (gives == about.end()) continue;
            const double usual = strength == about.end() ? 1 : numberIn(strength->second).value_or(1);
            if (usual > 0) usual_[gives->second] = std::max(usual_[gives->second], usual);
        }
        for (const auto& [name, recipe] : gameplay_->recipes()) {
            if (recipe.needs.empty()) continue;
            for (const auto& one : recipe.makes) ways_[one.item].push_back(name);
        }
    }
    void check(const GameData&) override {
        const auto line = [&](const std::string& text, const std::string& file, int number) {
            if (text.empty()) return;
            try {
                commands_->check(text);
            } catch (const std::exception& error) {
                throw ProjectError(file, number, error.what());
            }
        };
        for (const auto& [name, number] : coins_) {
            const bool there = gameplay_->knowsItem(name) || gameplay_->values().contains(name) || alchemy_->kind(name) || std::any_of(others_.begin(), others_.end(), [&, &name = name](const auto& kind) { return kind.second.contains(name); });
            if (!there) throw ProjectError(lines_.at(name).first, lines_.at(name).second, "There is no item, value, status, enchantment or ability named '" + name + "'");
        }
        for (const auto& one : offers_) {
            const auto& at = lines_.at("offer " + one.item);
            if (!prices_) throw ProjectError(at.first, at.second, "An [offer] needs a [prices] section");
            if (!gameplay_->knowsItem(one.item)) throw ProjectError(at.first, at.second, "There is no [item " + one.item + "]");
            try {
                if (!one.when.empty()) (void)commands_->isSo(one.when, doer());
            } catch (const std::exception& error) {
                throw ProjectError(at.first, at.second, error.what());
            }
        }
        if (!prices_) return;
        line(prices_->whenSold, prices_->file, prices_->line);
        line(prices_->whenBought, prices_->file, prices_->line);
        for (const auto* text : {&prices_->more, &prices_->less, &prices_->purse, &prices_->market}) {
            if (!text->empty() && !gameplay_->sum(*text)) throw ProjectError(prices_->file, prices_->line, "'" + *text + "' should be a sum of numbers, values and skills, such as 500+trading*10");
        }
    }
    void enter(Project& project, const RunningScene&) override { project_ = &project; }
    void leave() override { project_ = nullptr; }
    void save(SaveData& to) const override {
        if (spent_ > 0 || marketSpent_ > 0) to["purse"] = {{"day", day_}, {"spent", textOf(spent_)}, {"market", textOf(marketSpent_)}};
    }
    void restore(const SaveData& from) override {
        day_.clear();
        spent_ = marketSpent_ = 0;
        const auto found = from.find("purse");
        if (found == from.end()) return;
        for (const auto& [name, text] : found->second) {
            if (name == "day") day_ = text;
            if (name == "spent") spent_ = std::max(numberIn(text).value_or(0), 0.0);
            if (name == "market") marketSpent_ = std::max(numberIn(text).value_or(0), 0.0);
        }
    }

private:
    using About = std::map<std::string, std::string>;

    [[nodiscard]] std::string say(const std::string& text) const { return interface_->translate(text); }
    [[nodiscard]] Doer doer() const { return {project_ ? project_->currentScene() : "", project_ ? project_->player() : 0, 0}; }
    void run(const std::string& line) const {
        if (!line.empty()) (void)commands_->run(std::string(line), doer());
    }
    [[nodiscard]] double sumOf(const std::string& text, double usual) const { return text.empty() ? usual : gameplay_->sum(text).value_or(usual); }
    [[nodiscard]] std::string titleOf(const std::string& item) const { return gameplay_->knowsItem(item) ? say(gameplay_->items().at(item).title) : item; }
    void change(double coins) const { gameplay_->setValue(prices_->coins, gameplay_->value(prices_->coins) + coins); }
    [[nodiscard]] std::string day() const { return commands_->read("day number", doer()).value_or(""); } // a game without days has one purse for ever
    void clearFiles() {
        others_.clear();
        usual_.clear();
        ways_.clear();
        worths_.clear();
        coins_.clear();
        offers_.clear();
        lines_.clear();
    }
    [[nodiscard]] const About* about(const std::string& kind, const std::string& name) const {
        const auto all = others_.find(kind);
        if (all == others_.end()) return nullptr;
        const auto found = all->second.find(name);
        return found == all->second.end() ? nullptr : &found->second;
    }
    [[nodiscard]] static std::string in(const About* about, const std::string& key) {
        if (!about) return "";
        const auto found = about->find(key);
        return found == about->end() ? "" : found->second;
    }

    // ---- How much an effect is worth ----

    [[nodiscard]] std::optional<double> own(const std::string& name) const {
        const auto found = coins_.find(name);
        return found == coins_.end() ? std::nullopt : std::optional(found->second);
    }
    // One of a value, for as long as somebody wears it. Values that an enchantment gives are measured by how much that is.
    [[nodiscard]] double pointOf(const std::string& value) const {
        if (const auto coins = own(value)) return *coins;
        const auto usual = usual_.find(value);
        return usual == usual_.end() ? prices_->point : prices_->full / usual->second;
    }
    // A sum without the player, so that a thing costs the same for everybody: values count with what they start with.
    [[nodiscard]] double amountIn(const std::string& text, const Names& names) const {
        const auto one = [&](const std::string& word) {
            if (const auto number = numberIn(word)) return *number;
            if (const auto known = names.find(word); known != names.end()) return known->second;
            const auto value = gameplay_->values().find(word);
            return value == gameplay_->values().end() ? 0.0 : value->second.start;
        };
        double all = 0, now = 1;
        char sign = '*';
        bool minus = false;
        std::string word;
        const auto add = [&] {
            const double next = one(trimmed(word));
            now = sign == '*' ? now * next : next == 0 ? 0 : now / next;
            word.clear();
        };
        for (std::size_t i = 0; i <= text.size(); ++i) {
            const char letter = i < text.size() ? text[i] : '+';
            if (letter != '+' && letter != '-' && letter != '*' && letter != '/') {
                word += letter;
                continue;
            }
            if (word.empty()) {
                if (letter == '-') minus = !minus;
                continue;
            }
            add();
            sign = letter;
            if (letter == '*' || letter == '/') continue;
            all += minus ? -now : now;
            now = 1;
            sign = '*';
            minus = letter == '-';
        }
        return all;
    }
    // What commands do once. 'seconds' is how long what they add stays, or 0 for good.
    [[nodiscard]] double effects(const std::string& line, const Names& names, double seconds, int deep) const {
        if (deep > mostDeep) return 0;
        const double share = seconds > 0 ? std::min(seconds / prices_->forever, 1.0) : 1;
        double all = 0;
        for (const auto& command : piecesOf(line, ';')) {
            const auto [verb, rest] = firstWord(command);
            if (verb == "by") { // by chance a | b | nothing: each is as likely, and the last ones can have more commands after them
                const auto choices = piecesOf(line.substr(line.find(command) + std::min<std::size_t>(command.size(), 9)) + " ", '|');
                double sum = 0;
                for (const auto& one : choices) sum += effects(one, names, seconds, deep + 1);
                return all + sum / static_cast<double>(choices.size());
            }
            if (verb == "add") {
                const auto [amount, after] = firstWord(rest);
                const auto to = after.find(" to ");
                const std::string value = trimmed(after.substr(0, to));
                const double number = amountIn(amount, names) * pointOf(value) * share;
                all += to == std::string::npos ? number : std::abs(number); // whatever it does to somebody else is what it is for
            } else if (verb == "afflict") {
                const std::string status = trimmed(rest.substr(0, rest.find(" to ")));
                const auto wait = rest.rfind(" for ");
                all += statusWorth(status, wait == std::string::npos ? 0 : numberIn(rest.substr(wait + 5)).value_or(0), names, deep + 1);
            } else if (verb == "give") {
                const auto [count, item] = firstWord(rest);
                all += numberIn(count).value_or(0) * own(item).value_or(1);
            } else if (verb == "brew") {
                std::istringstream words(rest);
                std::string name;
                double strength = 0, time = 0;
                words >> name >> strength >> time;
                all += brewWorth(name, strength, time, deep + 1);
            } else if (verb == "use" && rest.starts_with("ability ")) {
                const std::string name = trimmed(rest.substr(8));
                all += own(name) ? *own(name) : effects(in(about("ability", name), "do"), names, seconds, deep + 1);
            }
        }
        return all;
    }
    [[nodiscard]] double statusWorth(const std::string& name, double seconds, const Names& names, int deep) const {
        if (const auto coins = own(name)) return *coins;
        const About* kind = about("status", name);
        if (!kind || deep > mostDeep) return 0;
        if (seconds <= 0) seconds = numberIn(in(kind, "lasts")).value_or(5);
        const double every = std::max(numberIn(in(kind, "every")).value_or(1), 0.1), pace = numberIn(in(kind, "pace")).value_or(1);
        return std::abs(effects(in(kind, "do"), names, 0, deep + 1)) * seconds / every + effects(in(kind, "when starts"), names, seconds, deep + 1) + std::abs(1 - pace) * seconds * prices_->pace;
    }
    [[nodiscard]] double brewWorth(const std::string& name, double strength, double seconds, int deep = 0) const {
        const BrewKind* kind = alchemy_->kind(name);
        if (!kind || deep > mostDeep) return 0;
        if (const auto coins = own(name)) return *coins * strength * (kind->poison() ? alchemy_->hits() : 1);
        const Names names{{in(about("alchemy", ""), "power"), strength}};
        const double share = std::min(seconds / prices_->forever, 1.0);
        return (kind->gives.empty() ? 0 : strength * pointOf(kind->gives) * share) + (kind->adds.empty() ? 0 : strength * pointOf(kind->adds)) + effects(kind->does, names, seconds, deep + 1) + effects(kind->whenHit, names, 0, deep + 1) * usualHits();
    }
    // Without the perks of the player, so that it costs the same for everybody.
    [[nodiscard]] double usualHits() const {
        const std::string hits = in(about("alchemy", ""), "hits");
        return hits.empty() ? 3 : std::max(amountIn(hits, {}), 1.0);
    }
    // What it does with each hit. What it gives while worn is in the gear already, and only counts here when 'alone'.
    [[nodiscard]] double enchantmentWorth(const std::string& name, double strength, bool alone) const {
        const About* kind = about("enchantment", name);
        if (!kind) return 0;
        const std::string gives = in(kind, "gives"), does = in(kind, "when hit");
        if (const auto coins = own(name)) return gives.empty() || alone ? *coins * strength : 0;
        const Names names{{in(about("enchanting", ""), "power"), strength}};
        return (alone && !gives.empty() ? strength * pointOf(gives) : 0) + effects(does, names, 0, 0) * prices_->blows;
    }

    // ---- What a thing is worth ----

    [[nodiscard]] std::vector<std::pair<std::string, int>> enchantmentsOf(const std::string& item) const {
        std::vector<std::pair<std::string, int>> all;
        if (const auto thing = assembly_->thing(item)) {
            for (const auto& one : assembly_->together(*thing)) all.emplace_back(one.name, one.strength);
        } else if (const auto part = assembly_->part(item)) {
            for (const auto& one : part->enchantments) all.emplace_back(one.name, one.strength);
        } else if (const auto work = workOf(item)) {
            for (const auto& one : work->enchantments) all.emplace_back(one.name, one.strength);
        }
        return all;
    }
    [[nodiscard]] double grown(double points) const { return points > 0 ? std::pow(points, prices_->growth) : 0; }
    // All that it does for whoever wears it.
    [[nodiscard]] double powerOf(const std::string& item) const {
        double points = 0;
        if (const GearKind* gear = equipment_->gear(item)) {
            points += gear->hits * prices_->hits * std::max(1 + gear->quicker / 100, 0.1) + gear->reaches * prices_->point;
            for (const auto& one : gear->gives) points += one.count * pointOf(one.item);
        }
        for (const auto& [name, strength] : enchantmentsOf(item)) points += enchantmentWorth(name, strength, false);
        return grown(points);
    }
    [[nodiscard]] double materials(const MadePart& part, std::set<std::string>& busy) const {
        double all = 0;
        for (const auto& one : assembly_->costOf(part)) all += worthOf(one.item, busy) * one.count;
        return all * prices_->craft * (1 + part.quality * prices_->quality / 100);
    }
    [[nodiscard]] double worthOf(const std::string& item, std::set<std::string>& busy) const {
        if (const auto coins = own(item)) return *coins;
        if (const auto known = worths_.find(item); known != worths_.end()) return known->second;
        double all = 0;
        if (const auto brew = alchemy_->brew(item)) {
            all = worthOf(brew->base, busy);
            double effect = 0;
            for (const auto& one : brew->parts) effect += brewWorth(one.name, one.strength, one.seconds);
            all += grown(effect);
        } else if (const auto thing = assembly_->thing(item)) {
            for (const auto& part : thing->parts) all += materials(part, busy);
            // What a plain one can do is mostly in its materials already. Better work and enchantments count in full.
            MadeThing plain = *thing;
            for (auto& part : plain.parts) {
                part.quality = 0;
                part.hones = {};
                part.enchantments.clear();
                part.charge = 0;
            }
            const double usual = powerOf(nameOf(plain));
            all += usual * prices_->plain + std::max(powerOf(item) - usual, 0.0);
        } else if (const auto part = assembly_->part(item)) {
            double effect = 0;
            for (const auto& [name, strength] : enchantmentsOf(item)) effect += enchantmentWorth(name, strength, true);
            all = materials(*part, busy) + grown(effect);
        } else if (const std::string base = itemBase(item); base != item) {
            all = worthOf(base, busy) + std::max(powerOf(item) - powerOf(base), 0.0);
        } else {
            all = made(item, busy).value_or(prices_->point / 2) + powerOf(item);
            const auto kind = gameplay_->items().find(item);
            if (kind != gameplay_->items().end() && !equipment_->gear(item)) all = std::max(all, grown(effects(kind->second.whenUsed, {}, 0, 0)));
        }
        return std::min(all, greatestWorth);
    }
    // By the cheapest recipe. Empty when nobody makes it, or only out of itself.
    [[nodiscard]] std::optional<double> made(const std::string& item, std::set<std::string>& busy) const {
        const auto ways = ways_.find(item);
        if (ways == ways_.end() || busy.size() >= mostMade || !busy.insert(item).second) return std::nullopt;
        std::optional<double> least;
        for (const auto& name : ways->second) {
            const RecipeKind& recipe = gameplay_->recipes().at(name);
            double all = 0;
            bool whole = true;
            for (const auto& need : recipe.needs) {
                std::optional<double> cheapest;
                for (const auto& one : gameplay_->fitting(need.item)) {
                    if (one.find(workedMark) != std::string::npos) continue; // what the player made is no measure
                    if (busy.contains(one)) continue;
                    const double now = worthOf(one, busy);
                    if (!cheapest || now < *cheapest) cheapest = now;
                }
                if (!cheapest) whole = false;
                else all += *cheapest * need.count;
            }
            int count = 1;
            for (const auto& one : recipe.makes) {
                if (one.item == item) count = std::max(one.count, 1);
            }
            const double each = all * prices_->craft / count;
            if (whole && (!least || each < *least)) least = each;
        }
        busy.erase(item);
        return least;
    }

    // ---- Trading ----

    // Gear and potions, and what was worked on. Everything else has its own trades.
    [[nodiscard]] bool made(const std::string& item) const {
        if (item.find(workedMark) != std::string::npos || prices_->also.contains(item)) return true;
        return equipment_->gear(item) && powerOf(item) > 0;
    }
    // How many the player does not wear.
    [[nodiscard]] int free(const std::string& item) const {
        int count = gameplay_->count(item);
        for (const auto& place : equipment_->places()) count -= equipment_->worn(place) == item ? 1 : 0;
        return count;
    }
    void showSelling() {
        if (!prices_) throw CommandError("This game has no [prices]");
        MenuData menu{.title = say("Sell what you made")};
        menu.refill = [this](MenuData& data) {
            data.choices.clear();
            const double left = purse();
            data.text = say("Your coins") + ": " + textOf(std::floor(gameplay_->value(prices_->coins))) + (prices_->purse.empty() ? "" : ". " + (left > 0 ? say("The traders still spend about") + " " + textOf(std::floor(left)) + " " + say("on such things today") : say("The traders have spent all they had for such things today")));
            std::vector<std::pair<int, std::string>> all;
            std::set<std::string> bases;
            for (const auto& [name, kind] : gameplay_->items()) bases.insert(itemBase(name));
            for (const auto& base : bases) {
                for (const auto& item : gameplay_->carriedOf(base)) {
                    if (itemBase(item) == base && made(item) && free(item) > 0 && earned(pays(item)) > 0) all.emplace_back(-earned(pays(item)), item);
                }
            }
            std::sort(all.begin(), all.end());
            all.erase(std::unique(all.begin(), all.end()), all.end());
            for (const auto& [price, item] : all) {
                MenuChoice line{titleOf(item) + " (" + std::to_string(free(item)) + ")   " + std::to_string(-price), [this, item = item] { sell(item); }, false};
                line.dim = left <= 0;
                line.details = [this, item = item] { return aboutItem(item); };
                data.choices.push_back(std::move(line));
            }
            if (all.empty()) data.text += ". " + say("You carry no gear or potions that you do not wear");
        };
        interface_->open(std::move(menu));
    }
    void showBuying() {
        if (!prices_) throw CommandError("This game has no [prices]");
        MenuData menu{.title = say("Buy gear and potions")};
        menu.refill = [this](MenuData& data) {
            data.choices.clear();
            const double coins = gameplay_->value(prices_->coins);
            data.text = say("Your coins") + ": " + textOf(std::floor(coins));
            for (const auto& one : offers_) {
                if (!one.when.empty() && !commands_->isSo(one.when, doer())) continue;
                const int price = paid(asks(one.item));
                MenuChoice line{titleOf(one.item) + "   " + std::to_string(price), [this, item = one.item] { buy(item); }, false};
                line.dim = coins < price;
                line.details = [this, item = one.item] { return aboutItem(item); };
                data.choices.push_back(std::move(line));
            }
        };
        interface_->open(std::move(menu));
    }
    [[nodiscard]] std::vector<MenuDetail> aboutItem(const std::string& item) const {
        if (!gameplay_->knowsItem(item)) return {};
        std::vector<MenuDetail> all{{MenuDetail::Look::title, titleOf(item)}};
        if (const std::string& text = gameplay_->items().at(item).text; !text.empty()) all.push_back({MenuDetail::Look::good, say(text)});
        if (const GearKind* gear = equipment_->gear(item)) {
            if (gear->hits > 0) all.push_back({MenuDetail::Look::good, textOf(gear->hits) + " " + say("damage")});
            for (const auto& one : gear->gives) all.push_back({one.count < 0 ? MenuDetail::Look::bad : MenuDetail::Look::good, (one.count > 0 ? "+" : "") + textOf(one.count) + " " + say(gameplay_->values().at(one.item).title)});
        }
        return all;
    }
    void addCommands() {
        // "earn 14 coins", with the word only to read it better.
        const auto coinsIn = [this](const std::string& rest) {
            const auto [number, word] = firstWord(rest);
            const auto coins = numberIn(number);
            if (!coins || *coins < 0) throw CommandError("This needs a number, such as '4 coins'");
            if (!prices_) throw CommandError("This game has no [prices]");
            return *coins;
        };
        commands_->add({"earn", "earn <number> coins: what somebody pays the player, who can haggle", [this, coinsIn](const std::string& rest, const Doer&) {
            const int price = earned(coinsIn(rest));
            newDay();
            marketSpent_ += price;
            change(price);
        }, [coinsIn](const std::string& rest) { (void)coinsIn(rest); }});
        commands_->add({"pay", "pay <number> coins: what the player pays somebody, and can haggle about", [this, coinsIn](const std::string& rest, const Doer&) { change(-paid(coinsIn(rest))); }, [coinsIn](const std::string& rest) { (void)coinsIn(rest); }});
        commands_->add({"selling", "selling: opens the menu for selling gear and potions", [this](const std::string&, const Doer&) { showSelling(); }, {}});
        commands_->add({"buying", "buying: opens the menu with each [offer]", [this](const std::string&, const Doer&) { showBuying(); }, {}});
        commands_->add({"sell", "sell <item>: sells one piece of gear or one potion", [this](const std::string& rest, const Doer&) { sell(rest); }, {}});
    }
    [[nodiscard]] std::optional<std::string> read(const std::string& name) const {
        if (!prices_) return std::nullopt;
        if (name == "purse") return textOf(std::floor(std::min(purse(), 1e9)));
        if (name == "market purse") return textOf(std::floor(std::min(market(), 1e9)));
        for (const std::string what : {"worth of ", "price of ", "offer for "}) { // what it is worth, what it costs, and what somebody pays
            if (!name.starts_with(what) || !gameplay_->knowsItem(name.substr(what.size()))) continue;
            const std::string item = name.substr(what.size());
            return what == "worth of " ? textOf(std::round(worth(item) * 10) / 10) : std::to_string(what == "price of " ? paid(asks(item)) : earned(pays(item)));
        }
        return std::nullopt;
    }

    std::optional<PricesKind> prices_;
    std::map<std::string, double> coins_, usual_; // by the name of a [worth], and by that of a value: what a usual enchantment gives of it
    std::map<std::string, std::map<std::string, About>> others_;
    std::map<std::string, std::vector<std::string>> ways_; // recipes by what they make
    std::map<std::string, std::pair<std::string, int>> lines_;
    std::vector<Offer> offers_;
    mutable std::map<std::string, double> worths_;
    std::string day_;
    double spent_ = 0, marketSpent_ = 0; // by all traders on that day
    Interface* interface_ = nullptr;
    Commands* commands_ = nullptr;
    Gameplay* gameplay_ = nullptr;
    Equipment* equipment_ = nullptr;
    Assembly* assembly_ = nullptr;
    Alchemy* alchemy_ = nullptr;
    GameParts* parts_ = nullptr;
    Project* project_ = nullptr;
};

} // namespace

std::unique_ptr<Module> makePrices() { return std::make_unique<PricesModule>(); }

} // namespace accursed
