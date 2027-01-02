# Playing together, safely

This page explains how the host treats guest messages. It goes with [playing together](game-rules.md#playing-together).

The host is in charge of the shared world. A guest can still walk, chat and look after their own player. When `[network]` says `no`, changing the scene, the blocks, the panels, the objects or the shared values is refused.

## What was wrong

Before this change, the host applied a guest message as soon as it arrived. It did not ask who sent it, or whether that guest was allowed to change the shared game.

A guest named Mallory could send:

```
gone
a
coin
```

On `claude/project-thread-y3aue1`, the host handled that in `fromGuest` and removed the object, then passed the same message on (`engine/network/src/network_module.cpp:650-652` on `0fa24af`):

```
} else if (kind == "gone") {
    for (std::size_t i = 2; i < message.size(); ++i) takeAway(message[i]);
    tell(message, connection);
```

The same was true of the other world-changing messages:

- `go` moved everybody to another scene (`:590-593`)
- `change` added to a shared value (`:610-614`)
- `block` changed blocks and told the others (`:633-646`)
- `panel` changed thin walls and told the others (`:647-649`)
- `make` created an object for everybody (`:653-657`)

Joining checked the protocol number and a hash of the game files. There was no password. The host listened on every network unless the game said `reach = this computer`.

## Why it matters

Among friends on one computer, or on a home network you trust, the old behavior could feel convenient. It is not safe once someone else can reach the host.

- A guest could send `gone` and delete objects that everybody was using.
- A guest could send `go` and pull the whole group into another scene.
- A guest could send `block` or `panel` and rewrite a shared world, including a world other people had built.
- A guest could send `make` over and over and fill the scene with objects.
- If the host opened the port, anyone who could reach it and had the same game files could join, with no password.

The host still believes each computer about where its own player stands. A changed program can still cheat about that. This change is about the shared world, joining, and who can reach the host.

## What the fix does

The host now checks each guest message before applying it, when the game has locked that kind of change. A refused message is dropped. The guest stays in the game, and is sent what is really so. The host sees a line such as:

```
Mallory was not allowed to remove objects (gone)
```

That line comes from `refuse` in `engine/network/src/network_module.cpp`. The host says at most one such line for each guest every few seconds, so a flood of refused messages does not fill the screen.

The same `gone` message as above, when the game says `guests may make = no`, is refused here:

```
} else if (kind == "gone") {
    if (!mayMake_) {
        refuse(peer, kind, "remove objects");
        correctGone(connection, message);
        return;
    }
```

The coin stays. The host sends the guest a `make` for that object, so the guest sees it again.

If the game leaves `guests may make` out, or says `yes`, the same `gone` is applied, as before.

Other examples, when the game has locked those changes:

| Guest sends | Host does |
| --- | --- |
| `go` / `b`, when `b` is a scene | stays in the current scene, and sends that scene back to the guest. Log: `Mallory was not allowed to change the scene (go)` |
| `block` / `a` / `3 4 5\|0 0 0\|stone` | leaves the block as it was, and sends the real block back. Log: `Mallory was not allowed to change blocks (block)` |
| `panel` / `a` / `3 4 5\|0\|stone` | leaves the panel as it was, and sends the real panel back. Log: `Mallory was not allowed to change panels (panel)` |
| `make` / `a` / `star\|0 4 0\|star` | does not create the object, and tells the guest it is gone. Log: `Mallory was not allowed to make objects (make)` |
| `change` / `coins` / `` / `5`, when `coins` is shared | leaves `coins` as it was, and sends the real value back. Log: `Mallory was not allowed to change coins (change)` |
| `chat` / `hello` | still says it, because chat is about that guest |
| `at` / ... | still takes that guest's own place |

Each changed block is its own message, so those lines are counted apart from the other messages. A guest may send 4000 block or panel lines in one second, and 80 other messages. Places, `at`, are not counted, because only the newest place matters. Extra world-changing messages are ignored, and the host sends that guest the real blocks, panels, objects or values. A name, chat, look, held item, saved things, game part or `enter` is still taken, even after a stall, because those are not sent again. If the extra message is `block`, the log is `Mallory sent too many messages (block)`.

Joining now starts with `ask` and a challenge. The guest answers with a hash of the challenge and the password. The password itself is not sent. A wrong password gets `The password is wrong`. A password typed with `password cave` stays in force when the game files are read again. The typed password wins over the one in `[network]`.

When `reach` is left out, another computer can still join, as before. `reach = this computer` keeps the host on this computer.

## How to configure it

A game that keeps the old open behavior can leave the new settings out. `--check`, and the start of the game, then print which lines to add. Players who host do not see that list on the screen.

A game that wants LAN play, a password, and guests who may build:

```
[network]
players = 4
reach = network
password = cave
guests may go = yes
guests may build = yes
guests may make = yes
guests may change = coins
guests may store = yes
```

A game that wants to lock the shared world down:

```
[network]
reach = this computer
guests may go = no
guests may build = no
guests may make = no
guests may change = no
```

- `reach = this computer` keeps other computers from joining. `reach = network` lets them join, and lets `play together` look for games nearby.
- `password = cave` is optional. Both computers can read it from the same game files. You can also type `password cave` before hosting or joining, or `join 192.168.1.20 cave`.
- `guests may change` can be `yes`, `no`, or the names of values, such as `coins`.
- `guests may store` is `yes` unless you say `no`.
- The host can send a guest away with `kick Ann`.

The constants at the top of `engine/network/src/network_module.cpp` choose what a missing setting means. They are `true`, and `reachUnlessSaid` is `"network"`, so a missing setting keeps the old behavior. Set a flag to `false`, or `reachUnlessSaid` to `"this computer"`, to lock a missing setting down.

The village sample sets `reach = network` and lets guests go, build, make things, change shared values and use storage, so playing together there still works as before.

The protocol number on this branch is now `11`, so an older engine and this one will not mix.

## What a missing setting means

| Guest message | When the setting is left out | What it is |
| --- | --- | --- |
| `hello` | allowed, after `ask` | joining. Needs the password when one is set |
| `enter` | allowed | asks for the current scene |
| `at` | allowed | where that guest's own player is |
| `name` | allowed | that guest's own name |
| `chat` | allowed | that guest's own words |
| `look` | allowed | what that guest looks like |
| `holds` | allowed | what that guest holds |
| `gesture` | allowed | that guest's own gesture |
| `part` | allowed | a line from another part of the game |
| `mine` | allowed, if the ticket matches | that guest's own saved things |
| `store` | allowed, unless `guests may store = no` | using a chest |
| `change` | allowed, unless `guests may change` says otherwise | a shared value |
| `go` | allowed, unless `guests may go = no` | moving everybody to another scene |
| `block` | allowed, unless `guests may build = no` | changing a block |
| `panel` | allowed, unless `guests may build = no` | changing a thin wall |
| `gone` | allowed, unless `guests may make = no` | removing an object |
| `make` | allowed, unless `guests may make = no` | creating an object |

Messages are still not encrypted. A later step could keep the current connection and add encryption, for example with libsodium or TLS. Encryption would hide chat and the password on the way. The host would still need these permission checks.
