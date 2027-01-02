// Made by AI
// What is said between computers, and what it means for the game.
//
// A message is a few lines of text. The first line is its kind:
//   ask                     the host gives a challenge before hello
//   hello, welcome, no      a guest comes in, or cannot
//   people                  who plays: number|name|what they look like
//   look                    a guest looks different now
//   scene, go, enter        everybody is always in the same scene. The host leads, and guests can ask to go
//   attack                  an object of the host attacks a guest
//   at                      where players are, about twenty times a second
//   things                  where NPCs and other moving objects are
//   make, named, gone       objects that came and went
//   block                   blocks that changed
//   all                     a guest who just came in has heard of everything now
//   value, change           numbers that are shared
//   chat, name              words of a player
//   store, stored           a guest looks into a chest of the host, or moves things
//   given                   what was in a chest that a guest dug up
//   mine                    what a guest carries, knows and wears. The host keeps it, and gives it back
//   who                     the names of everybody who played in this world before, and is not here now
//
// The host checks every guest message. A guest who is not allowed to change the shared world is
// told what is really so, and the others never see the refused message.

#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <cstdint>
#include <fstream>
#include <iostream>
#include <iterator>
#include <optional>
#include <random>
#include <set>
#include <sstream>
#include <utility>

#include "accursed/animation/animation.hpp"
#include "accursed/blocks/blocks.hpp"
#include "accursed/commands/commands.hpp"
#include "accursed/creatures/creatures.hpp"
#include "accursed/gameplay/gameplay.hpp"
#include "accursed/interface/interface.hpp"
#include "accursed/kernel/kernel.hpp"
#include "accursed/gestures/gestures.hpp"
#include "accursed/holding/holding.hpp"
#include "accursed/looks/looks.hpp"
#include "accursed/network/network.hpp"
#include "accursed/physics/physics.hpp"
#include "accursed/day/day.hpp"
#include "accursed/processing/processing.hpp"
#include "accursed/project/project.hpp"
#include "accursed/project/save_data.hpp"
#include "accursed/rigging/rigging.hpp"
#include "accursed/world/geometry.hpp"
#include "accursed/world/world_module.hpp"

namespace accursed {

namespace {

// ---- Numbers worth changing ----
constexpr double secondsBetween = 0.05;  // between two times that places are sent
constexpr double catchesUp = 12;         // how quickly things move to where they should be. Higher is less smooth
constexpr std::size_t mostSaid = 8;      // lines of the chat to look back at
constexpr std::size_t longestSaid = 500; // bytes of one chat message
constexpr std::size_t longestPart = 900; // bytes of a line from another part of the game
constexpr double apart = 1.5;            // meters between two players at the start
constexpr double jumpsAfter = 3;         // meters it may be wrong before it is put right at once
constexpr double guessesFor = 0.25;      // seconds that things keep moving without news
constexpr double patience = 10;          // seconds for connecting, and for saying hello
constexpr double searchesFor = 1;        // seconds to wait for answers of games nearby
constexpr std::size_t linesAtOnce = 1000; // in one message
constexpr std::size_t mostMade = 2000;   // objects that guests can add to one scene
constexpr std::size_t longestText = 200, longestLooks = 2000, longestHeld = 1000;
constexpr double keepsEvery = 5;         // seconds between two times that a guest tells what they have
constexpr std::size_t mostKept = 200;    // guests that one world remembers
constexpr std::size_t longestMine = 200 * 1024; // bytes
constexpr std::size_t longestName = 24;  // bytes
constexpr std::size_t mostHeard = 80;    // messages from one guest in a second, before the rest are ignored
constexpr std::size_t mostBlockLines = 4000; // block and panel lines from one guest in a second
constexpr double saysRefusalEvery = 3;   // seconds between two refusal lines for one guest
// When [network] leaves a setting out, keep what games did before this change.
// Set a flag to false, or reachUnlessSaid to "this computer", to lock a missing setting down.
constexpr bool guestsMayGoUnlessSaid = true;
constexpr bool guestsMayBuildUnlessSaid = true;
constexpr bool guestsMayMakeUnlessSaid = true;
constexpr bool guestsMayChangeUnlessSaid = true;
constexpr const char* reachUnlessSaid = "network";
constexpr const char* protocol = "11";    // change this when messages change, so old and new do not mix
constexpr int hoursEvery = 40;            // how many times something is sent before the time of the day goes along

using Lines = std::vector<std::string>;

Lines split(const std::string& text, char by) {
    Lines all;
    for (std::size_t from = 0;;) {
        const auto end = text.find(by, from);
        all.push_back(text.substr(from, end - from));
        if (end == std::string::npos) return all;
        from = end + 1;
    }
}
std::string joined(const Lines& all) {
    std::string text;
    for (const auto& line : all) text += (&line == &all.front() ? "" : "\n") + line;
    return text;
}

// Everything that comes in goes through these, because it can be anything.
[[noreturn]] void nonsense() { throw NetworkError("This message makes no sense"); }
const std::string& part(const Lines& all, std::size_t at) {
    if (at >= all.size()) nonsense();
    return all[at];
}
double numberOf(const std::string& text) {
    const auto value = numberIn(text);
    if (!value || !std::isfinite(*value) || std::abs(*value) > 1e8) nonsense();
    return *value;
}
std::vector<double> numbers(const std::string& text, std::size_t count) {
    std::vector<double> all;
    std::istringstream words(text);
    for (std::string word; words >> word && all.size() <= count;) all.push_back(numberOf(word));
    if (all.size() != count) nonsense();
    return all;
}
int whole(double value) { return static_cast<int>(std::lround(value)); }
// Words of a person, without anything that could do more than be read.
std::string plain(const std::string& text, std::size_t longest = longestText) {
    std::string safe;
    for (const char c : text) {
        if (safe.size() >= longest) break;
        if (static_cast<unsigned char>(c) >= 32 && c != 127) safe += c == '{' ? '(' : c == '}' ? ')' : c == '|' ? '/' : c;
    }
    // Not half a letter at the end.
    if (safe.size() >= longest) {
        while (!safe.empty() && (static_cast<unsigned char>(safe.back()) & 0xC0) == 0x80) safe.pop_back();
        if (!safe.empty() && static_cast<unsigned char>(safe.back()) >= 0xC0) safe.pop_back();
    }
    return trimmed(safe);
}
// It also stands in saved games, so some signs are left out.
std::string nameIn(const std::string& text) {
    std::string name;
    for (const char c : plain(text)) {
        if (c != '/' && c != '[' && c != ']' && c != '=' && c != '#') name += c;
    }
    if (name.size() > longestName) {
        std::size_t end = longestName;
        while (end > 0 && (static_cast<unsigned char>(name[end]) & 0xC0) == 0x80) --end; // not half a letter
        name.resize(end);
    }
    return trimmed(name);
}
// Short, because places are sent all the time.
std::string shortly(double value) { return textOf(std::round(value * 1000) / 1000); }
std::string words(const std::vector<double>& all) {
    std::string text;
    for (const double one : all) text += (text.empty() ? "" : " ") + shortly(one);
    return text;
}

// The SHA-256 of some bytes, as it is described in FIPS 180-4. Used so that a password is not sent as it is.
std::string sha256(std::string bytes) {
    constexpr std::array<std::uint32_t, 64> steps{
        0x428a2f98, 0x71374491, 0xb5c0fbcf, 0xe9b5dba5, 0x3956c25b, 0x59f111f1, 0x923f82a4, 0xab1c5ed5, 0xd807aa98, 0x12835b01, 0x243185be, 0x550c7dc3, 0x72be5d74, 0x80deb1fe, 0x9bdc06a7, 0xc19bf174,
        0xe49b69c1, 0xefbe4786, 0x0fc19dc6, 0x240ca1cc, 0x2de92c6f, 0x4a7484aa, 0x5cb0a9dc, 0x76f988da, 0x983e5152, 0xa831c66d, 0xb00327c8, 0xbf597fc7, 0xc6e00bf3, 0xd5a79147, 0x06ca6351, 0x14292967,
        0x27b70a85, 0x2e1b2138, 0x4d2c6dfc, 0x53380d13, 0x650a7354, 0x766a0abb, 0x81c2c92e, 0x92722c85, 0xa2bfe8a1, 0xa81a664b, 0xc24b8b70, 0xc76c51a3, 0xd192e819, 0xd6990624, 0xf40e3585, 0x106aa070,
        0x19a4c116, 0x1e376c08, 0x2748774c, 0x34b0bcb5, 0x391c0cb3, 0x4ed8aa4a, 0x5b9cca4f, 0x682e6ff3, 0x748f82ee, 0x78a5636f, 0x84c87814, 0x8cc70208, 0x90befffa, 0xa4506ceb, 0xbef9a3f7, 0xc67178f2};
    std::array<std::uint32_t, 8> sum{0x6a09e667, 0xbb67ae85, 0x3c6ef372, 0xa54ff53a, 0x510e527f, 0x9b05688c, 0x1f83d9ab, 0x5be0cd19};
    const std::uint64_t bits = static_cast<std::uint64_t>(bytes.size()) * 8;
    bytes += '\x80';
    while (bytes.size() % 64 != 56) bytes += '\0';
    for (int i = 7; i >= 0; --i) bytes += static_cast<char>(bits >> (8 * i) & 0xFF);
    for (std::size_t at = 0; at < bytes.size(); at += 64) {
        std::array<std::uint32_t, 64> w{};
        for (std::size_t i = 0; i < 64; ++i) w[i / 4] = w[i / 4] << 8 | static_cast<unsigned char>(bytes[at + i]);
        for (std::size_t i = 16; i < 64; ++i) {
            w[i] = w[i - 16] + (std::rotr(w[i - 15], 7) ^ std::rotr(w[i - 15], 18) ^ w[i - 15] >> 3) + w[i - 7] + (std::rotr(w[i - 2], 17) ^ std::rotr(w[i - 2], 19) ^ w[i - 2] >> 10);
        }
        auto [a, b, c, d, e, f, g, h] = sum;
        for (std::size_t i = 0; i < 64; ++i) {
            const std::uint32_t one = h + (std::rotr(e, 6) ^ std::rotr(e, 11) ^ std::rotr(e, 25)) + ((e & f) ^ (~e & g)) + steps[i] + w[i];
            const std::uint32_t two = (std::rotr(a, 2) ^ std::rotr(a, 13) ^ std::rotr(a, 22)) + ((a & b) ^ (a & c) ^ (b & c));
            h = g;
            g = f;
            f = e;
            e = d + one;
            d = c;
            c = b;
            b = a;
            a = one + two;
        }
        const std::array<std::uint32_t, 8> more{a, b, c, d, e, f, g, h};
        for (std::size_t i = 0; i < 8; ++i) sum[i] += more[i];
    }
    std::string text;
    for (const std::uint32_t part : sum) {
        for (int i = 7; i >= 0; --i) text += "0123456789abcdef"[part >> (4 * i) & 15];
    }
    return text;
}
std::string proofOf(const std::string& challenge, const std::string& password) { return sha256(challenge + "\n" + password); }
std::string newChallenge() {
    std::random_device random;
    std::string text;
    for (int i = 0; i < 16; ++i) {
        const unsigned value = random();
        text += "0123456789abcdef"[value & 15];
        text += "0123456789abcdef"[value >> 4 & 15];
    }
    return text;
}

class NetworkModule final : public Module, public Network, public GamePart {
public:
    NetworkModule() {
        transports_.add("tcp", [] { return makeTcpTransport(); });
    }

    ModuleInfo info() const override {
        return {"AI_accursed-network", {0, 1}, {{"network", {1, 3}}}, {{"world", {1, 0}}, {"physics", {1, 4}}, {"rigging", {1, 0}}, {"animation", {1, 0}}, {"blocks", {1, 1}}, {"assets", {1, 0}}, {"commands", {1, 0}}, {"game parts", {1, 0}}, {"interface", {1, 0}}, {"gameplay", {1, 1}}}};
    }

    void start(Kernel& kernel) override {
        world_ = &kernel.get<World>();
        physics_ = &kernel.get<Physics>();
        rigging_ = &kernel.get<Rigging>();
        animation_ = &kernel.get<Animation>();
        blocks_ = &kernel.get<Blocks>();
        assets_ = &kernel.get<Assets>();
        interface_ = &kernel.get<Interface>();
        gameplay_ = &kernel.get<Gameplay>();
        looks_ = kernel.find<Looks>();
        messages_ = &kernel.messages();
        processing_ = kernel.find<Processing>();
        day_ = kernel.find<Day>();
        stores_ = messages_->subscribe<StoreAsked>([this](const StoreAsked& asked) {
            if (role_ == NetworkRole::guest) tell({"store", scene_, placeLine(asked.at), asked.item, std::to_string(asked.count)});
        });
        lookChanges_ = messages_->subscribe<LooksChanged>([this](const LooksChanged&) {
            if (!connected() || !looks_ || looks_->shown() == toldLooks_) return;
            toldLooks_ = looks_->shown();
            if (role_ == NetworkRole::host) tellPeople();
            else tell({"look", toldLooks_});
        });
        holding_ = kernel.find<Holding>();
        holdingChanges_ = messages_->subscribe<HoldingChanged>([this](const HoldingChanged&) {
            if (connected() && !serves_) tell({"holds", std::to_string(number_), holding_->held()});
        });
        parts_ = &kernel.get<GameParts>();
        parts_->add(*this);
        attacks_ = messages_->subscribe<OtherAttacked>([this](const OtherAttacked& attack) {
            if (role_ != NetworkRole::host) return;
            for (const auto& [number, other] : others_) {
                if (other.figure != attack.figure) continue;
                for (const auto& [connection, peer] : peers_) {
                    if (peer.number == number && peer.here) transport_->send(connection, joined({"attack", scene_, attack.object}));
                }
            }
        });
        gestures_ = &kernel.get<Gestures>();
        gestureMade_ = messages_->subscribe<Gestured>([this](const Gestured& made) {
            if (!connected() || !project_) return;
            const bool own = made.object == project_->player();
            std::string name;
            if (!own && role_ == NetworkRole::host) {
                for (const auto& object : project_->objects()) {
                    if (object.id == made.object) name = object.name;
                }
            }
            if (own || !name.empty()) tell({"gesture", scene_, own ? std::to_string(number_) : "", name, made.animation, made.mirrored ? "1" : "0"});
        });
        blockChanges_ = messages_->subscribe<BlockChanged>([this](const BlockChanged& change) {
            if (applying_ || !connected() || change.scene != scene_) return;
            const BlockGrid* grid = blocks_->find(scene_);
            if (grid) tell({"block", scene_, blockLine(change.place, change.block, change.turn, grid->kinds())});
        });
        panelChanges_ = messages_->subscribe<PanelChanged>([this](const PanelChanged& change) {
            if (applying_ || !connected() || change.scene != scene_) return;
            const BlockGrid* grid = blocks_->find(scene_);
            if (grid) tell({"panel", scene_, panelLine(change.place, change.side, change.block, grid->kinds())});
        });
        ends_ = messages_->subscribe<GameEnds>([this](const GameEnds&) {
            if (role_ == NetworkRole::guest) end(""); // so that the host has the last of it
        });
        valueChanges_ = messages_->subscribe<ValueChanged>([this](const ValueChanged& change) { onValue(change); });
        addCommands(kernel.get<Commands>());
        kernel.provide<Network>(*this);
    }

    void stop() noexcept override {
        attacks_.reset();
        gestureMade_.reset();
        stores_.reset();
        processing_ = nullptr;
        day_ = nullptr;
        ends_.reset();
        characters_.clear();
        mine_.clear();
        before_.clear();
        asks_ = fresh_ = isNew_ = false;
        openWindow_ = {};
        said_.clear();
        serves_ = false;
        blockChanges_.reset();
        panelChanges_.reset();
        valueChanges_.reset();
        lookChanges_.reset();
        holdingChanges_.reset();
        looks_ = nullptr;
        parts_->remove(*this);
        transport_.reset();
        role_ = NetworkRole::alone;
        project_ = nullptr;
        others_.clear();
        peers_.clear();
        forget();
        shared_.clear();
        number_ = 0;
        searchLeft_ = 0;
    }

    // ---- The contract ----

    void serve(bool onlyHere) override {
        leaveGame();
        connection().host(port_, onlyHere || onlyHere_, title_);
        serves_ = true;
        setRole(NetworkRole::host);
        if (project_) project_->setAbsent(true);
    }

    void setOpenWindow(OpenWindow open) override { openWindow_ = std::move(open); }

    void send(const std::string& channel, const std::string& text, int to) override {
        if (!connected()) return;
        const Lines message{"part", scene_, channel, plain(text, longestPart)};
        if (role_ == NetworkRole::guest || to == 0) return tell(message);
        for (const auto& [connection, peer] : peers_) {
            if (peer.number == to && peer.here) transport_->send(connection, joined(message));
        }
    }

    std::string nameHere(const std::string& hosts) const override { return here(hosts); }
    std::string nameThere(const std::string& own) const override { return there(own); }

    void host() override { hostFor(onlyHere_); }
    void hostFor(bool onlyHere) {
        leaveGame();
        connection().host(port_, onlyHere, title_);
        number_ = 1;
        setRole(NetworkRole::host);
        interface_->say(interface_->translate("Others can join now"));
    }

    void join(const std::string& address) override {
        leaveGame();
        connection().join(address, port_);
        address_ = address;
        waited_ = 0;
        setRole(NetworkRole::joining);
    }

    void leaveGame() override { end(""); }

    NetworkRole role() const override { return role_; }
    int number() const override { return number_; }
    std::vector<NetworkPlayer> players() const override {
        if (!connected()) return {};
        std::vector<NetworkPlayer> all;
        if (!serves_) all.push_back({number_, ownName()});
        for (const auto& [number, other] : others_) all.push_back({number, other.name});
        std::sort(all.begin(), all.end(), [](const NetworkPlayer& a, const NetworkPlayer& b) { return a.number < b.number; });
        return all;
    }
    ObjectId figure(int number) const override {
        const auto found = others_.find(number);
        return found == others_.end() ? 0 : found->second.figure;
    }
    PartShelf<Transport>& transports() override { return transports_; }

    // ---- As a part of the game ----

    std::vector<std::string> sections() const override { return {"network"}; }

    void load(const GameData& game) override {
        std::set<std::string> shared;
        int port = 47310, most = 8;
        bool onlyHere = std::string(reachUnlessSaid) == "this computer";
        bool mayGo = guestsMayGoUnlessSaid, mayBuild = guestsMayBuildUnlessSaid, mayMake = guestsMayMakeUnlessSaid, mayStore = true, mayChangeAll = false;
        bool saidReach = false, saidGo = false, saidBuild = false, saidMake = false, saidChange = false;
        std::string transport = "tcp", password, guestsChange = guestsMayChangeUnlessSaid ? "yes" : "no";
        std::set<std::string> mayChange;
        for (const auto& [scene, section] : game.others) {
            if (section.kind != "network") continue;
            const auto wrong = [&section = section](const std::string& what) { throw ProjectError(section.file, section.line, what); };
            Fields fields(section);
            const double door = fields.number("port", port), people = fields.number("players", most);
            if (door < 1024 || door > 65535 || door != std::floor(door)) wrong("'port' should be a whole number from 1024 to 65535");
            if (people < 2 || people > 64 || people != std::floor(people)) wrong("'players' should be a whole number from 2 to 64");
            port = static_cast<int>(door);
            most = static_cast<int>(people);
            saidReach = saidReach || fields.find("reach");
            const std::string reach = fields.text("reach", reachUnlessSaid);
            if (reach != "network" && reach != "this computer") wrong("'reach' should be network or this computer");
            onlyHere = reach == "this computer";
            transport = fields.text("transport", transport);
            if (!transports_.has(transport)) wrong("There is no transport named '" + transport + "'");
            for (const auto& name : split(fields.text("shared", ""), ',')) {
                if (!trimmed(name).empty()) shared.insert(trimmed(name));
            }
            password = plain(fields.text("password", password));
            filePassword_ = password;
            saidGo = saidGo || fields.find("guests may go");
            saidBuild = saidBuild || fields.find("guests may build");
            saidMake = saidMake || fields.find("guests may make");
            saidChange = saidChange || fields.find("guests may change");
            mayGo = fields.yes("guests may go", mayGo);
            mayBuild = fields.yes("guests may build", mayBuild);
            mayMake = fields.yes("guests may make", mayMake);
            mayStore = fields.yes("guests may store", mayStore);
            guestsChange = fields.text("guests may change", guestsChange);
            fields.finish();
            sharedAt_ = {section.file, section.line};
        }
        const std::string changeChoice = lowercase(trimmed(guestsChange));
        if (changeChoice == "yes") mayChangeAll = true;
        else if (changeChoice != "no") {
            if (changeChoice.empty()) throw ProjectError(sharedAt_.first, sharedAt_.second, "'guests may change' should be yes, no, or the names of values");
            for (const auto& name : split(guestsChange, ',')) {
                if (!trimmed(name).empty()) mayChange.insert(trimmed(name));
            }
        }
        shared_ = std::move(shared);
        port_ = port;
        most_ = most;
        onlyHere_ = onlyHere;
        transportName_ = transport;
        filePassword_ = password;
        mayGo_ = mayGo;
        mayBuild_ = mayBuild;
        mayMake_ = mayMake;
        mayStore_ = mayStore;
        mayChangeAll_ = mayChangeAll;
        mayChange_ = std::move(mayChange);
        openNotice_.clear();
        const auto missing = [&](bool said, bool open, const char* line) {
            if (!said && open) openNotice_ += std::string(openNotice_.empty() ? "" : "\n") + line;
        };
        missing(saidReach, !onlyHere_, "reach = this computer");
        missing(saidGo, mayGo_, "guests may go = no");
        missing(saidBuild, mayBuild_, "guests may build = no");
        missing(saidMake, mayMake_, "guests may make = no");
        missing(saidChange, mayChangeAll_, "guests may change = no");
        if (!openNotice_.empty()) {
            openNotice_ = "This game leaves some [network] settings out, so playing together still works as it did before. To lock it down, add:\n" + openNotice_;
        }
        title_ = plain(readGameInfo(assets_->folders().front()).title).substr(0, 60);
    }

    void check(const GameData&) override {
        for (const auto& name : shared_) {
            const auto found = gameplay_->values().find(name);
            if (found == gameplay_->values().end()) throw ProjectError(sharedAt_.first, sharedAt_.second, "There is no [value " + name + "] to share");
            if (found->second.eachSecond != 0) throw ProjectError(sharedAt_.first, sharedAt_.second, "'" + name + "' changes by itself on every computer, with 'each second', so it cannot be shared");
        }
        if (!openNotice_.empty()) std::cout << openNotice_ << '\n';
    }

    void enter(Project& project, const RunningScene& scene) override {
        project_ = &project;
        forget();
        scene_ = scene.name;
        for (const auto& object : scene.objects) alive_.insert(object.id);
        if (role_ == NetworkRole::host) {
            for (auto& [connection, peer] : peers_) peer.here = false;
            tellsScene_ = true; // at the next tick, when all of a saved world is there
        } else if (role_ == NetworkRole::guest) {
            // Going somewhere by itself is a question to the host, who takes everybody along.
            if (std::exchange(led_, false)) {
                stepAside();
                tell({"enter", scene_});
            }
            else tell({"go", scene_});
        }
    }
    void leave() override { forget(); }

    // The guests of this world, and what they had.
    void save(SaveData& to) const override {
        if (role_ == NetworkRole::guest) return;
        for (const auto& [name, data] : characters_) {
            for (const auto& [group, values] : data) to["character " + name + "/" + group] = values;
        }
    }
    void restore(const SaveData& from) override {
        characters_.clear();
        for (const auto& [group, values] : from) {
            const auto slash = group.find('/');
            if (group.starts_with("character ") && slash != std::string::npos) characters_[group.substr(10, slash - 10)][group.substr(slash + 1)] = values;
        }
        fresh_ = true;       // the host tells the guests what they have here
        ticket_ = given_;    // and for a guest, this is that
        if (Scene* now = scene(); std::exchange(placed_, false) && now && project_ && now->has(project_->player())) stands_ = now->placement(project_->player());
        sinceKept_ = 0;
    }

    void added(const PlacedObject& object) override {
        alive_.insert(object.id);
        if (!applying_) new_.push_back(object.id);
    }

    void tick(double seconds) override {
        if (searchLeft_ > 0 && (searchLeft_ -= seconds) <= 0) showGames();
        if (role_ == NetworkRole::alone || !transport_) return;
        for (const auto& arrival : transport_->take()) {
            take(arrival);
            if (role_ == NetworkRole::alone) return;
        }
        // Not while things that came in are done, because others have to hear what this changes.
        for (const auto& object : std::exchange(attackedBy_, {})) messages_->publish(AttackArrived{object});
        if (role_ == NetworkRole::joining) {
            waited_ += seconds;
            if (waited_ > patience) end("Nobody answers there");
            return;
        }
        for (auto& [connection, peer] : peers_) {
            peer.silent += seconds;
            peer.window += seconds;
            if (peer.window >= 1) {
                peer.window = 0;
                peer.heard = 0;
                peer.heardLines = 0;
            }
            peer.sinceRefusal += seconds;
            if (peer.number == 0 && peer.silent > patience) transport_->drop(connection);
        }
        if (std::exchange(tellsScene_, false) && role_ == NetworkRole::host) {
            if (std::exchange(fresh_, false)) {
                for (auto& [connection, peer] : peers_) {
                    if (peer.number != 0) giveBack(connection, peer);
                }
            }
            tell(sceneLine("scene"));
        }
        if (role_ == NetworkRole::guest && !led_ && !scene_.empty()) {
            if (std::exchange(asks_, false)) askName();
            if ((sinceKept_ += seconds) > keepsEvery) tellMine();
        }
        follow(seconds);
        sinceSent_ += seconds;
        if (sinceSent_ < secondsBetween || scene_.empty()) return;
        sinceSent_ = 0;
        if (role_ == NetworkRole::host && day_ && day_->here() && ++hoursLeft_ >= hoursEvery) {
            hoursLeft_ = 0;
            tell({"hours", textOf(day_->hours())});
        }
        tellObjects();
        tellPlaces();
    }

private:
    struct Where {
        Vec3 position, velocity;
        double across = 0, up = 0;
        std::string clip;
        double age = 0; // seconds since the news
    };
    struct Other {
        std::string name;
        std::string looks = {}, holds = {};
        ObjectId figure = 0;
        std::optional<Where> where = {};
    };
    // For the host: someone who is connected. number is 0 until they said hello.
    struct Peer {
        int number = 0;
        bool here = false; // in the scene that the host is in
        bool named = false; // so what they have is kept
        int ticket = 0;     // for what they were given last. What they send about something older does not count
        double silent = 0, window = 0, sinceRefusal = saysRefusalEvery;
        std::size_t heard = 0, heardLines = 0;
        std::string challenge;
    };

    [[nodiscard]] bool connected() const { return role_ == NetworkRole::guest || role_ == NetworkRole::host; }
    [[nodiscard]] Scene* scene() const { return scene_.empty() ? nullptr : world_->findScene(scene_); }
    [[nodiscard]] std::string ownName() const { return name_.empty() ? "Player " + std::to_string(number_) : name_; }

    Transport& connection() {
        if (!transport_ || madeAs_ != transportName_) {
            transport_ = transports_.make(transportName_);
            madeAs_ = transportName_;
        }
        return *transport_;
    }

    void setRole(NetworkRole role) {
        role_ = role;
        toldLooks_.clear();
        if (project_) project_->setGuided(role == NetworkRole::guest);
        messages_->publish(NetworkChanged{role});
    }

    void forget() {
        scene_.clear();
        alive_.clear();
        new_.clear();
        targets_.clear();
        sent_.clear();
        toHere_.clear();
        toHost_.clear();
        attackedBy_.clear();
        ownValues_.clear();
        madeCount_ = 0;
        for (auto& [number, other] : others_) {
            other.figure = 0;
            other.where.reset();
        }
    }

    // Back to playing alone.
    void end(const std::string& why) {
        if (role_ == NetworkRole::alone) return;
        if (role_ == NetworkRole::guest) tellMine();
        asks_ = isNew_ = false;
        for (auto& [number, other] : others_) removeFigure(other);
        others_.clear();
        peers_.clear();
        targets_.clear();
        transport_->close();
        number_ = 0;
        led_ = false;
        if (project_) project_->setOthers({});
        if (std::exchange(serves_, false) && project_) project_->setAbsent(false);
        setRole(NetworkRole::alone);
        if (!why.empty()) interface_->say(interface_->translate(why));
    }

    void removeFigure(Other& other) {
        if (Scene* here = scene(); here && other.figure != 0 && here->has(other.figure)) here->remove(other.figure);
        other.figure = 0;
    }

    // To everybody who is in the game, except one connection.
    void tell(const Lines& message, int except = 0) {
        const std::string text = joined(message);
        if (role_ == NetworkRole::guest) return transport_->send(host_, text);
        const bool aboutScene = message.front() != "scene" && message.front() != "people" && message.front() != "chat" && message.front() != "holds" && message.front() != "value";
        for (const auto& [connection, peer] : peers_) {
            if (peer.number != 0 && connection != except && (peer.here || !aboutScene)) transport_->send(connection, text);
        }
    }

    // ---- What comes in ----

    void take(const Arrival& arrival) {
        const bool hosts = role_ == NetworkRole::host;
        if (arrival.kind == Arrival::Kind::opened) {
            if (hosts) {
                Peer peer;
                peer.challenge = newChallenge();
                peers_[arrival.from] = peer;
                transport_->send(arrival.from, joined({"ask", peer.challenge}));
            } else host_ = arrival.from;
            return;
        }
        if (arrival.kind == Arrival::Kind::closed) {
            if (hosts) gone(arrival.from);
            else end(role_ == NetworkRole::joining ? "Could not connect" : "The host left the game");
            return;
        }
        const Lines message = split(arrival.text, '\n');
        applying_ = true;
        try {
            if (!hosts) fromHost(message);
            else if (const auto peer = peers_.find(arrival.from); peer != peers_.end()) fromGuest(message, arrival.from, peer->second);
        } catch (const std::exception&) {
            applying_ = false;
            // One broken guest should not end the game of the others.
            if (hosts) transport_->drop(arrival.from);
            else end("The host said something that makes no sense");
        }
        applying_ = false;
    }

    void gone(int connection) {
        const auto peer = peers_.find(connection);
        if (peer == peers_.end()) return;
        const int number = peer->second.number;
        peers_.erase(peer);
        const auto other = others_.find(number);
        if (other == others_.end()) return;
        removeFigure(other->second);
        interface_->say(other->second.name + " " + interface_->translate("left"));
        others_.erase(other);
        tellPeople();
        tellFigures();
    }

    void fromGuest(const Lines& message, int connection, Peer& peer) {
        const std::string& kind = message.front();
        if (peer.number == 0) {
            if (kind != "hello") nonsense();
            welcome(message, connection, peer);
            return;
        }
        const bool blocks = kind == "block" || kind == "panel";
        // Only the newest place matters, so a pile of 'at' after a stall must not use up the limit.
        if (kind != "at") {
            if (blocks) peer.heardLines += message.size() > 2 ? message.size() - 2 : 1;
            else ++peer.heard;
        }
        const bool over = (blocks && peer.heardLines > mostBlockLines) || (!blocks && kind != "at" && peer.heard > mostHeard);
        const bool kept = kind == "enter" || kind == "name" || kind == "chat" || kind == "look" || kind == "holds" || kind == "mine" || kind == "part";
        if (over && !kept) {
            refuse(peer, kind, "");
            correctDropped(connection, peer, message);
            return;
        }
        if (over) refuse(peer, kind, "");
        if (kind == "enter") {
            if (part(message, 1) == scene_) tellAll(connection, peer);
        } else if (kind == "go") {
            const std::string& name = part(message, 1);
            if (!project_->game().scenes.contains(name)) nonsense();
            if (!mayGo_) {
                refuse(peer, kind, "change the scene");
                transport_->send(connection, joined(sceneLine("scene")));
                return;
            }
            project_->goTo(name);
        } else if (kind == "name") {
            rename(nameIn(part(message, 1)), connection, peer);
        } else if (kind == "mine") {
            if (peer.named && whole(numberOf(part(message, 1))) == peer.ticket) keep(others_.at(peer.number).name, {message.begin() + 2, message.end()});
        } else if (kind == "look") {
            setLooks(others_.at(peer.number), part(message, 1));
            tellPeople();
        } else if (kind == "holds") {
            setHolds(others_.at(peer.number), part(message, 2));
            tell({"holds", std::to_string(peer.number), others_.at(peer.number).holds}, connection);
        } else if (kind == "chat") {
            const std::string text = plain(part(message, 1), longestSaid);
            const std::string& name = others_.at(peer.number).name;
            if (text.empty()) return;
            heard(name, text);
            tell({"chat", name, text}, connection);
        } else if (kind == "change") {
            const std::string &name = part(message, 1), &object = part(message, 2);
            if (!canShare(name, object)) return;
            if (!mayChange(name)) {
                refuse(peer, kind, "change " + name);
                transport_->send(connection, joined({"value", name, object, textOf(gameplay_->value(name, object))}));
                return;
            }
            gameplay_->putValue(name, gameplay_->value(name, object) + numberOf(part(message, 3)), object);
            tellValue(name, object);
        } else if (!peer.here || part(message, 1) != scene_) return; // it is about a scene that just ended
        else if (kind == "at") {
            const auto line = split(part(message, 2), '|');
            others_.at(peer.number).where = whereIn(line);
        } else if (kind == "gesture") {
            const std::string animation = plain(part(message, 4), longestPart);
            const bool mirrored = part(message, 5) == "1";
            gestures_->show(others_.at(peer.number).figure, animation, mirrored);
            tell({"gesture", scene_, std::to_string(peer.number), "", animation, mirrored ? "1" : "0"}, connection);
        } else if (kind == "part") {
            messages_->publish(ChannelHeard{plain(part(message, 2)), plain(part(message, 3), longestPart), peer.number});
        } else if (kind == "store") {
            const BlockPlace at = placeIn(part(message, 2));
            const std::string& item = part(message, 3);
            const int asked = static_cast<int>(std::clamp(numberOf(part(message, 4)), -1e6, 1e6));
            if (!processing_) return;
            if (!mayStore_) {
                refuse(peer, kind, "use storage");
                transport_->send(connection, joined({"stored", scene_, placeLine(at), item, std::to_string(asked), "0", thingsLine(processing_->insideFor(others_.at(peer.number).name, at))}));
                return;
            }
            const int moved = item.empty() ? 0 : processing_->putFor(others_.at(peer.number).name, at, item, asked);
            transport_->send(connection, joined({"stored", scene_, placeLine(at), item, std::to_string(asked), std::to_string(moved), thingsLine(processing_->insideFor(others_.at(peer.number).name, at))}));
        } else if (kind == "block") {
            if (!mayBuild_) {
                refuse(peer, kind, "change blocks");
                correctBlocks(connection, message);
                return;
            }
            for (std::size_t i = 2; i < message.size(); ++i) {
                // What was in a chest is for the one who digs it up.
                if (processing_) {
                    const auto line = split(message[i], '|');
                    const BlockPlace at = placeIn(part(line, 0));
                    const BlockGrid* grid = blocks_->find(scene_);
                    if (const BlockId before = grid ? grid->at(at) : air; before != air && grid->kinds().kind(before).name != part(line, 2)) {
                        if (const auto things = processing_->emptiedFor(others_.at(peer.number).name, at); !things.empty()) transport_->send(connection, joined({"given", scene_, thingsLine(things)}));
                    }
                }
                setBlock(message[i]);
            }
            tell(message, connection);
        } else if (kind == "panel") {
            if (!mayBuild_) {
                refuse(peer, kind, "change panels");
                correctPanels(connection, message);
                return;
            }
            for (std::size_t i = 2; i < message.size(); ++i) setPanel(message[i]);
            tell(message, connection);
        } else if (kind == "gone") {
            if (!mayMake_) {
                refuse(peer, kind, "remove objects");
                correctGone(connection, message);
                return;
            }
            for (std::size_t i = 2; i < message.size(); ++i) takeAway(message[i]);
            tell(message, connection);
        } else if (kind == "make") {
            const auto line = split(part(message, 2), '|');
            if (!mayMake_) {
                refuse(peer, kind, "make objects");
                transport_->send(connection, joined({"gone", scene_, part(line, 2)}));
                return;
            }
            const std::string own = makeObject(line);
            transport_->send(connection, joined({"named", scene_, part(line, 2) + "|" + own}));
            tell({"make", scene_, line[0] + "|" + line[1] + "|" + own}, connection);
        } else nonsense();
    }

    void fromHost(const Lines& message) {
        const std::string& kind = message.front();
        if (kind == "no") return end(plain(part(message, 1)));
        if (kind == "ask") {
            if (role_ != NetworkRole::joining) nonsense();
            transport_->send(host_, joined({"hello", protocol, gameSum(), name_, proofOf(part(message, 1), password())}));
            return;
        }
        if (kind == "mine") {
            given_ = whole(numberOf(part(message, 1)));
            mine_ = project_->onlyPlayer(readSave(joined({message.begin() + 2, message.end()}), "mine"));
            isNew_ = true;
            return;
        }
        if (kind == "who") {
            before_.clear();
            for (std::size_t i = 2; i < message.size(); ++i) before_.push_back(nameIn(message[i]));
            asks_ = part(message, 1) == "ask";
            if (asks_) name_.clear();
            return;
        }
        if (kind == "welcome") {
            if (role_ != NetworkRole::joining) nonsense();
            number_ = whole(numberOf(part(message, 1)));
            setRole(NetworkRole::guest);
            begin(message, 2);
            interface_->say(interface_->translate("You are in the game"));
            return;
        }
        if (role_ != NetworkRole::guest) nonsense();
        if (kind == "scene") {
            // Another world of the host, where this player can have other things.
            if (isNew_) return begin(message, 1);
            if (part(message, 2) != seedNow()) {
                mine_ = project_->savePlayer();
                return begin(message, 1);
            }
            const std::string& name = part(message, 1);
            if (!project_->game().scenes.contains(name)) nonsense();
            led_ = true;
            project_->goTo(name);
        } else if (kind == "people") people(message);
        else if (kind == "holds") {
            if (const auto other = others_.find(whole(numberOf(part(message, 1)))); other != others_.end()) setHolds(other->second, part(message, 2));
        }
        else if (kind == "chat") heard(plain(part(message, 1)), plain(part(message, 2), longestSaid));
        else if (kind == "hours") {
            if (day_) day_->setHours(numberOf(part(message, 1)));
        } else if (kind == "value") {
            const std::string &name = part(message, 1), object = here(part(message, 2));
            if (canShare(name, object)) gameplay_->putValue(name, numberOf(part(message, 3)), object);
        } else if (part(message, 1) != scene_) return;
        else if (kind == "at") {
            for (std::size_t i = 2; i < message.size(); ++i) {
                const auto line = split(message[i], '|');
                const auto other = others_.find(whole(numberOf(line[0])));
                if (other != others_.end()) other->second.where = whereIn(line);
            }
        } else if (kind == "things") {
            for (std::size_t i = 2; i < message.size(); ++i) {
                const auto line = split(message[i], '|');
                if (const PlacedObject* object = project_->find(here(line[0]))) targets_[object->id] = whereIn(line);
            }
        } else if (kind == "block") {
            for (std::size_t i = 2; i < message.size(); ++i) setBlock(message[i]);
        } else if (kind == "panel") {
            for (std::size_t i = 2; i < message.size(); ++i) setPanel(message[i]);
        } else if (kind == "gone") {
            for (std::size_t i = 2; i < message.size(); ++i) takeAway(here(message[i]));
        } else if (kind == "all") {
            // What the others built and dug is there now, so this is no longer in the ground or in the air.
            Scene* now = scene();
            if (const ObjectId own = project_->player(); stands_ && now && now->has(own)) {
                now->place(own, *stands_);
                physics_->setVelocity(scene_, own, {});
            }
            stands_.reset();
        } else if (kind == "stored") {
            if (processing_) processing_->told(placeIn(part(message, 2)), thingsIn(part(message, 6)), part(message, 3), whole(numberOf(part(message, 4))), whole(numberOf(part(message, 5))));
        } else if (kind == "given") {
            for (const auto& [item, count] : thingsIn(part(message, 2))) (void)gameplay_->give(item, count);
        } else if (kind == "part") {
            messages_->publish(ChannelHeard{plain(part(message, 2)), plain(part(message, 3), longestPart), 1});
        } else if (kind == "gesture") {
            if (const std::string& number = part(message, 2); number.empty()) {
                if (const PlacedObject* object = project_->find(here(part(message, 3)))) gestures_->show(object->id, part(message, 4), part(message, 5) == "1");
            } else if (const auto other = others_.find(whole(numberOf(number))); other != others_.end()) gestures_->show(other->second.figure, part(message, 4), part(message, 5) == "1");
        } else if (kind == "attack") {
            attackedBy_.push_back(here(part(message, 2)));
        } else if (kind == "make") {
            const auto line = split(part(message, 2), '|');
            link(makeObject(line), part(line, 2));
        } else if (kind == "named") {
            const auto line = split(part(message, 2), '|');
            link(part(line, 0), part(line, 1));
        } else nonsense();
    }

    [[nodiscard]] std::string seedNow() const {
        const SaveData now = project_->save();
        const auto game = now.find("game");
        return game == now.end() || !game->second.contains("seed") ? "" : game->second.at("seed");
    }
    // The scene, its seed, and what was chosen for this world.
    [[nodiscard]] Lines sceneLine(const std::string& kind) const {
        Lines line{kind, scene_, project_ ? seedNow() : ""};
        if (!project_) return line;
        const SaveData now = project_->save();
        if (const auto world = now.find("world"); world != now.end()) {
            for (const auto& [name, text] : world->second) line.push_back(name + "|" + text);
        }
        // Parts of the land that are older than the game: "land x z|version".
        if (const auto land = now.find("land"); land != now.end()) {
            for (const auto& [place, version] : land->second) {
                if (place == scene_) line.push_back("land|" + version);
                else if (place.starts_with(scene_ + "|")) line.push_back("land " + place.substr(scene_.size() + 1) + "|" + version);
            }
        }
        return line;
    }
    // Everything starts as new, and then gets the values of the host.
    void begin(const Lines& message, std::size_t at) {
        const std::string &name = part(message, at), &seed = part(message, at + 1);
        if (!project_->game().scenes.contains(name)) nonsense();
        isNew_ = false;
        SaveData anew = std::exchange(mine_, {});
        const bool again = !anew.empty();
        // They stand where they were, if that is in this scene.
        const auto about = anew.find("character");
        placed_ = about != anew.end() && about->second.contains("scene") && about->second.at("scene") == name && anew.contains("places");
        if (!placed_) anew.erase("places");
        stands_.reset();
        const std::string building = about != anew.end() && about->second.contains("building") ? about->second.at("building") : "";
        std::map<std::string, std::string> starts;
        for (const auto& [key, value] : about == anew.end() ? starts : about->second) {
            if (key.starts_with("start ")) starts[key] = value;
        }
        anew.erase("character");
        anew["game"] = {{"scene", name}, {"joined", again ? "again" : "yes"}};
        anew["game"].insert(starts.begin(), starts.end());
        if (!building.empty()) anew["game"]["building"] = building;
        if (!seed.empty()) {
            (void)numberOf(seed.substr(0, 8)); // only digits get further
            if (seed.size() > 10 || seed.find_first_not_of("0123456789") != std::string::npos) nonsense();
            anew["game"]["seed"] = seed;
        }
        for (std::size_t i = at + 2; i < message.size(); ++i) {
            const auto line = split(message[i], '|');
            const std::string& what = part(line, 0);
            if (what == "land") anew["land"][name] = std::to_string(static_cast<int>(std::clamp(numberOf(part(line, 1)), 0.0, 1e6)));
            else if (what.starts_with("land ")) {
                const auto place = numbers(what.substr(5), 2);
                anew["land"][name + "|" + std::to_string(static_cast<int>(std::clamp(place[0], -1e6, 1e6))) + " " + std::to_string(static_cast<int>(std::clamp(place[1], -1e6, 1e6)))] = std::to_string(static_cast<int>(std::clamp(numberOf(part(line, 1)), 0.0, 1e6)));
            } else anew["world"][what] = part(line, 1);
        }
        led_ = true;
        project_->restore(std::move(anew));
    }

    // Everybody starts at the same place, so they stand next to each other instead of in each other.
    void stepAside() {
        if (placed_) return;
        Scene* now = scene();
        const BlockGrid* grid = blocks_->find(scene_);
        const ObjectId own = project_->player();
        if (!now || !grid || !now->has(own)) return;
        Placement at = now->placement(own);
        const int place = number_ % 8;
        at.position.x += apart * ((place + 1) / 2) * (place % 2 == 0 ? 1 : -1);
        const BlockPlace on = blockAt(at.position);
        const double tall = physics_->body(scene_, own).size.y;
        at.position.y = std::max(at.position.y, grid->landscape().surface(on.x, on.z) + tall / 2 + 0.05);
        now->place(own, at);
    }

    void welcome(const Lines& message, int connection, Peer& peer) {
        std::string why;
        if (part(message, 1) != protocol) why = "The host has another version of the engine";
        else if (part(message, 2) != gameSum()) why = "The host has another version of this game";
        else if (message.size() < 5 || part(message, 4) != proofOf(peer.challenge, password())) why = password().empty() ? "The host has another version of the engine" : "The password is wrong";
        else if (static_cast<int>(others_.size()) + (serves_ ? 0 : 1) >= most_) why = "This game is full";
        if (!why.empty()) {
            transport_->send(connection, joined({"no", why}));
            transport_->drop(connection);
            return;
        }
        peer.number = serves_ ? 1 : 2;
        while (others_.contains(peer.number)) ++peer.number;
        const std::string wanted = nameIn(part(message, 3)), name = nameFor(wanted, peer.number);
        others_[peer.number].name = name;
        peer.named = !wanted.empty() && name == wanted;
        giveBack(connection, peer);
        Lines line = sceneLine("welcome");
        line.insert(line.begin() + 1, std::to_string(peer.number));
        transport_->send(connection, joined(line));
        tellNames(connection, !peer.named);
        tellPeople();
        interface_->say(others_.at(peer.number).name + " " + interface_->translate("joined"));
    }

    // ---- What guests have. The host keeps it by their names ----

    void giveBack(int connection, Peer& peer) {
        peer.ticket = ++tickets_;
        const auto found = peer.named ? characters_.find(others_.at(peer.number).name) : characters_.end();
        transport_->send(connection, joined({"mine", std::to_string(peer.ticket), found == characters_.end() ? "" : writeSave(found->second)}));
    }
    void keep(const std::string& name, const Lines& text) {
        const std::string all = joined(text);
        if (all.size() > longestMine) nonsense();
        if (!characters_.contains(name) && characters_.size() >= mostKept) return;
        SaveData data = project_->onlyPlayer(readSave(all, name));
        // What everybody has together is not theirs.
        if (const auto values = data.find("values"); values != data.end()) {
            for (const auto& shared : shared_) values->second.erase(shared);
        }
        characters_[name] = std::move(data);
    }
    void tellMine() {
        sinceKept_ = 0;
        if (name_.empty() || ticket_ != given_ || isNew_ || !project_ || scene_.empty()) return;
        const std::string text = writeSave(project_->savePlayer());
        if (text.size() <= longestMine) tell({"mine", std::to_string(ticket_), text});
    }
    void tellNames(int connection, bool asks) {
        Lines message{"who", asks ? "ask" : ""};
        const auto now = players();
        for (const auto& [name, data] : characters_) {
            if (std::none_of(now.begin(), now.end(), [&, &name = name](const NetworkPlayer& one) { return one.name == name; })) message.push_back(name);
        }
        transport_->send(connection, joined(message));
    }
    // Someone who was here before gets their things. Anybody else keeps what they have.
    void rename(const std::string& wanted, int connection, Peer& peer) {
        Other& other = others_.at(peer.number);
        if (wanted.empty() || wanted == other.name) return;
        if (nameFor(wanted, peer.number) != wanted) return tellNames(connection, true);
        const std::string old = std::exchange(other.name, wanted);
        const bool had = std::exchange(peer.named, true);
        if (characters_.contains(wanted)) {
            peer.here = false;
            giveBack(connection, peer);
            transport_->send(connection, joined(sceneLine("scene")));
        } else if (auto found = had ? characters_.extract(old) : decltype(characters_)::node_type{}) {
            found.key() = wanted;
            characters_.insert(std::move(found));
        }
        tellPeople();
    }

    void askName() {
        typedName_ = name_;
        MenuData menu{.title = interface_->translate("Who are you?"), .text = interface_->translate("This world keeps your things under your name, for when you come back"), .choices = {}, .pauses = false};
        for (const auto& name : before_) menu.choices.push_back({name, [this, name] { takeName(name); }});
        MenuChoice box{interface_->translate(before_.empty() ? "Your name" : "Somebody new")};
        box.value = [this] { return typedName_; };
        box.typed = [this](const std::string& text) { typedName_ = text; };
        box.longest = longestName;
        box.chosen = [this] {
            if (nameIn(typedName_).empty()) askName();
            else takeName(typedName_);
        };
        menu.choices.push_back(std::move(box));
        interface_->open(std::move(menu));
    }
    void takeName(const std::string& given) {
        name_ = nameIn(given);
        if (role_ == NetworkRole::host) tellPeople();
        else if (role_ == NetworkRole::guest) tell({"name", name_});
    }

    void people(const Lines& message) {
        std::map<int, std::pair<std::string, std::string>> now;
        for (std::size_t i = 1; i < message.size(); ++i) {
            const auto line = split(message[i], '|');
            now[whole(numberOf(line[0]))] = {plain(part(line, 1)), part(line, 2)};
        }
        now.erase(number_);
        for (auto other = others_.begin(); other != others_.end();) {
            if (now.contains(other->first)) ++other;
            else {
                removeFigure(other->second);
                other = others_.erase(other);
            }
        }
        for (const auto& [number, person] : now) {
            others_[number].name = person.first;
            setLooks(others_[number], person.second);
        }
        messages_->publish(NetworkChanged{role_});
    }

    // Whoever knows less looks than there are leaves the others out.
    void setLooks(Other& other, const std::string& looks) {
        if (looks.size() > longestLooks || looks == other.looks) return;
        other.looks = looks;
        dress(other);
    }
    void setHolds(Other& other, const std::string& holds) {
        if (holds.size() > longestHeld) return;
        other.holds = holds;
        dress(other);
    }
    void dress(const Other& other) {
        const Scene* now = scene();
        if (looks_ && now && other.figure != 0 && now->has(other.figure)) looks_->dress(other.figure, other.looks);
        if (holding_ && now && other.figure != 0 && now->has(other.figure)) holding_->show(other.figure, other.holds);
    }

    // Nobody can take the name of someone else.
    [[nodiscard]] std::string nameFor(const std::string& wanted, int number) const {
        const std::string usual = "Player " + std::to_string(number);
        if (wanted.empty() || wanted == ownName()) return usual;
        for (const auto& [other, data] : others_) {
            if (other != number && data.name == wanted) return usual;
        }
        return wanted;
    }

    // number or name | position | velocity | across and up | clip
    static Where whereIn(const Lines& line) {
        const auto at = numbers(part(line, 1), 3), speed = numbers(part(line, 2), 3), facing = numbers(part(line, 3), 2);
        return {{at[0], at[1], at[2]}, {speed[0], speed[1], speed[2]}, facing[0], facing[1], line.size() > 4 ? line[4] : "", 0};
    }

    static std::string placeLine(const BlockPlace& at) { return words({static_cast<double>(at.x), static_cast<double>(at.y), static_cast<double>(at.z)}); }
    static BlockPlace placeIn(const std::string& text) {
        const auto at = numbers(text, 3);
        return {whole(at[0]), whole(at[1]), whole(at[2])};
    }
    // Such as "3 iron;1 gold".
    static std::string thingsLine(const std::map<std::string, int>& things) {
        std::string text;
        for (const auto& [item, count] : things) text += (text.empty() ? "" : ";") + std::to_string(count) + " " + item;
        return text;
    }
    [[nodiscard]] std::map<std::string, int> thingsIn(const std::string& text) const {
        std::map<std::string, int> all;
        for (const auto& one : split(text, ';')) {
            const auto [count, item] = firstWord(one);
            if (gameplay_->knowsItem(item)) all[item] = static_cast<int>(std::clamp(numberOf(count), 0.0, 1e6));
        }
        return all;
    }

    void setBlock(const std::string& text) {
        const auto line = split(text, '|');
        const auto at = numbers(part(line, 0), 3), turn = numbers(part(line, 1), 3);
        const BlockGrid* grid = blocks_->find(scene_);
        if (!grid) nonsense();
        const std::string& name = part(line, 2);
        const auto block = name.empty() ? std::optional(air) : grid->kinds().find(name);
        if (!block) nonsense();
        blocks_->setBlock(scene_, {whole(at[0]), whole(at[1]), whole(at[2])}, *block, blockTurn(Turn{turn[0], turn[1], turn[2]}));
    }

    // Such as "3 1 5|4|planks".
    static std::string panelLine(const BlockPlace& place, int side, BlockId block, const BlockKinds& kinds) {
        return std::to_string(place.x) + " " + std::to_string(place.y) + " " + std::to_string(place.z) + "|" + std::to_string(side) + "|" + (block == air ? "" : kinds.kind(block).name);
    }
    void setPanel(const std::string& text) {
        const auto line = split(text, '|');
        const auto at = numbers(part(line, 0), 3);
        const int side = whole(numberOf(part(line, 1)));
        const BlockGrid* grid = blocks_->find(scene_);
        if (!grid || side < 0 || side > 5) nonsense();
        const std::string& name = part(line, 2);
        const auto block = name.empty() ? std::optional(air) : grid->kinds().find(name);
        if (!block) nonsense();
        blocks_->setPanel(scene_, {whole(at[0]), whole(at[1]), whole(at[2])}, side, *block);
    }

    void takeAway(const std::string& name) {
        const PlacedObject* object = project_->find(name);
        if (!object || object->data->player) return;
        alive_.erase(object->id);
        targets_.erase(object->id);
        scene()->remove(object->id);
        if (madeCount_ > 0) --madeCount_; // so only those that are there now count
    }

    // Its name here.
    std::string makeObject(const Lines& line) {
        if (++madeCount_ > mostMade) nonsense();
        const auto at = numbers(part(line, 1), 3);
        const Vec3 place{at[0], at[1], at[2]};
        const ObjectId id = project_->make(line[0], &place);
        for (const auto& object : project_->objects()) {
            if (object.id == id) return object.name;
        }
        nonsense();
    }

    // For guests: objects that were made while playing can have another name on the host.
    [[nodiscard]] std::string here(const std::string& name) const { return toHere_.contains(name) ? toHere_.at(name) : name; }
    [[nodiscard]] std::string there(const std::string& name) const { return toHost_.contains(name) ? toHost_.at(name) : name; }
    void link(const std::string& own, const std::string& hosts) {
        if (own == hosts) return;
        toHere_[hosts] = own;
        toHost_[own] = hosts;
    }

    // ---- Values ----

    // The game's own values are shared when [network] says so. Those of objects always are, because
    // everybody sees the same objects, but not those of a player.
    [[nodiscard]] bool canShare(const std::string& name, const std::string& object) const {
        if (object.empty()) return shared_.contains(name);
        const auto kind = gameplay_->values().find(name);
        const PlacedObject* owner = project_ ? project_->find(object) : nullptr;
        return kind != gameplay_->values().end() && kind->second.eachSecond == 0 && owner && !owner->data->player;
    }
    [[nodiscard]] bool mayChange(const std::string& name) const { return mayChangeAll_ || mayChange_.contains(name); }

    [[nodiscard]] const std::string& password() const { return typed_ ? typedPassword_ : filePassword_; }

    void refuse(Peer& peer, const std::string& kind, const std::string& why) {
        if (peer.sinceRefusal < saysRefusalEvery) return;
        peer.sinceRefusal = 0;
        const std::string name = peer.number != 0 && others_.contains(peer.number) ? others_.at(peer.number).name : "Someone";
        if (why.empty()) interface_->say(name + " sent too many messages (" + kind + ")");
        else interface_->say(name + " was not allowed to " + why + " (" + kind + ")");
    }

    // A dropped message must not leave the guest with a world the host never got.
    void correctDropped(int connection, const Peer& peer, const Lines& message) {
        const std::string& kind = message.front();
        if (kind == "go") {
            transport_->send(connection, joined(sceneLine("scene")));
        } else if (kind == "change") {
            const std::string &name = part(message, 1), &object = part(message, 2);
            if (canShare(name, object)) transport_->send(connection, joined({"value", name, object, textOf(gameplay_->value(name, object))}));
        } else if (!peer.here || part(message, 1) != scene_) {
            return;
        } else if (kind == "block") {
            correctBlocks(connection, message);
        } else if (kind == "panel") {
            correctPanels(connection, message);
        } else if (kind == "gone") {
            correctGone(connection, message);
        } else if (kind == "make") {
            transport_->send(connection, joined({"gone", scene_, part(split(part(message, 2), '|'), 2)}));
        } else if (kind == "store" && processing_) {
            const BlockPlace at = placeIn(part(message, 2));
            const std::string& item = part(message, 3);
            const int asked = static_cast<int>(std::clamp(numberOf(part(message, 4)), -1e6, 1e6));
            transport_->send(connection, joined({"stored", scene_, placeLine(at), item, std::to_string(asked), "0", thingsLine(processing_->insideFor(others_.at(peer.number).name, at))}));
        }
    }

    void correctBlocks(int connection, const Lines& message) {
        const BlockGrid* grid = blocks_->find(scene_);
        if (!grid) return;
        Lines back{"block", scene_};
        for (std::size_t i = 2; i < message.size(); ++i) {
            const auto line = split(message[i], '|');
            const auto at = numbers(part(line, 0), 3);
            const BlockPlace place{whole(at[0]), whole(at[1]), whole(at[2])};
            back.push_back(blockLine(place, grid->at(place), grid->turnAt(place), grid->kinds()));
        }
        if (back.size() > 2) transport_->send(connection, joined(back));
    }

    void correctPanels(int connection, const Lines& message) {
        const BlockGrid* grid = blocks_->find(scene_);
        if (!grid) return;
        Lines back{"panel", scene_};
        for (std::size_t i = 2; i < message.size(); ++i) {
            const auto line = split(message[i], '|');
            const auto at = numbers(part(line, 0), 3);
            const int side = whole(numberOf(part(line, 1)));
            if (side < 0 || side > 5) continue;
            const BlockPlace place{whole(at[0]), whole(at[1]), whole(at[2])};
            back.push_back(panelLine(place, side, grid->panelAt(place, side), grid->kinds()));
        }
        if (back.size() > 2) transport_->send(connection, joined(back));
    }

    void correctGone(int connection, const Lines& message) {
        for (std::size_t i = 2; i < message.size(); ++i) {
            const PlacedObject* object = project_->find(message[i]);
            if (!object || !scene() || !scene()->has(object->id) || object->data->player) continue;
            const Vec3 at = scene()->placement(object->id).position;
            transport_->send(connection, joined({"make", scene_, object->data->name + "|" + words({at.x, at.y, at.z}) + "|" + object->name}));
        }
    }

    void onValue(const ValueChanged& change) {
        if (applying_ || !connected() || !canShare(change.name, change.object)) return;
        if (role_ == NetworkRole::host) tellValue(change.name, change.object);
        else tell({"change", change.name, there(change.object), textOf(change.now - change.before)});
    }

    void tellValue(const std::string& name, const std::string& object) {
        if (!object.empty()) ownValues_.insert({name, object});
        tell({"value", name, object, textOf(gameplay_->value(name, object))});
    }

    // ---- What goes out ----

    void tellPeople() {
        Lines message{"people"};
        for (const auto& player : players()) {
            const auto other = others_.find(player.number);
            message.push_back(std::to_string(player.number) + "|" + player.name + "|" + (other != others_.end() ? other->second.looks : looks_ ? looks_->shown() : ""));
        }
        tell(message);
        messages_->publish(NetworkChanged{role_});
    }

    // Everything about this scene that is not in its file, for someone who just came in.
    void tellAll(int connection, Peer& peer) {
        peer.here = true;
        if (holding_ && !serves_) transport_->send(connection, joined({"holds", std::to_string(number_), holding_->held()}));
        for (const auto& [number, other] : others_) {
            if (number != peer.number) transport_->send(connection, joined({"holds", std::to_string(number), other.holds}));
        }
        const auto send = [&](const std::string& kind, const Lines& all) {
            for (std::size_t from = 0; from < all.size(); from += linesAtOnce) {
                Lines message{kind, scene_};
                message.insert(message.end(), all.begin() + static_cast<std::ptrdiff_t>(from), all.begin() + static_cast<std::ptrdiff_t>(std::min(from + linesAtOnce, all.size())));
                transport_->send(connection, joined(message));
            }
        };
        const auto made = project_->save()["made"]; // name = source|x y z
        for (const auto& [name, from] : made) {
            const auto line = split(from, '|');
            send("make", {line[0] + "|" + part(line, 1) + "|" + name});
        }
        Lines gone, blocks;
        for (const auto& object : project_->objects()) {
            if (!scene()->has(object.id) && !object.data->player) gone.push_back(object.name);
        }
        send("gone", gone);
        if (const BlockGrid* grid = blocks_->find(scene_)) {
            for (const auto& [place, change] : grid->changes()) blocks.push_back(blockLine(place, change.block, change.turn, grid->kinds()));
        }
        send("block", blocks);
        Lines panels;
        if (const BlockGrid* grid = blocks_->find(scene_)) {
            for (const auto& [place, all] : grid->panelChanges()) {
                for (int side = 0; side < 6; ++side) panels.push_back(panelLine(place, side, all[static_cast<std::size_t>(side)], grid->kinds()));
            }
        }
        send("panel", panels);
        for (const auto& name : shared_) transport_->send(connection, joined({"value", name, "", textOf(gameplay_->value(name))}));
        for (const auto& [name, object] : ownValues_) {
            if (canShare(name, object)) transport_->send(connection, joined({"value", name, object, textOf(gameplay_->value(name, object))}));
        }
        transport_->send(connection, joined({"all", scene_}));
        messages_->publish(GuestArrived{peer.number});
        sent_.clear(); // so that all places are sent again
    }

    static std::string blockLine(const BlockPlace& place, BlockId block, BlockTurn turn, const BlockKinds& kinds) {
        const Turn degrees = degreesOf(turn);
        return words({static_cast<double>(place.x), static_cast<double>(place.y), static_cast<double>(place.z)}) + "|" + words({degrees.x, degrees.y, degrees.z}) + "|" + (block == air ? "" : kinds.kind(block).name);
    }

    // Objects that came and went here since the last time.
    void tellObjects() {
        const Scene& now = *scene();
        for (const ObjectId id : std::exchange(new_, {})) {
            const auto& all = project_->objects();
            const auto object = std::find_if(all.begin(), all.end(), [&](const PlacedObject& one) { return one.id == id; });
            if (object == all.end() || !now.has(id)) continue;
            const Vec3 at = now.placement(id).position;
            tell({"make", scene_, object->data->name + "|" + words({at.x, at.y, at.z}) + "|" + object->name});
        }
        Lines message{"gone", scene_};
        for (const auto& object : project_->objects()) {
            if (now.has(object.id) || alive_.erase(object.id) == 0 || object.data->player) continue;
            message.push_back(role_ == NetworkRole::guest ? there(object.name) : object.name);
        }
        if (message.size() > 2) tell(message);
    }

    [[nodiscard]] std::string whereLine(const std::string& who, ObjectId id, bool rigged) const {
        const Vec3 at = scene()->placement(id).position, speed = physics_->body(scene_, id).velocity;
        const Facing facing = rigged ? rigging_->facing(scene_, id) : Facing{};
        return who + "|" + words({at.x, at.y, at.z}) + "|" + words({speed.x, speed.y, speed.z}) + "|" + words({facing.across, facing.up}) + "|" + (rigged ? animation_->playing(scene_, id) : "");
    }

    void tellPlaces() {
        const Scene& now = *scene();
        const ObjectId own = project_->player();
        Lines at{"at", scene_};
        for (const auto& object : project_->objects()) {
            if (!serves_ && object.id == own && now.has(own)) at.push_back(whereLine(std::to_string(number_), own, object.data->rig != nullptr));
        }
        if (role_ == NetworkRole::guest) {
            if (at.size() > 2) tell(at);
            return;
        }
        for (const auto& [number, other] : others_) {
            if (!other.where) continue;
            const Where& w = *other.where;
            at.push_back(std::to_string(number) + "|" + words({w.position.x, w.position.y, w.position.z}) + "|" + words({w.velocity.x, w.velocity.y, w.velocity.z}) + "|" + words({w.across, w.up}) + "|" + w.clip);
        }
        if (at.size() > 2) tell(at);

        Lines things{"things", scene_};
        for (const auto& object : project_->objects()) {
            if (object.data->player || !object.data->body || object.data->body->kind != BodyKind::moving || !now.has(object.id)) continue;
            std::string line = whereLine(object.name, object.id, object.data->rig != nullptr);
            // Nothing about things that stand still.
            if (std::string& before = sent_[object.id]; before != line) {
                things.push_back(line);
                before = std::move(line);
            }
            if (things.size() < linesAtOnce) continue;
            tell(things);
            things.resize(2);
        }
        if (things.size() > 2) tell(things);
    }

    // ---- Showing the others ----

    void follow(double seconds) {
        Scene* now = scene();
        if (!now) return;
        bool isNew = false;
        for (auto& [number, other] : others_) {
            if (!other.where) continue;
            Where& to = *other.where;
            if (other.figure == 0) {
                other.figure = project_->makeFigure(to.position);
                if (other.figure == 0) continue; // this game has no player to look like
                dress(other);
                isNew = true;
            }
            if (!now->has(other.figure)) continue;
            Placement at = now->placement(other.figure);
            at.position = nearer(at.position, to, seconds);
            now->place(other.figure, at);
            if (!rigging_->rig(scene_, other.figure)) continue;
            rigging_->turnTo(scene_, other.figure, {to.across, to.up});
            if (animation_->findClip(to.clip)) animation_->play(scene_, other.figure, to.clip);
        }
        if (isNew) tellFigures();

        std::erase_if(targets_, [&](const auto& entry) { return !now->has(entry.first); });
        for (auto& [id, to] : targets_) {
            Placement at = now->placement(id);
            const Vec3 wanted = nearer(at.position, to, seconds);
            const Vec3 way = geometry::minus(to.position, at.position);
            if (std::sqrt(geometry::dot(way, way)) > jumpsAfter) {
                at.position = wanted;
                now->place(id, at);
            }
            // Through its speed, so it still walks on the ground and moves its legs.
            const Vec3 pull = geometry::times(geometry::minus(to.position, now->placement(id).position), catchesUp / 2);
            physics_->setVelocity(scene_, id, geometry::plus(to.age < guessesFor ? to.velocity : Vec3{}, pull));
            if (rigging_->rig(scene_, id)) rigging_->turnTo(scene_, id, {to.across, to.up});
        }
    }

    // Where it should be next, on the way to where it is now for the others.
    static Vec3 nearer(const Vec3& from, Where& to, double seconds) {
        to.age += seconds;
        if (to.age < guessesFor) to.position = geometry::plus(to.position, geometry::times(to.velocity, seconds));
        const Vec3 way = geometry::minus(to.position, from);
        if (std::sqrt(geometry::dot(way, way)) > jumpsAfter) return to.position;
        return geometry::plus(from, geometry::times(way, 1 - std::exp(-catchesUp * seconds)));
    }

    // NPCs of the host should notice them too.
    void tellFigures() {
        std::vector<ObjectId> all;
        for (const auto& [number, other] : others_) {
            if (other.figure != 0) all.push_back(other.figure);
        }
        project_->setOthers(std::move(all));
    }

    // ---- Commands and menus ----

    void addCommands(Commands& commands) {
        const auto nothing = [](const std::string& rest) {
            if (!rest.empty()) throw CommandError("'" + rest + "' does not belong here");
        };
        commands.add({"host", "host: lets others join this game", [this](const std::string&, const Doer&) { host(); }, nothing});
        commands.add({"join", "join <address>: plays in the game of another computer, such as 'join 192.168.1.20'. A password can follow the address", [this](const std::string& rest, const Doer&) {
            const auto space = rest.find(' ');
            if (space == std::string::npos) join(rest);
            else {
                typed_ = true;
                typedPassword_ = plain(rest.substr(space + 1));
                join(trimmed(rest.substr(0, space)));
            }
        }, [](const std::string& rest) {
            if (rest.empty()) throw CommandError("This needs an address, such as 'join 192.168.1.20'");
        }});
        commands.add({"password", "password <text>: the password for hosting or joining. Empty means none", [this](const std::string& rest, const Doer&) {
            typed_ = true;
            typedPassword_ = plain(rest);
        }, {}});
        commands.add({"kick", "kick <name>: the host sends a guest away", [this](const std::string& rest, const Doer&) {
            if (role_ != NetworkRole::host) throw CommandError("Only the host can send someone away");
            for (auto& [connection, peer] : peers_) {
                if (peer.number != 0 && others_.contains(peer.number) && others_.at(peer.number).name == rest) {
                    transport_->send(connection, joined({"no", "The host sent you away"}));
                    transport_->drop(connection);
                    return;
                }
            }
            throw CommandError("There is no player named '" + rest + "'");
        }, [](const std::string& rest) {
            if (rest.empty()) throw CommandError("This needs the name of a player");
        }});
        commands.add({"leave game", "leave game: plays alone again", [this](const std::string&, const Doer&) { leaveGame(); }, nothing});
        commands.add({"play together", "play together: a menu to host a game, or to find one nearby", [this](const std::string&, const Doer&) { showMenu(); }, nothing});
        commands.add({"open window", "open window: one more player on this computer, in a window of their own", [this](const std::string&, const Doer&) { openAnother(); }, nothing});
        commands.add({"nickname", "nickname <name>: what others see", [this](const std::string& rest, const Doer&) {
            takeName(rest);
        }, {}});
        commands.add({"chat", "chat <text>: says something to everybody who plays. Without a text it opens a box to type in", [this](const std::string& rest, const Doer&) {
            const std::string text = plain(rest, longestSaid);
            if (text.empty()) openChat();
            else sayInChat(text);
        }, {}});
        commands.addReader([this](const std::string& name, const Doer&) -> std::optional<std::string> {
            if (name == "players") return std::to_string(others_.size() + (serves_ ? 0 : 1));
            if (name != "network") return std::nullopt;
            return role_ == NetworkRole::host ? "host" : role_ == NetworkRole::guest ? "guest" : role_ == NetworkRole::joining ? "joining" : "alone";
        });
    }

    void sayInChat(const std::string& text) {
        heard(ownName(), text);
        if (role_ == NetworkRole::host) tell({"chat", ownName(), text});
        else if (role_ == NetworkRole::guest) tell({"chat", text});
    }
    void heard(const std::string& name, const std::string& text) {
        said_.push_back(name + ": " + text);
        if (said_.size() > mostSaid) said_.erase(said_.begin());
        interface_->say(said_.back());
        messages_->publish(ChatSaid{name, text});
    }
    // The last things that were said, and a box for what comes next. The game goes on behind it.
    void openChat() {
        typing_.clear();
        MenuData menu{.title = "", .text = "", .choices = {}, .pauses = false, .atBottom = true};
        menu.refill = [this](MenuData& now) {
            now.text.clear();
            for (const auto& line : said_) now.text += (now.text.empty() ? "" : "\n") + line;
            if (now.text.empty()) now.text = interface_->translate("Enter sends it, and Escape closes this");
            MenuChoice box{interface_->translate("Say")};
            box.value = [this] { return typing_; };
            box.typed = [this](const std::string& text) { typing_ = text; };
            box.longest = longestSaid;
            box.chosen = [this] {
                if (const std::string text = plain(typing_, longestSaid); !text.empty()) sayInChat(text);
                typing_.clear();
            };
            now.choices = {std::move(box)};
        };
        menu.again = 0.5;
        interface_->open(std::move(menu));
    }

    // Without anybody else, this window lets the new one in.
    void openAnother() {
        if (!openWindow_) throw CommandError("There can be no other window here");
        if (role_ == NetworkRole::joining) throw CommandError("This window is still joining");
        if (role_ == NetworkRole::alone) hostFor(true);
        openWindow_(role_ == NetworkRole::guest ? address_ : "127.0.0.1");
        interface_->say(interface_->translate("Another window opens"));
    }

    // Mistakes are shown, because nobody sees the title of the window behind a menu.
    void attempt(const std::function<void()>& what) {
        try {
            what();
        } catch (const std::exception& error) {
            interface_->say(error.what());
        }
    }

    void showMenu() {
        MenuData menu{.title = interface_->translate("Play together"), .text = "", .choices = {}};
        if (connected()) {
            for (const auto& player : players()) menu.text += (menu.text.empty() ? "" : "\n") + player.name;
            if (openWindow_) menu.choices.push_back({interface_->translate("Open another window"), [this] { attempt([this] { openAnother(); }); }});
            menu.choices.push_back({interface_->translate("Your name") + ": " + ownName(), [this] { askName(); }});
            menu.choices.push_back({interface_->translate("Leave the game"), [this] { leaveGame(); }});
        } else {
            menu.choices.push_back({interface_->translate("Let others join"), [this] { attempt([this] { host(); }); }});
            menu.choices.push_back({interface_->translate("Find a game nearby"), [this] {
                attempt([this] {
                    connection().search(port_, onlyHere_);
                    searchLeft_ = searchesFor;
                    interface_->say(interface_->translate("Searching"));
                });
            }});
            if (openWindow_) menu.choices.push_back({interface_->translate("Open another window"), [this] { attempt([this] { openAnother(); }); }});
        }
        interface_->open(std::move(menu));
    }

    void showGames() {
        MenuData menu{.title = interface_->translate("Games nearby"), .text = "", .choices = {}};
        for (const auto& game : connection().nearby()) {
            menu.choices.push_back({plain(game.title) + "   " + game.address, [this, address = game.address] { attempt([&] { join(address); }); }});
        }
        if (menu.choices.empty()) menu.text = interface_->translate("There are none now");
        interface_->open(std::move(menu));
    }

    // Two computers can only play together with the same files. Pictures, sounds and languages may differ.
    [[nodiscard]] std::string gameSum() const {
        std::map<std::string, std::filesystem::path> files;
        for (const auto& folder : assets_->folders()) {
            for (const auto& [file, time] : assets_->times()) {
                const auto name = file.lexically_relative(folder);
                if (name.empty() || *name.begin() == ".." || file.extension() != ".txt" || *name.begin() == "languages") continue;
                files[name.generic_string()] = file;
            }
        }
        std::uint64_t sum = 14695981039346656037u;
        const auto add = [&](const std::string& text) {
            for (const char c : text) {
                if (c != '\r') sum = (sum ^ static_cast<unsigned char>(c)) * 1099511628211u;
            }
        };
        for (const auto& [name, file] : files) {
            std::ifstream in(file, std::ios::binary);
            add(name + "\n");
            add(std::string(std::istreambuf_iterator<char>(in), {}));
        }
        return std::to_string(sum);
    }

    PartShelf<Transport> transports_{"transport"};
    std::unique_ptr<Transport> transport_;
    std::string transportName_ = "tcp", madeAs_, title_, name_;
    std::set<std::string> shared_, mayChange_;
    std::pair<std::string, int> sharedAt_;
    int port_ = 0, most_ = 8;
    bool onlyHere_ = false, serves_ = false, mayGo_ = true, mayBuild_ = true, mayMake_ = true, mayStore_ = true, mayChangeAll_ = true;
    std::string filePassword_, typedPassword_, openNotice_;
    bool typed_ = false;
    std::string address_; // that was joined last
    OpenWindow openWindow_;
    std::vector<std::string> said_; // the last lines of the chat
    std::string typing_;
    std::vector<std::string> attackedBy_; // objects, for a guest
    Subscription attacks_, ends_, stores_;
    Processing* processing_ = nullptr;
    Day* day_ = nullptr;

    std::map<std::string, SaveData> characters_; // for the host: what each guest had, by name
    int tickets_ = 0;
    bool fresh_ = false;                         // a saved game was just opened
    // For a guest.
    SaveData mine_;                   // from the host, for the next world
    std::vector<std::string> before_; // names that are free
    std::string typedName_;
    std::optional<Placement> stands_; // where they were, until the world around it is there
    int given_ = 0, ticket_ = 0;      // of what came last, and of what this player has now
    bool isNew_ = false, asks_ = false, placed_ = false;
    double sinceKept_ = 0;
    int hoursLeft_ = 0;

    NetworkRole role_ = NetworkRole::alone;
    int number_ = 0, host_ = 0;
    std::map<int, Peer> peers_;   // by connection, for the host
    std::map<int, Other> others_; // by number
    bool applying_ = false;       // something that came in, so it is not sent back
    bool tellsScene_ = false;     // the host went to another scene
    bool led_ = false;            // the next scene is the one the host is in
    double waited_ = 0, sinceSent_ = 0, searchLeft_ = 0;

    std::string scene_;
    std::set<ObjectId> alive_;
    std::vector<ObjectId> new_;
    std::map<ObjectId, Where> targets_;
    std::map<ObjectId, std::string> sent_;
    std::map<std::string, std::string> toHere_, toHost_;
    std::set<std::pair<std::string, std::string>> ownValues_; // of objects, that changed here: value and object
    std::size_t madeCount_ = 0;

    World* world_ = nullptr;
    Physics* physics_ = nullptr;
    Rigging* rigging_ = nullptr;
    Animation* animation_ = nullptr;
    Blocks* blocks_ = nullptr;
    Assets* assets_ = nullptr;
    Interface* interface_ = nullptr;
    Gameplay* gameplay_ = nullptr;
    GameParts* parts_ = nullptr;
    MessageBus* messages_ = nullptr;
    Looks* looks_ = nullptr;
    std::string toldLooks_;
    Holding* holding_ = nullptr;
    Subscription holdingChanges_, gestureMade_;
    Gestures* gestures_ = nullptr;
    Subscription lookChanges_;
    Project* project_ = nullptr;
    Subscription blockChanges_, panelChanges_, valueChanges_;
};

} // namespace

std::unique_ptr<Module> makeNetwork() { return std::make_unique<NetworkModule>(); }

} // namespace accursed
