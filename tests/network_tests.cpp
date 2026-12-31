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

#include "accursed/blocks/blocks.hpp"
#include "accursed/gameplay/gameplay.hpp"
#include "accursed/interface/interface.hpp"
#include "accursed/network/network.hpp"
#include "playing.hpp"

using namespace accursed;

namespace {

// Another one for each test, so that they do not wait for each other.
int port() {
    static int last = 49200 + static_cast<int>(std::chrono::steady_clock::now().time_since_epoch().count() / 1000 % 8000);
    return ++last;
}
std::string settings(const std::string& more = "") { return "start = a\n[network]\nport = " + std::to_string(port()) + "\nreach = this computer\n" + more; }

void run(double seconds, std::initializer_list<Playing*> all) {
    for (int i = 0; i < static_cast<int>(seconds * 60); ++i) {
        for (auto* one : all) one->run(1.0 / 60);
        std::this_thread::sleep_for(std::chrono::milliseconds(1)); // for the messages to get there
    }
}

Network& network(Playing& playing) { return playing.kernel.get<Network>(); }

void together(Playing& host, Playing& guest) {
    CHECK(host.say("host"));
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

// A guest that speaks the protocol by hand, so a test can send what a normal game would not.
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
                    link->send(from, "hello\n2\n" + gameSum(folder) + "\n" + name + "\n" + sha256(challenge + "\n" + password));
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
    [[nodiscard]] bool heard(const std::string& kind) const {
        return std::any_of(inbox.begin(), inbox.end(), [&](const std::string& text) { return text == kind || text.starts_with(kind + "\n"); });
    }
};

void runUntil(Playing& host, Playing& hostGuest, Hostile& stranger, const std::function<bool()>& done) {
    for (int i = 0; i < 90 && !done(); ++i) {
        host.run(1.0 / 60);
        hostGuest.run(1.0 / 60);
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
        CHECK(guest.say("join 127.0.0.1"));
        run(0.5, {&host, &guest});
        CHECK(host.value("players") == "2");
        host.say("leave game");
        run(0.3, {&host, &guest});
        CHECK(guest.value("network") == "alone" && guest.kernel.get<Interface>().said().size() > 3);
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
        runWith(0.4, host, guest, stranger);
        CHECK(host.value("players") == "3");
        CHECK(network(host).players()[2].name == "Ann");
        CHECK(network(host).figure(3) != 0);
    });

    test("a guest cannot move everybody to another scene", [] {
        TestFolder game;
        const std::string text = settings();
        game.write("game.txt", text).write("scenes/a.txt", flatScene).write("scenes/b.txt", flatScene);
        Playing host(game.folder), guest(game.folder);
        together(host, guest);
        Hostile stranger(game.folder, text);
        stranger.hello("Mallory");
        runUntil(host, guest, stranger, [&] { return stranger.welcomed; });
        CHECK(stranger.welcomed);
        stranger.send("go\nb");
        runWith(0.4, host, guest, stranger);
        CHECK(host.value("scene") == "a" && guest.value("scene") == "a");
        CHECK(host.value("players") == "3");
    });

    test("a guest cannot change blocks unless the game allows it", [] {
        TestFolder game;
        const std::string text = settings();
        game.write("game.txt", text)
            .write("scenes/a.txt", "environment = 3D\n[block stone]\ncolor = gray\n[landscape]\nhills = 0\ncaves = no\n[object hero]\ncontrols = player\n");
        Playing host(game.folder), guest(game.folder);
        together(host, guest);
        const auto block = [](Playing& playing, int x, int y, int z) { return playing.kernel.get<Blocks>().find("a")->at({x, y, z}); };
        Hostile stranger(game.folder, text);
        stranger.hello("Mallory");
        runUntil(host, guest, stranger, [&] { return stranger.welcomed; });
        stranger.send("enter\na");
        runUntil(host, guest, stranger, [&] { return stranger.heard("block") || stranger.heard("scene"); });
        runWith(0.3, host, guest, stranger);
        stranger.send("block\na\n3 4 5|0 0 0|stone");
        runWith(0.4, host, guest, stranger);
        CHECK(block(host, 3, 4, 5) == air && block(guest, 3, 4, 5) == air);
        CHECK(host.value("players") == "3");
    });

    test("a guest cannot remove or make objects unless the game allows it", [] {
        TestFolder game;
        const std::string text = settings();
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
        CHECK(host.value("left star") == "0");
    });

    test("a guest cannot change a shared value unless the game allows it", [] {
        TestFolder game;
        const std::string text = settings("shared = coins\n[value coins]\n");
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
        wrong.say("join 127.0.0.1");
        run(0.6, {&host, &guest, &wrong});
        CHECK(wrong.value("network") == "alone" && wrong.kernel.get<Interface>().said().find("password") != std::string::npos);
    });

    test("by default the host listens only on this computer", [] {
        TestFolder game;
        const int door = port();
        game.write("game.txt", "start = a\n[network]\nport = " + std::to_string(door) + "\n").write("scenes/a.txt", flatScene);
        Playing host(game.folder);
        CHECK(host.say("host"));
        host.run(0.2);
        CHECK(canConnect(host, "127.0.0.1", door));
        if (const std::string away = otherAddress(); !away.empty()) CHECK(!canConnect(host, away, door));
        host.say("leave game");
    });

    test("with reach = network another address can join, still on this computer", [] {
        TestFolder game;
        const int door = port();
        game.write("game.txt", "start = a\n[network]\nport = " + std::to_string(door) + "\nreach = network\n").write("scenes/a.txt", flatScene);
        Playing host(game.folder);
        CHECK(host.say("host"));
        host.run(0.2);
        CHECK(canConnect(host, "127.0.0.1", door));
        if (const std::string away = otherAddress(); !away.empty()) CHECK(canConnect(host, away, door));
        host.say("leave game");
    });

    return failures == 0 ? 0 : 1;
}
