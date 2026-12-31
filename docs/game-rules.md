# Rules, menus, worlds, saves, playing together and mods

This goes on from [making a game without code](making-a-game.md). Everything here is written in the same text files. The sample in [games/village](../games/village) uses all of it, so it is a good one to look at next to this page.

![The village sample](images/village.png)

## Commands

A command is a short line that makes something happen. `when touched` and `when used` of an object take one, and so do buttons, conversations, rules, scripts and the [console](#the-console).

```
when touched = add 1 coins; disappear
when used = if key >= 1: go to cave
when touched = effect sparks; wait 2; restart
```

- `;` puts one after the other.
- `if ...:` only does the rest of the line when it is so. Use `=`, `!=`, `<`, `<=`, `>` and `>=`, and `and` when more than one thing has to be so.
- `wait 2` does the rest of the line two seconds later.
- `{coins}` in a text shows a value.

Press F1 in a game and type `help` for all of them. These are the ones every game has:

| Command | What it does |
| --- | --- |
| `disappear` | Takes away what was touched or used |
| `make <object>` | Adds an object of this scene. Give it `starts = no` to have it only then. `make torch here` puts it where the command is done |
| `remove <object>` | Takes away an object, with its copies |
| `restart`, `go to <scene>` | Starts this scene again, or another one |
| `send back` | Puts the player where they started |
| `push <x>, <y>, <z>` | Throws the player that way, in meters per second |
| `shake <object> <speed>` | The soft parts of a model get a blow from the side of the player, in meters per second. The object can also be `this`, which is what was touched, or `player` |
| `play <sound>`, `animate <object> <animation>` | Plays a sound or an animation |
| `pause`, `go on` | Stops everything, and goes on again |

`scene`, `players`, `network`, `language`, `menu`, `left <object>` (how many there still are), and the name of any value or item can be used in conditions and texts.

## Values, items and quests

The engine does not know what health or money is. You make what your game needs.

```
[value coins]
start = 0

[value hearts]
start = 5
least = 0
most = 5
when least = restart
```

| `[value]` | What it does |
| --- | --- |
| `start`, `least`, `most` | Its first number, and its limits |
| `when least`, `when most`, `when changed` | Commands for those moments |
| `each second` | How much it changes by itself |
| `resets` | `yes` to start again with every scene |

`add 1 coins`, `add -1 hearts` and `set coins to 0` change them. Every object also has its own: `add -1 hearts to wolf`, or `to nearest`, `to this` and `to player`. A condition can ask for `hearts of wolf`.

| Section | Settings | Commands |
| --- | --- | --- |
| `[item apple]` | `title`, `text`, `most`, `when used`, `used up` | `give 1 apple`, `take 1 apple`, `use item apple`, `inventory` |
| `[recipe torch]` | `needs = 1 wood, 1 gem`, `makes = 2 torch` | `craft torch`, `crafting` |
| `[quest gems]` | `title`, `text`, `starts`, `done when`, `when done` | `start quest gems`, `finish quest gems`, `quests`. A condition can ask for `quest gems = open`, `done` or `hidden` |
| `[talk hello]` | `who`, `text`, `answer 1` to `answer 9`, `then` | `talk hello` |
| `[ability dash]` | `key`, `do`, `needs`, `costs`, `wait` | `use ability dash` |

An answer is the words, and then what happens: `answer 1 = Yes please: give 1 apple; talk thanks`.

## Rules and scripts

A rule does something by itself:

```
[rule rich]
when = coins >= 10
do = say You are rich!

[rule rain]
every = 5
do = effect rain
```

With only `when`, it is done once each time that it becomes so. With `every`, it is done again and again, as long as `when` is so. With neither, it is done when a scene starts. A rule in the file of a scene only counts there.

For more lines, make a file in the folder `scripts` and start it with `run <name>`. Each line is a command. `wait 2` on a line of its own holds up everything after it, `stop` ends the script, and `again` goes back to the top. The last two can have a condition, such as `if coins >= 3: stop`.

A command starts when something happens, so it can never freeze a game or touch other files on the computer.

## NPCs that think

| Setting of an NPC | What it does |
| --- | --- |
| `mind` | `roamer` walks around and chases, `guard` stays at its place and chases, `follower` stays close to the player, and `coward` runs away. `roamer` if left out |
| `needs to see` | `yes` when walls hide players from it |
| `group` | NPCs of one group call each other when they notice a player |
| `chases when` | A condition, such as `trust < 0` |

In 3D and the angled view of 2.5D they find their way around walls and up steps of one meter.

## On the screen

```
[text coins]
text = Coins: {coins}
place = top left

[bar hearts]
value = hearts
most = 5
color = #E0506A

[menu bag]
title = Bag
key = tab

[button carry]
menu = bag
text = What I carry
do = inventory
```

| Section | Settings |
| --- | --- |
| `[text]` | `text`, `place`, `size`, `color`, `shown when` |
| `[bar]` | `value`, `most`, `width`, and the ones above |
| `[image]` | `picture`, from the folder `pictures`, and the ones above |
| `[button]` | `text`, `do`, `menu`, and the ones above. Without a menu it is on the screen, for the mouse |
| `[menu]` | `title`, `text`, `key`, `pauses`, `can close`, `starts open` |
| `[theme]` | `font`, `text size`, `text`, `title`, `back`, `button`, `chosen`, `solid` |

`place` is `top left`, `top`, `top right`, `left`, `middle`, `right`, `bottom left`, `bottom` or `bottom right`. Things in the same place stand below each other. Menus work with the keyboard, the mouse and a controller. `say <text>` shows a line for a moment.

To translate a game, make `languages/dutch.txt` with lines such as `Coins: {coins} = Munten: {coins}`. Write `use = dutch` under `[language]`, or do `language dutch`.

## How things look

| Section | Settings | Use it with |
| --- | --- | --- |
| `[material shiny]` | `color`, `shine` from 0 to 1, `glow` | `material = shiny` for an object |
| `[effect sparks]` | `count` for one burst or `each second` for a stream, `life`, `speed`, `direction`, `spread`, `gravity`, `size`, `end size`, `color`, `end color`, `area` | `effect = sparks` for an object, or the command `effect sparks` |
| `[screen]` | `brightness`, `contrast`, `colorful`, `dark edges`, `tint` | In the file of a scene, or in `game.txt` for all of them |

`fade out 1`, `fade in 1` and `flash 0.3` are commands.

An object can be a flat picture with `picture = cat.png`, from the folder `pictures`. When the picture has more than one frame next to each other, `frames = 4` cuts it up and plays them. `walk frames = 2, 5` uses the second to the fifth while walking, and `stand frames` and `jump frames` work the same. In 3D, `faces camera = yes` turns it to whoever looks.

## Music

`music = calm` at the top of a scene plays that `[sound]` as music, and `music = none` ends it. `music battle` is a command, and so are `stop music` and `loudness music 0.5`.

## Trees, houses and biomes

These grow in a [landscape](making-a-game.md#worlds-of-blocks-and-tiles), always at the same places for the same `seed`.

```
[biome beach]
surface = sand
under = sand

[plant tree]
every = 9
chance = 0.8
biomes = meadow

[structure house]
at = 9, 0, 12
```

| `[plant]` and `[structure]` | What it does | If left out |
| --- | --- | --- |
| `structure` | A file in the folder `structures` | The name of the section |
| `block` | Plants only: one block instead | |
| `every` | About how many meters are between two of them | `6`, or `48` for a structure |
| `chance` | From 0 to 1, how often one is really there | `1` |
| `biomes`, `on` | Only in these biomes, or only on this block | Everywhere |
| `sink` | How many meters it goes into the ground | `0` |
| `at` | One, at this place. The height is measured from the ground, unless `on ground = no` | |

`biome size` at the top of a scene is about how many meters a biome is wide.

### Climates

Give each biome a `climate`, which is `cold`, `cool`, `warm` or `hot`, and hot places never touch cold ones. A cool and a warm biome always come in between, on flat land and up a mountain. Biomes with the same climate take turns in a shuffled order, so none of them takes over. Every climate needs at least one biome.

```
[biome desert]
climate = hot
surface = sand
```

It gets half a degree colder with each meter above the usual height of the ground, and hot near the bottom of the world. Most of that heat is close to the bottom, so mines near the surface stay cool.

| At the top of a scene | What it does | If left out |
| --- | --- | --- |
| `climate size` | About how many meters it is from one climate to another | 8 times `biome size` |
| `core heat` | Degrees Celsius at the bottom of the world | `1200` |

Conditions and texts can use `temperature`, in degrees Celsius where the player is. This hurts players who dig too deep:

```
[rule too hot]
when = temperature > 60
every = 1
do = add -10 health
```

### Structures on a grid

`[structures]` rolls a chance at every crossing of a grid over the whole world, such as 0, 0 and 0, 200 and 200, 0. When there is one, it is the next from the `pool`, in a shuffled order where each gets its turn before any comes again. Name one twice to see it twice as often. The same seed gives the same structures, whichever way a player walks.

```
[structures ruins]
pool = house, tower
every = 200
chance = 0.5
```

`biomes`, `on` and `sink` work here too. The structures have to be smaller than the grid. There can be one at 0, 0, so let players start somewhere else.

A structure is a drawing in letters. `[blocks]` says what each letter is. `[layer]` is a piece seen from above, from the lowest one up. `[wall]` is a piece seen from the front, from the nearest one back. `.` is nothing, and `_` makes a hole. A turned block is written as `s = stairs turned 0, 90, 0`.

```
[blocks]
w = planks

[wall]
1 = www
2 = w_w
3 = w_w
```

`build house` puts one where the player is, and `set block stone at 3, 0, 5` changes one block.

What you [build by hand](model-editor.md#building-by-hand) in the editor is in the `[built]` of a scene. Each line is a block and its places, along x, up, and along z. `3..7` is a row, and `nothing` is a hole.

```
[built]
1 = planks at 3 0 5, 3..7 1 5
2 = nothing at 0..2 -1 8
```

## A main menu, and making worlds

A game with a `[main menu]` opens on it. From there, players make a world and play it, or go on with one they made before: main menu, world creation, game. **Main menu** in the engine's bar sets this up without typing.

![Making a world in the sample village](images/world-creation.png)

```
[main menu]
text = Dig deep.
scene = cave

[world type land]
title = Wide land

[world type islands]
scene = many islands

[world choice difficulty]
title = Difficulty
choice 1 = Easy: set hearts to 9
choice 2 = Hard: set hearts to 2
usual = Easy
```

| Section | Settings |
| --- | --- |
| `[main menu]` | `title` (the game's, if left out), `text` under it, `picture` behind it from the folder `pictures`, `scene` to see behind it, `worlds = no` for a game with one story instead of many worlds, `seeds = no` to make every world the same |
| `[world type]` | A kind of world to choose. `scene` is where it starts, and is the name of the type if left out. Without any, a world starts in the first scene |
| `[world choice]` | One more thing to choose. After the `:` of a choice comes what to do when the world starts |

- A new world gets a name and a seed. The seed makes its landscape. The same seed makes the same one, and an empty box gives a surprise.
- Each world is a saved game. Players can go back to it or delete it in the list of worlds. Set `autosave` under [Saving](#saving), so that nothing is lost.
- Escape in the game has **Save and go to the main menu**, and `main menu` is a command for buttons of your own.
- Add your own lines to it with `[button credits]` and `menu = main menu`.
- `world`, `seed` and `choice difficulty` can be used in conditions and texts.

The sample `games/village` has one.

## Saving

`save` and `open save` are commands, and both can have a name. A saved game keeps the scene, every object that moved, came or went, all changed blocks, and all values, items and quests. It is a text file in the folder `saves` of the game.

```
[saves]
autosave = 60
save new scenes = yes
```

`autosave` is in seconds. `keeps = yes` at the top of a scene remembers it while you are somewhere else. When you change your game so that old saves no longer fit, raise `version` under `[saves]`. With `[save upgrade 1]` and lines such as `old name = new name`, saves of version 1 still find what has another name now. `item gem = red gem` renames only the item, and `block stone = rock` the blocks that were built.

## Playing together

`play together` is a command that opens a menu, to let others join or to find a game on the same network. `host`, `join 192.168.1.20`, `leave game`, `nickname Ann` and `chat hello` are commands too. The host can send a guest away with `kick Ann`. The first time you host for others on the network, Windows asks whether the game may use the network.

```
[network]
players = 4
shared = coins
reach = network
password = cave
guests may go = yes
guests may build = yes
guests may make = yes
guests may change = coins
```

One computer is the host, and moves the NPCs. Everybody is always in the same scene. Blocks and objects are the same for everybody, and so are the values under `shared`. Each player has their own of everything else, such as items and quests. Both computers need the same files.

The host decides what guests may change. By default a guest can walk, chat, and choose a name, and cannot move everybody to another scene, change blocks, make or remove objects, or change shared values. `guests may go`, `guests may build` and `guests may make` can be `yes`. `guests may change` can be `yes`, `no`, or the names of values, such as `coins`. A refused message is ignored, the host is told, and the guest is shown what is really so. [Playing together, safely](multiplayer-security.md) has examples of the messages, and a table of the defaults.

`reach` is `this computer` unless you say `network`. Only then can another computer join, and only then does `play together` look for games on the same network. `password` is optional. Guests of the same game files use that password. You can also type `password cave` before hosting or joining, or `join 192.168.1.20 cave`. The password itself is not sent. Without it, anybody who can reach the host and has the same files can join.

Rules run on every computer. Start one with `when = network != guest` when only one of them should do it.

`port` is `47310`, unless you choose another. To play over the internet, set `reach = network`, and the host has to open that port in their router, and gives others their address. Messages are not encrypted, so do not use the chat for secrets.

## Mods

A mod is a folder in the folder `mods` of a game. It does not change the game's own files.

```
mods/
    golden-gems/
        mod.txt           title, version, by, text, needs, after
        add/
            game.txt      goes with the game's own game.txt
            village.txt   goes with scenes/village.txt
        models/           and any other folder a game has
```

- A section in `add` that the game has too only changes the settings it lists. A new one is added.
- A file in another folder is added, or takes the place of the game's file with the same name.
- `needs = other-mod` puts that one first, and turns this mod off without it. `after = other-mod` only decides the order.

The command `mods` opens a menu that turns them on and off, and says when two of them change the same thing. The last one wins. The choice is in `mods/mods.txt`, where `order = a, b` changes the order. `accursed.exe my-game --no-mods` starts without them.

Mods made of text files can only do what the engine lets them. A mod can also bring a C++ module, with `module = my-mod.dll`. That is a real program, so the engine asks the player before it runs one, and asks again when the file changes. See [changing the engine](changing-the-engine.md#a-mod-with-c-modules).

## The console

F1 opens a place to type commands while a game runs. The name of a value alone shows it. Up brings back what you typed, and Tab finishes a word.

| Command | What it shows |
| --- | --- |
| `help`, `help <command>` | What you can type |
| `inspect`, `inspect <object>` | What is near, or everything about one object, with the line in the file where it is |
| `profile` | How long each module takes, in a corner |
| `modules` | All modules that are running |

`[console]` with `on = no` in `game.txt` turns it off for players, and `key = f3` moves it.

## Giving your game to others

Press **Export** in the bar of [the engine's window](model-editor.md). Choose a name, a folder, a picture for the icon, and whether it is for Windows, Linux or both.

- You get a folder with a program that has the name of your game. Players start that, and need nothing else than Windows 10 or 11, or Linux. The engine is not in it.
- You can also get all of it as one zip file, to upload or send.
- For Linux there is always a zip file, and that is what you give to players. Windows cannot mark a file in a folder as a program for Linux, but the zip file says so.
- Players cannot open the console, unless you check that. Your own saved games and worlds stay behind.
- The game is checked first, and nothing is ever written over.
- Windows may warn players about a program it does not know, because it is not signed. Signing needs a certificate, which costs money.

The program for Linux is not made on your computer, but by GitHub, after every change of the engine. Get the file `accursed` from the branch [linux-build](https://github.com/SADOMEN/The-Accursed-Engine/tree/linux-build), and put it in a folder named `linux` next to `accursed_engine.exe`.

Linux needs to be from 2024 or later, such as Ubuntu 24.04, with a graphics card that knows OpenGL 4.5. A mod with a C++ module needs a `.so` file with the same name next to its `.dll`.

The same without the window, for scripts:

```powershell
.\accursed.exe --pack my-game my-game-to-share
.\accursed.exe --pack my-game my-game-for-linux linux\accursed
```

These make only the folder, with the usual icon, and leave the console as `game.txt` says.

`accursed.exe --picture my-game picture.png 2` takes a picture of a game after 2 seconds, without showing it.
