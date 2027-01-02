// Made by AI
#include "accursed/looks/looks.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <map>
#include <optional>
#include <random>
#include <utility>
#include <vector>

#include "accursed/animation/animation.hpp"
#include "accursed/commands/commands.hpp"
#include "accursed/interface/interface.hpp"
#include "accursed/kernel/kernel.hpp"
#include "accursed/looks/dressing.hpp"
#include "accursed/mainmenu/main_menu.hpp"
#include "accursed/project/project.hpp"
#include "accursed/rendering/rendering.hpp"
#include "accursed/rigging/rigging.hpp"
#include "accursed/world/world_module.hpp"

namespace accursed {

namespace {

// ---- Numbers worth changing ----
constexpr double cameraAway = 2.6;    // from the character, compared with how tall it is
constexpr double cameraAngle = 38;    // degrees from top to bottom
constexpr double asideOfMenu = 0.42;  // how far right of the middle the character stands, compared with how tall it is
constexpr double firstTurn = -20, turnStep = 30; // degrees
constexpr std::size_t longestLine = 2000;
constexpr int colorStep = 8;           // of 255, for each press while a color is mixed
const std::string room = "looks room", menuName = "looks", cameraName = "looks camera";

// Straight at the character, from the front.
class LooksCamera final : public Camera {
public:
    CameraView look(Vec3 focus) const override {
        CameraView view{.eye = {focus.x, focus.y, focus.z - cameraAway}, .right = {1, 0, 0}, .up = {0, 1, 0}, .forward = {0, 0, 1}};
        view.angleShown = cameraAngle;
        view.towardsLight = {-0.45, 0.7, -0.6};
        return view;
    }
};

struct LookChoice {
    std::string title;
    std::vector<std::shared_ptr<const Model>> models;
    std::optional<Color> color; // or empty to leave the body as it is
    Vec3 stretch{1, 1, 1};      // of the whole body
};
// One [look]: either a color of the body that can be another one, or things to wear.
struct LookKind {
    std::string name, title, page;
    std::optional<Color> replaces;
    std::set<std::string> parts;
    std::vector<LookChoice> choices; // the first one is what the body looks like by itself
    bool underClothes = false;       // the choices are shapes of the body, with the clothes over them
    std::string bare;                // the [look] whose color never shows on them
    std::size_t usual = 0;           // the choice of whoever has not chosen
    std::string onlyWith;            // it is only there when this [look] has one of these choices, or empty for always
    std::vector<std::string> onlyTitles;
    bool playersOnly = false;        // cannot be changed for somebody else
};
// One [worn], with the name of an item: what it looks like on somebody.
struct WornKind {
    std::vector<std::shared_ptr<const Model>> models;
    std::set<std::string> insteadOf; // each [look] that does not show then, such as hair under a helmet
};
// One [form]: another body instead of the player's own.
struct FormKind {
    std::string name, title, whenStarts, whenEnds;
    std::shared_ptr<const Model> model;
    double wings = 0;
    std::string file;
    int line = 0;
};
const std::string formKey = "form";
const std::string wornKey = "worn";
constexpr std::size_t mostPainted = 2000; // colors of worn things that are remembered
struct LooksKind {
    bool there = false, starts = true, mixes = false;
    std::string title = "Your character", text;
};

// Colors that players mixed themselves are "#A0B0C0" instead of a name.
std::optional<Color> mixedIn(const std::string& text) {
    if (text.size() != 7 || text[0] != '#' || text.find_first_not_of("0123456789ABCDEF", 1) != std::string::npos) return std::nullopt;
    const auto part = [&](std::size_t from) { return static_cast<float>(std::stoi(text.substr(from, 2), nullptr, 16)) / 255.0f; };
    return Color{part(1), part(3), part(5)};
}
std::string mixed(const std::array<int, 3>& parts) {
    std::string text = "#";
    for (const int part : parts) {
        for (const int digit : {part / 16, part % 16}) text += "0123456789ABCDEF"[digit];
    }
    return text;
}
// Around the middle of the feet.
Model stretched(Model model, const Vec3& by) {
    const auto times = [&](const Vec3& one) { return Vec3{one.x * by.x, one.y * by.y, one.z * by.z}; };
    for (auto& part : model.parts) {
        part.position = times(part.position);
        part.size = times(part.size);
        if (part.joint) part.joint = times(*part.joint);
    }
    return model;
}

std::string titled(const std::string& name) {
    std::string usual = name;
    if (!usual.empty() && usual[0] >= 'a' && usual[0] <= 'z') usual[0] = static_cast<char>(usual[0] - 'a' + 'A');
    return usual;
}
std::vector<std::string> listed(const std::string& text, char by = ',') {
    std::vector<std::string> all;
    for (std::size_t from = 0;;) {
        const auto end = text.find(by, from);
        if (std::string one = trimmed(text.substr(from, end - from)); !one.empty()) all.push_back(std::move(one));
        if (end == std::string::npos) return all;
        from = end + 1;
    }
}

class LooksModule final : public Module, public Looks, public GamePart {
public:
    ModuleInfo info() const override {
        return {"AI_accursed-looks", {0, 1}, {{"looks", {1, 6}}},
                {{"world", {1, 0}}, {"rendering", {1, 11}}, {"rigging", {1, 0}}, {"animation", {1, 0}}, {"assets", {1, 0}}, {"commands", {1, 0}}, {"game parts", {1, 0}}, {"interface", {1, 5}}}};
    }

    void start(Kernel& kernel) override {
        world_ = &kernel.get<World>();
        rendering_ = &kernel.get<Rendering>();
        rigging_ = &kernel.get<Rigging>();
        animation_ = &kernel.get<Animation>();
        assets_ = &kernel.get<Assets>();
        commands_ = &kernel.get<Commands>();
        interface_ = &kernel.get<Interface>();
        mainMenu_ = kernel.find<MainMenu>();
        messages_ = &kernel.messages();
        if (!rendering_->cameras().has(cameraName)) rendering_->cameras().add(cameraName, [] { return std::make_unique<LooksCamera>(); });
        parts_ = &kernel.get<GameParts>();
        parts_->add(*this);
        addCommands();
        kernel.provide<Looks>(*this);
    }
    void stop() noexcept override {
        parts_->remove(*this);
        kind_ = {};
        kinds_.clear();
        forms_.clear();
        form_.clear();
        now_.clear();
        project_ = nullptr;
        figure_ = 0;
        open_ = asked_ = false;
    }

    // ---- The contract ----

    void open() override {
        if (!kind_.there) throw CommandError("This game has no [looks]");
        const PlacedObject* player = project_ ? playerObject() : nullptr;
        if (!player || open_) return;
        asked_ = true;
        edits_.reset();
        openFor(*player, kind_.title, kind_.text);
    }
    void edit(ObjectId object, const std::string& title, const std::string& looks, std::function<void(const std::string&)> done, const std::set<std::string>& without) override {
        if (!kind_.there || !project_ || open_) return;
        for (const auto& one : project_->objects()) {
            if (one.id != object || !one.data->rig || !one.data->model || !one.data->look) continue;
            Chosen now = read(looks);
            now.erase(formKey);
            now.erase(wornKey);
            for (const auto& look : without) now.erase(look);
            edits_ = Edit{object, std::move(now), std::move(done), without};
            return openFor(PlacedObject(one), title, "");
        }
    }
    std::string cleaned(const std::string& looks) const override { return written(read(looks)); }
    void openFor(const PlacedObject& like, const std::string& title, const std::string& text) {
        Scene& scene = world_->findScene(room) ? *world_->findScene(room) : world_->createScene(room, {.environment = "3D"});
        figure_ = scene.add({});
        turn_ = firstTurn;
        showFigure();
        animation_->play(room, figure_, "stand");
        const Bounds bounds = boundsOf(*like.data->model);
        const double tall = std::max(bounds.size().y * like.data->scale, 0.1);
        // The camera belongs to a character of one meter, so a larger one is seen from further away.
        const ObjectId floor = scene.add({{0, -tall / 2 - 0.05 * tall, 0}, {}});
        rendering_->setLook(room, floor, {.color = {0.23f, 0.25f, 0.30f}, .size = {tall * 0.9, tall * 0.1, tall * 0.9}});
        rendering_->setStage(Stage{.scene = room, .camera = cameraName, .focus = {-asideOfMenu * tall, 0, -cameraAway * (tall - 1)},
                                   .background = {0.10f, 0.11f, 0.14f}, .daylight = {.strength = 1.05, .shade = 0.55}});
        open_ = true;
        MenuData menu{.title = title, .text = text, .choices = {}, .name = menuName};
        menu.atSide = true;
        pages_.clear();
        for (const auto& kind : kinds_) {
            if (std::find(pages_.begin(), pages_.end(), kind.page) == pages_.end()) pages_.push_back(kind.page);
        }
        if (std::any_of(kinds_.begin(), kinds_.end(), [](const LookKind& one) { return !one.onlyWith.empty(); })) {
            // Lines come and go with the choices of others.
            menu.again = 0.1;
            menu.refill = [this](MenuData& data) { data.choices = lines(pages_.empty() ? "" : pages_.front()); };
        }
        const auto extra = edits_ ? std::vector<std::string>{} : [&] {
            std::vector<std::string> names;
            for (const auto& [name, page] : added_) names.push_back(name);
            return names;
        }();
        const bool mixes = kind_.mixes && std::any_of(kinds_.begin(), kinds_.end(), [](const LookKind& one) { return one.replaces.has_value(); });
        if (pages_.size() > 1 || mixes || !extra.empty()) {
            for (const auto& name : extra) menu.tabs.push_back(interface_->translate(added_.at(name).title));
            for (const auto& page : pages_) menu.tabs.push_back(interface_->translate(page.empty() ? "Looks" : page));
            if (mixes) menu.tabs.push_back(interface_->translate("Own colors"));
            menu.refill = [this, extra, text](MenuData& data) {
                data.text = text;
                if (data.tab < extra.size()) {
                    data.choices.clear();
                    if (const auto page = added_.find(extra[data.tab]); page != added_.end()) page->second.fill(data);
                    addLast(data.choices);
                    return;
                }
                const std::size_t page = data.tab - extra.size();
                data.choices = page < pages_.size() ? lines(pages_[page]) : mixingLines();
            };
        }
        menu.choices = lines(pages_.empty() ? "" : pages_.front());
        interface_->open(std::move(menu));
    }
    bool isOpen() const override { return open_; }

    std::string chosen() const override { return written(now_); }
    std::string shown() const override {
        const std::string text = written(withOver());
        const std::string all = worn_.empty() ? text : text + (text.empty() ? "" : ";") + wornKey + "=" + worn_;
        return form_.empty() ? all : all + (all.empty() ? "" : ";") + formKey + "=" + form_;
    }
    void addPage(const std::string& name, LooksPage page) override { added_[name] = std::move(page); }
    void removePage(const std::string& name) override { added_.erase(name); }
    void setOver(const std::string& looks) override {
        Chosen next = read(looks);
        next.erase(formKey);
        next.erase(wornKey);
        if (next == over_) return;
        over_ = std::move(next);
        dressPlayer();
    }
    void setWorn(const std::string& worn) override {
        const std::string next = known(worn);
        if (next == worn_) return;
        worn_ = next;
        dressPlayer();
    }
    bool knowsWorn(const std::string& name) const override { return wornNamed(name) != nullptr; }
    void choose(const std::string& looks) override {
        now_ = read(looks);
        now_.erase(formKey);
        now_.erase(wornKey);
        asked_ = true;
        if (open_ && !edits_) showFigure();
        dressPlayer();
    }
    void dress(ObjectId object, const std::string& looks) override {
        if (!project_) return;
        const PlacedObject* like = playerObject();
        for (const auto& one : project_->objects()) {
            if (one.id == object && one.data->rig && one.data->model && one.data->look) like = &one;
        }
        if (like) dressLike(project_->currentScene(), object, *like->data, read(looks));
    }
    std::vector<std::pair<std::string, std::vector<std::string>>> choices() const override {
        std::vector<std::pair<std::string, std::vector<std::string>>> all;
        for (const auto& kind : kinds_) {
            all.push_back({kind.name, {}});
            for (const auto& choice : kind.choices) all.back().second.push_back(choice.title);
            auto& titles = all.back().second;
            std::rotate(titles.begin(), titles.begin() + static_cast<std::ptrdiff_t>(kind.usual), titles.begin() + static_cast<std::ptrdiff_t>(kind.usual) + 1);
        }
        return all;
    }

    // ---- As a part of the game ----

    std::vector<std::string> sections() const override { return {"looks", "look", "form", "worn"}; }

    void load(const GameData& game) override {
        LooksKind kind;
        std::vector<LookKind> kinds;
        std::vector<FormKind> forms;
        std::map<std::string, WornKind> wears;
        for (const auto& [scene, section] : game.others) {
            if (section.kind != "looks" && section.kind != "look" && section.kind != "form" && section.kind != "worn") continue;
            const auto wrong = [&section = section](const std::string& what) { throw ProjectError(section.file, section.line, what); };
            if (!scene.empty()) wrong("This belongs in game.txt, because it is for the whole game");
            Fields fields(section);
            if (section.kind == "looks") {
                if (kind.there) wrong("There can only be one [looks]");
                kind.there = true;
                kind.title = fields.text("title", kind.title);
                kind.text = fields.text("text", "");
                kind.starts = fields.yes("starts open", true);
                kind.mixes = fields.yes("own colors", false);
            } else if (section.kind == "form") {
                if (section.name.empty() || section.name == "myself") wrong("This needs a name, such as [form wolf]");
                if (section.name.find_first_of("=;:|") != std::string::npos) wrong("The name of a [form] cannot have = ; : or |");
                if (std::any_of(forms.begin(), forms.end(), [&section = section](const FormKind& one) { return one.name == section.name; })) wrong("There already is a [form " + section.name + "]");
                FormKind form{.name = section.name, .title = fields.text("title", titled(section.name)), .whenStarts = fields.text("when starts", ""), .whenEnds = fields.text("when ends", ""), .file = section.file, .line = section.line};
                form.wings = fields.number("flies", 0);
                if (form.wings < 0 || form.wings > 100) wrong("'flies' should be from 0 to 100 meters a second");
                const auto* model = fields.find("model");
                if (!model) wrong("This needs a 'model', with the same names of parts as the player's own");
                try {
                    form.model = assets_->model(model->value);
                } catch (const std::exception& error) {
                    throw ProjectError(model->file, model->line, error.what());
                }
                forms.push_back(std::move(form));
            } else if (section.kind == "worn") {
                if (section.name.empty()) wrong("This needs the name of an item, such as [worn helmet]");
                if (section.name.find_first_of("=;:|/+") != std::string::npos) wrong("The name of a [worn] cannot have = ; : | + or /");
                if (wears.contains(section.name)) wrong("There already is a [worn " + section.name + "]");
                wears[section.name] = readWorn(section, fields);
            } else {
                if (section.name == formKey || section.name == wornKey) wrong("A [look] cannot have the name '" + section.name + "'");
                if (section.name.empty()) wrong("This needs a name, such as [look hair]");
                if (section.name.find_first_of("=;:|") != std::string::npos) wrong("The name of a [look] cannot have = ; : or |");
                if (std::any_of(kinds.begin(), kinds.end(), [&section = section](const LookKind& one) { return one.name == section.name; })) wrong("There already is a [look " + section.name + "]");
                kinds.push_back(readLook(section, fields));
            }
            fields.finish();
        }
        if (!kinds.empty() && !kind.there) kind.there = true;
        kind_ = std::move(kind);
        kinds_ = std::move(kinds);
        forms_ = std::move(forms);
        wears_ = std::move(wears);
        painted_.clear();
        for (const auto& [name, one] : wears_) {
            for (const auto& look : one.insteadOf) {
                if (!find(look)) throw ProjectError("game.txt", 1, "[worn " + name + "] is instead of '" + look + "', but there is no [look " + look + "]");
            }
        }
        for (const auto& one : kinds_) {
            if (!one.onlyWith.empty()) {
                const LookKind* other = find(one.onlyWith);
                if (!other || !other->onlyWith.empty()) throw ProjectError("game.txt", 1, "[look " + one.name + "] is only with '" + one.onlyWith + "', which should be a [look] that is always there");
                for (const auto& title : one.onlyTitles) {
                    if (!choiceOf(*other, title)) throw ProjectError("game.txt", 1, "[look " + one.name + "] is only with '" + title + "', but [look " + one.onlyWith + "] has no such choice");
                }
            }
            if (const LookKind* bare = one.bare.empty() ? nullptr : find(one.bare); !one.bare.empty() && (!bare || !bare->replaces)) throw ProjectError("game.txt", 1, "[look " + one.name + "] never shows '" + one.bare + "', but there is no [look " + one.bare + "] that replaces a color");
        }
        worn_ = known(worn_);
        if (!formNamed(form_)) form_.clear();
    }

    void check(const GameData&) override {
        for (const auto& form : forms_) {
            for (const auto& line : {form.whenStarts, form.whenEnds}) try {
                if (!line.empty()) commands_->check(line);
            } catch (const std::exception& error) {
                throw ProjectError(form.file, form.line, error.what());
            }
        }
    }

    void enter(Project& project, const RunningScene&) override {
        project_ = &project;
        dressPlayer();
    }
    void leave() override {
        if (open_) finish();
        form_.clear();
        if (project_) project_->setWings(0);
        project_ = nullptr;
    }

    void save(SaveData& to) const override {
        if (kind_.there && asked_) to["looks"]["chosen"] = chosen();
        if (!form_.empty()) to["looks"][formKey] = form_;
    }
    void restore(const SaveData& from) override {
        const auto found = from.find("looks");
        asked_ = found != from.end() && found->second.contains("chosen");
        // Otherwise it begins with the character of the world before, if any.
        if (asked_) now_ = read(found->second.at("chosen"));
        now_.erase(formKey);
        // What it gave is saved with the values, so nothing starts again.
        const auto was = found != from.end() ? found->second.find(formKey) : SaveData::mapped_type::const_iterator{};
        form_ = found != from.end() && was != found->second.end() && formNamed(was->second) ? was->second : "";
        if (project_) project_->setWings(form_.empty() ? 0 : formNamed(form_)->wings);
        dressPlayer();
    }

    void tick(double) override {
        if (!project_ || !kind_.there) return;
        const MenuData* menu = interface_->menu();
        if (open_) {
            if (!menu || menu->name != menuName) finish();
            return;
        }
        // A new world begins with this.
        if (kind_.starts && !asked_ && !menu && !(mainMenu_ && mainMenu_->isOpen()) && playerObject()) open();
    }

private:
    using Chosen = std::map<std::string, std::string>; // [look] to the title of a choice

    WornKind readWorn(const Section& section, Fields& fields) const {
        WornKind made;
        const auto* models = fields.find("model");
        if (!models) throw ProjectError(section.file, section.line, "This needs a 'model', with the names of the parts of the body that it is on");
        // The same thing out of another metal, such as: colors = #A0A4AC is #D8B040
        std::vector<Recolor> colors;
        if (const auto* setting = fields.find("colors")) {
            for (const auto& one : listed(setting->value)) {
                const auto is = one.find(" is ");
                if (is == std::string::npos) throw ProjectError(setting->file, setting->line, "'colors' has pairs such as: #A0A4AC is #D8B040");
                const auto read = [&](const std::string& text) {
                    const Section small{"", "", setting->file, setting->line, {{"color", trimmed(text), setting->file, setting->line}}};
                    return Fields(small).color("color", {});
                };
                colors.push_back({read(one.substr(0, is)), read(one.substr(is + 4)), {}});
            }
        }
        for (const auto& name : listed(models->value)) try {
            made.models.push_back(std::make_shared<const Model>(dressed(*assets_->model(name), {}, colors)));
        } catch (const std::exception& error) {
            throw ProjectError(models->file, models->line, error.what());
        }
        for (const auto& look : listed(fields.text("instead of", ""))) made.insteadOf.insert(look);
        return made;
    }
    // "iron plate+A0B0C0" is [worn iron plate] in another color: everything gray becomes that color, as bright as the gray is.
    [[nodiscard]] const WornKind* wornNamed(const std::string& name) const {
        if (const auto found = wears_.find(name); found != wears_.end()) return &found->second;
        if (const auto found = painted_.find(name); found != painted_.end()) return &found->second;
        const auto plus = name.rfind('+');
        if (plus == std::string::npos || name.size() != plus + 7 || name.find_first_not_of("0123456789ABCDEF", plus + 1) != std::string::npos) return nullptr;
        const auto found = wears_.find(name.substr(0, plus));
        if (found == wears_.end()) return nullptr;
        if (painted_.size() >= mostPainted) return &found->second;
        const auto part = [&](std::size_t at) { return static_cast<float>(std::stoi(name.substr(plus + at, 2), nullptr, 16)) / 255.0f; };
        const Color color{part(1), part(3), part(5)};
        WornKind made = found->second;
        for (auto& model : made.models) {
            Model next = *model;
            for (auto& one : next.parts) {
                const float gray = one.color.red;
                if (one.color.green == gray && one.color.blue == gray) one.color = {color.red * gray, color.green * gray, color.blue * gray};
            }
            model = std::make_shared<const Model>(std::move(next));
        }
        return &painted_.emplace(name, std::move(made)).first->second;
    }
    // Only what there is, each once.
    [[nodiscard]] std::string known(const std::string& worn) const {
        std::string all;
        std::set<std::string> had;
        for (const auto& name : listed(worn, '/')) {
            if (wornNamed(name) && had.insert(name).second) all += (all.empty() ? "" : "/") + name;
        }
        return all;
    }

    LookKind readLook(const Section& section, Fields& fields) const {
        LookKind kind{.name = section.name, .title = fields.text("title", titled(section.name)), .page = fields.text("page", ""), .replaces = {}, .parts = {}, .choices = {}};
        kind.underClothes = fields.yes("under clothes", false);
        kind.bare = fields.text("never shows", "");
        kind.playersOnly = fields.yes("players only", false);
        if (const auto* only = fields.find("only with")) {
            const auto colon = only->value.find(':');
            kind.onlyWith = trimmed(only->value.substr(0, colon));
            if (colon != std::string::npos) kind.onlyTitles = listed(only->value.substr(colon + 1));
            if (kind.onlyWith.empty() || kind.onlyTitles.empty()) throw ProjectError(only->file, only->line, "'only with' needs a [look] and its choices, such as: only with = gender: Woman");
        }
        if (!kind.bare.empty() && !kind.underClothes) throw ProjectError(section.file, section.line, "'never shows' is only for a [look] with under clothes = yes");
        for (const auto& part : listed(fields.text("parts", ""))) kind.parts.insert(part);
        const auto wrong = [](const Setting& setting, const std::string& what) { throw ProjectError(setting.file, setting.line, what); };
        const auto add = [&](const Setting& setting, LookChoice choice) {
            if (choice.title.empty() || choice.title.find_first_of("=;|") != std::string::npos) wrong(setting, "Each choice needs a name, without = ; or |");
            if (std::any_of(kind.choices.begin(), kind.choices.end(), [&](const LookChoice& one) { return one.title == choice.title; })) wrong(setting, "'" + choice.title + "' is there twice");
            kind.choices.push_back(std::move(choice));
        };
        if (const auto* setting = fields.find("replaces")) {
            kind.replaces = fields.color("replaces", {});
            add(*setting, {.title = fields.text("usual", "Usual")});
            const auto* colors = fields.find("colors");
            if (!colors) throw ProjectError(section.file, section.line, "This needs 'colors', such as: colors = Red #B03030, Blue #3050B0");
            for (const auto& one : listed(colors->value)) {
                const auto space = one.rfind(' ');
                if (space == std::string::npos) wrong(*colors, "Each color needs a name and a color, such as: Red #B03030");
                // The same reader as everywhere, so that it also takes the same colors.
                const Section small{"", "", colors->file, colors->line, {{"color", trimmed(one.substr(space + 1)), colors->file, colors->line}}};
                add(*colors, {.title = trimmed(one.substr(0, space)), .color = Fields(small).color("color", {})});
            }
            return kind;
        }
        if (const auto* sizes = fields.find("sizes")) {
            add(*sizes, {.title = fields.text("usual", "Usual")});
            for (const auto& one : listed(sizes->value)) {
                std::vector<std::string> words = listed(one, ' ');
                std::array<double, 3> by{};
                bool right = words.size() > 3;
                for (std::size_t i = 0; right && i < 3; ++i) {
                    by[i] = numberIn(words[words.size() - 3 + i]).value_or(0);
                    right = by[i] >= 0.25 && by[i] <= 4;
                }
                if (!right) wrong(*sizes, "Each size needs a name and how wide, tall and deep it is from 0.25 to 4, such as: Broad 1.15 1 1.1");
                std::string title;
                for (std::size_t i = 0; i + 3 < words.size(); ++i) title += (i == 0 ? "" : " ") + words[i];
                add(*sizes, {.title = title, .stretch = {by[0], by[1], by[2]}});
            }
            return kind;
        }
        for (int i = 1; i <= 99; ++i) {
            const auto* setting = fields.find("choice " + std::to_string(i));
            if (!setting) continue;
            const auto colon = setting->value.find(':');
            LookChoice choice{.title = trimmed(setting->value.substr(0, colon))};
            if (colon != std::string::npos) {
                for (const auto& name : listed(setting->value.substr(colon + 1))) try {
                    choice.models.push_back(assets_->model(name));
                } catch (const std::exception& error) {
                    wrong(*setting, error.what());
                }
            }
            add(*setting, std::move(choice));
        }
        if (const auto* usual = fields.find("usual"); usual && !kind.choices.empty()) {
            const auto* choice = choiceOf(kind, usual->value);
            if (!choice) wrong(*usual, "There is no choice named '" + usual->value + "'");
            kind.usual = static_cast<std::size_t>(choice - kind.choices.data());
        }
        if (kind.choices.empty()) throw ProjectError(section.file, section.line, "This needs choices, such as: choice 1 = Long: looks/long hair. Or 'replaces' and 'colors'");
        return kind;
    }

    void addCommands() {
        commands_->add({"looks", "looks: opens the menu where the player chooses what their character looks like", [this](const std::string&, const Doer&) { open(); }, [this](const std::string&) {
            if (!kind_.there) throw CommandError("This game has no [looks]");
        }});
        const auto parted = [this](const std::string& rest) -> std::pair<const LookKind*, std::string> {
            const auto colon = rest.find(':');
            const std::string name = trimmed(rest.substr(0, colon)), title = colon == std::string::npos ? "" : trimmed(rest.substr(colon + 1));
            const LookKind* kind = find(name);
            if (!kind) throw CommandError("There is no [look " + name + "]");
            if (!choiceOf(*kind, title)) throw CommandError("'" + name + "' has no choice named '" + title + "'");
            return {kind, title};
        };
        commands_->add({"wear", "wear <look>: <choice>: changes one thing about the player, such as: wear hair: Long", [this, parted](const std::string& rest, const Doer&) {
            const auto [kind, title] = parted(rest);
            now_[kind->name] = title;
            dressPlayer();
        }, [parted](const std::string& rest) { (void)parted(rest); }});
        commands_->add({"become", "become <form>: the player gets another body, such as: become wolf. 'become myself' ends it", [this](const std::string& rest, const Doer& doer) { become(rest, doer); }, [this](const std::string& rest) {
            if (rest != "myself" && !formNamed(rest)) throw CommandError("There is no [form " + rest + "]");
        }});
        commands_->addReader([this](const std::string& name, const Doer&) -> std::optional<std::string> {
            if (name == formKey && !forms_.empty()) return form_.empty() ? "myself" : form_;
            if (name == "form title" && !forms_.empty()) return form_.empty() ? "" : formNamed(form_)->title;
            if (!name.starts_with("look ")) return std::nullopt;
            const LookKind* kind = find(name.substr(5));
            return kind ? std::optional(titleIn(*kind, now_)) : std::nullopt;
        });
    }

    [[nodiscard]] const LookKind* find(const std::string& name) const {
        const auto found = std::find_if(kinds_.begin(), kinds_.end(), [&](const LookKind& one) { return one.name == name; });
        return found == kinds_.end() ? nullptr : &*found;
    }
    [[nodiscard]] const FormKind* formNamed(const std::string& name) const {
        const auto found = std::find_if(forms_.begin(), forms_.end(), [&](const FormKind& one) { return one.name == name; });
        return found == forms_.end() ? nullptr : &*found;
    }
    void become(const std::string& name, const Doer& doer) {
        const std::string next = name == "myself" ? "" : name;
        if (!next.empty() && !formNamed(next)) throw CommandError("There is no [form " + next + "]");
        if (!project_ || next == form_) return;
        const FormKind* before = formNamed(form_);
        const FormKind* after = formNamed(next);
        const std::string ends = before ? before->whenEnds : "", starts = after ? after->whenStarts : "";
        form_ = after ? next : "";
        project_->setWings(after ? after->wings : 0);
        dressPlayer();
        if (!ends.empty()) (void)commands_->run(ends, doer);
        if (!starts.empty()) (void)commands_->run(starts, doer);
    }
    static const LookChoice* choiceOf(const LookKind& kind, const std::string& title) {
        const auto found = std::find_if(kind.choices.begin(), kind.choices.end(), [&](const LookChoice& one) { return one.title == title; });
        return found == kind.choices.end() ? nullptr : &*found;
    }
    static std::size_t indexOf(const LookKind& kind, const Chosen& from) {
        const auto found = from.find(kind.name);
        const LookChoice* choice = found == from.end() ? nullptr : choiceOf(kind, found->second);
        return choice ? static_cast<std::size_t>(choice - kind.choices.data()) : kind.usual;
    }
    [[nodiscard]] bool isThere(const LookKind& kind, const Chosen& from) const {
        const LookKind* other = kind.onlyWith.empty() ? nullptr : find(kind.onlyWith);
        return !other || std::find(kind.onlyTitles.begin(), kind.onlyTitles.end(), titleIn(*other, from)) != kind.onlyTitles.end();
    }

    // The color that somebody mixed for it, or nothing.
    [[nodiscard]] std::optional<Color> mixedFor(const LookKind& kind, const Chosen& from) const {
        const auto found = from.find(kind.name);
        return !kind_.mixes || !kind.replaces || found == from.end() ? std::nullopt : mixedIn(found->second);
    }
    [[nodiscard]] std::string titleIn(const LookKind& kind, const Chosen& from) const { return mixedFor(kind, from) ? from.at(kind.name) : kind.choices[indexOf(kind, from)].title; }
    [[nodiscard]] std::string written(const Chosen& from) const {
        std::string text;
        for (const auto& kind : kinds_) {
            if (mixedFor(kind, from) || indexOf(kind, from) != kind.usual) text += (text.empty() ? "" : ";") + kind.name + "=" + titleIn(kind, from);
        }
        return text;
    }
    // It can come from another computer, so only what is in this game's files counts.
    [[nodiscard]] Chosen read(const std::string& text) const {
        Chosen all;
        for (const auto& one : listed(text.substr(0, longestLine), ';')) {
            const auto equals = one.find('=');
            if (equals == std::string::npos) continue;
            if (one.substr(0, equals) == formKey && formNamed(one.substr(equals + 1))) all[formKey] = one.substr(equals + 1);
            if (one.substr(0, equals) == wornKey) {
                if (const std::string worn = known(one.substr(equals + 1)); !worn.empty()) all[wornKey] = worn;
                continue;
            }
            const LookKind* kind = find(one.substr(0, equals));
            if (kind && (choiceOf(*kind, one.substr(equals + 1)) || mixedFor(*kind, {{kind->name, one.substr(equals + 1)}}))) all[kind->name] = one.substr(equals + 1);
        }
        return all;
    }

    // ---- The character ----

    [[nodiscard]] const PlacedObject* playerObject() const {
        for (const auto& object : project_->objects()) {
            if (object.data->player && object.data->rig && object.data->model) return &object;
        }
        return nullptr;
    }

    [[nodiscard]] Rig rigFor(const ObjectData& body, const Chosen& looks, bool zIsHeight) const {
        const auto form = looks.find(formKey);
        if (const FormKind* other = form == looks.end() ? nullptr : formNamed(form->second)) return rigLike(body, dressed(*other->model, {}, {}, body.scale), zIsHeight);
        std::vector<std::shared_ptr<const Model>> worn, shapes;
        std::optional<Color> bare;
        std::vector<Recolor> colors;
        std::vector<const WornKind*> over;
        std::set<std::string> hidden;
        Vec3 size{1, 1, 1};
        if (const auto wears = looks.find(wornKey); wears != looks.end()) {
            for (const auto& name : listed(wears->second, '/')) {
                const WornKind* found = wornNamed(name);
                if (!found) continue;
                over.push_back(found);
                hidden.insert(found->insteadOf.begin(), found->insteadOf.end());
            }
        }
        for (const auto& kind : kinds_) {
            if (!isThere(kind, looks)) {
                if (kind.replaces) colors.push_back({*kind.replaces, *kind.replaces, kind.parts, true});
                continue;
            }
            const LookChoice& choice = kind.choices[hidden.contains(kind.name) ? 0 : indexOf(kind, looks)];
            auto& models = kind.underClothes ? shapes : worn;
            models.insert(models.end(), choice.models.begin(), choice.models.end());
            if (const LookKind* never = kind.bare.empty() ? nullptr : find(kind.bare)) bare = never->replaces;
            const std::optional<Color> color = mixedFor(kind, looks) ? mixedFor(kind, looks) : choice.color;
            if (kind.replaces) colors.push_back({*kind.replaces, color.value_or(*kind.replaces), kind.parts, !color});
            size = {size.x * choice.stretch.x, size.y * choice.stretch.y, size.z * choice.stretch.z};
        }
        if (over.empty()) return rigLike(body, stretched(dressed(*body.model, worn, colors, body.scale, shapes, bare), size), zIsHeight);
        // What is worn keeps its own colors, whatever those of the body are.
        std::vector<std::shared_ptr<const Model>> last;
        for (const WornKind* one : over) last.insert(last.end(), one->models.begin(), one->models.end());
        return rigLike(body, stretched(dressed(dressed(*body.model, worn, colors, body.scale, shapes, bare), last, {}, body.scale), size), zIsHeight);
    }

    void dressLike(const std::string& scene, ObjectId object, const ObjectData& body, const Chosen& looks) {
        const Rig* before = rigging_->rig(scene, object);
        const Scene* found = world_->findScene(scene);
        if (!before || !found || !found->has(object)) return;
        const Facing facing = rigging_->facing(scene, object);
        rigging_->setRig(scene, object, rigFor(body, looks, before->zIsHeight), *body.look);
        rigging_->face(scene, object, facing);
    }

    void dressPlayer() {
        if (!project_ || (!kind_.there && forms_.empty())) return;
        Chosen now = withOver();
        if (!worn_.empty()) now[wornKey] = worn_;
        if (!form_.empty()) now[formKey] = form_;
        for (const auto& object : project_->objects()) {
            if (object.data->player && object.data->rig && object.data->model) dressLike(project_->currentScene(), object.id, *object.data, now);
        }
        messages_->publish(LooksChanged{});
    }

    [[nodiscard]] Chosen withOver() const {
        Chosen all = now_;
        for (const auto& [look, title] : over_) all[look] = title;
        return all;
    }
    // Of whoever is in the menu now.
    [[nodiscard]] Chosen& mine() { return edits_ ? edits_->looks : now_; }
    [[nodiscard]] bool isFor(const LookKind& kind) const { return !edits_ || (!kind.playersOnly && !edits_->without.contains(kind.name)); }
    void showFigure() {
        const PlacedObject* like = edits_ ? nullptr : playerObject();
        for (const auto& one : project_->objects()) {
            if (edits_ && one.id == edits_->object) like = &one;
        }
        if (!like) return;
        rigging_->setRig(room, figure_, rigFor(*like->data, mine(), false), *like->data->look);
        rigging_->face(room, figure_, {.across = turn_});
    }

    // ---- The menu ----

    [[nodiscard]] std::vector<MenuChoice> lines(const std::string& page) {
        std::vector<MenuChoice> all;
        for (const auto& kind : kinds_) {
            if (kind.page != page || !isFor(kind) || !isThere(kind, mine())) continue;
            MenuChoice line{kind.title};
            line.value = [this, name = kind.name]() -> std::string {
                const LookKind* now = find(name);
                return now ? interface_->translate(titleIn(*now, mine())) : "";
            };
            line.turned = [this, name = kind.name](int by) {
                const LookKind* now = find(name);
                if (!now) return;
                const auto count = static_cast<int>(now->choices.size());
                mine()[name] = now->choices[static_cast<std::size_t>((static_cast<int>(indexOf(*now, mine())) + by + count) % count)].title;
                showFigure();
            };
            all.push_back(std::move(line));
        }
        addLast(all);
        return all;
    }
    // One color of the body, mixed from red, green and blue.
    [[nodiscard]] std::vector<MenuChoice> mixingLines() {
        std::vector<MenuChoice> all;
        std::vector<std::string> names;
        for (const auto& kind : kinds_) {
            if (kind.replaces) names.push_back(kind.name);
        }
        if (std::find(names.begin(), names.end(), mixing_) == names.end()) mixing_ = names.front();
        MenuChoice which{"Color of"};
        which.value = [this] { const LookKind* kind = find(mixing_); return kind ? interface_->translate(kind->title) : std::string(); };
        which.turned = [this, names](int by) {
            const auto count = static_cast<int>(names.size()), at = static_cast<int>(std::find(names.begin(), names.end(), mixing_) - names.begin());
            mixing_ = names[static_cast<std::size_t>((at + by + count) % count)];
        };
        all.push_back(std::move(which));
        for (std::size_t i = 0; i < 3; ++i) {
            MenuChoice line{i == 0 ? "Red" : i == 1 ? "Green" : "Blue"};
            line.value = [this, i] { return std::to_string(partsNow()[i]); };
            line.turned = [this, i](int by) {
                auto parts = partsNow();
                parts[i] = std::clamp((by > 0 ? parts[i] / colorStep + 1 : (parts[i] + colorStep - 1) / colorStep - 1) * colorStep, 0, 255);
                mine()[mixing_] = mixed(parts);
                showFigure();
            };
            all.push_back(std::move(line));
        }
        all.push_back({"The usual color", [this] {
            mine().erase(mixing_);
            showFigure();
        }, false});
        addLast(all);
        return all;
    }
    [[nodiscard]] std::array<int, 3> partsNow() {
        const LookKind* kind = find(mixing_);
        if (!kind || !kind->replaces) return {};
        const auto own = mixedFor(*kind, mine());
        const Color now = own ? *own : kind->choices[indexOf(*kind, mine())].color.value_or(*kind->replaces);
        const auto whole = [](float part) { return std::clamp(static_cast<int>(std::lround(part * 255)), 0, 255); };
        return {whole(now.red), whole(now.green), whole(now.blue)};
    }
    void addLast(std::vector<MenuChoice>& all) {
        MenuChoice turn{"Turn around"};
        turn.value = [] { return std::string(); };
        turn.turned = [this](int by) {
            turn_ += by * turnStep;
            rigging_->turnTo(room, figure_, {.across = turn_}, 240);
        };
        all.push_back(std::move(turn));
        all.push_back({"Surprise me", [this] {
            for (const auto& kind : kinds_) if (isFor(kind)) mine()[kind.name] = kind.choices[std::uniform_int_distribution<std::size_t>(0, kind.choices.size() - 1)(luck_)].title;
            tellPages();
            showFigure();
        }, false});
        all.push_back({"Start over", [this] {
            std::erase_if(mine(), [&](const auto& one) { const LookKind* kind = find(one.first); return !kind || isFor(*kind); });
            tellPages();
            showFigure();
        }, false});
        all.push_back({"Done", {}});
    }

    void tellPages() {
        for (const auto& [name, page] : added_) {
            if (!edits_ && page.mixed) page.mixed();
        }
    }

    void finish() {
        open_ = false;
        rendering_->setStage(std::nullopt);
        figure_ = 0;
        if (world_->findScene(room)) world_->removeScene(room);
        if (const auto edited = std::exchange(edits_, std::nullopt)) return edited->done(written(edited->looks));
        dressPlayer();
    }

    World* world_ = nullptr;
    Rendering* rendering_ = nullptr;
    Rigging* rigging_ = nullptr;
    Animation* animation_ = nullptr;
    Assets* assets_ = nullptr;
    Commands* commands_ = nullptr;
    Interface* interface_ = nullptr;
    MainMenu* mainMenu_ = nullptr;
    GameParts* parts_ = nullptr;
    MessageBus* messages_ = nullptr;
    Project* project_ = nullptr;
    LooksKind kind_;
    std::vector<LookKind> kinds_;
    std::vector<FormKind> forms_;
    std::map<std::string, WornKind> wears_;
    mutable std::map<std::string, WornKind> painted_; // the same in other colors, once somebody wore them
    std::string worn_; // by the player, with a / between them
    std::string form_; // the name of the one that the player has now, or empty
    Chosen now_, over_;
    std::map<std::string, LooksPage> added_;
    struct Edit { // for somebody else than the player
        ObjectId object = 0;
        Chosen looks;
        std::function<void(const std::string&)> done;
        std::set<std::string> without; // each [look] that is not for them
    };
    std::optional<Edit> edits_;
    std::vector<std::string> pages_; // tabs of the menu
    std::string mixing_;             // the [look] whose color is mixed
    ObjectId figure_ = 0;
    double turn_ = 0;
    bool open_ = false;
    bool asked_ = false; // whether the player has chosen in this world
    std::mt19937 luck_{std::random_device{}()};
};

} // namespace

std::unique_ptr<Module> makeLooks() { return std::make_unique<LooksModule>(); }

} // namespace accursed
