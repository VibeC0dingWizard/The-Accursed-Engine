// Made by AI
#include "spell_files.hpp"

#include <algorithm>
#include <cmath>
#include <functional>
#include <set>
#include <sstream>

#include "accursed/commands/commands.hpp"
#include "accursed/project/game_part.hpp"

namespace accursed {

namespace {

std::vector<std::string> namesIn(const std::string& text) {
    std::vector<std::string> all;
    std::istringstream words(text);
    for (std::string name; std::getline(words, name, ',');) {
        if (!trimmed(name).empty()) all.push_back(trimmed(name));
    }
    return all;
}

std::string titleOf(Fields& fields, const Section& section) {
    std::string usual = section.name;
    if (!usual.empty() && usual[0] >= 'a' && usual[0] <= 'z') usual[0] = static_cast<char>(usual[0] - 'a' + 'A');
    return fields.text("title", usual);
}

using Wrong = std::function<void(const std::string&)>;

// A number that has to be from low to high.
double within(Fields& fields, const Wrong& wrong, const std::string& key, double usual, double low, double high) {
    const double number = fields.number(key, usual);
    if (!(number >= low && number <= high)) wrong("'" + key + "' should be from " + textOf(low) + " to " + textOf(high));
    return number;
}
int whole(Fields& fields, const Wrong& wrong, const std::string& key, int usual, int low, int high) {
    const double number = within(fields, wrong, key, usual, low, high);
    if (number != std::floor(number)) wrong("'" + key + "' should be a whole number");
    return static_cast<int>(number);
}

SpellKind readSpell(const Section& section, const Wrong& wrong) {
    Fields fields(section);
    SpellKind made{.name = section.name, .title = titleOf(fields, section), .text = fields.text("text", ""), .file = section.file, .line = section.line};
    const auto number = [&](const std::string& key, double usual, double low, double high) { return within(fields, wrong, key, usual, low, high); };
    made.school = fields.text("school", "");
    made.level = number("level", 0, 0, 1000);
    for (const auto& piece : namesIn(fields.text("costs", ""))) {
        const auto [first, rest] = firstWord(piece);
        const auto count = numberIn(first);
        if (count && (rest.empty() || *count <= 0)) wrong("'costs' should be a list such as 20 mana, 1 ash");
        made.costs.push_back(count ? Cost{rest, *count} : Cost{piece, 1});
    }
    made.castTime = number("cast time", 0, 0, 60);
    made.wait = number("wait", 0, 0, 86400);
    const std::map<std::string, SpellShape> shapes{{"self", SpellShape::self}, {"touch", SpellShape::touch}, {"bolt", SpellShape::bolt}, {"beam", SpellShape::beam}, {"burst", SpellShape::burst}, {"rain", SpellShape::rain}};
    const std::string shape = fields.text("shape", "bolt");
    if (!shapes.contains(shape)) wrong("'shape' should be self, touch, bolt, beam, burst or rain");
    else made.shape = shapes.at(shape);
    made.reach = number("reach", 0, 0, 200);
    made.speed = number("speed", made.speed, 1, 200);
    made.size = number("size", made.size, 0.02, 10);
    made.gravity = number("gravity", 0, -100, 100);
    made.radius = number("radius", 0, 0, 50);
    made.count = whole(fields, wrong, "count", 1, 1, 60);
    made.spread = number("spread", 0, 0, 360);
    made.pierces = whole(fields, wrong, "pierces", 0, 0, 100);
    made.jumps = whole(fields, wrong, "jumps", 0, 0, 30);
    made.homes = fields.yes("homes", false);
    made.lasts = number("lasts", 0, 0, 600);
    made.every = number("every", 1, 0.1, 60);
    made.damage = number("damage", 0, 0, 1e6);
    made.heals = number("heals", 0, 0, 1e6);
    made.drains = number("drains", 0, 0, 10);
    made.pushes = number("pushes", 0, -100, 100);
    made.blinks = number("blinks", 0, 0, 200);
    made.digs = number("digs", 0, 0, 8);
    for (const auto& piece : namesIn(fields.text("changes", ""))) {
        const auto to = piece.find(" > ");
        if (to == std::string::npos) wrong("'changes' should be a list such as: water > ice, grass > nothing");
        else made.changes.push_back({trimmed(piece.substr(0, to)), trimmed(piece.substr(to + 3))});
    }
    for (const auto& piece : namesIn(fields.text("gives", ""))) {
        // A [status], and maybe how long: "burning for 8".
        const auto to = piece.rfind(" for ");
        const auto seconds = to == std::string::npos ? std::nullopt : numberIn(trimmed(piece.substr(to + 5)));
        if (seconds && *seconds <= 0) wrong("'gives' should be a list such as: burning, slow for 8");
        made.statuses.push_back(seconds ? std::pair{trimmed(piece.substr(0, to)), *seconds} : std::pair{piece, 0.0});
    }
    made.summons = fields.text("summons", "");
    made.stays = number("stays", made.stays, 1, 86400);
    made.when = fields.text("when", "");
    made.whenNot = fields.text("when not", "This does not work now");
    made.whenCast = fields.text("when cast", "");
    made.whenHit = fields.text("when hit", "");
    made.whenLanded = fields.text("when landed", "");
    if (fields.find("color")) made.color = fields.color("color", {});
    made.trail = fields.text("trail", "");
    made.flash = fields.text("flash", "");
    made.castFlash = fields.text("cast flash", "");
    made.sound = fields.text("sound", "");
    made.known = fields.yes("known", false);
    made.streams = number("streams", 0, 0, 60);
    made.streamEvery = number("stream every", 0.25, 0.05, 10);
    if (section.kind == "spell") {
        const std::string by = fields.text("by", "hand");
        if (by != "hand" && by != "book") wrong("'by' should be hand or book");
        made.book = by == "book";
        made.scroll = fields.text("scroll", "");
        made.hands = whole(fields, wrong, "hands", 1, 1, 2);
        if (made.book && made.known) wrong("'known' is for spells that are cast by hand");
    }
    if (section.kind == "rune") {
        const std::string part = fields.text("part", "");
        if (part == "form") made.part = SpellKind::Part::form;
        else if (part == "act") made.part = SpellKind::Part::act;
        else if (part == "change") made.part = SpellKind::Part::change;
        else wrong("'part' should be form, act or change");
        made.stronger = number("stronger", 1, 0.01, 100);
        made.wider = number("wider", 1, 0.01, 100);
        made.longer = number("longer", 1, 0.01, 100);
        made.further = number("further", 1, 0.01, 100);
        made.dearer = number("costs times", 1, 0, 100);
        made.more = whole(fields, wrong, "more", 0, 0, 20);
    }
    fields.finish();
    return made;
}

} // namespace

std::vector<BlockId> blocksNamed(const BlockKinds& kinds, const std::string& name) {
    std::vector<BlockId> all, full;
    for (std::size_t i = 1; i <= kinds.count(); ++i) {
        const BlockKind& kind = kinds.kind(static_cast<BlockId>(i));
        if (!kind.fluid.empty() && kind.fluid == name) (kind.amount == mostFluid ? full : all).push_back(static_cast<BlockId>(i));
        else if (kind.name == name) all.push_back(static_cast<BlockId>(i));
    }
    all.insert(all.begin(), full.begin(), full.end());
    return all;
}

MagicFiles readMagic(const GameData& game) {
    MagicFiles all;
    std::set<std::string> effects, values, items, skills, blocks;
    bool magic = false;
    for (const auto& [scene, section] : game.others) {
        (section.kind == "effect" ? effects : section.kind == "value" ? values : section.kind == "item" ? items : section.kind == "skill" ? skills : blocks).insert(section.name);
    }
    const auto known = [](const std::set<std::string>& names, const std::string& name) { return name.empty() || names.contains(name); };
    for (const auto& [scene, section] : game.others) {
        const std::string& kind = section.kind;
        if (kind != "spell" && kind != "rune" && kind != "school" && kind != "pool" && kind != "status" && kind != "magic") continue;
        const Wrong wrong = [&section = section](const std::string& what) { throw ProjectError(section.file, section.line, what); };
        if (kind != "magic" && section.name.empty()) wrong("This needs a name, such as [" + kind + " fire]");
        const auto once = [&](bool isNew) {
            if (!isNew) wrong("There are two of these named '" + section.name + "'");
        };
        const auto valueOrNumber = [&](const std::string& key, const std::string& text) {
            if (!numberIn(text) && !values.contains(text)) wrong("'" + key + "' should be a number or the name of a [value]");
            return text;
        };
        if (kind == "spell" || kind == "rune") {
            once((kind == "spell" ? all.spells : all.runes).emplace(section.name, readSpell(section, wrong)).second);
            continue;
        }
        Fields fields(section);
        if (kind == "magic") {
            if (magic) wrong("There can only be one [magic]");
            magic = true;
            MagicKind& made = all.magic;
            made.life = fields.text("life", made.life);
            made.health = fields.text("health", made.health);
            made.power = fields.text("power", "");
            if (!known(values, made.power)) wrong("There is no [value " + made.power + "]");
            made.helpers = valueOrNumber("helpers", fields.text("helpers", made.helpers));
            made.parts = valueOrNumber("runes", fields.text("runes", made.parts));
            made.pages = valueOrNumber("pages", fields.text("pages", made.pages));
            made.bookPower = valueOrNumber("book power", fields.text("book power", made.bookPower));
            made.handPower = valueOrNumber("hand power", fields.text("hand power", made.handPower));
            made.savesHealth = valueOrNumber("saves health", fields.text("saves health", made.savesHealth));
            made.savesItems = valueOrNumber("saves items", fields.text("saves items", made.savesItems));
            made.criticalChance = valueOrNumber("critical chance", fields.text("critical chance", made.criticalChance));
            made.criticalDamage = valueOrNumber("critical damage", fields.text("critical damage", made.criticalDamage));
            made.pierces = valueOrNumber("pierces", fields.text("pierces", made.pierces));
            made.castsFaster = valueOrNumber("casts faster", fields.text("casts faster", made.castsFaster));
            made.waitsLess = valueOrNumber("waits less", fields.text("waits less", made.waitsLess));
            made.bothHands = valueOrNumber("both hands", fields.text("both hands", made.bothHands));
            made.dualPower = valueOrNumber("dual power", fields.text("dual power", made.dualPower));
            made.enhancedPower = valueOrNumber("enhanced power", fields.text("enhanced power", made.enhancedPower));
            for (const auto& piece : namesIn(fields.text("writing", ""))) {
                const auto [first, item] = firstWord(piece);
                const auto count = numberIn(first);
                if (!count || *count < 1 || *count != std::floor(*count) || !items.contains(item)) wrong("'writing' should be a list of items, such as 1 paper, 2 ink");
                made.writing.push_back({item, *count});
            }
            made.training = within(fields, wrong, "training", made.training, 0, 1000);
        } else if (kind == "school") {
            SchoolKind made{.name = section.name, .title = titleOf(fields, section), .skill = fields.text("skill", "")};
            made.color = fields.color("color", made.color);
            made.eachLevel = within(fields, wrong, "each level", made.eachLevel, 0, 100);
            made.power = namesIn(fields.text("power", ""));
            made.saving = namesIn(fields.text("saving", ""));
            if (!known(skills, made.skill)) wrong("There is no [skill " + made.skill + "]");
            for (const auto* list : {&made.power, &made.saving}) {
                for (const auto& name : *list) {
                    if (!values.contains(name)) wrong("There is no [value " + name + "]");
                }
            }
            once(all.schools.emplace(section.name, made).second);
        } else if (kind == "pool") {
            PoolKind made{.name = section.name, .skill = fields.text("skill", "")};
            made.most = within(fields, wrong, "most", made.most, 0, 1e9);
            made.eachLevel = within(fields, wrong, "each level", 0, 0, 1e6);
            made.returns = within(fields, wrong, "returns", made.returns, 0, 1e6);
            made.returnsEachLevel = within(fields, wrong, "returns each level", 0, 0, 1e6);
            made.pause = within(fields, wrong, "pause", 0, 0, 3600);
            made.training = within(fields, wrong, "training", made.training, 0, 1000);
            made.more = fields.text("more", "");
            made.faster = fields.text("faster", "");
            if (!values.contains(section.name)) wrong("A pool needs a [value " + section.name + "] as well");
            if (!known(skills, made.skill)) wrong("There is no [skill " + made.skill + "]");
            for (const auto* name : {&made.more, &made.faster}) {
                if (!known(values, *name)) wrong("There is no [value " + *name + "]");
            }
            once(all.pools.emplace(section.name, made).second);
        } else {
            StatusKind made{.name = section.name, .title = titleOf(fields, section), .file = section.file, .line = section.line};
            made.lasts = within(fields, wrong, "lasts", made.lasts, 0.1, 86400);
            made.every = within(fields, wrong, "every", made.every, 0.1, 3600);
            made.pace = within(fields, wrong, "pace", made.pace, 0, 10);
            made.commands = fields.text("do", "");
            made.whenStarts = fields.text("when starts", "");
            made.whenEnds = fields.text("when ends", "");
            made.effect = fields.text("effect", "");
            if (!known(effects, made.effect)) wrong("There is no [effect " + made.effect + "]");
            once(all.statuses.emplace(section.name, made).second);
        }
        fields.finish();
    }
    // What they are about has to be there.
    const auto checkSpell = [&](const SpellKind& spell) {
        const auto wrong = [&](const std::string& what) { throw ProjectError(spell.file, spell.line, what); };
        if (!spell.school.empty() && !all.schools.contains(spell.school)) wrong("There is no [school " + spell.school + "]");
        for (const auto* effect : {&spell.trail, &spell.flash, &spell.castFlash}) {
            if (!known(effects, *effect)) wrong("There is no [effect " + *effect + "]");
        }
        for (const auto& cost : spell.costs) {
            if (!values.contains(cost.name) && !items.contains(cost.name)) wrong("There is no value or item named '" + cost.name + "'");
            if (items.contains(cost.name) && cost.count != std::floor(cost.count)) wrong("Items are paid in whole numbers");
        }
        if (!spell.scroll.empty() && !items.contains(spell.scroll)) wrong("There is no [item " + spell.scroll + "]");
        for (const auto& [status, seconds] : spell.statuses) {
            if (!all.statuses.contains(status)) wrong("There is no [status " + status + "]");
        }
        if (spell.damage > 0 && !values.contains(all.magic.life)) wrong("'damage' needs a [value " + all.magic.life + "], or say which one under [magic]");
        if ((spell.heals > 0 || spell.drains > 0) && !values.contains(all.magic.health)) wrong("'heals' and 'drains' need a [value " + all.magic.health + "], or say which one under [magic]");
        for (const auto& [name, scene] : game.scenes) {
            if (!spell.summons.empty() && std::none_of(scene.objects.begin(), scene.objects.end(), [&](const ObjectData& object) { return object.name == spell.summons; })) wrong("There is no [object " + spell.summons + "] in the scene '" + name + "'");
            if (!scene.landscape) continue;
            for (const auto& [from, to] : spell.changes) {
                for (const auto* block : {&from, &to}) {
                    if (*block != "nothing" && blocksNamed(*scene.landscape->kinds, *block).empty()) wrong("There is no block named '" + *block + "'");
                }
            }
        }
    };
    for (const auto& [name, spell] : all.spells) checkSpell(spell);
    for (const auto& [name, rune] : all.runes) checkSpell(rune);
    for (const auto& [name, scene] : game.scenes) {
        for (const auto& object : scene.objects) {
            const Section section = othersOf(object);
            const Wrong wrong = [&](const std::string& what) { throw ProjectError(section.file, section.line, what); };
            Fields fields(section);
            CreatureMagic made{.weak = namesIn(fields.text("weak to", "")), .resists = namesIn(fields.text("resists", "")), .file = section.file, .line = section.line};
            made.friendly = fields.yes("friendly", false);
            made.helps = fields.text("helps", "");
            made.reach = within(fields, wrong, "helper reach", made.reach, 0.1, 100);
            made.every = within(fields, wrong, "helper every", made.every, 0.1, 3600);
            made.speed = within(fields, wrong, "helper speed", made.speed, 0.1, 100);
            made.sees = within(fields, wrong, "helper sees", made.sees, 1, 200);
            made.height = within(fields, wrong, "helper height", made.height, -5, 20);
            for (const auto* list : {&made.weak, &made.resists}) {
                for (const auto& school : *list) {
                    if (!all.schools.contains(school)) wrong("There is no [school " + school + "]");
                }
            }
            all.creatures[{name, object.name}] = made;
        }
    }
    return all;
}

std::optional<SpellKind> joined(const std::string& title, const std::vector<const SpellKind*>& runes) {
    using Part = SpellKind::Part;
    if (runes.empty() || runes.front()->part != Part::form) return std::nullopt;
    if (std::count_if(runes.begin(), runes.end(), [](const SpellKind* one) { return one->part == Part::form; }) != 1) return std::nullopt;
    if (std::none_of(runes.begin(), runes.end(), [](const SpellKind* one) { return one->part == Part::act; })) return std::nullopt;
    SpellKind made = *runes.front();
    made.name = made.title = title;
    made.text.clear();
    made.part = Part::none;
    if (made.reach == 0) made.reach = usualReach(made.shape);
    double dearer = made.dearer, strong = made.stronger, wide = made.wider, far_ = made.further, more = made.more, stays = made.longer;
    const auto pay = [&](const Cost& cost) {
        const auto same = std::find_if(made.costs.begin(), made.costs.end(), [&](const Cost& one) { return one.name == cost.name; });
        if (same == made.costs.end()) made.costs.push_back(cost);
        else same->count += cost.count;
    };
    const auto line = [](std::string& all, const std::string& next) {
        if (!next.empty()) all += (all.empty() ? "" : "; ") + next;
    };
    for (std::size_t i = 1; i < runes.size(); ++i) {
        const SpellKind& one = *runes[i];
        for (const auto& cost : one.costs) pay(cost);
        made.level = std::max(made.level, one.level);
        made.castTime += one.castTime;
        made.wait = std::max(made.wait, one.wait);
        dearer *= one.dearer;
        strong *= one.stronger;
        wide *= one.wider;
        far_ *= one.further;
        stays *= one.longer;
        more += one.more;
        if (one.part == Part::change) {
            made.homes = made.homes || one.homes;
            made.pierces += one.pierces;
            made.jumps += one.jumps;
            made.lasts = std::max(made.lasts, one.lasts);
            made.radius = std::max(made.radius, one.radius);
            continue;
        }
        if (made.school.empty()) made.school = one.school;
        made.damage += one.damage;
        made.heals += one.heals;
        made.drains += one.drains;
        made.pushes += one.pushes;
        made.blinks = std::max(made.blinks, one.blinks);
        made.digs = std::max(made.digs, one.digs);
        made.radius = std::max(made.radius, one.radius);
        made.changes.insert(made.changes.end(), one.changes.begin(), one.changes.end());
        made.statuses.insert(made.statuses.end(), one.statuses.begin(), one.statuses.end());
        if (made.summons.empty()) {
            made.summons = one.summons;
            made.stays = one.stays;
        }
        line(made.whenCast, one.whenCast);
        line(made.whenHit, one.whenHit);
        line(made.whenLanded, one.whenLanded);
        if (!made.color) made.color = one.color;
        if (made.trail.empty()) made.trail = one.trail;
        if (made.flash.empty()) made.flash = one.flash;
        if (made.sound.empty()) made.sound = one.sound;
    }
    for (auto& cost : made.costs) cost.count = std::max(std::round(cost.count * dearer), 1.0);
    made.damage *= strong;
    made.heals *= strong;
    made.pushes = std::clamp(made.pushes * std::sqrt(strong), -100.0, 100.0);
    // A wider spell that only hits one creature starts to hit what is around it.
    made.radius = std::min(made.radius > 0 ? made.radius * wide : wide > 1 ? wide : 0, 30.0);
    made.digs = std::min(made.digs * wide, 8.0);
    made.reach *= far_;
    made.speed = std::min(made.speed * std::sqrt(far_), 200.0);
    made.blinks *= far_;
    made.lasts *= stays;
    made.stays *= stays;
    for (auto& status : made.statuses) status.second = status.second > 0 ? status.second * stays : -stays; // less than 0 is times the usual
    made.count = std::min(made.count + static_cast<int>(more), 60);
    if (more > 0 && made.spread == 0) made.spread = made.shape == SpellShape::rain ? 3 : 8;
    return made;
}

} // namespace accursed
