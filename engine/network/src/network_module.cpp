// Made by AI
// What is said between computers, and what it means for the game.
//
// A message is a few lines of text. The first line is its kind:
//   ask                     the host gives a challenge before hello
//   hello, welcome, no      a guest comes in, or cannot
//   people                  who plays: number|name
//   scene, go, enter        everybody is always in the same scene. The host leads, and guests can ask to go
//   at                      where players are, about twenty times a second
//   things                  where NPCs and other moving objects are
//   make, named, gone       objects that came and went
//   block                   blocks that changed
//   value, change           numbers that are shared
//   chat, name              words of a player
//
// The host checks every guest message. A guest who is not allowed to change the shared world is
// told what is really so, and the others never see the refused message.

#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <cstdint>
#include <fstream>
#include <iterator>
#include <optional>
#include <random>
#include <set>
#include <sstream>
#include <utility>

#include "accursed/animation/animation.hpp"
#include "accursed/blocks/blocks.hpp"
#include "accursed/commands/commands.hpp"
#include "accursed/gameplay/gameplay.hpp"
#include "accursed/interface/interface.hpp"
#include "accursed/kernel/kernel.hpp"
#include "accursed/network/network.hpp"
#include "accursed/physics/physics.hpp"
#include "accursed/project/project.hpp"
#include "accursed/rigging/rigging.hpp"
#include "accursed/world/geometry.hpp"
#include "accursed/world/world_module.hpp"

namespace accursed {

namespace {

// ---- Numbers worth changing ----
constexpr double secondsBetween = 0.05;  // between two times that places are sent
constexpr double catchesUp = 12;         // how quickly things move to where they should be. Higher is less smooth
constexpr double jumpsAfter = 3;         // meters it may be wrong before it is put right at once
constexpr double guessesFor = 0.25;      // seconds that things keep moving without news
constexpr double patience = 10;          // seconds for connecting, and for saying hello
constexpr double searchesFor = 1;        // seconds to wait for answers of games nearby
constexpr std::size_t linesAtOnce = 1000; // in one message
constexpr std::size_t mostMade = 2000;   // objects that guests can add to one scene
constexpr std::size_t longestText = 200;
constexpr std::size_t mostHeard = 80;    // messages from one guest in a second, before the rest are ignored
constexpr const char* protocol = "2";    // change this when messages change, so old and new do not mix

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
std::string plain(const std::string& text) {
    std::string safe;
    for (const char c : text) {
        if (safe.size() >= longestText) break;
        if (static_cast<unsigned char>(c) >= 32 && c != 127) safe += c == '{' ? '(' : c == '}' ? ')' : c == '|' ? '/' : c;
    }
    // Not half a letter at the end.
    if (safe.size() >= longestText) {
        while (!safe.empty() && (static_cast<unsigned char>(safe.back()) & 0xC0) == 0x80) safe.pop_back();
        if (!safe.empty() && static_cast<unsigned char>(safe.back()) >= 0xC0) safe.pop_back();
    }
    return trimmed(safe);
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
        return {"AI_accursed-network", {0, 1}, {{"network", {1, 0}}}, {{"world", {1, 0}}, {"physics", {1, 4}}, {"rigging", {1, 0}}, {"animation", {1, 0}}, {"blocks", {1, 1}}, {"assets", {1, 0}}, {"commands", {1, 0}}, {"game parts", {1, 0}}, {"interface", {1, 0}}, {"gameplay", {1, 1}}}};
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
        messages_ = &kernel.messages();
        parts_ = &kernel.get<GameParts>();
        parts_->add(*this);
        blockChanges_ = messages_->subscribe<BlockChanged>([this](const BlockChanged& change) {
            if (applying_ || !connected() || change.scene != scene_) return;
            const BlockGrid* grid = blocks_->find(scene_);
            if (grid) tell({"block", scene_, blockLine(change.place, change.block, change.turn, grid->kinds())});
        });
        valueChanges_ = messages_->subscribe<ValueChanged>([this](const ValueChanged& change) { onValue(change); });
        addCommands(kernel.get<Commands>());
        kernel.provide<Network>(*this);
    }

    void stop() noexcept override {
        blockChanges_.reset();
        valueChanges_.reset();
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

    void host() override {
        leaveGame();
        connection().host(port_, onlyHere_, title_);
        number_ = 1;
        setRole(NetworkRole::host);
        interface_->say(interface_->translate("Others can join now"));
    }

    void join(const std::string& address) override {
        leaveGame();
        connection().join(address, port_);
        waited_ = 0;
        setRole(NetworkRole::joining);
    }

    void leaveGame() override { end(""); }

    NetworkRole role() const override { return role_; }
    int number() const override { return number_; }
    std::vector<NetworkPlayer> players() const override {
        if (!connected()) return {};
        std::vector<NetworkPlayer> all{{number_, ownName()}};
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
        bool onlyHere = true, mayGo = false, mayBuild = false, mayMake = false, mayChangeAll = false;
        std::string transport = "tcp", password, guestsChange = "no";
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
            const std::string reach = fields.text("reach", "this computer");
            if (reach != "network" && reach != "this computer") wrong("'reach' should be network or this computer");
            onlyHere = reach == "this computer";
            transport = fields.text("transport", transport);
            if (!transports_.has(transport)) wrong("There is no transport named '" + transport + "'");
            for (const auto& name : split(fields.text("shared", ""), ',')) {
                if (!trimmed(name).empty()) shared.insert(trimmed(name));
            }
            password = plain(fields.text("password", password));
            mayGo = fields.yes("guests may go", mayGo);
            mayBuild = fields.yes("guests may build", mayBuild);
            mayMake = fields.yes("guests may make", mayMake);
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
        password_ = password;
        mayGo_ = mayGo;
        mayBuild_ = mayBuild;
        mayMake_ = mayMake;
        mayChangeAll_ = mayChangeAll;
        mayChange_ = std::move(mayChange);
        title_ = plain(readGameInfo(assets_->folders().front()).title).substr(0, 60);
    }

    void check(const GameData&) override {
        for (const auto& name : shared_) {
            const auto found = gameplay_->values().find(name);
            if (found == gameplay_->values().end()) throw ProjectError(sharedAt_.first, sharedAt_.second, "There is no [value " + name + "] to share");
            if (found->second.eachSecond != 0) throw ProjectError(sharedAt_.first, sharedAt_.second, "'" + name + "' changes by itself on every computer, with 'each second', so it cannot be shared");
        }
    }

    void enter(Project& project, const RunningScene& scene) override {
        project_ = &project;
        forget();
        scene_ = scene.name;
        for (const auto& object : scene.objects) alive_.insert(object.id);
        if (role_ == NetworkRole::host) {
            for (auto& [connection, peer] : peers_) peer.here = false;
            tell({"scene", scene_});
        } else if (role_ == NetworkRole::guest) {
            // Going somewhere by itself is a question to the host, who takes everybody along.
            if (std::exchange(led_, false)) tell({"enter", scene_});
            else tell({"go", scene_});
        }
    }
    void leave() override { forget(); }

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
            }
            if (peer.number == 0 && peer.silent > patience) transport_->drop(connection);
        }
        follow(seconds);
        sinceSent_ += seconds;
        if (sinceSent_ < secondsBetween || scene_.empty()) return;
        sinceSent_ = 0;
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
        ObjectId figure = 0;
        std::optional<Where> where = {};
    };
    // For the host: someone who is connected. number is 0 until they said hello.
    struct Peer {
        int number = 0;
        bool here = false; // in the scene that the host is in
        double silent = 0, window = 0;
        std::size_t heard = 0;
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
        for (auto& [number, other] : others_) removeFigure(other);
        others_.clear();
        peers_.clear();
        targets_.clear();
        transport_->close();
        number_ = 0;
        led_ = false;
        if (project_) project_->setOthers({});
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
        const bool aboutScene = message.front() != "scene" && message.front() != "people" && message.front() != "chat" && message.front() != "value";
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
        if (++peer.heard > mostHeard) {
            refuse(peer, kind, "too many messages");
            return;
        }
        if (kind == "enter") {
            if (part(message, 1) == scene_) tellAll(connection, peer);
        } else if (kind == "go") {
            const std::string& name = part(message, 1);
            if (!project_->game().scenes.contains(name)) nonsense();
            if (!mayGo_) {
                refuse(peer, kind, "change the scene");
                transport_->send(connection, joined({"scene", scene_}));
                return;
            }
            project_->goTo(name);
        } else if (kind == "name") {
            others_.at(peer.number).name = nameFor(plain(part(message, 1)), peer.number);
            tellPeople();
        } else if (kind == "chat") {
            const std::string text = plain(part(message, 1));
            const std::string& name = others_.at(peer.number).name;
            interface_->say(name + ": " + text);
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
        } else if (kind == "block") {
            if (!mayBuild_) {
                refuse(peer, kind, "change blocks");
                correctBlocks(connection, message);
                return;
            }
            for (std::size_t i = 2; i < message.size(); ++i) setBlock(message[i]);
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
            transport_->send(host_, joined({"hello", protocol, gameSum(), plain(name_), proofOf(part(message, 1), password_)}));
            return;
        }
        if (kind == "welcome") {
            if (role_ != NetworkRole::joining) nonsense();
            const std::string& name = part(message, 2);
            if (!project_->game().scenes.contains(name)) nonsense();
            number_ = whole(numberOf(part(message, 1)));
            setRole(NetworkRole::guest);
            led_ = true;
            // Everything starts as new, and then gets the values of the host.
            project_->restore({{"game", {{"scene", name}}}});
            interface_->say(interface_->translate("You are in the game"));
            return;
        }
        if (role_ != NetworkRole::guest) nonsense();
        if (kind == "scene") {
            const std::string& name = part(message, 1);
            if (!project_->game().scenes.contains(name)) nonsense();
            led_ = true;
            project_->goTo(name);
        } else if (kind == "people") people(message);
        else if (kind == "chat") interface_->say(plain(part(message, 1)) + ": " + plain(part(message, 2)));
        else if (kind == "value") {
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
        } else if (kind == "gone") {
            for (std::size_t i = 2; i < message.size(); ++i) takeAway(here(message[i]));
        } else if (kind == "make") {
            const auto line = split(part(message, 2), '|');
            link(makeObject(line), part(line, 2));
        } else if (kind == "named") {
            const auto line = split(part(message, 2), '|');
            link(part(line, 0), part(line, 1));
        } else nonsense();
    }

    void welcome(const Lines& message, int connection, Peer& peer) {
        std::string why;
        if (part(message, 1) != protocol) why = "The host has another version of the engine";
        else if (part(message, 2) != gameSum()) why = "The host has another version of this game";
        else if (message.size() < 5 || part(message, 4) != proofOf(peer.challenge, password_)) why = password_.empty() ? "The host has another version of the engine" : "The password is wrong";
        else if (static_cast<int>(others_.size()) + 1 >= most_) why = "This game is full";
        if (!why.empty()) {
            transport_->send(connection, joined({"no", why}));
            transport_->drop(connection);
            return;
        }
        peer.number = 2;
        while (others_.contains(peer.number)) ++peer.number;
        others_[peer.number].name = nameFor(plain(part(message, 3)), peer.number);
        transport_->send(connection, joined({"welcome", std::to_string(peer.number), scene_}));
        tellPeople();
        interface_->say(others_.at(peer.number).name + " " + interface_->translate("joined"));
    }

    void people(const Lines& message) {
        std::map<int, std::string> now;
        for (std::size_t i = 1; i < message.size(); ++i) {
            const auto line = split(message[i], '|');
            now[whole(numberOf(line[0]))] = plain(part(line, 1));
        }
        now.erase(number_);
        for (auto other = others_.begin(); other != others_.end();) {
            if (now.contains(other->first)) ++other;
            else {
                removeFigure(other->second);
                other = others_.erase(other);
            }
        }
        for (const auto& [number, name] : now) others_[number].name = name;
        messages_->publish(NetworkChanged{role_});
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

    void takeAway(const std::string& name) {
        const PlacedObject* object = project_->find(name);
        if (!object || object->data->player) return;
        alive_.erase(object->id);
        targets_.erase(object->id);
        scene()->remove(object->id);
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

    void refuse(const Peer& peer, const std::string& kind, const std::string& why) {
        const std::string name = peer.number != 0 && others_.contains(peer.number) ? others_.at(peer.number).name : "Someone";
        interface_->say(name + " was not allowed to " + why + " (" + kind + ")");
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
        for (const auto& player : players()) message.push_back(std::to_string(player.number) + "|" + player.name);
        tell(message);
        messages_->publish(NetworkChanged{role_});
    }

    // Everything about this scene that is not in its file, for someone who just came in.
    void tellAll(int connection, Peer& peer) {
        peer.here = true;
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
        for (const auto& name : shared_) transport_->send(connection, joined({"value", name, "", textOf(gameplay_->value(name))}));
        for (const auto& [name, object] : ownValues_) {
            if (canShare(name, object)) transport_->send(connection, joined({"value", name, object, textOf(gameplay_->value(name, object))}));
        }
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
            if (object.id == own && now.has(own)) at.push_back(whereLine(std::to_string(number_), own, object.data->rig != nullptr));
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
                password_ = plain(rest.substr(space + 1));
                join(trimmed(rest.substr(0, space)));
            }
        }, [](const std::string& rest) {
            if (rest.empty()) throw CommandError("This needs an address, such as 'join 192.168.1.20'");
        }});
        commands.add({"password", "password <text>: the password for hosting or joining. Empty means none", [this](const std::string& rest, const Doer&) { password_ = plain(rest); }, {}});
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
        commands.add({"nickname", "nickname <name>: what others see", [this](const std::string& rest, const Doer&) {
            name_ = plain(rest).substr(0, 24);
            if (role_ == NetworkRole::host) tellPeople();
            else if (role_ == NetworkRole::guest) tell({"name", name_});
        }, {}});
        commands.add({"chat", "chat <text>: says something to everybody who plays", [this](const std::string& rest, const Doer&) {
            const std::string text = plain(rest);
            if (text.empty()) return;
            interface_->say(ownName() + ": " + text);
            if (role_ == NetworkRole::host) tell({"chat", ownName(), text});
            else if (role_ == NetworkRole::guest) tell({"chat", text});
        }, {}});
        commands.addReader([this](const std::string& name, const Doer&) -> std::optional<std::string> {
            if (name == "players") return std::to_string(others_.size() + 1);
            if (name != "network") return std::nullopt;
            return role_ == NetworkRole::host ? "host" : role_ == NetworkRole::guest ? "guest" : role_ == NetworkRole::joining ? "joining" : "alone";
        });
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
    bool onlyHere_ = true, mayGo_ = false, mayBuild_ = false, mayMake_ = false, mayChangeAll_ = false;
    std::string password_;

    NetworkRole role_ = NetworkRole::alone;
    int number_ = 0, host_ = 0;
    std::map<int, Peer> peers_;   // by connection, for the host
    std::map<int, Other> others_; // by number
    bool applying_ = false;       // something that came in, so it is not sent back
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
    Project* project_ = nullptr;
    Subscription blockChanges_, valueChanges_;
};

} // namespace

std::unique_ptr<Module> makeNetwork() { return std::make_unique<NetworkModule>(); }

} // namespace accursed
