# Making a game without code

A game is a folder of plain text files. Choose **New game** in the list at the top right of [the engine's window](model-editor.md) to start one, and build its scenes [with the mouse](model-editor.md#building-a-scene). Everything you do there ends up in these files. You can also edit them in Notepad, or in [the editor's Code window](model-editor.md#the-code-of-anything), which lists everything in a game and points out mistakes. The sample in [games/first-game](../games/first-game) is a good one to copy and change.

```
my-game/
    game.txt          the title, the first scene and shared templates
    scenes/
        meadow.txt    one file for each scene
        cliffs.txt
    models/
        player/
            hero.txt  made with the model editor
            hero.png  its skins
    animations/
        dance.txt     only if you make your own
    sounds/
        bell.wav      only if you have sound files
    pictures/, structures/, scripts/, languages/, mods/
                      see the page about rules
```

When you know this page, go on with [rules, menus, saves, playing together and mods](game-rules.md).

## Playing it

Run `accursed.exe` and choose the game's `game.txt`. You can also drop the game's folder onto the program.

Leave the game open while you edit. Each time you save a file, the scene starts again with your changes. If there is a mistake, the window's title says which file and line, and the last good version keeps playing.

Arrow keys or WASD walk, Space jumps, C turns captions on or off and Escape opens the [settings](#keys-and-controllers), where players can change their keys or quit.

## A whole game

`game.txt`:

```
title = My Game
start = meadow
```

`scenes/meadow.txt`:

```
environment = 2D

[object ground]
position = 0, -1
size = 30, 1
color = green
body = still

[object player]
position = 0, 0
color = orange
controls = player
```

Lines starting with `#` are notes. A `#` later in a line is not a note, because colours use it.

## game.txt

| Setting | What it does | If left out |
| --- | --- | --- |
| `title` | The window's title | The Accursed Engine |
| `start` | The first scene | The only scene, if there is just one |
| `window` | The window's width and height | `1280, 720` |

## Scenes

These go at the top of a scene file, before any `[object]`.

| Setting | What it does | If left out |
| --- | --- | --- |
| `environment` | `2D`, `2.5D` or `3D` | Must be there |
| `style` | For 2.5D: `side-view` or `angled-view` | `side-view` |
| `background` | The colour behind everything | Dark blue |
| `cave background` | The same, for a player below the ground of a `[landscape]` | The same as `background` |
| `daylight` | The color of the natural light, which shines everywhere. A dark color makes it night | White |
| `daylight strength` | How bright the natural light is, from 0 to 100. `0.5` is half as bright | `1` |
| `daylight from` | Which way it comes from. `-3, 2, 0` is a low sun on the left | High, from the side |
| `shade` | How light it stays where the daylight does not shine: `0` is black, `1` is no shading | `0.4` |
| `shadows` | `no` turns all shadows off | `yes` |
| `gravity` | Which way things fall, and how fast | `0, -25` (`0, 0, -25` in the angled view) |
| `camera` | `flat-camera`, `side-camera`, `angled-camera` or `perspective-camera` | The environment's own |
| `camera turns` | `no` keeps players in 3D from turning the camera and zooming | `yes` |
| `look at` | Where the camera points when there is no player | `0, 0, 0` |
| `fall limit` | A player below this height starts again | `-30` |

`space`, `layout`, `regions` and `lookup` swap the environment's sub-modules. Most games never need them.

## Objects

Each `[object name]` adds something to the scene. The name is only for you.

| Setting | What it does | If left out |
| --- | --- | --- |
| `position` | Where its middle is: right, up, and depth or height | `0, 0, 0` |
| `model` | A model from the `models` folder, such as `player/hero`. Make one with the [model editor](model-editor.md) | One plain box |
| `size` | Width, height and depth | The model's size, or `1, 1, 1` |
| `scale` | How many times as large as its model, from 0.01 to 100. Only for objects with a `model` | `1` |
| `turn` | Degrees around each direction, for looks only. For players and NPCs, see [below](#players-and-npcs) | `0, 0, 0` |
| `color` | A name such as `red`, or a code such as `#FF8800`. Models use their own colors | Light gray |
| `visible` | `yes` or `no` | `yes` |
| `light` | The color of the light it gives. See [lights](#lights) | No light |
| `light reach`, `light strength` | How many meters the light goes, and how bright it is | `8` and `1` |
| `glows` | `yes` keeps it fully bright in the dark | `yes` if it gives light |
| `layer` | In 2D, higher numbers are drawn in front | `0` |
| `body` | `none` is only for show, `still` blocks, `moving` falls and can be pushed, `sensor` only notices touches | `none`, or what `controls` and `when touched` need |
| `velocity` | Starting speed in each direction | `0, 0, 0` |
| `bounce` | From 0 (stops) to 1 (bounces right back) | `0` |
| `friction` | How quickly it stops sliding | `10` |
| `gravity` | 0 floats, 1 is normal | `1` |
| `controls` | `player` lets the keyboard move it, and `npc` makes it a [character](#players-and-npcs) that watches the player | Nothing moves it |
| `animation` | An [animation](#animations) that it plays all the time | None, or what a player or NPC is doing |
| `speed`, `jump` | How fast a player or NPC walks and jumps | `6` and `11`. `3` and `11` for NPCs |
| `sprint` | How many times as fast a player is while holding Shift | `1`, so not at all |
| `climbs` | How high a step, in meters, it walks up without jumping, such as stairs and slabs | `0.5` for players and NPCs |
| `when touched` | What happens when a player touches it: `disappear`, `restart`, `send back` or `go to <scene>`. `send back` puts the player where they started and keeps the world as it is | Nothing |
| `copies` | How many to make in each direction | `1, 1, 1` |
| `spacing` | The distance between copies | Its size |
| `on ground` | `yes` measures the height in `position` from the top of the landscape | `yes` for players in a scene with a landscape |
| `template` | Starts from a template | |

One unit is one meter. In the angled view, the second number runs along the ground and the third is height.

## Players and NPCs

![A player, a villager who watches, and turned stairs](images/turning.png)

A player faces the way they walk, and their head follows the mouse. An NPC stands where you put it and turns to a player who comes near:

```
[object villager]
model = player/AI_villager
controls = npc
position = 4, 0
turn = 0, 90, 0
watches = 8
```

| Setting | What it does | If left out |
| --- | --- | --- |
| `turn` | Which way it faces at first: **up or down**, **around** and **leaning over**, in degrees | `0, 0, 0` |
| `watches` | How near a player has to be, in meters, before an NPC looks at them. `0` is never | `8` |
| `wanders` | NPCs: how many meters it walks around from where it starts. `0` is never | `0` |
| `hops` | NPCs: get around by hopping instead of walking, such as a slime. The number is how fast it goes up, in meters per second: `5` is about half a meter high. `speed` is how fast it goes through the air | `0`, which walks |
| `ethereal`, `squeezes` | NPCs: `yes` for one that goes through everything like a ghost, or through bars and small gaps like a slime. See [the rules](game-rules.md#dangers-ghosts-and-slimes) | `no` |
| `swims` | NPCs: `yes` for one that lives in the water. It swims up and down in it, and never leaves it | `no` |
| `chases` | NPCs: how near a player has to be, in meters, before it comes after them. `0` is never | `0` |
| `tilts` | What tilts when it looks up or down: `head` or `body` | `head` |

- They turn in steps of 1.5 degrees, in any direction. Other numbers become the nearest step.
- Looking up and down stops at straight up and straight down. `0` is straight ahead, `90` is straight up and `270` is straight down. Anything between 90 and 270 is a mistake that the window's title tells you about.
- With `turn = 0, 0, 0` they face the way the model does in the editor's **Front** view, which is towards you. `turn = 0, 90, 0` faces left, and `turn = 0, 270, 0` faces right.
- Players and NPCs walk through each other, so nobody can block the way.
- NPCs jump onto blocks one meter high. They stop at higher walls and at drops of more than 3 meters. With `chases`, they find a way around walls, up to about 20 meters.

### Enemies

An enemy is an NPC that chases. This one roams the `night` scene of `block-worlds`:

```
[template wendigo]
model = enemy/AI_wendigo
controls = npc
size = 0.8, 2.4, 0.8
speed = 4.5
jump = 9
wanders = 12
chases = 11
animation = AI_lurk
when touched = send back
```

![A wendigo with dim glowing eyes](images/wendigo.png)

It wanders at half its `speed` and chases at full speed. It gives up when the player is one and a half times as far away as `chases`. Its eyes are [glowing paint](model-editor.md#glowing-paint) with a low light strength, and `AI_lurk` is an animation of the game. What touching it does is one of the things under `when touched`, or any command from [the rules of a game](game-rules.md), such as losing health.

### Animations

Players and NPCs with a model move on their own. They play `stand`, `walk`, `jump` or `fall`, whichever fits. There is also `wave`, which you can give an NPC with `animation = wave`.

This works for any model with parts named like those of the base models, such as `left arm` and `right leg`. To choose what turns around what, use the [Rig layer](model-editor.md#rigging) of the model editor.

To make your own with the mouse, use the [Animate layer](model-editor.md#animating) of the model editor. It saves a text file in the `animations` folder, which you can also write by hand. This is `animations/nod.txt`:

```
length = 1
repeat = yes

[joint head]
0 = 0, 0, 0
0.5 = -20, 0, 0
1 = 0, 0, 0
```

- Each line is a time in seconds, and how far the joint is turned then: up or forwards, around, and sideways. In between, it moves smoothly.
- A line such as `0.5 move = 0, 0.1, 0` also moves the joint, in meters.
- Joints have the names of the model's parts. Those a model does not have are left out, so one animation works for many models.
- A file named `walk.txt` replaces the usual walk, and so on.
- `swing`, `punch`, `swipe`, `clap` and `bite` are the movements of [attacks](game-rules.md#movements-of-attacks). They have `repeat = no`, and are made for the `left arm`, which is the right hand of the one who has it. For the other hand they are mirrored. In these, `[joint everything]` moves the whole model.

An animation can also use [physics](model-editor.md#physics). These go at the top of its file:

| Setting | What it does | When left out |
| --- | --- | --- |
| `fall` | The model falls from this many meters when the animation starts | It does not fall |
| `hit` | A heavy ball comes from `above`, `front`, `back`, `left` or `right` | No ball |
| `hit time` | Seconds until the ball arrives | 0.5 |
| `hit speed` | How fast the ball is, in meters a second | 6 |

And these go with a part in the model's file. They work in every game, also without an animation that uses physics:

| Setting | What it does | When left out |
| --- | --- | --- |
| `softness` | From 0, which never bends, to 100, which is a puddle. Jelly is 70 | 0 |
| `springs back` | From 0, which keeps every dent, to 100, which keeps none | 100 |
| `wobble` | How long it goes on wobbling, from 0 to 100 | 40 |
| `ripples` | With `yes`, a soft part does not wobble. Each step or landing sends one ripple up through it instead | `no` |
| `painted softness`, `painted wobble` | A value for each spot. The [Paint page](model-editor.md#painting-physics) writes these | The same everywhere |
| `held` | Its joint is `stiff`, `springy` or `loose` | `stiff` |

Soft parts also shake, or ripple once, when something runs into them, and when the game says `shake <object> <speed>`, such as `shake brute 5` when it is hit. That is one of the commands in [the rules of a game](game-rules.md).

This only changes how the model looks. What the player bumps into stays the same box.

## Templates

A template is a set of settings to reuse. Put it in `game.txt` to use it in every scene, or in one scene to use it there. Settings on the object win over the template's.

```
[template coin]
color = yellow
size = 0.5, 0.5, 0.5
when touched = disappear

[object first coin]
template = coin
position = 4, 0
```

## Lights

A scene can have many lights, each in its own color. Where they overlap, their colors mix. They work in 2D, 2.5D and 3D.

![Lamps of different colors in a dark hall](images/lights.png)

First make the scene darker, because lights hardly show in full daylight:

```
daylight = #1C2030
background = #05060C
```

Then give an object a light. It moves along with the object, so this also works for a player or a falling crate:

```
[object lantern]
position = 4, 2, 0
size = 0.4, 0.4, 0.4
color = orange
light = orange
light reach = 8
```

Or add a light with nothing to see:

```
[light moonbeam]
position = 0, 3, 9
color = #3060FF
```

| Setting of a `[light]` | What it does | If left out |
| --- | --- | --- |
| `position` | Where it is | `0, 0, 0` |
| `color` | Its color | White |
| `reach` | How many meters it goes, up to 200. It fades away until nothing is left there | `8` |
| `strength` | 2 is twice as bright. Up to 100 | `1` |
| `copies`, `spacing`, `on ground` | The same as for objects | One light |

- The sample scenes `lanterns` in `first-game` and `night` in `block-worlds` show all of this. To start there, set `start` in `game.txt`.
- Things keep their own color under a light. Green grass has little red in it, so a red light looks brown there.
- The 256 lights nearest to the player are drawn, and at most 64 on one object or on one piece of land of 16 x 16 x 16 blocks.

### Glowing paint

A model can also give light by itself, from [glowing paint](model-editor.md#glowing-paint) on its skin. It works for objects, players, blocks and tiles, with nothing to set in the scene. The blocks `lantern` and `spotlight` in `block-worlds` are examples: the first shines all around, and the second only to the right.

![A spotlight and a lantern at night](images/glowing-blocks.png)

- Only the painted pixels stay bright in the dark. The rest of the model needs light to be seen.
- A block gives no light from a side that has another block against it.
- In 2D, light that shines straight at you lights up what is around it instead.

### Natural light and shadows

The natural light has the same choices as other lights, at the top of a scene:

```
daylight = #FFD9A8
daylight strength = 1.1
daylight from = -3, 2, -1.5
shade = 0.4
```

![Long shadows in the evening](images/shadows.png)

- In 3D and 2.5D, things block the natural light and the 8 lights nearest to the player. Lights further away shine through walls. Shadows of the natural light reach about 48 meters around the player.
- Things that glow cast no shadow, and an object does not block its own light.
- In 2D there are no shadows, and only the natural light notices the ground. It gets darker further from the open sky. `daylight reach` in `[landscape]` sets how many meters the daylight gets into the ground, and `shade` how dark it is below that. Digging lets the light in.

![Colored lights in a 2D world of tiles](images/lights-2d.png)

## Sounds

Give each sound a name, in `game.txt` or in a scene. It can be used everywhere in the game:

```
[sound bell]
caption = A bell rings
volume = 16

[object tower]
position = 10, 2, 0
sound = bell
sound every = 5
```

| Setting of a sound | What it does |
| --- | --- |
| `volume` | How many meters away it can be heard, from 0 to 200. It is 16 if you leave it out |
| `caption` | The words that captions show. The sound's name if you leave it out |
| `file` | A `.wav` file in the `sounds` folder. If you leave it out, the file with the sound's own name is used, such as `sounds/bell.wav` |
| `seconds` | How long it lasts while it has no file. It is 1.5 if you leave it out |

A sound is at its loudest at its source and fades evenly to nothing at the edge of its volume. With `volume = 16`, it is half as loud 8 meters away and cannot be heard from 16 meters on. The distance is measured from the player. Sounds also come from the left or the right, as you see them.

**A sound does not need a file.** Without one it is silent, but it still counts as playing and captions show it. So you can set up and test every sound first, and put the files in the `sounds` folder later. A running game picks them up by itself.

These settings say what makes a sound:

| Setting | Where | When it plays |
| --- | --- | --- |
| `sound` | objects, players and NPCs | All the time, over and over |
| `sound every` | together with `sound` | Once every so many seconds instead |
| `touch sound` | objects | When a player touches it |
| `step sound` | players and NPCs | With each step on the ground |
| `jump sound` | players and NPCs | When they jump |
| `chase sound` | NPCs | When they start to chase the player |
| `dig sound`, `build sound` | blocks and tiles | When one is dug out or placed |
| `when used`, `when dug` | blocks and tiles | [Commands](game-rules.md#crafting-stations) for when a player uses one or digs it up |

An object with a `touch sound` can be walked through, unless you give it another `body`.

Only `.wav` files work so far, and walls do not make sounds quieter. A `touch sound` is cut off when the same touch goes to another scene.

### Captions

Captions show each sound that can be heard, for players who cannot hear well. An arrow points to the side it comes from, and quieter sounds are dimmer. They are on at first. C turns them on and off, and the choice is remembered.

To see how far each sound reaches, use [View in editor](model-editor.md#testing-sounds).

## Keys and controllers

Games work with the keyboard, the mouse and an Xbox controller, or one that works like it. With a controller, the left stick walks, A jumps, the right stick points, and the triggers dig and build.

In 3D, players hold the middle mouse button to turn the camera, and zoom with the wheel. One step past the closest is first person: the player looks through their own eyes, the mouse looks around, and a reticle in the middle shows what they point at. It turns red for an NPC that would chase them and that has `when hit`, and gets a box around it when that one is close enough to hit. In third person, the same reticle comes at the mouse for as long as it points at one. The wheel zooms out again. On a controller, the right stick turns the camera while it is pressed, and always in first person. Up walks away from the camera, whichever way it looks.

### What players can change

Escape, or Start on a controller, opens the settings over the game. There players can give each action another key, choose their default keyboard, or quit. Press Enter on a line and then the new key. Backspace brings back the usual keys. The choices are kept in `player-settings.txt` next to the program, and count for every game. The game goes on behind the settings.

![The settings](images/settings.png)

### More than one keyboard

Each keyboard has a number, so an extra keyboard can be used for more keys. `KB_2-S` is the S key on the second keyboard, and it can do something else than `KB_1-S`. A plain `S` is that key on any keyboard. When one keyboard has a key of its own, only that one counts there.

The first time a game starts on a computer with one keyboard, that one becomes KB_1. With more, the game asks the player to press a key on their default keyboard. **Default keyboard** in the settings changes it later. The other keyboards get the next numbers when they are first used. Once a second one has been used, each key that is chosen in the settings is only for the keyboard it was pressed on.

Keep each keyboard in the same USB port. In another one, Windows may see it as a new keyboard. Two keyboards on one wireless receiver count as one.

### The keys a game starts with

A game can choose other keys in `game.txt`:

```
[controls]
jump = space, kb_2-s, pad a
dig = mouse left
captions = none
```

What a player chose themselves wins over this. The actions are `walk left`, `walk right`, `walk up`, `walk down`, `jump`, `sprint`, `dig`, `build`, `next block`, `previous block`, `no block`, `block 1` to `block 9`, `turn block`, `turn block forwards`, `turn block sideways`, `thin walls`, `look left`, `look right`, `look up`, `look down`, `turn camera`, `zoom in`, `zoom out`, `captions`, `settings` and `quit`.

| Keys | Names |
| --- | --- |
| Letters and digits | `a` to `z`, `0` to `9` |
| Other keys | `space`, `enter`, `escape`, `shift`, `control`, `tab`, `backspace`, `caps lock`, `left`, `right`, `up`, `down`, `insert`, `delete`, `home`, `end`, `page up`, `page down`, `comma`, `period`, `minus`, `plus`, `f1` to `f24` without `f10` |
| Number pad | `number 0` to `number 9`, `number plus`, `number minus`, `number times`, `number divide`, `number point` |
| Mouse | `mouse left`, `mouse middle`, `mouse right`, `wheel up`, `wheel down` |
| Controller | `pad a`, `pad b`, `pad x`, `pad y`, `pad up`, `pad down`, `pad left`, `pad right`, `pad start`, `pad back`, `pad left bumper`, `pad right bumper`, `pad left trigger`, `pad right trigger` |
| Sticks | `pad left stick up`, `down`, `left`, `right` and `press`, and the same for `pad right stick` |

Put `kb_1-` or `kb_2-` before a key of the keyboard to mean only that keyboard. Alt and F10 cannot be used, because Windows opens menus with them.

## Worlds of blocks and tiles

A `[landscape]` gives a scene a world that goes on forever, made of blocks in 3D or tiles in 2D. Each block is 1 x 1 x 1 meters, each tile is 1 x 1 meters, and the base player models are 2 meters tall. The sample in [games/block-worlds](../games/block-worlds) has one of each.

![A 3D world of blocks and a 2D world of tiles](images/block-worlds.png)

First say what kinds of blocks there are, in `game.txt` or in the scene. `[block name]` and `[tile name]` mean the same thing.

```
[block grass]
model = block/grass

[block stone]
color = #7D818C
```

One model can be many blocks: `colors = petal #FF0000, leaf #3A8A3A` in a `[block]` gives other colors to all parts with a name that starts with `petal` or `leaf`.

| Setting | What it does | If left out |
| --- | --- | --- |
| `model` | A model from the `models` folder. It has to fit in one meter each way | A plain block |
| `color` | The color of a plain block | Gray |
| `solid` | `no` lets everything pass through it | `yes` |
| `transparency` | How much one sees through all of it, from 0 to 100, such as 75 for glass. The model editor can set it for each part instead | What its model says |
| `turn` | Turns the block before anyone does, in steps of 90 degrees, such as `0, 90, 0` | `0, 0, 0` |
| `light`, `light reach`, `light strength` | Makes the block a lamp, as for objects | No light |
| `counts as` | Other names that blocks can join it by | None |
| `faces builder` | `yes` turns its front to whoever builds it, and `away` its back. `touched` puts its back against the block that it is built on, such as for a shaft. The keys for turning come on top | `no` |
| `joins` | Blocks that it connects to. See below | None |
| `turns parts` | The starts of the names of parts of its model that turn, for a block with a `[turning]`. They may reach out of the block | None |
| `part <name>` | When a part of its model is there. See below | Always |

**Blocks that join.** A fence, a wall, a window pane, a stalactite or the corner of a stair changes with what is next to it. Make one model that has all parts, and say when each of them is there:

```
[block fence]
model = block/fence
joins = fence, solid
part left = left
part right = right

[block stalactite]
model = block/stalactite
joins = stalactite
part tip = not below
part middle = below and not below 2
part base = below 2
```

- `joins` lists blocks by name, or by what they count as: `counts as = fence` in the `[block]` of every fence lets `joins = fence` mean all of them. `solid` is every block with a whole side there.
- A condition is `left`, `right`, `above`, `below`, `front` or `back`, which means that a block it joins is on that side. `below 2` asks for a row of at least two. `not` turns it around, and `and` puts several together.
- `front faces left` is so when the block in front, which it joins, has its own front on the left. `below is lava` asks for one block by name.
- The name is the start of the names of the parts, so `part left` goes for `left rail` and `left post` as well. The longest one that fits counts. Parts that are not there are not solid either.
- Sides turn along with the block when it is built. The front of a block looks to negative z until then. With `faces builder = yes` it looks at whoever builds it, which suits stairs, chests and furniture.

In a 2D world, each tile shows the front side of its skin. In a 3D world, every side of a block shows its own. The four blocks of the sample have skins of 16 x 16 pixels, which you can open in the model editor.

Then add the landscape to a scene:

```
environment = 3D

[landscape]
seed = 7
surface = grass
deep = stone
```

| Setting | What it does | If left out |
| --- | --- | --- |
| `shape` | `hills` or `level` | `hills` |
| `seed` | Any whole number. Each one gives a different world | `1` |
| `ground` | The usual height of the ground | `0` |
| `hills` | How far it goes above and below that | `6` |
| `hill width` | How far it is from one hill to the next | `48` |
| `depth` | How far down the world goes | `32` |
| `surface` | The block on top | The first kind |
| `under` | The blocks just below it | The same as `surface` |
| `topsoil` | How many blocks of `under` there are | `3` |
| `deep` | Everything below that | The same as `under` |
| `core`, `core depth` | The block or [fluid](game-rules.md#fluids) near the bottom of the world, and how many blocks of it | None |
| `caves` | `yes` or `no` | `yes` |
| `view` | How far away you can see, in meters | `64` |
| `outline` | Whether a thin frame shows the block that the player points at, `yes` or `no` | `yes` |
| `daylight reach` | 2D: how many meters the daylight gets into the ground, up to 64. `0` is everywhere | `8` |
| `build` | Whether the player can dig and build. With `carried`, only blocks can be chosen that the player has the `item` of. The command `building free` lets them build everything without items, `building carried` is the opposite, and `building usual` goes back to what the scene says | `yes` |

While playing, the left mouse button digs and the right one builds, up to 6 meters away. Blocks can take time to dig, and need [tools](game-rules.md#tools). The keys 1 to 9 choose the block, in the order they are listed. In the sample, 5 is a lamp, 6 is a lantern, 7 is a spotlight and 8 is a set of stairs.

Three keys turn the next block by 90 degrees. Together they reach all 24 ways a block can face. A small copy where the mouse is shows how it will be placed, and the window's title shows the degrees.

| Key | Turns the block |
| --- | --- |
| R | Around, like a spinning top |
| T | Forwards or backwards, tipping it over |
| F | Sideways, rolling it over |

Everything about a block turns along: its skin, its shape, what it blocks and the light of its glowing paint.

To keep what the player builds, use the commands `save` and `open save`, or [autosave](game-rules.md#saving). Trees, houses and biomes are in [the next page](game-rules.md#trees-houses-and-biomes). Landscapes do not work in 2.5D yet.

## For modders

These files are read by the Project module in [engine/project](../engine/project), which is a module like any other. To add a setting, read it in `src/game_files.cpp` and use it in `src/project_module.cpp`.

New sections and settings can also come from a module of their own, without changing this one. See [changing the engine](changing-the-engine.md#adding-something-to-game-files).

To use your own C++ modules, add them in [engine/game/src/engine_modules.cpp](../engine/game/src/engine_modules.cpp), or bring them in [a mod](changing-the-engine.md#a-mod-with-c-modules). When two modules do the same job, `game.txt` picks one by name:

```
[modules]
rendering = your-module-name
```

## Colors in Notepad++

![A scene in Notepad++](images/AI_notepad.png)

Notepad++ can color these files too: notes, headings, settings and numbers.

1. In Notepad++, choose **Language**, **User Defined Language**, **Open User Defined Language folder...**
2. Copy a file from [extras/notepad++](../extras/notepad++) into that folder. `AI_Accursed_Engine_dark.udl.xml` is for dark mode, and the other one is for a light window.
3. Start Notepad++ again, open a file of your game, and choose **AI_Accursed Engine** near the end of the **Language** menu.

It is not chosen by itself, because the files end in `.txt` and all your other text files would get these colors as well.
