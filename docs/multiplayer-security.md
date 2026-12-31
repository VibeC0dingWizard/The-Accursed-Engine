# Playing together, safely

This page explains how the host treats guest messages. It goes with [playing together](game-rules.md#playing-together).

The host is in charge of the shared world. A guest can still walk, chat and look after their own player. Changing the scene, the blocks, the objects or the shared values needs a yes in `[network]`.

## What was wrong

Before this change, the host applied a guest message as soon as it arrived. It did not ask who sent it, or whether that guest was allowed to change the shared game.

A guest named Mallory could send:

```
gone
a
coin
```

On `main`, the host handled that in `fromGuest` and removed the object, then passed the same message on (`engine/network/src/network_module.cpp:444-446` before this change):

```
} else if (kind == "gone") {
    for (std::size_t i = 2; i < message.size(); ++i) takeAway(message[i]);
    tell(message, connection);
```

The same was true of the other world-changing messages:

- `go` moved everybody to another scene (`:420-423`)
- `change` added to a shared value (`:432-436`)
- `block` changed blocks and told the others (`:441-443`)
- `make` created an object for everybody (`:447-451`)

Joining checked the protocol number and a hash of the game files. There was no password. The host listened on every network unless the game said `reach = this computer`.

## Why it matters

Among friends on one computer, or on a home network you trust, the old behavior could feel convenient. It is not safe once someone else can reach the host.

- A guest could send `gone` and delete objects that everybody was using.
- A guest could send `go` and pull the whole group into another scene.
- A guest could send `block` and rewrite a shared world, including a world other people had built.
- A guest could send `make` over and over and fill the scene with objects.
- If the host opened the port, anyone who could reach it and had the same game files could join, with no password.

The host still believes each computer about where its own player stands. A changed program can still cheat about that. This change is about the shared world, joining, and who can reach the host.

## What the fix does

The host now checks each guest message before applying it. A refused message is dropped. The guest stays in the game. The host sees a line such as:

```
Mallory was not allowed to remove objects (gone)
```

That line comes from `refuse` in `engine/network/src/network_module.cpp`.

The same `gone` message as above, with the default settings, is refused here:

```
} else if (kind == "gone") {
    if (!mayMake_) {
        refuse(peer, kind, "remove objects");
        correctGone(connection, message);
        return;
    }
```

The coin stays. The host sends the guest a `make` for that object, so the guest sees it again.

If the game says `guests may make = yes`, the same `gone` is applied, as before.

Other examples, with the default settings:

| Guest sends | Host does |
| --- | --- |
| `go` / `b`, when `b` is a scene | stays in the current scene, and sends that scene back to the guest. Log: `Mallory was not allowed to change the scene (go)` |
| `block` / `a` / `3 4 5\|0 0 0\|stone` | leaves the block as it was, and sends the real block back. Log: `Mallory was not allowed to change blocks (block)` |
| `make` / `a` / `star\|0 4 0\|star` | does not create the object, and tells the guest it is gone. Log: `Mallory was not allowed to make objects (make)` |
| `change` / `coins` / `` / `5`, when `coins` is shared | leaves `coins` as it was, and sends the real value back. Log: `Mallory was not allowed to change coins (change)` |
| `chat` / `hello` | still says it, because chat is about that guest |
| `at` / ... | still takes that guest's own place |

A guest who sends more than 80 messages in one second has the extra ones ignored. If the extra message is `at`, the log is `Mallory was not allowed to too many messages (at)`.

Joining now starts with `ask` and a challenge. The guest answers with a hash of the challenge and the password. The password itself is not sent. A wrong password gets `The password is wrong`.

By default the host listens only on this computer. Another computer can join only when the game says `reach = network`.

## How to configure it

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
```

- `reach = network` lets another computer join, and lets `play together` look for games nearby.
- `password = cave` is optional. Both computers can read it from the same game files. You can also type `password cave` before hosting or joining, or `join 192.168.1.20 cave`.
- `guests may change` can be `yes`, `no`, or the names of values, such as `coins`.
- The host can send a guest away with `kick Ann`.

The village sample sets `reach = network` and lets guests go, build, make things and change shared values, so playing together there still works as before.

The protocol number on this branch is now `2`, so an older engine and this one will not mix.

## Default permission for each guest message

| Guest message | Default | What it is |
| --- | --- | --- |
| `hello` | allowed, after `ask` | joining. Needs the password when one is set |
| `enter` | allowed | asks for the current scene |
| `at` | allowed | where that guest's own player is |
| `name` | allowed | that guest's own name |
| `chat` | allowed | that guest's own words |
| `change` | refused, unless `guests may change` names that value or is `yes` | a shared value |
| `go` | refused, unless `guests may go = yes` | moving everybody to another scene |
| `block` | refused, unless `guests may build = yes` | changing a block |
| `gone` | refused, unless `guests may make = yes` | removing an object |
| `make` | refused, unless `guests may make = yes` | creating an object |

Messages are still not encrypted. A later step could keep the current connection and add encryption, for example with libsodium or TLS. Encryption would hide chat and the password on the way. The host would still need these permission checks.
