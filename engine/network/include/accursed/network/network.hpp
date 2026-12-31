// Made by AI
#pragma once

// Playing together. One computer is the host. It moves the NPCs and decides what is so. The others
// are guests, and each computer moves its own player.
//
// The host listens only on this computer unless [network] says 'reach = network'. Guests may move,
// chat and change their own name. Changing the shared world needs a yes in [network]. An optional
// password keeps out those who do not know it. The password is not sent as it is, but nothing is
// encrypted, so do not send anything secret. What comes in is only ever data: it can never do
// commands here.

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
    int number = 0; // the host is 1
    std::string name;
};

// Sent when any of this changes.
struct NetworkChanged {
    NetworkRole role = NetworkRole::alone;
};

// The "network" contract. Games use it with [network] and commands such as "host".
class Network {
public:
    virtual ~Network() = default;
    virtual void host() = 0;
    virtual void join(const std::string& address) = 0;
    virtual void leaveGame() = 0;

    [[nodiscard]] virtual NetworkRole role() const = 0;
    // Everybody who plays, also this computer. Empty when alone.
    [[nodiscard]] virtual std::vector<NetworkPlayer> players() const = 0;
    [[nodiscard]] virtual int number() const = 0; // of this computer, or 0
    // The object that stands for another player in this scene, or 0.
    [[nodiscard]] virtual ObjectId figure(int number) const = 0;

    // Mods add their own ways to connect here, and a game chooses one with 'transport'.
    [[nodiscard]] virtual PartShelf<Transport>& transports() = 0;
};

[[nodiscard]] std::unique_ptr<Module> makeNetwork();
// In tcp_transport.cpp.
[[nodiscard]] std::unique_ptr<Transport> makeTcpTransport();

} // namespace accursed
