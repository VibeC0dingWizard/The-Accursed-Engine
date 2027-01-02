// Made by AI
// Two and three games that play together. Everything stays inside this computer.

#include <algorithm>
#include <array>
#include <bit>
#include <chrono>
#include <cstdint>
#include <fstream>
#include <iterator>
#include <map>
#include <memory>
#include <sstream>
#include <thread>
#include <vector>

#ifdef _WIN32
#include <winsock2.h>
#include <ws2tcpip.h>
#else
#include <arpa/inet.h>
#include <ifaddrs.h>
#include <netinet/in.h>
#endif

#include "accursed/animation/animation.hpp"
#include "accursed/blocks/blocks.hpp"
#include "accursed/creatures/creatures.hpp"
#include "accursed/gameplay/gameplay.hpp"
#include "accursed/interface/interface.hpp"
#include "accursed/holding/holding.hpp"
#include "accursed/looks/looks.hpp"
#include "accursed/mainmenu/main_menu.hpp"
#include "accursed/network/network.hpp"
#include "accursed/rigging/rigging.hpp"
#include "playing.hpp"

using namespace accursed;

namespace {

// Another one for each test, so that they do not wait for each other.
int port() {
    static int last = 49200 + static_cast<int>(std::chrono::steady_clock::now().time_since_epoch().count() / 1000 % 8000);
    return ++last;
}
std::string settings(const std::string& more = "") { return "start = a\n[network]\nport = " + std::to_string(port()) + "\nreach = this computer\n" + more; }
std::string locked(const std::string& more = "") { return settings("guests may go = no\nguests may build = no\nguests may make = no\nguests may change = no\n" + more); }

void run(double seconds, std::initializer_list<Playing*> all) {
    for (int i = 0; i < static_cast<int>(seconds * 60); ++i) {
        for (auto* one : all) one->run(1.0 / 60);
        std::this_thread::sleep_for(std::chrono::milliseconds(1)); // for the messages to get there
    }
}

Network& network(Playing& playing) { return playing.kernel.get<Network>(); }

void together(Playing& host, Playing& guest) {
    CHECK(host.say("host"));
    if (guest.kernel.get<Network>().players().empty()) CHECK(guest.say("nickname Guest"));
    CHECK(guest.say("join 127.0.0.1"));
    run(0.7, {&host, &guest});
    CHECK(network(host).role() == NetworkRole::host && network(guest).role() == NetworkRole::guest);
}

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

std::string gameSum(const std::filesystem::path& folder) {
    std::map<std::string, std::filesystem::path> files;
    for (const auto& entry : std::filesystem::recursive_directory_iterator(folder)) {
        if (!entry.is_regular_file() || entry.path().extension() != ".txt") continue;
        const auto name = entry.path().lexically_relative(folder);
        if (name.empty() || *name.begin() == ".." || *name.begin() == "languages") continue;
        files[name.generic_string()] = entry.path();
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

int doorOf(const std::string& text) { return std::stoi(text.substr(text.find("port = ") + 7)); }

std::string passwordOf(const std::string& text) {
    const auto at = text.find("password = ");
    if (at == std::string::npos) return {};
    const auto end = text.find('\n', at);
    return text.substr(at + 11, end == std::string::npos ? std::string::npos : end - at - 11);
}

struct Hostile {
    std::unique_ptr<Transport> link = makeTcpTransport();
    std::filesystem::path folder;
    std::string password;
    int from = 0;
    bool welcomed = false, closed = false, asked = false;
    std::string name;
    std::vector<std::string> inbox;

    Hostile(std::filesystem::path game, const std::string& text) : folder(std::move(game)), password(passwordOf(text)) {
        link->join("127.0.0.1", doorOf(text));
    }

    void pump() {
        for (const auto& arrival : link->take()) {
            if (arrival.kind == Arrival::Kind::opened) from = arrival.from;
            if (arrival.kind == Arrival::Kind::closed) closed = true;
            if (arrival.kind == Arrival::Kind::message) {
                inbox.push_back(arrival.text);
                if (arrival.text.starts_with("ask\n") && !asked) {
                    asked = true;
                    const std::string challenge = arrival.text.substr(4);
                    link->send(from, "hello\n11\n" + gameSum(folder) + "\n" + name + "\n" + sha256(challenge + "\n" + password));
                }
                if (arrival.text.starts_with("welcome\n")) welcomed = true;
            }
        }
    }

    void hello(const std::string& who, const std::string& instead = "") {
        name = who;
        if (!instead.empty()) password = instead;
    }

    void send(const std::string& text) { link->send(from, text); }
};

void runUntil(Playing& host, Playing& guest, Hostile& stranger, const std::function<bool()>& done) {
    for (int i = 0; i < 120 && !done(); ++i) {
        host.run(1.0 / 60);
        guest.run(1.0 / 60);
        stranger.pump();
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
}
void runWith(double seconds, Playing& host, Playing& guest, Hostile& stranger) {
    for (int i = 0; i < static_cast<int>(seconds * 60); ++i) {
        host.run(1.0 / 60);
        guest.run(1.0 / 60);
        stranger.pump();
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
}

bool canConnect(Playing& host, const std::string& address, int port) {
    const auto link = makeTcpTransport();
    try {
        link->join(address, port);
    } catch (const std::exception&) {
        return false;
    }
    for (int i = 0; i < 40; ++i) {
        host.run(1.0 / 60);
        for (const auto& arrival : link->take()) {
            if (arrival.kind == Arrival::Kind::opened) return true;
            if (arrival.kind == Arrival::Kind::closed) return false;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(5));
    }
    return false;
}

std::string otherAddress() {
#ifdef _WIN32
    return {};
#else
    ifaddrs* all = nullptr;
    if (getifaddrs(&all) != 0) return {};
    std::string found;
    for (ifaddrs* one = all; one; one = one->ifa_next) {
        if (!one->ifa_addr || one->ifa_addr->sa_family != AF_INET) continue;
        char text[INET_ADDRSTRLEN] = {};
        const auto* in = reinterpret_cast<sockaddr_in*>(one->ifa_addr);
        inet_ntop(AF_INET, &in->sin_addr, text, sizeof(text));
        if (std::string(text) != "127.0.0.1") {
            found = text;
            break;
        }
    }
    freeifaddrs(all);
    return found;
#endif
}

} // namespace

int main() {
    test("players see each other move, and see when someone leaves", [] {
        TestFolder game;
        game.write("game.txt", settings()).write("scenes/a.txt", flatScene);
        Playing host(game.folder), guest(game.folder);
        together(host, guest);
        CHECK(host.value("network") == "host" && guest.value("network") == "guest" && host.value("players") == "2" && network(guest).number() == 2);
        host.key("d", true);
        run(1, {&host, &guest});
        host.key("d", false);
        run(0.6, {&host, &guest});
        const ObjectId figure = network(guest).figure(1);
        CHECK(figure != 0 && host.at("hero").x > 2);
        CHECK(std::abs(guest.scene().placement(figure).position.x - host.at("hero").x) < 0.1 && std::abs(guest.at("hero").x) < 0.1);
        CHECK(network(host).figure(2) != 0);
        guest.say("nickname Ann; chat hi {scene}");
        run(0.3, {&host, &guest});
        CHECK(network(host).players().size() == 2 && network(host).players()[1].name == "Ann");
        guest.say("leave game");
        run(0.3, {&host, &guest});
        CHECK(host.value("players") == "1" && guest.value("network") == "alone" && !guest.scene().has(figure));
        if (guest.kernel.get<Network>().players().empty()) CHECK(guest.say("nickname Guest"));
    CHECK(guest.say("join 127.0.0.1"));
        run(0.5, {&host, &guest});
        CHECK(host.value("players") == "2");
        host.say("leave game");
        run(0.3, {&host, &guest});
        CHECK(guest.value("network") == "alone" && guest.kernel.get<Interface>().said().size() > 3);
    });

    test("players see what the others look like", [] {
        TestFolder game;
        game.write("game.txt", settings("[looks]\nstarts open = no\n[look hat]\nchoice 1 = None\nchoice 2 = Tall: hat\n"))
            .write("models/hero.txt", "[part head]\nposition = 0, 0.5, 0\n").write("models/hat.txt", "[part head]\n[part hat]\nposition = 0, 1.5, 0\nattached to = head\n")
            .write("scenes/a.txt", "environment = 3D\n[object floor]\nposition = 0, -1, 0\nsize = 60, 1, 60\nbody = still\n[object hero]\ncontrols = player\nmodel = hero\n");
        Playing host(game.folder), guest(game.folder), late(game.folder);
        const auto pieces = [](Playing& at, int number) {
            const Rig* rig = at.kernel.get<Rigging>().rig("a", network(at).figure(number));
            return rig ? rig->pieces.size() : 0;
        };
        CHECK(host.say("wear hat: Tall"));
        together(host, guest);
        CHECK(pieces(guest, 1) == 2 && pieces(host, 2) == 1);
        CHECK(guest.say("wear hat: Tall") && host.say("wear hat: None"));
        run(0.4, {&host, &guest});
        CHECK(pieces(guest, 1) == 1 && pieces(host, 2) == 2);
        CHECK(late.say("join 127.0.0.1"));
        run(0.7, {&host, &guest, &late});
        CHECK(pieces(late, 1) == 1 && pieces(late, 2) == 2);
    });

    test("players see what the others hold", [] {
        TestFolder game;
        game.write("game.txt", settings("[item sword]\n[slot right]\nattack = left\n[gear sword]\nslot = right\n[spell spark]\nknown = yes\n[holding]\nmain hand = head\n[held blade]\nmodel = hero\nitems = sword\n"))
            .write("models/hero.txt", "[part head]\nposition = 0, 0.5, 0\n")
            .write("scenes/a.txt", "environment = 3D\n[object floor]\nposition = 0, -1, 0\nsize = 60, 1, 60\nbody = still\n[object hero]\ncontrols = player\nmodel = hero\n");
        Playing host(game.folder), guest(game.folder), late(game.folder);
        const auto shown = [](Playing& at) { return at.kernel.get<Holding>().shown(); };
        host.run(0.1);
        CHECK(shown(host) == 1); // the spell
        CHECK(host.say("give 1 sword; equip sword"));
        together(host, guest);
        CHECK(shown(host) == 3 && shown(guest) == 3);
        CHECK(guest.say("give 1 sword; equip sword"));
        run(0.4, {&host, &guest});
        CHECK(shown(host) == 4 && shown(guest) == 4);
        CHECK(late.say("join 127.0.0.1"));
        run(0.7, {&host, &guest, &late});
        CHECK(shown(late) == 5 && shown(host) == 5);
    });

    test("players see how the others and the creatures attack", [] {
        TestFolder game;
        game.write("game.txt", settings("[value health]\nstart = 100\n[spell spark]\nshape = beam\nknown = yes\n[spell ember]\nshape = beam\nknown = yes\n"))
            .write("models/hero.txt", "[part left arm]\nposition = -0.4, 0.5, 0\nsize = 0.2, 0.8, 0.2\n[part right arm]\nposition = 0.4, 0.5, 0\nsize = 0.2, 0.8, 0.2\n")
            .write("scenes/a.txt", "environment = 3D\n[object floor]\nposition = 0, -1, 0\nsize = 60, 1, 60\nbody = still\n[object hero]\ncontrols = player\nmodel = hero\n[object foe]\ncontrols = npc\nmodel = hero\nposition = 3, 0, 0\nattack = add -1 health\nattack reach = 20\nattack every = 0.6\n");
        Playing host(game.folder), guest(game.folder), late(game.folder);
        const auto sees = [](Playing& at, const std::string& clip, bool mirrored, ObjectId but) { // on anyone else
            const Scene& scene = at.scene();
            for (ObjectId id = 1; id < 200; ++id) {
                if (!scene.has(id)) continue;
                const Act* act = id == but ? nullptr : at.kernel.get<Animation>().acting("a", id);
                if (act && act->clip == clip && act->mirrored == mirrored && id != at.project().player()) return true;
            }
            return false;
        };
        together(host, guest);
        CHECK(late.say("join 127.0.0.1"));
        run(0.7, {&host, &guest, &late});
        CHECK(guest.say("ready spark; ready off hand ember; cast off hand"));
        bool atHost = false, atLate = false, foe = false;
        for (int i = 0; i < 60; ++i) {
            run(1.0 / 60 + 1e-6, {&host, &guest, &late});
            atHost = atHost || sees(host, "swipe", true, host.project().find("foe")->id);
            atLate = atLate || sees(late, "swipe", true, late.project().find("foe")->id);
            const Act* act = late.kernel.get<Animation>().acting("a", late.project().find("foe")->id);
            foe = foe || (act && act->clip == "swipe"); // from afar
        }
        CHECK(atHost && atLate && foe);
    });

    test("objects, values and blocks are the same for everybody", [] {
        TestFolder game;
        game.write("game.txt", settings("shared = coins\nguests may build = yes\nguests may make = yes\nguests may change = yes\n[value coins]\n[value health]\nstart = 5\n"))
            .write("scenes/a.txt", "environment = 3D\n[block stone]\ncolor = gray\n[landscape]\nhills = 0\ncaves = no\n[object hero]\ncontrols = player\n[object coin]\nposition = 5, 1, 0\ncopies = 3, 1\nspacing = 2, 1\n[object star]\nstarts = no\nposition = 0, 4, 0\n");
        Playing host(game.folder), guest(game.folder), late(game.folder);
        host.run(0.2);
        // This happened before anyone came.
        host.say("add 2 coins; set block stone at 3, 4, 5; remove coin 2; make star");
        together(host, guest);
        const auto block = [](Playing& playing, int x, int y, int z) { return playing.kernel.get<Blocks>().find("a")->at({x, y, z}); };
        CHECK(guest.value("coins") == "2" && block(guest, 3, 4, 5) != air && guest.project().find("star"));
        CHECK(!guest.project().find("coin 2") && guest.project().find("coin") && guest.project().find("coin 3"));
        // And this after, on both sides.
        guest.say("add 3 coins; add -1 health; add -2 health to coin; set block stone at 9, 9, 9; set block nothing at 3, 4, 5; remove coin 3");
        host.say("add 1 coins");
        run(0.4, {&host, &guest});
        CHECK(host.value("coins") == "6" && guest.value("coins") == "6");
        CHECK(host.value("health") == "5" && guest.value("health") == "4" && host.value("health of coin") == "3");
        CHECK(block(host, 9, 9, 9) != air && block(host, 3, 4, 5) == air && !host.project().find("coin 3") && host.project().find("coin"));
        late.say("join 127.0.0.1");
        run(0.6, {&host, &guest, &late});
        CHECK(late.value("coins") == "6" && late.value("health of coin") == "3" && block(late, 9, 9, 9) != air && !late.project().find("coin 3"));
        CHECK(network(guest).figure(3) != 0 && network(late).figure(1) != 0 && network(late).figure(2) != 0);
        // Made at the same moment, so each side gives it a name of its own at first.
        guest.say("make star");
        host.say("make star");
        run(0.4, {&host, &guest, &late});
        CHECK(host.value("left star") == "3" && guest.value("left star") == "3" && late.value("left star") == "3");
    });

    test("the host moves the npcs, and they come after guests too", [] {
        TestFolder game;
        game.write("models/npc/a.txt", "[part body]\nsize = 0.8, 2, 0.8\nposition = 0, 1, 0\n").write("game.txt", settings())
            .write("scenes/a.txt", flatScene + "[object wolf]\ncontrols = npc\nmodel = npc/a\nposition = 14, 0.6\nchases = 8\nspeed = 3\n");
        Playing host(game.folder), guest(game.folder);
        together(host, guest);
        CHECK(host.at("wolf").x > 13.5);
        guest.key("d", true);
        run(1.6, {&host, &guest});
        guest.key("d", false);
        run(1, {&host, &guest});
        CHECK(host.at("wolf").x < 13);
        CHECK(std::abs(host.at("wolf").x - guest.at("wolf").x) < 0.6);
    });

    test("everybody goes to another scene together", [] {
        TestFolder game;
        game.write("game.txt", settings("guests may go = yes\n")).write("scenes/a.txt", flatScene).write("scenes/b.txt", flatScene);
        Playing host(game.folder), guest(game.folder);
        together(host, guest);
        guest.say("go to b");
        run(0.5, {&host, &guest});
        CHECK(host.value("scene") == "b" && guest.value("scene") == "b" && network(host).figure(2) != 0);
        host.say("go to a");
        run(0.5, {&host, &guest});
        CHECK(host.value("scene") == "a" && guest.value("scene") == "a" && network(guest).figure(1) != 0);
    });

    test("another game cannot join, and neither can more than there is room for", [] {
        TestFolder game, other;
        const std::string text = settings("players = 2\n");
        game.write("game.txt", text).write("scenes/a.txt", flatScene);
        other.write("game.txt", text).write("scenes/a.txt", flatScene + "[object box]\n");
        Playing host(game.folder), guest(game.folder), third(game.folder), wrong(other.folder);
        together(host, guest);
        wrong.say("join 127.0.0.1");
        third.say("join 127.0.0.1");
        run(0.6, {&host, &guest, &third, &wrong});
        CHECK(wrong.value("network") == "alone" && wrong.kernel.get<Interface>().said().find("another version of this game") != std::string::npos);
        CHECK(third.value("network") == "alone" && third.kernel.get<Interface>().said().find("full") != std::string::npos);
        CHECK(host.value("players") == "2");
        CHECK(!third.say("host") && third.value("network") == "alone"); // the port is taken
    });

    test("nonsense only ends the connection of the one who sent it", [] {
        TestFolder game;
        const std::string text = settings();
        game.write("game.txt", text).write("scenes/a.txt", flatScene);
        Playing host(game.folder), guest(game.folder);
        together(host, guest);
        const int door = std::stoi(text.substr(text.find("port = ") + 7));
        for (const std::string& words : {std::string("make\na\nhero|1 2 3|x"), std::string("hello"), std::string("hello\n1\n0\n"), std::string(1000, '\n'), std::string()}) {
            const auto stranger = makeTcpTransport();
            stranger->join("127.0.0.1", door);
            bool closed = false;
            for (int i = 0; i < 60 && !closed; ++i) {
                for (const auto& arrival : stranger->take()) {
                    if (arrival.kind == Arrival::Kind::opened) stranger->send(arrival.from, words);
                    closed = closed || arrival.kind == Arrival::Kind::closed;
                }
                run(0.02, {&host, &guest});
            }
            CHECK(closed);
        }
        CHECK(host.value("players") == "2" && guest.value("network") == "guest");
    });

    test("games nearby can be found", [] {
        TestFolder game;
        game.write("game.txt", "title = Cave trip\n" + settings()).write("scenes/a.txt", flatScene);
        Playing host(game.folder), guest(game.folder);
        host.say("host");
        guest.say("play together");
        auto& interface_ = guest.kernel.get<Interface>();
        CHECK(interface_.menu() && interface_.menu()->choices.size() == 2);
        interface_.move(1);
        interface_.choose();
        run(1.2, {&host, &guest});
        CHECK(interface_.menu() && interface_.menu()->choices.size() == 1 && interface_.menu()->choices[0].text.starts_with("Cave trip"));
        interface_.choose();
        run(0.5, {&host, &guest});
        CHECK(guest.value("network") == "guest");
    });

    // A world of hills, where a wolf looks for players.
    const std::string wild = "[block stone]\n[block grass]\n[value health]\nstart = 100\nleast = 0\n";
    const std::string hills = "environment = 3D\n[landscape]\nsurface = grass\nunder = stone\nhills = 20\ncaves = no\ndepth = 20\n[object hero]\ncontrols = player\nposition = 0, 0, 0\n";
    const auto land = [](Playing& one) {
        std::string all;
        const auto& landscape = one.kernel.get<Blocks>().find(one.project().currentScene())->landscape();
        for (int x = -200; x <= 200; x += 25) all += std::to_string(static_cast<int>(landscape.surface(x, x / 2))) + " ";
        return all;
    };

    test("a server has no player, and everybody who joins gets its land", [&] {
        TestFolder game;
        game.write("game.txt", settings("guests may build = yes\n") + wild).write("scenes/a.txt", hills);
        Playing server(game.folder), one(game.folder), two(game.folder);
        server.project().restore({{"game", {{"scene", "a"}, {"seed", "77"}}}});
        server.run(0.1);
        one.project().restore({{"game", {{"scene", "a"}, {"seed", "5"}}}});
        one.run(0.1);
        CHECK(land(one) != land(server));
        network(server).serve(true);
        CHECK(server.value("network") == "host" && server.value("players") == "0" && server.project().everyone().empty());
        for (auto* guest : {&one, &two}) CHECK(guest->say("join 127.0.0.1"));
        run(1, {&server, &one, &two});
        CHECK(network(one).role() == NetworkRole::guest && network(two).role() == NetworkRole::guest);
        CHECK(land(one) == land(server) && land(two) == land(server));
        CHECK(server.value("players") == "2" && one.value("players") == "2" && two.value("players") == "2");
        CHECK(server.project().everyone().size() == 2 && one.project().everyone().size() == 2);
        // Next to each other, and not in each other.
        const Vec3 a = one.at("hero"), b = two.at("hero");
        CHECK(std::abs(a.x - b.x) > 0.9);
        // What one does, the other sees, through the server.
        one.kernel.get<Blocks>().setBlock("a", {4, 60, 4}, *one.kernel.get<Blocks>().find("a")->kinds().find("stone"));
        run(0.4, {&server, &one, &two});
        CHECK(two.kernel.get<Blocks>().find("a")->at({4, 60, 4}) != air && server.kernel.get<Blocks>().find("a")->at({4, 60, 4}) != air);
        // Everybody leaves, and the server says that it is empty.
        for (auto* guest : {&one, &two}) CHECK(guest->say("leave game"));
        run(0.4, {&server, &one, &two});
        CHECK(network(server).players().empty());
    });

    test("what the player of a server had is saved as it was", [&] {
        TestFolder game;
        game.write("game.txt", settings() + wild).write("scenes/a.txt", hills);
        Playing server(game.folder);
        server.run(1);
        CHECK(server.say("set health to 42"));
        const SaveData before = server.project().save();
        network(server).serve(true);
        server.run(0.5);
        CHECK(server.say("set health to 7"));
        server.kernel.get<Blocks>().setBlock("a", {4, 60, 4}, *server.kernel.get<Blocks>().find("a")->kinds().find("stone"));
        const SaveData after = server.project().save();
        CHECK(after.at("values") == before.at("values"));
        CHECK(after.at("places").at("hero") == before.at("places").at("hero"));
        CHECK(after.at("blocks").size() == 1);
        CHECK(server.say("leave game"));
        server.run(0.1);
        CHECK(server.project().everyone().size() == 1);
    });

    test("creatures appear around guests and attack them", [&] {
        std::string level = hills; // because attacks from afar do not go through a hill
        const auto line = level.find("hills = ");
        CHECK(line != std::string::npos);
        level.replace(line, level.find('\n', line) - line, "hills = 0");
        TestFolder game;
        game.write("models/npc/a.txt", "[part body]\nsize = 0.8, 0.9, 0.8\nposition = 0, 0.45, 0\n");
        game.write("game.txt", settings() + wild).write("scenes/a.txt", level + "[object wolf]\ncontrols = npc\nmodel = npc/a\nstarts = no\nattack = add -10 health\nattack every = 0.5\nattack reach = 40\n[spawns wild]\npool = wolf\nevery = 0.2\nmost = 1\nnearest = 10\nfurthest = 20\nleaves = 60\n");
        Playing server(game.folder), one(game.folder), two(game.folder);
        network(server).serve(true);
        run(0.6, {&server});
        CHECK(server.kernel.get<Creatures>().count("wild") == 0); // for nobody
        CHECK(one.say("join 127.0.0.1"));
        run(4, {&server, &one});
        CHECK(server.kernel.get<Creatures>().count("wild") == 1);
        const double hurt = std::stod(one.value("health"));
        CHECK(hurt < 100);
        CHECK(server.value("health") == "100"); // it is the guest who is hurt
        CHECK(two.say("join 127.0.0.1"));
        run(3, {&server, &one, &two});
        CHECK(server.kernel.get<Creatures>().count("wild") == 2); // as many for each
    });

    test("a guest sees the old plants where the host built, and the new ones elsewhere", [&] {
        TestFolder game;
        const std::string scene = "environment = 3D\n[block grass]\n[block stone]\n[block old]\n[block new]\n[landscape]\nsurface = grass\nhills = 0\ncaves = no\nversion = 2\n[plant old]\nevery = 3\nblock = old\nuntil version = 1\n[plant new]\nevery = 3\nblock = new\nsince version = 2\n[object hero]\ncontrols = player\n";
        game.write("game.txt", settings()).write("scenes/a.txt", scene);
        Playing server(game.folder), guest(game.folder);
        // A world from before there were versions, with one block in it.
        server.project().restore({{"game", {{"scene", "a"}, {"seed", "77"}}}, {"blocks", {{"500 3 500", "0 0 0|stone"}}}});
        run(0.1, {&server, &guest});
        const auto counted = [](Playing& playing, const std::string& name, int from) {
            const BlockGrid& grid = *playing.kernel.get<Blocks>().find("a");
            int count = 0;
            for (int x = from; x < from + 30; ++x) {
                for (int z = from; z < from + 30; ++z) count += grid.at({x, 0, z}) == *grid.kinds().find(name);
            }
            return count;
        };
        network(server).serve(true);
        CHECK(guest.say("join 127.0.0.1"));
        run(1, {&server, &guest});
        CHECK(network(guest).role() == NetworkRole::guest);
        for (auto* one : {&server, &guest}) {
            CHECK(counted(*one, "old", 485) > 50 && counted(*one, "new", 485) == 0);
            CHECK(counted(*one, "old", 5000) == 0 && counted(*one, "new", 5000) > 50);
        }
    });

    test("a world that is joined gets its choices, and the own world stays as it is", [&] {
        TestFolder game;
        game.write("game.txt", "title = Caves\nstart = a\n[main menu]\ntext = Dig.\n[world choice mode]\ntitle = Mode\nchoice 1 = Survival: set health to 50\nchoice 2 = Creative: set health to 900\n" + settings().substr(10) + wild + "").write("scenes/a.txt", hills);
        Playing server(game.folder), guest(game.folder);
        run(0.1, {&server, &guest});
        server.kernel.get<MainMenu>().make({.name = "Theirs", .type = "", .seed = "123", .choices = {{"mode", "Creative"}}});
        guest.kernel.get<MainMenu>().make({.name = "Mine", .type = "", .seed = "9", .choices = {{"mode", "Survival"}}});
        run(0.3, {&server, &guest});
        CHECK(guest.value("health") == "50");
        network(server).serve(true);
        if (guest.kernel.get<Network>().players().empty()) CHECK(guest.say("nickname Guest"));
    CHECK(guest.say("join 127.0.0.1"));
        run(1, {&server, &guest});
        CHECK(network(guest).role() == NetworkRole::guest && land(guest) == land(server));
        CHECK(guest.value("health") == "900");
        guest.kernel.messages().publish(GameEnds{});
        CHECK(guest.say("leave game"));
        run(0.2, {&guest});
        guest.kernel.get<MainMenu>().play("Mine");
        run(0.3, {&guest});
        CHECK(guest.value("health") == "50" && land(guest) != land(server));
    });

    test("the chat has a box to type in, and everybody hears it", [&] {
        TestFolder game;
        game.write("game.txt", settings() + "[ability chat]\ntitle = Chat\nkey = y\ndo = chat\n").write("scenes/a.txt", flatScene);
        Playing host(game.folder), guest(game.folder);
        std::string heard, own;
        const auto hears = host.kernel.messages().subscribe<ChatSaid>([&](const ChatSaid& now) { heard = now.name + "|" + now.text; });
        const auto ownHears = guest.kernel.messages().subscribe<ChatSaid>([&](const ChatSaid& now) { own += now.text; });
        CHECK(host.say("chat a note"));
        CHECK(heard.ends_with("|a note")); // alone as well, for the log
        together(host, guest);
        CHECK(host.say("chat " + std::string(480, 'a')));
        run(0.3, {&host, &guest});
        CHECK(own == std::string(480, 'a')); // a long one arrives whole
        own.clear();
        CHECK(guest.say("nickname Ann"));
        auto& interface_ = guest.kernel.get<Interface>();
        const double before = guest.at("hero").x;
        // Windows sends the letter of the key that opens it too.
        guest.key("y", true);
        guest.kernel.messages().publish(TextTyped{"y"});
        run(0.1, {&host, &guest});
        guest.key("y", false);
        CHECK(interface_.menu() && interface_.menu()->choices.size() == 1);
        guest.key("d", true);
        for (const char* letter : {"d", "i", "g", " ", "y"}) guest.kernel.messages().publish(TextTyped{letter});
        run(0.7, {&host, &guest});
        guest.key("d", false);
        CHECK(std::abs(guest.at("hero").x - before) < 0.01); // writing does not walk
        guest.press("enter");
        run(0.3, {&host, &guest});
        CHECK(!interface_.menu() && heard == "Ann|dig y" && own == "dig y");
        CHECK(guest.say("chat"));
        CHECK(interface_.menu() && interface_.menu()->text.find("Ann: dig y") != std::string::npos);
    });

    test("another window joins this one, or the same host", [&] {
        TestFolder game;
        game.write("game.txt", settings()).write("scenes/a.txt", flatScene);
        Playing host(game.folder), guest(game.folder);
        CHECK(!host.say("open window") && host.failed.find("no other window") != std::string::npos);
        std::string opened;
        network(host).setOpenWindow([&](const std::string& address) { opened = address; });
        CHECK(host.say("open window") && opened == "127.0.0.1" && network(host).role() == NetworkRole::host);
        CHECK(guest.say("join " + opened));
        run(0.7, {&host, &guest});
        CHECK(network(guest).role() == NetworkRole::guest);
    });

    test("mistakes in [network] say where they are", [] {
        TestFolder game;
        game.write("scenes/a.txt", flatScene);
        const auto refused = [&](const std::string& text, const std::string& words) {
            game.write("game.txt", text);
            return failsWith([&] { checkGame(game.folder); }, words);
        };
        CHECK(refused("[network]\nshared = gold\n", "no [value gold]"));
        CHECK(refused("[value air]\neach second = 1\n[network]\nshared = air\n", "cannot be shared"));
        CHECK(refused("[network]\nport = 80\n", "from 1024"));
        CHECK(refused("[network]\ntransport = pigeon\n", "no transport named 'pigeon'"));
        CHECK(refused("[network]\nguests may go = maybe\n", "yes or no"));
        CHECK(refused("[network]\nreach = everywhere\n", "network or this computer"));
    });

    test("a guest can still move, chat, change their name and ask for the scene", [] {
        TestFolder game;
        const std::string text = settings();
        game.write("game.txt", text).write("scenes/a.txt", flatScene);
        Playing host(game.folder), guest(game.folder);
        together(host, guest);
        Hostile stranger(game.folder, text);
        stranger.hello("Mallory");
        runUntil(host, guest, stranger, [&] { return stranger.welcomed; });
        CHECK(stranger.welcomed);
        stranger.send("enter\na");
        stranger.send("name\nAnn");
        stranger.send("chat\nhello");
        stranger.send("at\na\n2|1 0 0|0 0 0|0 0|");
        runWith(0.5, host, guest, stranger);
        CHECK(host.value("players") == "3");
        CHECK(network(host).players()[2].name == "Ann");
        CHECK(network(host).figure(3) != 0);
    });

    test("a guest cannot move everybody to another scene", [] {
        TestFolder game;
        const std::string text = locked();
        game.write("game.txt", text).write("scenes/a.txt", flatScene).write("scenes/b.txt", flatScene);
        Playing host(game.folder), guest(game.folder);
        together(host, guest);
        Hostile stranger(game.folder, text);
        stranger.hello("Mallory");
        runUntil(host, guest, stranger, [&] { return stranger.welcomed; });
        CHECK(stranger.welcomed);
        stranger.send("go\nb");
        runWith(0.5, host, guest, stranger);
        CHECK(host.value("scene") == "a" && guest.value("scene") == "a");
        CHECK(host.value("players") == "3");
    });

    test("a guest cannot change blocks or panels unless the game allows it", [] {
        TestFolder game;
        const std::string text = locked();
        game.write("game.txt", text)
            .write("scenes/a.txt", "environment = 3D\n[block stone]\ncolor = gray\n[landscape]\nhills = 0\ncaves = no\n[object hero]\ncontrols = player\n");
        Playing host(game.folder), guest(game.folder);
        together(host, guest);
        const auto block = [](Playing& playing, int x, int y, int z) { return playing.kernel.get<Blocks>().find("a")->at({x, y, z}); };
        const auto panel = [](Playing& playing) { return playing.kernel.get<Blocks>().find("a")->panelAt({3, 4, 5}, 0); };
        Hostile stranger(game.folder, text);
        stranger.hello("Mallory");
        runUntil(host, guest, stranger, [&] { return stranger.welcomed; });
        stranger.send("enter\na");
        runWith(0.4, host, guest, stranger);
        stranger.send("block\na\n3 4 5|0 0 0|stone");
        stranger.send("panel\na\n3 4 5|0|stone");
        runWith(0.5, host, guest, stranger);
        CHECK(block(host, 3, 4, 5) == air && block(guest, 3, 4, 5) == air);
        CHECK(panel(host) == air && panel(guest) == air);
        CHECK(host.value("players") == "3");
    });

    test("a guest cannot remove or make objects unless the game allows it", [] {
        TestFolder game;
        const std::string text = locked();
        game.write("game.txt", text)
            .write("scenes/a.txt", "environment = 2D\n[object floor]\nposition = 0, -1\nsize = 60, 1\nbody = still\n[object hero]\ncontrols = player\n[object coin]\nposition = 5, 1\n[object star]\nstarts = no\nposition = 0, 4\n");
        Playing host(game.folder), guest(game.folder);
        together(host, guest);
        Hostile stranger(game.folder, text);
        stranger.hello("Mallory");
        runUntil(host, guest, stranger, [&] { return stranger.welcomed; });
        stranger.send("enter\na");
        runWith(0.4, host, guest, stranger);
        stranger.send("gone\na\ncoin");
        runWith(0.4, host, guest, stranger);
        CHECK(host.project().find("coin") && guest.project().find("coin"));
        stranger.send("make\na\nstar|0 4 0|star");
        runWith(0.4, host, guest, stranger);
        CHECK(!host.project().find("star") && !guest.project().find("star"));
        CHECK(host.value("players") == "3");
    });

    test("a guest cannot change a shared value unless the game allows it", [] {
        TestFolder game;
        const std::string text = locked("shared = coins\n[value coins]\n");
        game.write("game.txt", text).write("scenes/a.txt", flatScene);
        Playing host(game.folder), guest(game.folder);
        together(host, guest);
        host.say("add 2 coins");
        run(0.3, {&host, &guest});
        CHECK(guest.value("coins") == "2");
        Hostile stranger(game.folder, text);
        stranger.hello("Mallory");
        runUntil(host, guest, stranger, [&] { return stranger.welcomed; });
        stranger.send("change\ncoins\n\n5");
        runWith(0.4, host, guest, stranger);
        CHECK(host.value("coins") == "2" && guest.value("coins") == "2");
        CHECK(host.value("players") == "3");
    });

    test("a password keeps out a guest who does not know it", [] {
        TestFolder game;
        const std::string text = settings("password = cave\n");
        game.write("game.txt", text).write("scenes/a.txt", flatScene);
        Playing host(game.folder), guest(game.folder), wrong(game.folder);
        together(host, guest);
        Hostile stranger(game.folder, text);
        stranger.hello("Mallory", "wrong");
        runUntil(host, guest, stranger, [&] { return stranger.closed; });
        CHECK(stranger.closed && !stranger.welcomed);
        CHECK(host.value("players") == "2");
        CHECK(wrong.say("password nope"));
        wrong.say("nickname Other");
        wrong.say("join 127.0.0.1");
        run(0.6, {&host, &guest, &wrong});
        CHECK(wrong.value("network") == "alone" && wrong.kernel.get<Interface>().said().find("password") != std::string::npos);
    });

    test("without reach the host still listens on the network, and says what to add", [] {
        TestFolder game;
        const int door = port();
        game.write("game.txt", "start = a\n[network]\nport = " + std::to_string(door) + "\n").write("scenes/a.txt", flatScene);
        Playing host(game.folder);
        CHECK(host.say("host"));
        host.run(0.2);
        CHECK(canConnect(host, "127.0.0.1", door));
        if (const std::string away = otherAddress(); !away.empty()) CHECK(canConnect(host, away, door));
        host.run(0.5);
        CHECK(host.kernel.get<Interface>().said().find("guests may build = no") == std::string::npos);
        std::stringstream checked;
        auto* const older = std::cout.rdbuf(checked.rdbuf());
        checkGame(game.folder);
        std::cout.rdbuf(older);
        CHECK(checked.str().find("guests may build = no") != std::string::npos);
        CHECK(checked.str().find("reach = this computer") != std::string::npos);
        host.say("leave game");
    });

    test("with reach = this computer another address cannot join", [] {
        TestFolder game;
        const int door = port();
        game.write("game.txt", "start = a\n[network]\nport = " + std::to_string(door) + "\nreach = this computer\n").write("scenes/a.txt", flatScene);
        Playing host(game.folder);
        CHECK(host.say("host"));
        host.run(0.2);
        CHECK(canConnect(host, "127.0.0.1", door));
        if (const std::string away = otherAddress(); !away.empty()) CHECK(!canConnect(host, away, door));
        host.say("leave game");
    });

    test("a large honest block edit stays the same for the host and the guest", [] {
        TestFolder game;
        game.write("game.txt", settings("guests may build = yes\n[block stone]\ncolor = gray\n"))
            .write("scenes/a.txt", "environment = 3D\n[landscape]\nhills = 0\ncaves = no\n[object hero]\ncontrols = player\n");
        Playing host(game.folder), guest(game.folder);
        together(host, guest);
        const auto stone = *guest.kernel.get<Blocks>().find("a")->kinds().find("stone");
        for (int i = 0; i < 120; ++i) guest.kernel.get<Blocks>().setBlock("a", {i % 20, 4, i / 20}, stone);
        run(1.2, {&host, &guest});
        int same = 0;
        for (int i = 0; i < 120; ++i) {
            const BlockPlace at{i % 20, 4, i / 20};
            if (host.kernel.get<Blocks>().find("a")->at(at) == stone && guest.kernel.get<Blocks>().find("a")->at(at) == stone) ++same;
        }
        CHECK(same == 120);
    });

    test("a typed password still keeps guests out after the files are read again", [] {
        TestFolder game;
        const std::string text = settings();
        game.write("game.txt", text).write("scenes/a.txt", flatScene);
        Playing host(game.folder), guest(game.folder), right(game.folder);
        CHECK(host.say("password cave; host"));
        Hostile stranger(game.folder, text);
        stranger.hello("Mallory");
        runUntil(host, guest, stranger, [&] { return stranger.closed; });
        CHECK(stranger.closed && !stranger.welcomed);
        game.write("scenes/a.txt", flatScene + "\n");
        run(1.2, {&host});
        Hostile again(game.folder, text);
        again.hello("Other");
        runUntil(host, guest, again, [&] { return again.closed; });
        CHECK(again.closed && !again.welcomed);
        CHECK(right.say("password cave"));
        right.say("nickname Right");
        right.say("join 127.0.0.1");
        run(0.8, {&host, &right});
        CHECK(network(right).role() == NetworkRole::guest);
    });

    test("a stall does not lose a name, chat or enter after a pile of places", [] {
        TestFolder game;
        const std::string text = settings();
        game.write("game.txt", text).write("scenes/a.txt", flatScene);
        Playing host(game.folder), guest(game.folder);
        together(host, guest);
        Hostile stranger(game.folder, text);
        stranger.hello("Mallory");
        runUntil(host, guest, stranger, [&] { return stranger.welcomed; });
        CHECK(stranger.welcomed);
        stranger.send("enter\na");
        runWith(0.3, host, guest, stranger);
        for (int i = 0; i < 120; ++i) stranger.send("at\na\n2|1 0 0|0 0 0|0 0|");
        stranger.send("name\nAnn");
        stranger.send("chat\nhello");
        stranger.send("enter\na");
        runWith(0.6, host, guest, stranger);
        bool named = false;
        for (const auto& player : network(host).players()) named = named || player.name == "Ann";
        CHECK(named);
        bool entered = false;
        for (const auto& line : stranger.inbox) entered = entered || line.starts_with("all\n") || line.starts_with("scene\n");
        CHECK(entered);
        CHECK(host.value("players") == "3");
    });

    return failures == 0 ? 0 : 1;
}
