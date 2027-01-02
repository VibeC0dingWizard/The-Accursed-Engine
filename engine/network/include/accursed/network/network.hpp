// Made by AI
#pragma once

// Playing together. One computer is the host. It moves the NPCs and decides what is so. The others
// are guests, and each computer moves its own player.
//
// When [network] leaves a setting out, the host keeps what games did before: other computers can
// join, and guests may change the shared world. The host says which lines to add to lock that down.
// Guests may always move, chat and change their own name. An optional password keeps out those who
// do not know it. The password is not sent as it is, but nothing is encrypted, so do not send
// anything secret. What comes in is only ever data: it can never do commands here.

#include <functional>
#include <map>
#include <memory>
#include <stdexcept>
#include <string>
#include <vector>

#include "accursed/kernel/module.hpp"
#include "accursed/kernel/part_shelf.hpp"
#include "accursed/world/scene.hpp"

namespace accursed {

class NetworkError : public std::runtime_error {
public:
    using std::runtime_error::runtime_error;
};

// Something that happened on a connection. from is a number that the transport chose.
struct Arrival {
    enum class Kind { opened, closed, message };
    Kind kind = Kind::message;
    int from = 0;
    std::string text;
};

struct GameNearby {
    std::string address, title;
};

// How messages get from one computer to another. "tcp" is there already. Messages have to arrive
// whole and in the right order. None of this may wait, because it is called every frame.
class Transport {
public:
    virtual ~Transport() = default;
    // onlyHere means that no other computer can connect. title is what searches are told.
    virtual void host(int port, bool onlyHere, const std::string& title) = 0;
    virtual void join(const std::string& address, int port) = 0;
    virtual void send(int to, const std::string& message) = 0;
    virtual void drop(int who) = 0; // after what was sent has gone out
    [[nodiscard]] virtual std::vector<Arrival> take() = 0;
    virtual void close() = 0;

    // Asks around for games on the same network. The answers come a little later.
    virtual void search(int port, bool onlyHere) = 0;
    [[nodiscard]] virtual std::vector<GameNearby> nearby() = 0;
};

enum class NetworkRole { alone, joining, guest, host };

struct NetworkPlayer {
    int number = 0; // the host is 1. A server is nobody, so then the first guest is
    std::string name;
};

// Sent when any of this changes.
// Sent for everything that is said in the chat, here and on other computers, also when nobody else plays.
struct ChatSaid {
    std::string name, text;
};

// Something that another part of the game sent with Network::send. from is the number of a player.
struct ChannelHeard {
    std::string channel, text;
    int from = 0;
};
// Sent on the host when somebody has just come into the scene and knows about its objects.
struct GuestArrived {
    int number = 0;
};

struct NetworkChanged {
    NetworkRole role = NetworkRole::alone;
};

// The "network" contract. Games use it with [network] and commands such as "host".
class Network {
public:
    virtual ~Network() = default;
    virtual void host() = 0;
    // Hosts the world without playing in it. onlyHere means that only windows on this computer can join.
    virtual void serve(bool onlyHere) = 0;
    virtual void join(const std::string& address) = 0;
    virtual void leaveGame() = 0;

    [[nodiscard]] virtual NetworkRole role() const = 0;
    // Everybody who plays, also this computer. Empty when alone.
    [[nodiscard]] virtual std::vector<NetworkPlayer> players() const = 0;
    [[nodiscard]] virtual int number() const = 0; // of this computer, or 0
    // The object that stands for another player in this scene, or 0.
    [[nodiscard]] virtual ObjectId figure(int number) const = 0;

    // For other parts of the game that have something to tell on another computer, in one line. They get it as
    // ChannelHeard. A guest always tells the host, and the host tells one guest, or everyone in the scene with 0.
    virtual void send(const std::string& channel, const std::string& text, int to = 0) = 0;

    // Objects that were made while the scene runs can have another name on each computer. These tell what the
    // host's object is called here, and what one from here is called there.
    [[nodiscard]] virtual std::string nameHere(const std::string& hosts) const = 0;
    [[nodiscard]] virtual std::string nameThere(const std::string& own) const = 0;

    // Opens one more window that joins at an address, on this computer. Without it, the menu
    // for playing together cannot offer that.
    using OpenWindow = std::function<void(const std::string& address)>;
    virtual void setOpenWindow(OpenWindow open) = 0;

    // Mods add their own ways to connect here, and a game chooses one with 'transport'.
    [[nodiscard]] virtual PartShelf<Transport>& transports() = 0;
};

[[nodiscard]] std::unique_ptr<Module> makeNetwork();
// In tcp_transport.cpp.
[[nodiscard]] std::unique_ptr<Transport> makeTcpTransport();

} // namespace accursed
