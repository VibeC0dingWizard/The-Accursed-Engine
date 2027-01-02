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
- `if ...:` only does the rest of the line when it is so. Use `=`, `!=`, `<`, `<=`, `>` and `>=`, and `and` when more than one thing has to be so. With `or`, one of the parts is enough: `a = 1 and b = 1 or c = 1`.
- `wait 2` does the rest of the line two seconds later.
- `by chance give 1 gem | give 1 coin | ` does one of these. Each is as likely as the others, and nothing between two `|` is a chance of nothing.
- `dice` is another number from 1 to 100 each time, so `if dice <= luck: give 1 gem` has a chance of as many percent as the value `luck` says.
- `{coins}` in a text shows a value.

Press F1 in a game and type `help` for all of them. These are the ones every game has:

| Command | What it does |
| --- | --- |
| `disappear` | Takes away what was touched or used |
| `make <object>` | Adds an object of this scene. Give it `starts = no` to have it only then. `make torch here` puts it where the command is done |
| `remove <object>` | Takes away an object, with its copies |
| `restart`, `go to <scene>` | Starts this scene again, or another one |
| `send back` | Puts the player where they started |
| `zoom <steps>` | Brings the camera closer. Past the closest is first person |
| `push <x>, <y>, <z>` | Throws the player that way, in meters per second |
| `shake <object> <speed>` | The soft parts of a model get a blow from the side of the player, in meters per second. The object can also be `this`, which is what was touched, or `player` |
| `throw <object> <speed>` | Throws it away from the player, in meters per second. The object can be `this`, and the speed can be a value, such as `throw this knockback` |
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

`add 1 coins`, `add -1 hearts` and `set coins to 0` change them. `set` can also copy a value, such as `set wounds to hearts of this`. The number can be another value, or a few together: `add -damage-strength hearts to this`. Every object also has its own: `add -1 hearts to wolf`, or `to nearest`, `to this` and `to player`. A condition can ask for `hearts of wolf`.

Numbers can also be multiplied and divided: `add -0.25*hunger_rate/100 hunger`. There are no spaces inside such a number. Dividing by 0 gives 0.

### Attributes

An attribute is a value that says what a player can do, such as how fast they walk or how much their spells cost. Gear, perks, food, statuses and rituals all change it in the same way, with `add`. The command `attributes` opens a page with all of them.

```
[value swiftness]

[attribute swiftness]
title = Walking speed
group = Body
unit = %
text = How much faster you walk

[attribute most mana]
title = Most mana
shows = {most mana}

[movement]
faster = swiftness
jumps = leaping
```

| Setting | What it does |
| --- | --- |
| `title`, `text`, `group` | What players read, and where it stands on the page |
| `unit` | Comes after the number |
| `shows` | A text for a number that is no value of its own. Without it, the name of the attribute is the name of its value. One that starts at 0 is shown with a `+` |

`[movement]` holds values with percent that players walk faster, and that their jumps leave the ground faster. `quicker` in `[fighting]` is one for attacks that follow each other faster, and `faster` and `trains faster` in `[leveling]` are for more experience and for skills that grow faster. `[magic]`, `[school]`, `[pool]` and `[digging]` have settings for the others.

Falls hurt when `[movement]` says so. `when fallen` has commands for landing after a fall from more than `safe fall` meters (`5`), and `fallen` is how many meters it was more than that. Who jumps higher can also fall from higher up, and water makes a fall softer:

```
[movement]
jumps = leaping
safe fall = 5
when fallen = use ability land hard

[value hurt]

[ability land hard]
do = set hurt to fallen; add -5*hurt health
```

| Section | Settings | Commands |
| --- | --- | --- |
| `[item apple]` | `title`, `text`, `category`, `most`, `weight`, `when used`, `used up`, `carried` | `give 1 apple`, `take 1 apple`, `use item apple`, `inventory` |
| `[recipe torch]` | `needs = 1 wood, 1 gem`, `makes = 2 torch`, `category`, `station`, `seconds`, `when`, `when made` | `craft torch`, `crafting` |
| `[quest gems]` | `title`, `text`, `starts`, `done when`, `when done` | `start quest gems`, `finish quest gems`, `quests`. A condition can ask for `quest gems = open`, `done` or `hidden` |
| `[talk hello]` | `who`, `text`, `answer 1` to `answer 9`, `then` | `talk hello` |
| `[ability dash]` | `key`, `do`, `needs`, `costs`, `wait` | `use ability dash` |

An answer is the words, and then what happens: `answer 1 = Yes please: give 1 apple; talk thanks`.

### Carrying too much

Give items a `weight`, and say how much a player can carry. Above `most` there is no sprinting. From twice as much on, only a crawl is left.

```
[carrying]
most = strength
crawl = 0.2
```

`most` is a number, or the name of a value that can grow while someone plays. `crawl` is how much of the usual speed is left. Players sprint with Shift when they have a `sprint`, such as `sprint = 1.6`. Conditions and texts can use `weight` and `most weight`.

Carrying can also be work that makes stronger. `when carried` has commands for every `10` meters (`every`) that the player walks with at least half (`from = 0.5`) of what they can carry:

```
[carrying]
most = strength
when carried = train 1 carrying

[skill carrying]
when level = add 4 strength
```

### Skills and perks

A skill grows by being used. Any commands can train it, such as those of a block, a recipe or an attack.

```
[skill mining]
text = Grows when you dig

[block stone]
when dug = train 5 mining

[perk miner]
title = Strong back
text = Carry 50 more
skill = mining
level = 10
when taken = add 50 strength

[leveling]
skill levels = 5
```

| Section | Settings |
| --- | --- |
| `[skill]` | `title`, `text`, `start` (`1`), `most` (`100`), `first`: the training for the first level (`100`), `growth`: how many times more each next level needs (`1.05`), `when level` |
| `[perk]` | `title`, `text`, `skill`, `level`, `needs`: other perks, `cost` in points (`1`), `when taken` |
| `[leveling]` | `skill levels`: how many levels of all skills together are one level of the player (`5`), `points` for perks that each of those gives (`1`), `when level` |

Skills that belong together can start at 10 and go to 100 with `start = 10` and `most = 100`. A perk can also have `ranks`, for how often it can be taken, and `each rank`, for how many more levels each next time needs. `when taken` happens every time.

The perks of a skill are drawn as a tree. One that `needs` another stands above it, with a line between them. `place = 2, 1` puts one in a column and a row of your choice.

#### Challenges

A skill with a `limit` stops there until its `[challenge]` is won, and then goes on to `most`:

```
[skill mining]
most = 200
limit = 100
growth after limit = 1.01

[challenge one more swing]
skill = mining
text = Dig as fast as you can
train = 700
time = 600
```

This one is won when 700 training for mining comes together within 600 seconds. Instead of `train`, or on top of it, `wins when` can have a condition. `fails when` is a condition that ends it, `needs` is one that has to be so before it begins, and `when begins`, `when won` and `when lost` have commands. Whoever loses can try again. The challenge is in the menu of its skill. There are also the commands `begin challenge <name>` and `give up challenge`, and in texts and conditions `{challenge}` for how it stands, or `none`, `{challenge done}` in percent, and `{won one more swing}`.

#### Levels that are earned

Instead of `skill levels`, `[leveling]` can ask for experience. Levels are then also what points for perks are bought with:

```
[leveling]
first = 40
growth = 1.004
levels per point = 5

[value worth]

[value life]
start = 10
least = 0
when least = gain experience worth of this; loot; disappear
```

| `[leveling]` | What it does | When left out |
| --- | --- | --- |
| `first` | The experience for the first level | `100` |
| `growth` | How many times more each next level needs | `1.05` |
| `skill up` | The experience for a skill that goes up, times its new level | `1` |
| `levels per point` | What one point costs. The level itself never goes down | `5` |

`gain experience 5` gives some, and so does `gain experience worth of this`, with a value of a creature. `buy perk point` pays for one, and the menu has a line for it. Texts can show `levels left`, `experience` in percent, and `rank of miner`.

`train 5 mining` trains a skill, `skills` opens the menu, and `take perk miner` takes a perk. Conditions and texts can use `mining` for its level, or `skill mining` when something else in the game has that name too, such as `fighting`, `progress of mining` in percent, `level`, `perk points`, `perks` for how many were taken, and `perk miner`, which is `yes` or `no`.

### Magic

Spells need a `[school]` for how strong they are and a value to pay with. Both are optional: a spell can also be free.

```
[value life]
start = 20

[value mana]
start = 50

[skill willpower]
[skill fire magic]

[pool mana]
skill = willpower
most = 40
each level = 2
returns = 1

[school fire]
skill = fire magic
color = #FF8A30

[status burning]
lasts = 4
do = add -2 life to this

[spell fire ball]
school = fire
costs = 20 mana
damage = 15
radius = 3
gives = burning
known = yes

[ability cast]
key = q
do = cast
```

A **pool** is a value that comes back by itself. Using it trains its skill, and each level of that makes it larger.

| `[pool]` | What it does | When left out |
| --- | --- | --- |
| `most`, `each level` | How much fits in it, and how much more with each level | `100` and `0` |
| `returns`, `returns each level` | How much comes back every second | `1` and `0` |
| `pause` | Seconds before it starts to come back | `0` |
| `skill`, `training` | What using it trains, and how much for each point | None, and `1` |
| `more`, `faster` | Values that add to what fits in it, and percent to how quickly it comes back. Perks can change them | None |

In `[magic]`, four more settings take a number or a value, in percent: `saves health` makes spells cost less health, `saves items` is the chance that an item for a spell is not used up, `casts faster` is about `cast time`, and `waits less` about `wait`.

Three more are for what spells do to creatures: `critical chance` is how many percent of the hits are critical, `critical damage` how many percent more those do, and `pierces` how much of what a creature `resists` does not count.

| `[school]` | What it does | When left out |
| --- | --- | --- |
| `title`, `skill`, `color` | Its skill is trained by casting | |
| `each level` | Percent stronger for each level of the skill | `1` |
| `power`, `saving` | Values with percent that spells are stronger, or cost less of a pool | None |

| `[spell]` | What it does |
| --- | --- |
| `title`, `text`, `school`, `level` | The level is what the skill of the school has to be |
| `costs` | A list of values and items, such as `20 mana`, `5 health` or `10 mana, 1 ash` |
| `cast time`, `wait` | Seconds before it happens, and before it can be cast again |
| `shape` | `bolt` flies, `beam` hits at once, `touch` is for close by, `burst` is all around the player, `rain` falls from above, and `self` is for the player |
| `reach`, `speed`, `size`, `gravity` | For how it flies |
| `count`, `spread` | More bolts, and degrees between them. For rain, meters |
| `radius` | It works on everything this near to where it lands |
| `pierces`, `jumps`, `homes` | Goes through creatures, goes on to others, and finds its own way |
| `lasts`, `every` | Stays there for so many seconds, and works again every so often |
| `damage`, `heals`, `drains` | `drains = 0.5` gives half of the damage to the player as health |
| `pushes`, `blinks`, `digs` | Meters a second away, or closer with a number below 0, meters that the player is brought further, and blocks dug up |
| `changes` | Blocks and fluids that turn into others: `water > ice, grass > nothing` |
| `gives` | Statuses: `burning, slow for 8` |
| `summons`, `stays` | An object that helps for so many seconds |
| `when`, `when not` | A condition for casting it, such as `form = wolf`, and what players are told when it is not so |
| `when cast`, `when hit`, `when landed` | Commands. `this` is the creature that was hit |
| `color`, `trail`, `flash`, `cast flash`, `sound` | Effects and a sound |
| `known` | `yes` when the player knows it from the start |
| `streams`, `stream every` | It goes on by itself for so many seconds, such as a flame out of the hand, and does and costs the same again every so often. `0.25` when left out. Casting it again ends it |
| `by`, `scroll` | `by = book` is too much for bare hands: it needs a scroll. `scroll` is the item that it is written on |

Creatures are NPCs. An `[object]` can have `weak to = fire`, `resists = frost`, and `friendly = yes` for one that spells do not hit, unless its `chases when` is so.

| `[status]` | What it does |
| --- | --- |
| `lasts`, `every`, `do` | Commands every so many seconds, for as long as it lasts |
| `when starts`, `when ends` | Such as `add 5 armor` and `add -5 armor` |
| `pace` | How many times as fast it walks. `0` holds it |
| `effect` | An effect to show |

A **helper** is an object with `starts = no` and `body = none`. `helps` is what it does to a creature, such as `add -5 life to this`. `helper reach`, `helper every`, `helper speed`, `helper sees` and `helper height` are the rest.

`[magic]` is for everything together: `life` is the value of creatures that damage takes from, `health` that of the player, `power` a value that is set to how strong a spell is, `helpers` how many there can be at once, `runes` how many of each sort fit in a spell of the player's own, and `training` for each point of a pool that a spell costs. `helpers` and `runes` can be values, so that a perk can change them.

#### Two hands

Each hand has a spell of its own. `cast` is for the main hand and `cast off hand` for the other one, and the grimoire casts by itself, so all three can go on at the same time.

| Command | What it does |
| --- | --- |
| `ready <spell>`, `ready off hand <spell>` | Puts a spell into a hand. `ready off hand` alone empties that hand |
| `next spell`, `next off spell` | Another one of those that the player knows |
| `cast both` | Casts with both hands at once |

A `[spell]` with `hands = 2` goes into both hands. With `by = book` as well, it needs both hands and a grimoire: it is in both hands while its page is open.

In `[magic]`, `both hands` is a value that has to be above 0 before `cast both` does anything. Without it, everybody can. `dual power` is how much stronger the same spell in both hands is, in percent, for twice the cost, and `enhanced power` the same with a grimoire in use, for three times the cost. While they are 0, both hands cast their own. So `400` is five times as strong. Texts can show `off spell` and `off spell cost`.

#### Grimoires and scrolls

A grimoire has pages for scrolls. A spell from a page is stronger than one by hand, costs what it always costs, and needs no level. A scroll can also be cast without a grimoire. Then it costs nothing, and burns.

```
[value pages]
start = 0

[magic]
pages = pages
book power = 40
writing = 1 blank_scroll, 1 ink

[spell storm]
by = book
scroll = storm_scroll
costs = 40 mana
damage = 60

[item storm_scroll]
when used = read scroll storm
used up = no

[gear grimoire]
slot = off hand
gives = 4 pages
when swung = cast page

[ability cast page]
key = z
do = cast page
```

`pages`, `book power` and `hand power` in `[magic]` are numbers or values. The powers are percent. With `writing`, spells that players make are written on scrolls, and each costs these items. Without it, they are cast by hand.

`grimoire` opens the menu, `next page` turns to another scroll, and `read scroll storm` asks what to do with one. Texts can show `page`, `page cost` and `scrolls in grimoire`.

A creature that casts is an NPC with a far `attack reach`. `ray fire` in its `attack` shows a ray in the color of that school.

#### Spells of the player's own

A `[rune]` is a part of a spell, with the same settings and a `part`: `form` for how it goes, `act` for what it does, and `change`, which can have `stronger`, `wider`, `longer`, `further`, `costs times` and `more`.

```
[rune dart]
part = form
costs = 4 mana
known = yes

[rune flame]
part = act
school = fire
damage = 10
costs = 6 mana
known = yes
```

| Command | What it does |
| --- | --- |
| `cast`, `cast fire ball` | The one that is ready, or that one, to where the player points |
| `ready fire ball`, `next spell` | Which one is ready |
| `spells`, `make spell` | The menus |
| `learn fire ball` | Also for a rune. A book can do it with `when used` |
| `afflict burning to this for 5`, `cure burning`, `cure all` | Statuses. `cure` is for the player |
| `summon wisp for 60` | A helper without a spell, such as for a ritual |
| `mark`, `recall` | Remembers a place, and goes back to it |

Texts can show `spell`, `spell cost`, `spell wait`, `statuses`, `most mana` and `helpers`. Conditions can ask for `knows fire ball` and `status burning of this`.

### Groups: any vegetable will do

```
[group vegetable]
title = Any vegetable

[item carrot]
counts as = vegetable

[item potato]
counts as = vegetable, root

[recipe soup]
needs = 3 vegetable
makes = 1 soup
```

Recipes, costs and `take` can ask for a group, and `{vegetable}` is how many the player has of all of them together. Nobody can have the group itself. An item can also count as another item, such as each kind of berry as `berry`. When several fit, the one with the lowest `rank` goes first, and then the one there is most of.

### Food

```
[eating]
fills = hunger
heals = health
quality = taste
luck = 10

[quality poor]
title = Poor
from = -1000
times = 0.7

[quality plain]
from = -20

[quality fine]
title = Fine
from = 35
times = 1.6

[meal bonus strong]
title = Strength
value = might
each = 0.5
seconds = 45

[food bread]
fills = 20
skilled = baking

[food soup]
fills = 30
heals = 5
gives = strong
```

A `[food]` has the name of an `[item]`, and using that item eats it.

- **Complexity** comes from the recipes. What nobody makes is 1. A dish is as complex as its most complex ingredient, and one more for each kind of food in it. A `[food]` without `fills` is only an ingredient, such as flour. `complexity = 5` says it yourself.
- **Quality** is rolled when somebody cooks a dish. The score is all values in `quality` of `[eating]` and in `skilled` of the food, minus `harder` (`4`) for each step of complexity after the first, and up to `luck` (`10`) more or less. The best `[quality]` with a `from` at or below the score is what comes out, and everything it does is `times` as much. Let perks add to these values. One quality can be without a `title`: that is the item itself, and what recipes and shops name. The others are items such as `soup (fine)`, which recipes use like `soup`. What nobody cooks has no quality.
- **Bonuses** add `each` to a value for every step of complexity, times the quality, for `seconds` for every step. `power` in `[eating]` is a value that makes them larger, in percent. `most bonuses` (`3`) can last at a time, and the one that ends first makes room. The same bonus again takes the place of a smaller one.
- `when eaten` has commands. `eat soup` does all that eating it does, and `end meals` ends all bonuses. `{meals}` shows them, and `complexity of soup` is a number.

Hunger itself is only a value, such as one with `each second = -0.05`, and rules that ask for it.

### Tools

```
[block stone]
item = stone
hardness = 2
tool = pick
tool level = 1

[item wood pick]

[tool wood pick]
digs = pick
level = 1
times = 2
lasts = 45

[digging]
faster = dig speed
lasts longer = tool care
```

`hardness` is how many seconds it takes to dig a block with bare hands. The player holds the button until the block is gone, and goes on with the next one. A block without it is dug at once.

A `[tool]` has the name of an `[item]`. The best tool that the player carries is used by itself, so nobody has to choose one first.

| Setting | What it does | If left out |
| --- | --- | --- |
| `digs` | What kinds of tool it is, such as `pick, axe`. A block asks for one of them with `tool` | Needed |
| `level` | How good it is. A block gives nothing to a tool below its `tool level` | `1` |
| `times` | As fast as bare hands | `2` |
| `lasts` | How many blocks it digs until it breaks | For ever |

With `tool` and no `tool level`, a block also gives its item to bare hands. With one, digging without a good enough tool takes `without the tool` (`3`) times as long, and the block is only gone.

In `[digging]`, `faster` and `lasts longer` are values in percent, which perks can add to, and `when broken` has commands. The command `mend tools` makes all tools like new. `{digging}` is how far the block is, from 0 to 100, for a `[bar]`. `{pointed tool}` is what the player digs with there, or what they need for it. Spells and `building free` do not need tools.

`when built` in `[digging]` has commands for each block that the player builds with an item, such as `train 2 construction`. It counts once for each place, so building and digging up the same block again does nothing, and neither does planting a seed. `reaches further` is a value with how many more blocks away the player can dig and build.

### Fishing

```
[fishing]
bait = worm
luck = fish luck
when bites = say Something bites!
when caught = train 5 angling

[rod fishing_rod]
level = 1
lasts = 60

[catch carp]
fluids = water
share = 10

[catch pearl]
share = 0.2
rare = yes
rod level = 2

[ability fish]
key = c
do = fish
```

The command `fish` throws a line to the water that the mouse points at. After a while something bites, and the float goes down. `fish` at that moment catches it, and at any other time pulls the line in with nothing on it. A `[rod]` has the name of an `[item]`, and the best one that the player carries is used by itself.

| Section | Settings |
| --- | --- |
| `[fishing]` | `reach` in meters (`12`), `shortest wait` and `longest wait` in seconds (`5` and `15`), `bite`: how long a bite lasts (`1.2`), `smallest water`: how many blocks of water there have to be within 2 blocks (`6`), `bait`: items, of which each bite eats one, and `bait helps` in percent (`100`) |
| | `luck`, `faster` and `longer bites` are values in percent, which perks can add to. `luck` is for what is `rare` |
| | `when thrown`, `when bites`, `when caught`, `when missed`, `when broken`: commands, which happen at the float |
| `[rod]` | `level` (`1`), `faster` in percent, `lasts`: how many catches until it breaks (for ever) |
| `[catch]` | `item` (its own name), `amount` (`1`), `share`: how often, compared with the others (`1`), `rare`, `rod level`, `fluids` (all of them), `when`: a condition such as `temperature < 5`, `when caught` |

`{fishing}` is `no`, `waiting` or `bite`, and `{fishing rod}` is the rod with its line in the water.

### Things that grow

```
[block seedling]
model = block/seedling
item = carrot
solid = no

[growing seedling]
becomes = ripe carrot
seconds = 200
on = grass, dirt
```

A `[growing]` has the name of a block. After `seconds` it becomes another block, or a structure from the folder `structures`, such as a sapling that becomes a tree. A tree only takes places that are free, and waits until the player steps back. `faster` is a value that makes it quicker, in percent, and `when grown` has commands. It goes on while the player is somewhere else, and is saved. Only one of them changes at a time, so large fields do not slow the game down. `hurry growing 60` lets everything within 3 blocks grow a minute sooner.

Some ground can be better than other ground. This makes everything that is planted on it grow one and a half times as fast:

```
[soil rich soil]
times = 1.5
```

**Farmland.** `tilled` says what ground becomes when somebody tills it. A plant that is only `on` farmland then has to go into tilled ground:

```
[soil dirt]
tilled = farmland

[soil farmland]
times = 1.2

[growing seedling]
becomes = ripe carrot
on = farmland

[tilling]
tool = hoe
when tilled = effect dust

[tool iron_hoe]
digs = hoe
lasts = 300
```

When the player carries a tool that `digs` what `tool` says, a click with the seedling tills the ground first, and the next click plants it. Without such a tool they read what they need. Without `tool`, bare hands will do. The command `till` tills the block that the player points at, and `till 3` or `till 5` a square that wide, which suits `when swung` of a hoe. Grass and wild flowers make room. What was planted before a game had farmland goes on growing. People of villages till their fields as well.

### Categories

The inventory stays open until the player closes it. For something that is used up, it asks how many when there are several. It has a tab for crafting. `inventory` opens it at what the player carries, and `crafting` at what can be made. Tab, Q and the shoulder buttons change tabs.

```
[crafting]
categories = Weapons, Food, Building

[item sword]
category = Weapons / Swords
```

A `category` can have others inside it, with a `/` between them. A recipe is in the category of what it makes, unless it has its own. Categories come in the order of `[crafting]`, and then in the order of the files. Without any category, there is one list.

### Crafting stations

```
[block anvil]
when used = crafting anvil

[recipe sword]
needs = 2 iron
station = anvil
when = smithing >= 10
when made = train 20 smithing
```

`crafting anvil` shows the recipes with `station = anvil`. With `station = anvil, forge` either one will do. A recipe with `when` can only be made when that is so. A block with `when used` works with the key for using things, and `when dug` is for when a player digs it up.

A `[station]` says more about one. The crafting tab then shows its recipes too. They can be made while the station is at most 4 blocks away.

```
[station anvil]

[station smithy]
title = Smithy
text = Master work in steel
block = master anvil
shape = smithy
also = anvil, forge
```

| `[station]` | What it does |
| --- | --- |
| `title`, `text` | Its name, and a line about it |
| `block` | The block that is used. Without it, the one with the name of the station |
| `shape` | A file in the folder `structures`, for a station of many blocks. It needs the `block` somewhere in it, and can be built in all four directions. What is in holes does not matter |
| `also` | Other stations whose recipes it can make as well |

A player who uses the block of an unfinished shape sees what is missing, and can build it from what they carry. A recipe that only has a station with a `shape` cannot be made at any single block.

### Styles: bricks of any rock

A `[style]` is a kind of block that takes the look of whatever it is made of. Say once what bricks are and once what each rock is, and the engine makes the blocks, items and recipes of all of them.

```
[substance granite]
group = rock

[style bricks]
takes = rock
block = *_bricks
title = * bricks
model = block/bricks
needs = 2 block
makes = 2
station = mason

[style brick stairs]
takes = rock
block = stairs_*_bricks
title = * brick stairs
model = block/brick_stairs
needs = 3 bricks
makes = 4
faces builder = yes
```

This gives `granite_bricks` and `stairs_granite_bricks`. The `*` is the name of the substance, or its title. The model of a style only needs what is different, such as dark lines on a clear skin: the pixels of the granite show below it. The crafting list has one line for each style, and players choose there what to make it of.

| `[substance]` | What it does | If left out |
| --- | --- | --- |
| `group` | One word, for the styles that take it | Has to be there |
| `block` | Its own block. Its item, tool, hardness and weight are the start for every style | The name of the substance |
| `title` | Its name in titles | That of its item |
| `hardness`, `weight`, `tool` | Other than those of the block | Those of the block |
| `block bricks` | The block it has in this style, when it has another name. When there is a `[block]` with that name it stays as it is, such as `block log = birch_log` | From the style |

| `[style]` | What it does | If left out |
| --- | --- | --- |
| `takes` | Groups of substances | Has to be there |
| `model` | Its shape, and what is painted over the substance | Has to be there |
| `block`, `title` | Names with a `*` | `*_` and its name, `*` and its name |
| `family` | The line in the crafting list | The title without the `*` |
| `needs`, `makes` | `block` is the substance itself, and the name of a style is the same substance in that style. `needs = nothing` is for no recipe | `1 block`, `1` |
| `station`, `when made`, `category`, `text` | As for any recipe and item | |
| `item counts as` | An item or group that all of them do for in recipes | |
| `hardness`, `weight` | Times that of the substance | `1` |
| Anything else | Is a setting of the block | |

A mod adds a rock with its `[block]`, `[item]` and `[substance]`, and it comes in every style. A block, item or recipe that is there already is not made again.

Any recipe can have a `family`, to be one line together with others, and `exactly = yes`, so that nothing else [counts as](#groups-any-vegetable-will-do) what it needs. A single block can have `made of = granite` as well.

### Stations that work by themselves

A recipe with `seconds` is not done at once. The player orders it, and the station works on it while the game goes on.

```
[item molten iron]
carried = no

[recipe molten iron]
needs = 1 iron ore
makes = 10 molten iron
station = melter
seconds = 8

[station crusher]
power = 10
speed = 2

[station windmill]
gives power = 10

[station chest]
holds = 500

[line cable]
carries = power

[line pipe]
carries = things
```

| `[station]` | What it does |
| --- | --- |
| `speed` | How many times as fast it works. `1` when left out |
| `power` | It needs this much while it works, and waits when there is less |
| `gives power` | It gives this much while it works, or always when it has no recipes |
| `holds`, `holds melted` | How many things it keeps, and how much of what cannot be carried. Stations next to it put in what they make |

- What a station made stays inside until the player takes it. An item with `carried = no` can only be inside stations, such as molten metal.
- A station also uses what is in the stations it touches, and in those at the other end of a `[line]` with `carries = things`. A `[line]` is a block, and lines next to each other are one line.
- Power goes through a `[line]` with `carries = power`, and from one station to the next when they touch.
- **Power lines.** `reaches = 24` in a `[line]` with `carries = power` makes its block a pole. Poles up to that far from each other are joined through the air, with a wire that hangs between them. Two poles with different numbers use the smaller one. A row of poles gets one wire from each to the next, and what touches a pole has its power.
- **Go on by itself** in the menu of a station repeats its last recipe, for as long as it finds what it needs and has room for 64 of what it makes. Without `needs`, a recipe always goes on like this.
- `when` is about the place of the station, so `when = temperature > 300` works deep down, wherever the player is.
- `makes = nothing` is for a recipe that only has a `when made`, or that a station burns for power.
- Digging up a station gives back what is inside, except what cannot be carried.

**Chests with something in them.** A `[loot]` fills stations that the land has from the start, such as an old chest in a ruin of your `structures`:

```
[block old_chest]
model = block/chest
item = wood
when used = crafting old_chest

[station old_chest]
holds = 100

[loot common]
station = old_chest
picks = 2 to 4
one of = 5 iron | 2 bread, 1 apple | 20 coins |

[loot rare]
station = old_chest
chance = 0.1
one of = 1 gold_ring | 1 magic_sword
```

`picks` is how many of the choices are in there, and `chance` is how often there is any of it, from 0 to 1. The choices are like cards: none comes twice before all of them came once. One without anything is bad luck. Several `[loot]` for one station are added together. The same world has the same things in the same places, and what players took does not come back. Chests that players build start out empty.

With `each player = yes` in one `[loot]` of a station, every guest of a shared game finds things of their own in it, and nobody can take what is for someone else. Their names decide what it is, and what they put in there is only theirs as well. Digging up such a chest gives a player their own part, the host's part to the host, and the rest is gone.

Only stations where something changes get a turn, one after the other. When there is too much to do in a few milliseconds, the stations become slower, and the game stays smooth. In a shared game, the host's computer runs the stations, and only the host can give them work for now. Everyone can put things into chests and take them out. `stations working` is how many work now.

A `[block]` with `item = rock` gives one rock when a player digs it up, and needs one to be built. `next block` is the name of the block that comes next, and `next block title` is the title of its item. `pointed title` is what the player points at: the `title` of the `[block]`, or of its item. `gained` lists what the player got in the last seconds. `build with rock` chooses another one, such as with `when used = build with rock` and `used up = no` in the `[item]`.

## Machines

A `[machine]` makes a block pass on signals. Parts work on the blocks right next to them.

```
[block wire]
model = block/wire
[block hot wire]
model = block/hot_wire
[machine wire]
is = wire
lit = hot wire

[block lever]
when used = operate
[machine lever]
is = switch

[machine lamp]
is = device
lit = bright lamp
when on = play click
```

| `is` | What it does |
| --- | --- |
| `wire` | Takes a signal to all of its sides |
| `switch` | On or off, with the command `operate` |
| `button` | On for `wait` seconds after `operate` |
| `clock` | On and off again, once `every` so many seconds |
| `and`, `or`, `not`, `xor` | On when all of its other sides have a signal, any of them, none of them, or an odd number of them |
| `delay` | The same as `or`, for a longer `wait` |
| `memory` | Goes on with one signal, and off with the next |
| `device` | Does `when on` and `when off`, at its place. `make boulder here`, `pour water` and `effect smoke` then happen there |

Gates, which are `and` to `memory`, give their signal at the front only, and listen at every other side. Their front is where a model looks, and `turn block` turns them. `wait` is in seconds, in steps of 0.05. `lit` is another block to show while a part is on. Give that one its own `[block]`, with the same `item` and `when used`. A lit block that is not `solid` makes a door. `signal at 4, 0, 2` is `on` or `off` in a condition.

Parts have their turn one after the other, always in the same order: from the source outwards, and gates after the wires. Only parts where something changes have a turn, so machines that stand still cost nothing. When a machine is too large to finish in a few milliseconds, it goes on in the next frame. The machine becomes slower, and the game stays smooth. In a shared game, the host's computer runs the machines, and guests can use switches and buttons up to 12 meters away.

### Pistons

```
[block piston]
model = block/piston
faces builder = away

[machine piston]
is = device

[piston piston]
arm = piston arm
```

A `[piston]` pushes what is in front of it by one block while its `[machine]` has a signal, and goes back in without it. Its front is where the model looks.

| `[piston]` | What it does | When left out |
| --- | --- | --- |
| `arm` | The block that comes out of it. Give it no `item` | Needed |
| `pushes` | How many blocks it can push at once | `12` |
| `pulls` | `yes` takes one block back with it | `no` |
| `speed` | Meters each second | `6` |

Stations and chests cannot be pushed, and neither can another piston that is out. When there is too much in front of it, it tries again each second. Plants and fluids give way.

### Lifts, trains and large doors

```
[block lift]
when used = go

[machine lift]
is = device

[carriage lift]
track = rail
glue = frame
```

A `[carriage]` goes along a line of `track` blocks that it touches, up, down or around corners, to the other end. It starts with the command `go`, or with a signal. It takes along every `glue` block that is joined to it, and each block that touches one of these. A lever that only touches the carriage stays where it is, so it can call a lift.

| `[carriage]` | What it does | When left out |
| --- | --- | --- |
| `track` | The block it goes along | Needed |
| `glue` | The block that holds on to others | It goes alone |
| `speed` | Meters each second | `4` |
| `waits` | Seconds from a signal until it goes | `2` |
| `most` | The most blocks that it takes along, up to 2000 | `300` |

- Only blocks that somebody built go along, so the ground stays. A floor that touches the glue does go along.
- Stations and chests stay behind. A carriage with too many blocks does not go at all.
- It stops when something is in its way, and `go` sends it back or on.
- Whoever stands on it rides along, and whoever is in its way is pushed.
- While blocks move they are one object, so machines on them wait until it stops. Something that stands still costs nothing.
- A saved game that was made on the way goes on from there.
- Guests see everything move, and can send off a carriage up to 12 meters away.

### Shafts and cogwheels

```
[block shaft]
model = block/shaft
turns parts = rod
faces builder = touched

[turning shaft]
is = shaft

[block water_wheel]

[turning water_wheel]
is = source
driven by = water
speed = 8
strength = 24

[block press]

[station press]

[turning press]
is = user
load = 2
```

A `[turning]` belongs to the block with the same name. Blocks whose ends touch turn together, and so do cogwheels side by side. Each net has a strength: the `speed` times the `strength` of everything that turns it. Each user takes its `load` times its own speed. When that is more than there is, all of it stops until there is less load. When two ways lead to the same part with other speeds, or something would go faster than 256 turns a minute, it is jammed.

| `is` | What it does |
|------|--------------|
| `shaft` | Passes turning on to both of its ends |
| `cogwheel`, `large cogwheel` | The same, and turns a cogwheel beside it the other way. A large one turns a small one across a corner twice as fast |
| `gearbox` | Passes it on to the four sides around its axis |
| `belt wheel` | Turns the next one in line with it, up to `reaches` blocks away |
| `chain` | Turns others of its kind beside it, such as for conveyors |
| `clutch`, `reverser` | Stops passing it on, or turns it around, with a signal. It is a `[machine]` too, with a `lit` block |
| `source` | Turns others |
| `sail` | Belongs to a windmill, in front of a source that is `driven by = wind` |
| `user` | Takes a load. When it is a `[station]` too, that one works while it turns |
| `drill` | Digs what is in front of it into a chest or station beside it |

| `[turning]` | What it does | When left out |
|-------------|--------------|---------------|
| `around` | The way that it turns around: `front`, `side` or `up`, before the block is turned | `front` |
| `load` | Strength that it takes for each turn a minute | 0 |
| `driven by` | Of a source: `always`, `hand` (the command `crank`), `water`, `wind` or `station`, which works while the station with the same name does | `always` |
| `speed`, `strength` | Of a source. For wind and water, the strength is for each sail, or for each place where water touches it | 16 and 1 |
| `seconds` | How long one `crank` lasts | 3 |
| `runs` | A recipe that its station keeps making by itself, such as to make power | None |
| `least speed` | A user or drill does nothing below it | 1 |
| `needed` | `no` for a station that also works without turning, and only gets faster with it | `yes` |
| `digs`, `tool`, `tool level` | How fast a drill digs, at 64 turns a minute, and what with | 1, none and 0 |
| `fells trees` | A drill takes the whole tree | `no` |

A station that turns 64 times a minute works at its usual speed, and faster or slower with it. One that has `power` too works with either of them. `turns = yes` in a `[conveyor]` or a `[piston]` makes it need turning, and `turning pushes` in a `[ship]` is how much more it pushes when it turned 64 times a minute while the ship left.

`{pointed turning}`, `{pointed turning load}`, `{pointed turning strength}` and `{pointed turning problem}` (`jammed` or `too much`) tell about the block that is pointed at.

### Vehicles and animals to ride

```
[item boat]
used up = no
when used = launch boat

[vehicle boat]
item = boat
moves = water
speed = 6
wide = 1.4
seats = 0, -0.3, -0.2 | 0, -0.3, 0.7
```

A `[vehicle]` has the name of an `[object]` in the scene, which can have `starts = no`:

```
[object boat]
model = vehicle/boat
starts = no
body = moving
when used = ride
when hit = pack up
```

The first one who gets on steers, with the keys for walking. Up and down go faster and slower, left and right turn, and the keys for jumping and sprinting go up and down. The key for using things gets off again. The front of the model is at negative z.

| `[vehicle]` | What it does | When left out |
| --- | --- | --- |
| `moves` | `land`, `water`, `under water`, `plane`, `balloon` or `animal` | `land` |
| `speed` | Meters each second at most | `8` |
| `gains` | How much faster it gets in each second | `6` |
| `turns` | Degrees each second | `90` |
| `climbs` | Meters each second up and down, in the air and under water | `4` |
| `jump` | How fast a jump of an animal starts | `9` |
| `wide` | Meters that it takes up to each side, for walls and the ground. Wings can reach further | The size of its model |
| `seats` | Where the feet of each rider are, from the middle of its underside, with a `|` between them | One in the middle |
| `rider` | The animation of riders, such as `sit` or `ride` | `sit`, or `ride` on an animal |
| `item` | What it is as an item, for `launch` and `pack up` | It cannot be taken along |
| `fuel` | What it burns: seconds and items, such as `60 coal, 240 oil`. It is taken from the one who steers | It needs nothing |
| `faster` | For animals: a value with percent that they are faster with this rider | |
| `throws off` | For animals: how often a wild one throws its rider off, from 0 to 1 | `0` |
| `when on`, `when tamed`, `when thrown` | Commands for the rider | Nothing |

- `land` drives up steps of one block. `water` floats, and is slow on land. `under water` stays as deep as it is.
- A `plane` needs about half of its speed to fly. Its power stays as it was set, and without power it comes down.
- A `balloon` stays in the air while someone steers it, and sinks slowly without anyone.
- An `animal` needs `controls = npc` in its `[object]`. After 3 seconds it throws its rider off, or becomes tame. A tame one waits where it was left, and never disappears. It goes where its rider looks, with the same keys as on foot.
- Commands: `ride` gets on and off, `get off`, `launch <vehicle>` puts one where the player points, and `pack up` takes one along when nobody is in it.
- `riding` is the name of what the player rides, or `None`. `ride speed` is in kilometers each hour, and `ride fuel` in seconds.
- In a shared game everyone can steer and ride along. The host's computer moves all vehicles.

### Ships that players build

```
[block helm]
when used = cast off

[helm helm]
object = ship
glue = frame
speed = 20
fuel = 60 coal

[ship balloon_bag]
lifts = 8

[ship propeller]
pushes = 40
```

The block of a `[helm]` makes one ship of what is joined to it. The `[object]` is what the ship is while it moves, with `starts = no` and `body = moving`. Its look is made from the blocks.

- What belongs to it: the helm, the blocks of `glue` and `[ship]` that are connected to it, and every block that someone put against one of those. What is below all of those is only what the ship stands on. The land itself never comes along.
- Chests and other stations come along with what is in them. Stations with `holds melted` stay, because fluids cannot be taken out.
- When all `lifts` together are as many as the blocks, it is an airship and flies like a balloon. With `wings` for what is missing and something that `pushes`, it is a plane. In water it needs only something that pushes, and is a boat. Otherwise it stays where it is, and `when too heavy` runs. `ship blocks`, `ship lift` and `ship wings` are the numbers of the last try.
- Its front is where the front of the helm looks. More that pushes makes it faster, and more blocks make it slower.
- Everyone who stands on it rides along. When the one who steers gets off, it turns to the nearest quarter and is blocks again. It goes up to 3 meters higher when there is no room, and keeps going when that is not enough.
- A saved game puts down a ship that was on its way where it was.

| `[helm]` | What it does | When left out |
| --- | --- | --- |
| `object`, `glue` | The object it becomes, and the block that joins others | Needed |
| `speed`, `gains`, `turns`, `climbs` | As in `[vehicle]`. `speed` is the most that any ship reaches | `30`, `4`, `45`, `4` |
| `most` | Blocks at most, up to 3000 | `600` |
| `fuel`, `when on` | As in `[vehicle]` | Nothing |
| `when too heavy` | Commands when it cannot leave | Nothing |

| `[ship]` | What it does |
| --- | --- |
| `lifts` | How many blocks it carries |
| `wings` | How many blocks it carries when the ship is fast |
| `pushes` | How strongly it pushes |

### Conveyors

```
[conveyor belt]
speed = 2
```

A `[conveyor]` is a block that carries who stands on it towards its front, `speed` meters each second. `needs signal = yes` makes it run only with a signal, for a block that is also a `[machine]` with `is = device`. `high` is where things lie on it, in meters from its bottom, `1` when left out.

- Conveyors one after the other are one belt. It takes things from the station or chest behind its start, and puts them into the one in front of its end. One that comes from the side puts its things onto the other.
- A chest gives everything, and a station that works gives only what it made. A station only takes what its recipes need, so other things wait on the belt.
- When there is no room at the end, the belt fills up and waits. Nothing gets lost. What lies on a conveyor that somebody takes away is for them.
- A guest sees no things on belts for now, only what is in the chests.
- `things on conveyors` is how many there are.

### Depots, funnels, presses and arms

```
[block depot]
when used = handle

[depot depot]
holds = 16

[block funnel]
when used = handle
faces builder = yes

[handler funnel]
is = funnel
moves = out
other way = funnel in

[station press]

[handler press]
is = press
head = 0.5, 0.2, 0.5

[block arm]
when used = handle

[handler arm]
is = arm
reaches = 4
```

A `[depot]` is a block where things lie still, up to `holds` of them (16 when left out). `high` is the same as for a conveyor. Conveyors put things down on it, and only funnels, arms and people take them away.

A `[handler]` works with what lies on conveyors and depots. The command `handle` opens the menu of a funnel, an arm or a depot, in the `when used` of its block.

| `is` | What it does |
|------|--------------|
| `funnel` | Moves things between the chest or station behind it and the conveyor or depot in front of it, below it, or below the place in front of it. Without one of those, `moves = out` goes right into a chest in front of it |
| `press` | A `[station]` with the same name that works on what comes by two blocks below it, with air between them. What it makes goes on along the belt. This is for deployers, saws and mixers too |
| `arm` | Takes things from some places that it reaches and puts them into others. Players say in its menu which ones |

| `[handler]` | What it does | When left out |
|-------------|--------------|---------------|
| `moves` | Of a funnel: `out` of the chest, or `in` to it | `out` |
| `other way` | The block of a funnel for the other way. Its menu changes one into the other | None |
| `seconds` | For each thing that a funnel puts out, or for each reach of an arm. For a press, how long a recipe takes that has no `seconds` itself | 0.4, 0.6 and 2 |
| `reaches` | Of an arm, in meters, up to 8 | 4 |
| `chooses` | `no` for a funnel or an arm that always moves everything | `yes` |
| `turns` | Only works while its `[turning]` turns, and as fast as that does | `no` |
| `stops with signal` | Stands still while its `[machine]` has a signal | `no` |
| `head` | The size of what goes down from a press to the thing below it | Nothing is shown |
| `head turns` | It stays down and turns around, such as a whisk | `no` |
| `color`, `second color` | Of the head, or of the two halves of an arm | Gray and brass |

- On a conveyor, a press takes one thing at a time, and what else a recipe needs comes from the chests that touch the press. On a depot, it takes as many as the recipe needs.
- A thing only stops below a press when that has everything else it needs. All other things go by.
- When more than one recipe fits, it does the one that needs the most different things. Players choose another one with "Go on by itself" in its menu, and then it does only that.
- With `power` or turning, a press works as fast as its station does. A recipe without `seconds` needs `seconds` in the `[handler]`, and everything for it has to lie below the press.
- Recipes one after the other, each with a thing that is not finished yet, make a whole line: `1 plate, 1 gear` gives a `half motor`, and the next deployer makes a `motor` of that.
- A guest sees no things on depots and no moving heads for now, and can use all of the menus.

### Another body for a while

A `[form]` in `game.txt` is another body for the player, such as that of a wolf. `become wolf` changes them, and `become myself` changes them back:

```
[form wolf]
model = forms/wolf
when starts = add 40 swiftness
when ends = add -40 swiftness

[form bat]
model = forms/bat
flies = 6
```

- The model needs the names of parts that the player's own model has, such as `head`, `torso` and `left arm`, so that it moves in the same way. It can have more, or fewer.
- With `flies`, players rise at that many meters a second while they hold the key for `jump`, and glide down slowly otherwise.
- `form` is what they are now, or `myself`, in a text or a condition, such as `when = form = wolf`. `form title` is its `title`.
- It is saved with the world, and players of a shared game see each other's. How large the player is for walls and doors stays the same.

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
| `chases when` | A condition, such as `trust < 0`. Values that the creature has itself count too, such as `life < 50` |

In 3D and the angled view of 2.5D they find their way around walls and up steps of one meter.

### Creatures that appear by themselves

`[spawns]` lets objects of a scene with a `[landscape]` appear around the player. Give those objects `starts = no`.

```
[spawns meadow]
pool = hare, hare, wolf
biomes = field, forest
every = 10
most = 6
```

| Setting | What it does | When left out |
| --- | --- | --- |
| `pool` | The objects. They take turns in a shuffled order, and one that is named twice comes twice as often | It is needed |
| `every`, `most` | About how many seconds between them, and how many there can be at once | `10` and `6` |
| `nearest`, `furthest` | Meters from the player to where they appear | `24` and `48` |
| `leaves` | They go away when the player is this far from them | Twice `furthest`, and at least `96` |
| `biomes`, `when` | Only there, and only when that is so, such as `temperature > 100` where the player is | Everywhere, always |
| `where` | `surface`, `caves`, or `water` for lakes and seas of any fluid | `surface` |

`spawn meadow` lets the next one appear right away.

### People who live in villages

With `[people]` in `game.txt`, villages and buildings have people of their own. Each has a name, an age, a face, a job, a personality and a home, and the same world always has the same ones. They appear when a player is near, and only what changed about them is saved.

```
[people]
objects = villager, child
live in = village, town 14
beds = bed
women = Ada, Maren
men = Tom, Bran
families = Reed, Oakes
never = hat: Crown; skin: Blue
usually = hat 0.7, beard 0.5
greets = Welcome to <village>! | I am <me>.

[job baker]
title = Baker
places = oven
most = 2
likes = grain, honey
wears = hat: Cap; shirt color: White
trade = crafting Baker
says = The bread is done.

[personality gloomy]
mood = -30
loses = 1.5

[way joke]
title = Tell a joke
chance = 0.55
hearts = 4
fails = 3
fits = gloomy -0.3, playful 0.3
good = Ha!
bad = I do not get it.
```

`objects` are NPCs with `starts = no`, the first for grown-ups and the second for children. To have the looks that players choose from, they need the model of the player. `when used = meet` opens the menu for talking. Things to say have a `|` between them, and can have `<me>`, `<family>`, `<player>`, `<village>` and `<job>` in them.

| `[people]` | What it does | Without it |
| --- | --- | --- |
| `live in` | The names of villages and buildings. A number after one is the least that live there | Needed |
| `beds` | The blocks that are beds. People live near one, and those who share a house share a family name | None |
| `for each bed`, `least`, `most` | How many there are | `0.7`, `4`, `16` |
| `never`, `women never`, `men never` | Looks they do not have. Without choices after the name, it is all but the first one | All looks |
| `women wear`, `men wear` | Looks that only grown-ups have, on top of their others, such as `figure: Small, Medium`. Each one keeps theirs. Children never have them, and nobody else changes, also in older worlds | None |
| `usually` | How many have the first choice of a look | As many as each other choice |
| `old` | Looks of those over 60 | |
| `later`, `later since version` | Looks, written as in `never`, that nobody has in land from before that `version` of the `[landscape]`. A name without choices is a whole new look. So everybody in older worlds stays as they were | None |
| `style from` | The hearts from which a player can change what somebody looks like, in the menu for talking | Never |
| `children`, `traits` | How many are children, and how many have a trait | `0.15`, `0.25` |
| `friends from`, `follow from` | The hearts of a friend, and of one who comes along or stays when asked | `40`, `15` |
| `reach` | Meters from a player at which they are there | `64` |
| `greets`, `agrees`, `refuses`, `thanks`, `declines` | What they say | Nothing |
| `knows` | Places they tell about, such as `crypt: an old crypt` | None |
| `gives`, `gives every` | Commands for a present from a friend, and the seconds between two | None, `900` |

`[job]`, `[personality]` and `[trait]` can have `title`, `share` (how frequent it is), `likes` and `dislikes` (items or groups), `says`, `wears`, `mood`, `pace`, and `wins` and `loses`, which change how many hearts a good or a bad talk counts. A `[job]` also has `places`, the blocks in the village that make it more likely, `most` in one village, and `trade` with `trade title`. A `[mood]` has `from`, the mood at which it begins, from -100 to 100.

`[race elf]` can have all of what those have in common, an `object` for its grown-ups, such as a smaller one, and `shown = no` for the one that need not be mentioned. When there is any, everybody has one: most houses of a village have the same, by `same race` of `[people]` (`0.7`), and children have that of a parent. With `villages = 0.1`, one of ten villages has only people of that race, in land from `since version` on, and `share = 0` keeps them out of all others. `nights = yes` lets them sleep by day and be up at night.

#### Races for players, and layers on top of them

A `[race]` with `players = yes` can be chosen by players too, on a page of its own in [the menu for looks](#what-the-player-looks-like). One with `layer = yes` goes on top of another race instead, such as vampire, so an elf and a dwarf can both be one. A `[blend]` says what is special about the two together.

```
[race elf]
players = yes
text = Light feet and a deep well of magic
wears = ears: Pointed; hair: Long, Braids
marks = ears
players wear = height: Tall
gives = 30 mana pool, 8 swiftness, -10 toughness
when chosen = learn wood step
when left = forget spell wood step

[race vampire]
layer = yes
players when = bitten >= 1
wears = skin: Pale; eyes: Red
marks = skin, eyes
gives = 15 shadow resist

[blend elf vampire]
title = Night elf
gives = 20 mana pool
says = I had forever before. Now I have forever, and no mornings.
```

| `[race]` | What it does | Without it |
| --- | --- | --- |
| `players` | Players can choose it. The first one in the files is what they are without choosing | `no` |
| `gives` | Numbers and values that a player has more or less of, for as long as it lasts | Nothing |
| `marks` | Each look of `wears` that makes them who they are. A layer does not change it, and players get the first choice | None |
| `players wear` | More looks that players begin with. They can change these, and the marks as well | None |
| `when chosen`, `when left` | Commands for the player | Nothing |
| `layer`, `layer since version` | It goes on top of another race. Villages of such a race, see `villages`, also have a race below it, in land from that version on | `no`, `0` |
| `players when` | A condition for a layer. A player has it for as long as this is so | Players never have it |
| `creatures` | Values that a creature with this race has more or less of, such as `20 life` | None |

`since version` also keeps a race with a `share` out of older land. A `[blend]` can have `title`, `text`, `gives`, `wears`, `says`, `likes`, `dislikes`, `pace` and `mood`. An `[object]` with `races = yes` gets a race as well, as often as villagers do, with its marks over the `looks` of that object. So there are also undead dwarves.

`choose race elf` is a command, `{race}` is the name of the race, `{race title}` is what people call it, such as `Night elf`, and `{layer vampire}` is `yes` or `no`.

`[age 60]` is for everybody from that age on, until the next one. Its `wears` go over the looks that they were born with, and it can have `pace`, `says` and `holds main hand`. With `stops working = 0.5` and `works as = retired`, half of them get that `[job]` instead of their own.

A `[way]` of talking has a `chance`, the `hearts` it brings or takes when it `fails`, how much it changes the `mood`, the hearts it `needs`, and `fits` for those who like it more or less. With `tells of places = yes` they tell about a place nearby. Talking again and again bores them, and the same gift counts less each time.

`{person}`, `{job}`, `{personality}` and `{hearts}` can be used in commands of the object that is used. When players share a world, each has hearts of their own.

#### Buildings, ranks and laws

With `[towns]` in `game.txt`, a village has buildings, a treasury, laws, and ranks for players. The command `blueprint` shows them, such as for an item or a notice board. A player who stands in a new room can add it there.

```
[towns]
doors = door, open door
beds = bed
groups = seats: chair/bench
treasury for = mayor
treasury gives = add <coins> coins

[housing inn]
title = Inn
needs = 4 bed, 2 seats, 1 oven
mood = 5
coins = 6

[rank peasant]

[rank mayor]
hearts = 200
needs = inn

[law taxes]
rank = mayor
choice 1 = None: mood 3
choice 2 = High: coins 4, mood -7
usual = 1
```

| `[towns]` | What it does | Without it |
| --- | --- | --- |
| `doors` | Blocks that close a room, also while they are open | None |
| `beds` | One block of each bed. Newcomers come for the free beds of houses that players added | None |
| `groups` | Names for one of several blocks, to use in `needs` | None |
| `reach` | Blocks from the middle of the village that still belong to it | `90` |
| `treasury for`, `treasury needs` | The rank from which players can empty the treasury, and the building that it needs | Everybody, none |
| `treasury gives` | Commands for that, with `<coins>` in them | The treasury cannot be emptied |
| `outlaw`, `outlaw below` | The title of somebody whom the village dislikes, and the hearts of everybody together that are too few | None, `0` |
| `day length` | Seconds of a day, for games without `[day]` | `1200` |

A room has walls, a floor, a roof and doors, and no more than 3000 free places. It is the first `[housing]` in the files that has all it `needs` in it, so write those that need much before the others. When something is dug up later, it can stop being one. `mood` and `coins` are for each day, and `most` is how many of them count for that.

A `[rank]` can ask for `hearts` of everybody together, `people`, `buildings`, `needs` (kinds of buildings) and `when` (a condition). `when reached` has commands. The first one is where everybody begins. A `[law]` has choices with `coins` from each grown-up, `mood`, and `newcomers`, where 2 is twice as many. `rank` is who decides about it.

`{village}`, `{rank}`, `{village treasury}` and `{village has inn}` (how many) can be used in texts and conditions.

#### Guards, travelers and hiring

A `[job]` can fight. Somebody with that job goes after the nearest creature that `chases` players, and after a player who hurts one of the village.

```
[people]
punishes = add -10 health
hurt = Ouch! | Guards!

[job guard]
holds main hand = iron sword
holds off hand = iron shield
fights = add -9 life to this
fights every = 1.2
sees = 20
up at night = yes

[job mercenary]
share = 0
fights = add -20 life to this
hire title = Hire for 90 coins
hire needs = coins >= 90
hire pays = add -90 coins

[towns]
visitors = mercenary
visitors need = inn
```

| `[job]` | What it does | Without it |
| --- | --- | --- |
| `fights` | Commands for the creature that they hit | They do not fight |
| `fights every`, `fights reach`, `sees` | Seconds between two hits, and how many meters they hit and see | `1.2`, `2.4`, `16` |
| `holds main hand`, `holds off hand` | The `[held]` that they carry | Nothing |
| `up at night` | They do not go to bed | `no` |
| `fights ray` | A `[school]`, for a ray that shows from them to whoever they hit, such as for a wizard with a large `fights reach` | none |
| `races`, `not for` | Of these a village only gives the `[job]` to the ones in `races`, and never to those in `not for` | everybody |
| `least` | The first grown-ups of a village get this job until there are so many of them | `0` |
| `since version`, `least since version` | The `[landscape]` version from which on there is this job, or the `least` of it, so that villages of older worlds stay as they are | `0` |
| `hire title`, `hire needs`, `hire pays`, `hire lasts` | A line in the menu, a condition, commands, and seconds. Whoever is hired comes along, also without being a friend. In `[people]`, these are for every job that has no `hire pays` | Nobody can be hired, `1200` seconds |

| `[people]` | What it does | Without it |
| --- | --- | --- |
| `offense` | Hearts that it costs to hurt one of them. Others who see it lose a third of that | `12` |
| `angry for` | Seconds that those who fight come after that player | `30` |
| `punishes` | Commands for the player whom they reach | Nothing happens |
| `hurt` | What somebody says who was hurt | Nothing |

Write `when hit = offend` for the objects of `[people]`, so that hurting them counts.

`visitors` of `[towns]` are jobs of travelers, who sleep in a building of the kind `visitors need`. `visitor chance` is how likely a new one is each day, and `visitor stays` for how many days. A job with `share = 0` is only for travelers. `{outlaw}` is `yes` where the village has made the player an outlaw, such as for `when = outlaw = yes` of `[spawns]`.

#### Families

With `[families]` in `game.txt`, players can marry grown-up villagers, and have or adopt children who grow up. Villagers marry each other and have children too, and those who always lived in the same house are a family from the start. `family` shows it all, `call family` lets the partner and the children of the player come, and `adopt` brings a child who lives where the player stands.

```
[families]
courts with = flowers
promises with = ring
weds with = wedding band
weds says = I do!
parts with = divorce papers
pairs with = ring of a matchmaker
years each day = 2
inherits = skin, eyes

[chore farming]
title = Work on the field
every = 120
from = 6
gives = give 3 wheat | give 1 egg
```

| `[families]` | What it does | Without it |
| --- | --- | --- |
| `courts with`, `promises with`, `weds with` | Items that are given one after the other | That step is not there |
| `courts needs`, `promises needs`, `weds needs` | Hearts for each step | `10`, `50`, `100` |
| `courts says`, `promises says`, `weds says`, `too soon`, `taken`, `parted`, `paired`, `expecting`, `partner says`, `child says` | What they say, with <code>&#124;</code> between more than one | Nothing |
| `parts with`, `pairs with` | Items that end a marriage, and that bring together the two villagers who get it one after the other | None |
| `when married` | Commands for the player | None |
| `weddings`, `births`, `twins` | The chance of a wedding in each village and of a child for each couple, every day, and that a birth is of two | `0.1`, `0.05`, `0.05` |
| `years each day`, `most children`, `child hearts` | How fast children get older, how many a couple can have, and how much they like their parents at first | `2`, `5`, `50` |
| `grown years each day` | The same as `years each day`, for those who are grown up | As fast |
| `inherits` | Each `[look]` that comes from one of the parents | None |

A `[chore]` is work that a child of the player can do. Each `every` seconds it finds one of `gives`, up to 8 until the player asks for them.

Only people of 18 and older can marry, and nobody can marry somebody of their family, or, for players, somebody who was born or adopted in the game. `objects` of `[people]` can have a third object for those under 3.

A `[way]` of talking can have `only grown ups = yes` or `only children = yes`, and `when` with a condition. `{bond}` is `none`, `courting`, `promised`, `married` or `family`, `{partner}` is `yes` for the one whom the player courts or married, and `{married}` is `yes` for a player who is. The choices of a `[law]` can have `weddings` and `births`, where 2 is twice as many.

#### Birthdays

With `[birthdays]` in `game.txt`, the people of villages get a year older on their birthday, and one can wish them well on that day.

```
[birthdays]
year = 10
says = It is my birthday today!
thanks = You remembered!
when wished = give 1 cookie
```

| `[birthdays]` | What it does | Without it |
| --- | --- | --- |
| `year` | How many days a year has. Everybody has one birthday in it | `10` |
| `children grow` | The years that children get older each day, until they are 18. Those who were born in the game follow `[families]` | `1` |
| `oldest` | Nobody gets older than this | `95` |
| `hearts`, `mood` | What it changes when somebody wishes them well | `8`, `25` |
| `gift hearts` | More hearts for the first present on that day | `15` |
| `says`, `thanks` | What they say on that day, and as an answer | Nothing, needed |
| `anniversary says` | What somebody who is married to the player says each year on the day of the wedding. A present is worth more then as well | Nothing |
| `when wished` | Commands for the player | None |

`{birthdays}` is the names of those in this village whose birthday it is, or `none`, and `{birthday}` is `yes` for the one that is talked to.

#### Graves and sickness

With `[graves]` in `game.txt`, grown-up villagers can die for good. Give their object `values = 40 life`, and put `perish` first in `when least` of that value, before `disappear`. The village and the family of the dead are sad, and a stone stands where it happened. Children cannot be hurt or get sick.

```
[value life]
start = 10
least = 0
when least = perish; disappear

[block gravestone]
when used = read grave

[graves]
block = gravestone
monsters do = add -5 life to this
mourns says = I miss <dead>.
revives with = staff of life
revives sick with = scythe

[sickness]
from = ghoul
chance = 0.3
lasts = 1800
turns into = turned villager
cured by = golden apple
turned needs = potion of weakness, golden apple
looks = skin: Green
```

| `[graves]` | What it does | Without it |
| --- | --- | --- |
| `block` | The stone. With `when used = read grave` it shows who rests there | No stone |
| `life` | The value that they lose | `life` |
| `monsters do` | Commands for a villager whom a monster hurts, who is `this` | Monsters leave them alone |
| `monsters` | Which objects do that | Every NPC with `chases` |
| `monsters every`, `monsters reach` | Seconds between two hits, and how close | `1.5`, `2` |
| `flees` | How close a monster is when those who do not fight run away | `9` |
| `heals` | Life that comes back each second | `0` |
| `grief`, `village grief`, `mourns for`, `mourns says` | How much the mood of the family and of the others gets worse, for how many seconds the family talks about it, and what they say | `45`, `8`, `1800`, nothing |
| `revives with`, `revives sick with` | Items that bring somebody back at their grave. One is used up | None |

| `[sickness]` | What it does | Without it |
| --- | --- | --- |
| `from`, `chance` | Which monsters can make a villager sick, and how likely that is with each hit | None, `0.15` |
| `lasts` | Seconds until the sick turn | `1800` |
| `turns into` | The object that they are then. With `when used = heal turned` they can be saved | They die |
| `cured by` | Gifts that heal the sick | None |
| `turned needs` | Items that `heal turned` takes, one of each | They cannot be saved |
| `looks`, `says`, `cured says` | How they look, and what they say | As usual |

`infect` makes the villager who is used sick, and `{sick}` is `yes` or `no`.

#### Errands

People of villages can ask the player for things. They need `[people]`, and this:

```
[errands]
share = 0.3
every = 1440

[errand iron]
title = Iron for the smith
jobs = smith
brings = 10 iron | 8 copper
gives hearts = 6
when done = add 60 coins
asks = The forge is hot, and empty. Could you bring me <count> <what>?
waits = A cold forge is a sad thing.
thanks = That will ring nicely.

[errand wolves]
hunts = 4 wolf
asks = Too many teeth around here. Hunt <count> of them?

[errand map]
visits = ruin | tower
called = a ruin | an old tower
asks = They say there is <what>, <where>. Does it still stand?

[errand goat]
finds = goat
asks = My goat ran off, <where>.

[errand letter]
message = letter
asks = Would you take this to <to>?
```

| `[errands]` | What it is | If left out |
| --- | --- | --- |
| `share` | How many of the grown-ups would like something, from 0 to 1 | 0.3 |
| `every` | Seconds until somebody can have another wish | 1200 |
| `most` | How much a player can promise at once | 5 |
| `title` | The line in the menu for talking | Can I help you? |

| `[errand]` | What it is |
| --- | --- |
| `brings` | Items. They are taken when the player hands them over. With a `\|` between several, one of them is picked |
| `hunts` | Objects to beat. For this, their value needs `count beaten` in its `when least` |
| `visits` | A structure, building, dungeon or village to go to, up to `furthest` (1500) blocks away |
| `finds` | An object that is somewhere between `nearest` (60) and `furthest` (160) blocks away, and is found by going there |
| `message` | Any word. The message goes to somebody else who lives there or in another village that is known |
| `called` | What the player reads for each of these, when that is not their title |
| `jobs`, `needs hearts`, `share` | Who asks for it, how many hearts it takes, and how often it is picked compared with others |
| `gives hearts`, `cheers village`, `when done` | What the player gets, how much better everybody in the village feels, and commands |
| `asks`, `waits`, `thanks` | What they say, with a `\|` between several. They can have `<count>`, `<what>`, `<where>` and `<to>` |

Each errand has one of the first five. `errands` is a command that shows what the player promised, and `{errand}` in a text shows one of them with the way to it. Every player of a shared game has their own.

#### Builders

With `[builders]` in `game.txt`, whole buildings can be put up block by block, by whoever owns the plan.

```
[builders]
speed = 10
marker = flag

[plan cottage]
title = Cottage
building = small_house
takes = 2 log, deed

[item deed]
used up = no
when used = raise cottage
```

`raise <plan>` shows where the building would be, in front of the player and with its door on their side, and asks. It is only built where nothing is in the way: neither what players made, nor what the world has. Whatever grows there goes first, and then it goes up from the ground. When somebody stands where a block has to be, the builders wait. A village notices a new building when it is done.

| Section | Setting | What it does | Without it |
| --- | --- | --- | --- |
| `[builders]` | `speed` | Blocks each second | `8` |
| | `marker` | An object that shows the corners while the player is asked | None |
| | `when builds`, `every` | Commands at the block that was just set, and the seconds between two | None, `0.7` |
| `[plan]` | `building` | A `[building]`, or a file in `structures` | The name of the plan |
| | `takes` | Items | Nothing |
| | `when done` | Commands | None |

`{building site}` shows how far the nearest one is. A `[building]` looks the same each time at the same place, and can be as big as `smallest` and `biggest` say. For one size, give both the same number.

### Work and goods in villages

With `[labor]` in `game.txt`, the people of villages really do their jobs. They plant and harvest fields, hunt animals, fish, gather, make goods out of others and trade with other places. What they get goes into the store of their village, they eat from it, and shops can sell what is there. This needs `[people]`.

```
[labor]
meals = bread, food
day length = 1200

[goods bread]
start = 6
most = 24
worth = 3

[task field]
title = Working on the field
work = grow
jobs = farmer
crops = wheat seedling: 3 wheat, carrot seedling: 3 carrot
holds = hoe

[task hunt]
work = hunt
jobs = hunter
hunts = hare: 1 meat, deer: 3 meat & 1 hide
holds = bow

[task fish]
work = fish
jobs = fisher
pond = water 8

[task wood]
work = gather
jobs = carpenter
at = log
gives = 2 log | 3 log

[task bake]
work = make
jobs = baker
at = oven
takes = 2 wheat
gives = 1 bread

[recipe buy bread]
title = Buy 1 bread for 5
makes = 1 bread
when = coins >= 5 and village store bread >= 1
when made = add -5 coins; village sells 1 bread
```

| Section | Setting | What it does | Without it |
| --- | --- | --- | --- |
| `[labor]` | `keeps` | The most of each item that a village keeps | `40` |
| | `reach` | How many blocks from the middle of a village they go | `60` |
| | `rests` | Seconds between two tasks | `15` |
| | `day length` | Seconds that `arrives` and the work of villages far away count as a day | `1200` |
| | `meals`, `eats every` | Items and groups that they eat, and the seconds between two meals | Nothing, `600` |
| | `fed`, `hungry` | How much a meal helps the mood, and how much it hurts when there is none | `1`, `4` |
| | `eats title`, `brings title` | What they are said to do then | `Eating`, `Bringing goods home` |
| `[goods]` | `start`, `most` | How many of this item a village has at first, and at most | `0`, `keeps` |
| | `arrives` | How many come with carts each day | `0` |
| | `worth` | Coins for the treasury for each one that is sold | `0` |
| `[task]` | `title` | What the person is said to do | The name |
| | `work` | `grow`, `hunt`, `fish`, `gather`, `make` or `trade` | It has to be there |
| | `jobs` | Who does it | It has to be there |
| | `others help` | `yes` lets others do it in a village where nobody has one of these jobs. Their own work comes first | `no` |
| | `share` | How often, compared with their other tasks | `1` |
| | `seconds`, `times` | How long it takes at one place, and at how many | |
| | `holds`, `swings` | A `[held]` thing in the hand, and whether they swing it | Nothing, `yes` except for `fish` and `trade` |
| | `when works`, `when done` | Commands, every 1.6 seconds and at the end. For `hunt`, `when works` is done at the animal with each hit | None |
| | `crops`, `field` | For `grow`: seedlings of a `[growing]` with what the ripe plant gives, and how wide a field is | , `4` |
| | `hunts`, `hits`, `reach`, `sees` | For `hunt`: animals with what they give, how many hits they need, from how far, and how far they are seen | |
| | `rod level` | For `fish`: which catches the rod is good enough for | `0` |
| | `pond` | For `fish`: the fluid block of a pond that a village without water digs | They only fish where there is water |
| | `at` | Blocks to `gather` from, or furniture to `make` something at | Somewhere outside, or at home |
| | `takes` | Items or groups that are used up | Nothing |
| | `gives` | What comes of it. One of the parts between `|` each time | |

Items that are scarce are made first. Fields and ponds are only made on ground that nobody has touched, and trees and rocks stay as they are. When players come back to a village after some time, its people have worked in the meantime.

`village store` shows what the village has and who is at work. `village sells <number> <item>` takes something out for a shop, and `village gets <number> <item>` puts something in. `{village store <item>}` is how many there are, and `{doing}` is what the person that somebody talks with is doing.

### Rites and bosses

A `[rite]` is something that players do at a block, when certain other blocks are around it. A `[boss]` is a creature with moves of its own, on top of its usual attack. The moves come in a shuffled order, and none comes again before all the others did.

```
[block dark altar]
when used = rite reaper

[rite reaper]
needs = 9 obsidian, 3 brazier
when = night = yes
when not = He only comes at night
does = make reaper here

[boss reaper]
object = reaper
title = Grim Reaper
moves = blink | make shade here | take off main hand
every = 5
rages below = 0.45
rage moves = add 18 life to this
rage every = 3

[bar boss]
value = boss life
most = 100
place = top
shown when = boss != none
```

| `[rite]` | What it does | Without it |
| --- | --- | --- |
| `needs`, `reach` | Blocks, and how far away they can be. Players are told what is missing | None, `5` |
| `when`, `when not` | A condition, and what is said when it is not so | Always |
| `does` | Commands. `here` is above the block | It has to be there |
| `takes` | Whether the block of the rite is gone after that | `yes` |

| `[boss]` | What it does | Without it |
| --- | --- | --- |
| `object`, `title` | Which creature it is, and its name on the screen | The name of the section |
| `moves`, `every` | Commands with <code>&#124;</code> between them, and the seconds between two | It has to be there, `6` |
| `rages below` | The part of its life at which it gets angry | `0`, never |
| `shown when` | A condition for the creature, such as `lair awake = yes`. Until then nobody sees its name and life, and it has no moves | Always |
| `when raging`, `rage moves`, `rage every` | Commands when that begins, more moves, and the seconds between two then | None, none, half of `every` |

`blink` puts the creature somewhere else close to the player. `{boss}` is the title of the nearest one, or `none`, and `{boss life}` is its life in percent.

### Dragons and others who sleep in a lair

A `[lair]` puts a large creature into structures of the world. It sleeps there until somebody comes close or hits it, fights on foot, in the air and with its breath, and goes back to sleep when nobody is left:

```
[lair ice dragon]
object = ice dragon
in = ice cave
breath = add -15 health; afflict numb to player for 3
breath effect = ice breath
flies like = dragon flies
```

The creature is an `[object]` with `controls = npc` and `starts = no`. Its `attack` is used on foot, and also when it dives, with the `attack reach` that it has. With `chases when = lair awake = yes` it stays asleep until it is woken.

| Setting | What it does | Without it |
| --- | --- | --- |
| `object` | Which creature | The name of the section |
| `in` | Structures from `[structures]`, each with one of them | Needed |
| `sleeps at` | Blocks from the middle of the lowest layer of the structure: to the side, up, and to the back | `0, 1, 0` |
| `wakes` | How close somebody has to come, in meters | `14` |
| `guards` | How far from its place it still goes after somebody | `55` |
| `there` | How close to a player it has to be to be there at all | `80` |
| `returns after` | Seconds until there is another one, after it was slain. `0` for never | `3600` |
| `flies`, `fly speed` | How many meters above the others it flies, and how many times as fast as it walks. With `flies = 0` it stays on foot | `9`, `2` |
| `on foot`, `in the air` | Seconds that it fights in each way, a bit more or less each time | `9`, `14` |
| `breath`, `breath every`, `breath reach` | Commands for a player who is hit, the seconds between two, and how far it goes. It goes where the player was when it started, so moving away helps, and it does not go through walls | None, `3`, `24` |
| `breath effect`, `breath ends` | An `[effect]` along its way, and commands at the place where it ends | None |
| `breath hurts` | How much life it takes from other creatures | `0` |
| `when it wakes`, `when slain` | Commands | None |
| `sleeps like`, `stands like`, `walks like`, `flies like` | Clips from the `animations` folder of the game | The usual ones |

`{lair awake}` is `yes` for a creature that is not asleep. Saved games keep which lairs are empty, and for how long.

### Fighting

These are settings of an `[object]`:

| Setting | What it does |
| --- | --- |
| `attack` | Commands for when the player is near, such as `add -5 health` |
| `every second` | Commands that it does by itself each second. `this` is the creature, so `if night = no and outside = yes: add -8 life to this` lets it burn in the sun |
| `attack reach`, `attack every` | How near, in meters, and the seconds between attacks. `1.5` and `1` when left out. From more than 3 meters away it does not go through walls |
| `when hit` | Commands for when a player clicks on it from nearby, such as `add -damage life to this`. The key is the one for digging |
| `values` | What its own values start with, such as `values = 30 life, 2 armor` |
| `drops` | Items the player gets from the command `loot`, such as `drops = 2 hide, meat` |

```
[value life]
start = 10
least = 0
when least = loot; disappear
```

### Creatures that each look different

A creature with the model of the player can have `looks` from the [looks](#what-the-player-looks-like) that players choose from. Each one gets its own, the same on all computers:

```
[object zombie]
model = hero
controls = npc
starts = no
looks = skin: Green, Grey; hair; shirt: Torn
```

There is a `;` between the looks. One without choices after its name can be any of them, and one that is not there is the usual one. Those who turned with `[sickness]` look like they did before, with the `looks` of the sickness.

Larger villages can have a totem in their middle, which another side can take. `[village]` has `later middle` and `later since version`: a drawing that is in its middle, instead of `middle`, in land from that `[landscape]` version on, so that villages of older worlds stay as they are. A player can also build a totem in the middle of a village that has none:

```
[raids]
villages = town
totem = totem
players = villagers
chance = 0.1
when coming = say {raiders} are coming to {raid village}
when saved = say {raid village} is saved; add 50 coins

[raid vampires]
totem = red totem
creatures = vampire, vampire, bat
leader = old vampire
comes = 1
```

A totem belongs to the `[faction]` of those who live there. It is taken by another one, whose creatures stand near it when nobody of the village who fights is there, and no player who helps them. Then the raid begins: more of them come in waves. When all of them are beaten the village is saved. When the time is over they keep it, and some of them stay. A player takes it back with the command `claim totem`, such as in `when used` of the block, and stays there for a while. Those who lose it then come to get it back. Players can take the totem of any other side in this way.

| `[raids]` | What it does | Without it |
| --- | --- | --- |
| `villages` | The kinds that can have a totem | All |
| `totem` | The block. A `[raid]` can have another one, which shows whose it is | Needed |
| `players` | The `[faction]` that players count as | They can not take one |
| `reach`, `takes`, `fewest` | How many blocks around it count, how many seconds it takes, and how many creatures have to be there | `8`, `25`, `1` |
| `chance`, `hour` | How likely some come each night by themselves while a player is near, and when | `0`, `21` |
| `comes from` | Blocks from the totem where they appear | `34` |
| `many`, `more`, `waves`, `every` | How many come each time, how many more for each further player, how many times, and the most seconds in between | `4`, `1`, `3`, `50` |
| `lasts` | Seconds until the raid is over, or until they give up on the way there | `420` |
| `keeps`, `keeps every` | How many stay in a village that they have, and seconds until new ones come | `3`, `600` |
| `hearts`, `cheer` | How much more those who live there like the players who saved them, and how much happier they are | `0` |
| `when coming`, `when taken`, `when wave`, `when driven off`, `when saved`, `when claimed`, `when lost` | Commands for each player who is near | Nothing |

`[raid <faction>]` has `creatures`, which take turns, a `leader` for the last wave, `totem`, and `comes`: how often it is them who come by themselves, compared with the others, or `0` for never. The command `raid vampires` lets them come to the nearest village now. Texts and conditions can have `raiders`, `raid village`, `raid wave`, `raid waves`, `raid left`, `totem holder`, `totem taker` and `totem taken`, which goes from 0 to 100.

Bands roam the land, for hire, after a creature, or after the coins of a player:

```
[band mercenaries]
title = Mercenaries
members = swordsman, archer
many = 3
every = 240
hunts = bear, wolf
says = Good roads to you
says hunting = Somebody pays us for the {band target}. Help us, and you get a part
when done = add 20 coins
hire title = Hire them for 60 coins
hire needs = coins >= 60
hire pays = add -60 coins

[band robbers]
members = robber
demand says = Your coins, or your life
demand title = Give them 25 coins
demand needs = coins >= 25
demand pays = add -25 coins

[object robber]
model = hero
controls = npc
starts = no
chases = 20
chases when = band hostile = yes
attack = if band hostile = yes: add -5 health
when used = talk to band
when hit = anger band
```

| `[band]` | What it does | Without it |
| --- | --- | --- |
| `members` | Objects, which take turns | Needed |
| `fewest`, `many` | How many they are | `1`, `3` |
| `every`, `most`, `when` | Seconds until the next one comes, how many there are at once, and a condition. With `most = 0` they only come with the command `band robbers` | `200`, `1`, always |
| `nearest`, `furthest`, `leaves` | Blocks from a player where they appear, and at which they are gone | `28`, `45`, `110` |
| `hunts`, `hunts chance` | Creatures that they are paid for. One that is near, or else one more of them, and how likely that is | They only roam, `1` |
| `says`, `says hunting` | What they say, with a \| in between | Nothing |
| `when done` | Commands for each player who is near when that creature is dead | Nothing |
| `hire title`, `hire needs`, `hire pays`, `hire lasts` | Whoever hires them has them along, and they fight what comes after that player. The last one is in seconds | They can not be hired, `1200` |
| `demand says`, `demand title`, `demand needs`, `demand pays` | They come to a player and want this. Whoever does not pay, runs away or waits too long has to fight | They want nothing |
| `hits`, `hits every`, `reach` | How hard they hit creatures, how often, and from how far | `5`, `1.2`, `1.4` |

`band hostile` is `yes` for one whose band fights the player, `band target` is the title of who they are after, and `band followers` is how many the player has hired. In a game with `[faction]`s they also fight as those say.

What somebody wears can show on them, for players, for creatures, and for villagers with a `[job]`. A `[worn]` with the name of an item says how:

```
[worn iron helmet]
model = worn/helmet
instead of = hat, hair

[worn gold helmet]
model = worn/helmet
colors = #A0A4AC is #E8B830
instead of = hat, hair
```

The model has parts with the names of those of the body, for the others to be attached to, as with the looks. `colors` makes the same thing out of something else, and `instead of` names each `[look]` that does not show then.

`equips` of an `[object]` or a `[job]` has places and what can be there, and each one gets one of them. `nothing` can be there more than once, which makes it more likely:

```
[object bandit]
model = hero
controls = npc
equips = head: iron helmet, gold helmet, nothing; body: iron armor; main hand: iron sword, iron axe
```

`main hand` and `off hand` take a `[held]`, and only creatures can have those here: a job has `holds main hand`. The command `loot worn 0.1` gives the player each of these things with a chance of one in ten, such as in `when least` of the value for life.

### Factions

With a `[faction]` or more, creatures and people take sides. Each goes after the nearest enemy that it sees, unless a player whom it hunts is nearer:

```
[factions]
life = life
when hit = effect blood
when beaten = effect puff; disappear
angry for = 90

[faction undead]
title = The undead
members = ghoul, skeleton
attacks = villagers, wolves
hits = 9

[faction villagers]
people = yes
attacks = undead

[faction traders]
members = trader
```

| Section | Settings | Without it |
| --- | --- | --- |
| `[factions]` | `life`, the value that goes down. `when hit` and `when beaten`, commands for the one who was hit. Nobody gets what `when least` of that value gives, because no player did it | `life`, nothing, `disappear` |
| | `angry for`, how many seconds a faction remembers who hurt it | 60 |
| | `hits people = no` leaves the wounds of people in villages to [graves](#graves-and-sickness), which has its own list of monsters | `yes` |
| `[faction]` | `members`, names of objects, and `attacks`, other factions | None |
| | `people = yes` for those who live in villages. Only those with a `[job]` that `fights` do so, against the enemies of this faction | `no` |
| | `races = vampire` for those of a `[race]`, who then do not belong to the one with `people = yes` | None |
| | `hits`, `every`, `reach` and `sees`: life, seconds, and meters | 5, 1, 1.2, 16 |
| `[object]` | `faction hits`, `faction every`, `faction reach`, for one kind of member | Those of its faction |

A faction that attacks nobody is neutral. When one of its members is hurt, all of them fight back against that side for a while. For players, use `when hit = provoke`, with `chases when = provoked = yes` and an `attack` that begins with `if provoked = yes:`. `{faction}` is the title of the faction of `this`.

### What the mouse points at

With `[names]` in `game.txt`, a creature's name appears above it while the mouse points at it. What can be used has the key above it too, such as `[X] Chest`:

```
[names]
reach = 40
keys = yes
```

`title = Old hermit` in an `[object]` is the name to show. The `[item]` of a block gives a block its name. `reach` is how many meters away it still works, and `keys = no` shows only names.

The key for `use` takes what the mouse points at, or else what is nearest. The right mouse button uses what it points at too, such as a chest, a door or a workbench. Hold the key for `sprint` to build against it instead.

### Trees that come down

A `[block]` with `tree = trunk` or `tree = leaves` is a part of a tree. When a player cuts a trunk so that nothing holds up the part above it any more, that part comes down in about a second, with its leaves, and the player gets everything as if they had dug it. Leaves that another trunk holds stay. A trunk stands for as long as one piece of it is on the ground, so a thick one needs all of its lowest blocks cut. What players build themselves never comes down.

```
[block log]
item = log
tree = trunk

[block leaves]
tree = leaves
```

With `grown = round`, trees that a `[plant]` puts in the land or that grow from a sapling have round trunks of that block, in 3D. Those next to each other join: one above another is a column, two by two are one thick trunk, and one to the side is a branch. What players build with the same item, and the logs of buildings, stay square. The round one is a block of its own, named `log_grown` here, which gives the same item. A `[block]` with `round = yes` is always round, which also suits pipes and columns.

### Hands, clothes and jewelry

A `[slot]` is a place for something that a player holds or wears. `[gear]` says which items go there, and what they do for as long as they are worn:

```
[slot main hand]
title = Main hand
attack = left
empty = Bare hand

[slot off hand]
attack = right

[slot ring]
places = 2

[gear iron_sword]
slot = main hand, off hand
hits for = 14
runes = 2

[gear lucky_ring]
slot = ring
gives = 3 armor, -5 health
```

- `gives` is a list of values and what is added to them. It goes away again with the item, and also when the item is sold or used up.
- `hits for` is the damage of an attack with that hand. Without it, the hand hits as hard as the `start` of the damage value.
- `quicker = 20` makes the attacks 20% quicker, and a number below 0 slower. `reaches = 0.5` reaches half a meter further while fighting.
- `when swung` holds commands for each attack, such as the spell of a staff.
- `equipment` opens a menu with every slot. `equip iron_sword` puts one thing on, or takes it off again, which suits the `when used` of an item. `take off main hand` empties one place.

**Fighting or building.** With a `[fighting]` section, the mouse buttons can do two things. The command `fight` changes over. While fighting, left and right click attack with the hand that has that `attack`, and nothing is dug or built:

```
[fighting]
damage = damage
wait = 0.35
when fighting = say Fighting
when building = say Building

[ability fight]
key = g
do = fight
```

`damage` is the value that your `when hit` commands use. `wait` is the time between two attacks with the same hand. Texts can show `{worn main hand}`, `{damage of off hand}` and `{fighting}`, which is yes or no.

#### Movements of attacks

Whoever attacks moves by themself, also while walking, and other players see it: a weapon swings, an empty hand punches, a spell swipes, one that touches punches, both hands clap for a spell that needs or empowers both, and what has no arms bites. Spells from a grimoire leave the hands still. In first person one sees the own hand. Other [animations](making-a-game.md#animations) can take their place, or `none`:

```
[gestures]
weapon = swing
empty hand = punch
spell = swipe
touch = punch
both hands = clap
no arms = bite

[gear hammer]
slot = main hand
animation = slam

[object golem]
attack animation = slam
```

**Runes to carve.** Players learn a rune first, with `learn rune sharpness`, and can then carve it into gear from the equipment menu:

```
[carving sharpness]
title = Sharpness
slot = main hand, off hand
hits for = 2
levels = 5
needs = 1 fire_stone, 2 dust
station = enchanting_table

[item stone_of_sharpness]
when used = learn rune sharpness
```

Each level gives `hits for` and `gives` once more, and costs `needs` again. `runes` in a `[gear]` is how many different ones it has room for. `known = yes` is for a rune that everybody knows from the start. Runes belong to the item, so all swords of one kind share them, and they are gone when the player has none left.

**Senses and sneaking.** With `[senses]`, creatures only come for players whom they notice. Without it they know about everybody within their `chases`:

```
[senses]
usual = sight 1, hearing 0.7
seen = 100-stealth/4
noise = 100-stealth/4+armor
scent = 100
life = life
when unnoticed = train 7 stealth

[ability sneak]
key = control
do = sneak

[object bat]
controls = npc
chases = 12
senses = hearing 18
```

- **Sight** needs nothing in between, and only goes to the front. It is shorter in the dark, away from lamps, and for those who sneak. **Hearing** goes through walls, but not as far. Who stands still makes no noise, and who runs, digs or fights makes more. **Smell** goes through walls too, does not care about sneaking, and is weaker in bad weather.
- `senses` of an `[object]` are in meters, for somebody who walks in the light. What is left out, it does not have. `usual` is for all the others, as a part of their `chases`. `sight angle` and `sees in the dark = yes` are for an object as well.
- `seen`, `noise` and `scent` are sums in percent, for skills, potions and what somebody wears.
- `life` is a value. Whoever loses some of it knows where the nearest player is.
- `when unnoticed` happens every few seconds (`every`) while somebody sneaks past a creature, and `when noticed` when one notices them.
- `dark`, `sneak pace`, `sneak seen` and `sneak noise` are parts from 0 to 1. `notices after` and `forgets after` are seconds. `rain` is what bad weather leaves of smell.

A creature goes to where it noticed somebody last, and gives up when nobody is there. Animals with `mind = coward` run away from whom they notice. Creatures of a `[faction]` find their enemies with the same senses.

#### Dangers, ghosts and slimes

A `[danger]` is a list of blocks that hurt whoever touches them. Creatures and villagers go around them, and get out when they are in one. They go around holes deeper than 3 meters too, also without a `[danger]`.

```
[danger fire]
blocks = lava, campfire
hurts = add -6 life to this
hurts player = add -4 health
every = 0.5

[object fire hound]
safe from = fire
```

- `blocks` can also have the names of fluids. Standing on such a block or right next to it is enough.
- `hurts` is for creatures that have some `life` in their `values`, and `hurts player` for players. Both are commands, once each `every` seconds. `life = strength` looks for another value.
- `safe from` of an `[object]` lists the dangers that do nothing to it. It walks through them.

These are for NPCs that are not like others:

- `ethereal = yes` lets one float, and go through walls, creatures and the ground. No `[danger]` hurts it. It cannot attack while it is in something solid.
- `shuns light = 0.5` keeps one out of places that are brighter than that, from 0 to 1. The sun and lamps up to 4 blocks away count as 1, and under a roof there is less of the sun. An ethereal one waits in the ground by day.
- `squeezes = yes` lets one through each `[block]` with `bars = yes`, and through gaps of 0.5 meters: it makes itself small there, and is as large as before behind them.

#### Companions

A `[companion]` makes an NPC into one that can belong to a player, such as a tamed wolf or a golem. The object needs `when used = companion`, which opens its menu:

```
[companions]
most = 2+taming/25
trust = taming
damage = 100+taming/2

[companion wolf]
eats = meat, bone
chance = 0.25
life = 45
hits = 9
hits every = 1.1
young = pup
feast = 4

[companion pup]
eats = meat
grows into = wolf
grows after = 1200

[companion golem]
life = 200
hits = 15
room = 2
item = golem

[limb hammer arm]
slot = right arm
fits = golem
hits = 22
quicker = -25
```

- A wild one takes one of the items that it `eats`, and trusts the player with that `chance`. `needs` is a condition for trying. `heals` is how much life the same food gives later. Give a creature that attacks players `chases when = tame = no`, so that a tame one does not.
- It comes along, stays, guards a place or walks around there. With `hits` it fights whoever comes after its player, once each `hits every` seconds within its `reach`, and loses `takes` for each blow from close by. `mends` is life each second after a fight.
- `gives = 2 wool` with `gives every` is for wool, milk and eggs. `when tamed`, `when taken` and `when young` are commands for the player.
- Two of the same kind with `young` can have one when both have rested for `rests` seconds. `feast` is how much food that takes. A young one `grows into` another `[companion]` after `grows after` seconds.
- An `[item]` with `used up = no` and `when used = new companion golem for golem` becomes one, and with `item = golem` the menu makes it an item again. `free = yes` is for one that joins whoever asks first.
- `room` is for so many `[limb <item>]`: items that change its `life`, `hits`, `reach`, `armor`, `mends` and `carries`, and make it `faster` or its blows `quicker` by so many percent. There is only one for each `slot`.
- `[companions]` has sums for each player: `most` for how many there can be, `flock` for those with `counts = no`, `trust` for more percent of the chance, and `damage` and `harm` for the percent that they do and take.
- `villages of = human, elf` puts them in villages where most people are of those `[race]`s, one for each `one for` people and at most `most`. They belong to nobody and walk around there. Put them in a `[faction]`, so that they fight its enemies. A new one comes 10 minutes after one is lost.

The command `companions` lists all that a player has, and calls the one that is chosen. For texts and conditions there are `tame`, `tame by me`, `companions` and `companions carry`, which is the sum of `carries` of those that come along: `most = strength+companions carry` in `[carrying]`.

`{sneaking}`, `{noticed}` from 0 to 100 and `{noticed word}` are for the screen. `noticed by this = no` in the `needs` of an ability makes sneak attacks possible. The command `noise 3` makes a noise. The movements are the animations `crouch` and `sneak`. Running ends it.

**Improving gear.** Players make their weapons and armor better at a workbench, as well as their skill allows:

```
[improving weapons]
slot = main hand, off hand
station = grindstone
skill = smithing+smithing*smithing_power/100
levels = Fine 14, Superior 22, Exquisite 40
beyond = 17
hits = 10
needs = 1 steel
enchanted when = perk arcane_smith = yes
when improved = train 14 smithing

[improving armor]
slot = head, body, legs, feet
station = armor_bench
skill = smithing
levels = Fine 14, Superior 22
raises = armor
by = 12

[improves leather_armor]
needs = 2 leather
```

`levels` are names and the skill that each needs, and `beyond` is how much more skill gives a level after the last one. Each level gives `hits` percent more damage and `by` percent more of the values in `raises`. `skill` is a sum, so potions, perks and enchantments that change `smithing_power` count too. `needs` is what one improvement takes, and `[improves ...]` says it for one kind of gear. Without `enchanted when`, enchanted things can be improved by everybody. The command `improving grindstone` opens the menu, for example in `when used` of the block, and `improve sword` does it right away.

**Enchanting.** Players take enchanted things apart to learn what is on them, and then put it on something else. The strength depends on a skill and on a gem:

```
[enchanting]
station = enchanting_table
skill = enchanting+enchanting*enchanting_power/100
power = enchant_strength
gems = small_gem 0.35 40, gem 1 200
two when = perk extra_enchantment = yes
when enchanted = train 26 enchanting

[enchantment flames]
title = flames
text = Burns for {}
slot = main hand, off hand
when hit = add -enchant_strength life to this
strength = 18
uses = 1

[enchantment health]
title = health
text = +{} most health
slot = ring, body
gives = toughness
strength = 60
```

- `gems` are items, how much of the strength each gives, and how many uses it gives a weapon.
- `strength` is with a skill of 100 and a gem of 1. Without skill it is about a third of that, and more skill than 100 makes it stronger still.
- `gives` adds the strength to values while it is worn. `each = -1` takes it away instead. `known = yes` is for one that everybody knows.
- `when hit` happens when the weapon hits something, which is `this`. The value in `power` is the strength meanwhile. Write the command `weapon enchantments` in the `when hit` of creatures, or in an ability that they use, after the damage.
- Each hit takes `uses` from the charge of a weapon, and less with more skill. A gem charges it again.
- `when enchanted`, `when unmade` and `when recharged` are commands. `when unmade known` happens instead of `when unmade` when it had nothing new to teach. `two when` allows two enchantments on one thing.

`enchanting` opens the menu, and `learn enchantment flames` teaches one. `{charge of main hand}` and `{knows enchantment flames}` tell more.

Improved and enchanted things are items of their own, with a name such as `sword~3~flames:12~x90`: the third level, flames with a strength of 12, and 90 uses. That name works everywhere an item does, such as in `[loot ...]`, in `makes` of a `[recipe ...]` and in `give`. `item in main hand` is always the plain name, `sword`.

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
| `[image]` | `picture`, from the folder `pictures`, or `shows` with the name of a picture that the game makes, such as `map`. And the ones above |
| `[button]` | `text`, `do`, `menu`, and the ones above. Without a menu it is on the screen, for the mouse |
| `[menu]` | `title`, `text`, `key`, `pauses`, `can close`, `starts open` |
| `[theme]` | `font`, `text size`, `text`, `title`, `back`, `button`, `chosen`, `solid` |

`place` is `top left`, `top`, `top right`, `left`, `middle`, `right`, `bottom left`, `bottom` or `bottom right`. Things in the same place stand below each other. Menus work with the keyboard, the mouse and a controller. `say <text>` shows a line for a moment.

### A map

```
[map]
sight = 72
sizes = 128, 256, 512, 1024
small = 96

[landmark village]
kinds = oaks, pines
color = #E05040

[image small map]
shows = map
place = bottom right
size = 5
```

The command `map` opens it. Pull it along with the left or right mouse button, and turn the wheel over it to see more or less of the world. Each pixel is the average color of the highest block there, with light and shadow for slopes, and darker where water is deep. Only places where the player was near enough are on it, and that is saved. North is at the top. Choosing a landmark in the list goes there on the map. Places where [meteorites](#meteorites-and-comets) came down are marked too, also on the small map: those within 300 meters are at its edge when they do not fit on it. It is for 3D worlds of blocks.

| Section | Settings | Without it |
| --- | --- | --- |
| `[map]` | `title` | `Map` |
| | `sight`, the blocks around the player that come on the map | `72` |
| | `sizes`, how many blocks wide it can be shown | `128, 256, 512, 1024` |
| | `small`, how many blocks wide the picture `map` is, for an `[image]` | `0`, for none |
| `[landmark]` | `kinds`, names from `[structures]` pools. `title` and `color` | Its own name, red |

To translate a game, make `languages/dutch.txt` with lines such as `Coins: {coins} = Munten: {coins}`. Write `use = dutch` under `[language]`, or do `language dutch`.

## A guide in the game

A guide is a book with goals, and with pages about everything that there is. The command `guide` opens it, such as from a `[rule]` with a `key`.

```
[guide]
title = Guide
begins with = wood

[chapter first days]
title = Your first days

[goal wood]
chapter = first days
title = Collect wood
text = Hit a tree until it falls. | You need wood for nearly everything.
done when = log >= 4
gives = gain experience 5

[goal bench]
chapter = first days
title = Make a workbench
after = wood
done when = bench > 0

[page wolf]
title = Wolf
tab = Creatures
in = Forest / Hunters
text = A wolf hunts in packs. | # Taming | + It takes meat. | - It bites back when you miss.
```

| `[goal]` | What it does |
| --- | --- |
| `chapter` | The `[chapter]` that it is in. Goals and chapters stay in the order of the files |
| `title`, `text` | What it is called, and how to do it |
| `done when` | A [condition](#commands). Without it, only the command `reach goal <goal>` does it |
| `after` | Goals that come first, with a comma between them. Until then this one is dim, but it can be done already |
| `gives` | Commands for when it is done |

A player can follow one goal, and the next one takes its place when it is done. `begins with` in `[guide]` is the first one of a new world, and `goals` is what the tab with the goals is called. Texts and conditions can have `goal` (the title of the one that is followed, or nothing), `goals done`, `goals` and `reached <goal>` (`yes` or `no`), so `text = Next: {goal}` with `shown when = goal != ` shows it on the screen. `follow goal <goal>` follows another one. Each player of a shared game has goals of their own.

The guide is saved with the world. When a world from before the guide is opened, everything that is done already is ticked off together.

A `[page]` is under the tab `tab`, and in the categories of `in`, with a `/` between them. In a `text`, each `|` begins a new line. A line that begins with `#` is a title, `+` is green, `-` is red, and `=` alone leaves some room. A page that is too long for the screen moves with the wheel, or with Page up and Page down.

## How things look

| Section | Settings | Use it with |
| --- | --- | --- |
| `[material shiny]` | `color`, `shine` from 0 to 1, `glow` | `material = shiny` for an object |
| `[effect sparks]` | `count` for one burst or `each second` for a stream, `life`, `speed`, `direction`, `spread`, `gravity`, `size`, `end size`, `color`, `end color`, `area`, `tall` for how many times as high as wide, and `outside = yes` for what only falls under the open sky, such as rain | `effect = sparks` for an object, or the command `effect sparks` |
| `[screen]` | `brightness`, `contrast`, `colorful`, `dark edges`, `tint`, and `in fluids` from 0 to 1 for how much of its color one sees while the camera is in water or another fluid, usually `0.45` | In the file of a scene, or in `game.txt` for all of them |

`fade out 1`, `fade in 1` and `flash 0.3` are commands.

An object can be a flat picture with `picture = cat.png`, from the folder `pictures`. When the picture has more than one frame next to each other, `frames = 4` cuts it up and plays them. `walk frames = 2, 5` uses the second to the fifth while walking, and `stand frames` and `jump frames` work the same. In 3D, `faces camera = yes` turns it to whoever looks.

## Tools, weapons and armor made of parts

Players can make each part of a weapon or tool by itself, from a material of their choice, and then put the parts together. What comes out does all that its parts do.

```
[assembling]
skill = smithing+smithing*smithing_power/100
levels = Fine 14, Superior 22, Exquisite 40
beyond = 17
power = part_power
mending station = grindstone
honed after = 100

[item worked_sword]
title = Sword

[gear worked_sword]
slot = main hand, off hand
runes = 2

[assembly worked_sword]
parts = blade, guard, grip, pommel
may miss = guard, pommel
station = workbench

[stuff steel]
kind = metal
station = smithy
skill = 24
hits = 19
level = 4
times = 6.5
lasts = 800
bonus = 1.4
color = #A8B4C4
good as blade = 110
good as grip = 85
gives as guard = 1 warding

[item curved_blade]
title = Curved blade

[component curved_blade]
place = blade
kinds = metal, bone
needs = 2
hits = 0.92
quicker = 12
when hit = by chance afflict bleeding to this | |
text = One cut in three bleeds
makes = Saber
model = parts/curved_blade

[ornament set_gem]
title = Set gem
on = blade, guard, grip, pommel
kinds = gem
lasts by = 4
model = parts/set_gem
```

| `[assembling]` | What it does | If left out |
| --- | --- | --- |
| `skill` | A sum of numbers, values and skills. A potion, a perk or an enchantment that adds to one of them makes better parts | Always the best |
| `levels` | Names of qualities, and the skill that each needs | Only plain ones |
| `beyond` | After the last one, another step for each so much more skill | No more steps |
| `hits`, `by` | Percent for each step: the damage of blades and heads, and everything else | `10`, `10` |
| `power` | A `[value]` that has the `strength` during `when hit` | None |
| `protects` | The `[value]` that armor made of parts gives | No armor of parts |
| `protects by hits` | What a `[stuff]` without `protects` protects, for each of its `hits` | `0` |
| `again` | How much the same enchantment counts on a second part, and again on a third | `0.5` |
| `mending station` | Where parts are worked over, mended and honed | Anywhere |
| `honed after`, `hone`, `hones` | Hits or blocks until something can be honed, percent for each time, and how many times | Never, `5`, `5` |
| `when made`, `when joined`, `when reworked`, `when honed` | Commands | Nothing |

| `[stuff]`, a material | What it does | If left out |
| --- | --- | --- |
| `item`, `title` | The item that it takes | Its own name, the title of the item |
| `kind` | One word or more, for the `kinds` of the parts | Has to be there |
| `station`, `skill` | What working with it needs | Nothing |
| `hits`, `level`, `times`, `lasts` | Of a blade or a head: damage, how hard it digs, how much faster, and for how many blocks. Without `hits` nothing that hits can be made of it, and without a `level` nothing that digs | `0`, `0`, `1`, `0` |
| `protects` | Of the plates of armor made of it. Nothing that protects can be made of a material with `0` | `hits` times `protects by hits` |
| `protects as chest` | The same in that place | `protects` |
| `when made` | Commands for each part of it that a player makes or makes better | Nothing |
| `bonus` | How many times as much the other parts help when they are made of it | `1` |
| `weight` | Of each | `1` |
| `gives`, `gives as grip` | Values, in any part, or something else in the place with that name. The name of an ornament works too | Nothing |
| `good as grip` | How good it is in that place, in percent. It counts for everything that the part does there | `100` |
| `hits as limbs` | Its damage in that place instead of `hits` | `hits` |
| `when hit as grip`, `strength as grip`, `text as grip` | What it does with each hit when it is in that place, or is that ornament | Nothing |
| `when hit`, `strength`, `text` | What a blade or head of it does with each hit, on `this`. `{}` in the text is the strength | Nothing |

| `[component]`, a part. It has an `[item]` as well | What it does | If left out |
| --- | --- | --- |
| `place` | Which of the `parts` of an `[assembly]` it is | Has to be there |
| `kinds`, `needs` | The kinds of material, and how many of it. With 2 or more, players can mix two materials, and get the average | Has to be there, `1` |
| `hits`, `digs`, `times`, `lasts` | For blades and heads: how many times the damage of the material, tools that it is, and how many times as fast and lasting | `0`, nothing, `1`, `1` |
| `protects`, `protects by` | For armor: how many times the protection of the material, and percent for the whole thing | `0`, `0` |
| `weighs` | How many times the weight of its material | `1` |
| `of its material` | How much of the `gives` of its material it has | `1` |
| `worn` | The name of a `[worn]`: how this part looks on whoever wears it. Gray in its model becomes the color of the material | Nothing |
| `hits by`, `digs by`, `lasts by`, `quicker` | Percent for the whole thing | `0` |
| `reaches` | Meters | `0` |
| `gives`, `when hit`, `strength`, `text` | As above | Nothing |
| `takes magic` | How much of an enchantment it holds | `1` |
| `with` | Another place that has to be filled first | None |
| `ornaments`, `ornaments at` | How many ornaments it has room for, and where on the model they sit. The first number is half of its thickness | `2`, `0, 0, 0` |
| `makes` | What the whole thing is called when this is its first part | The title of the item |
| `model`, `at` | How it looks, and whether it goes to the `top`, `middle` or `bottom` of the handle. A model that goes `between` is one meter high, and is stretched from the bottom to the top. Gray in the model becomes the color of the material | Nothing, `top` |
| `top`, `bottom` | For a handle: where the other parts go, in meters | |

| `[ornament]`, a decoration for parts | What it does | If left out |
| --- | --- | --- |
| `title`, `text` | For players | Its name, nothing |
| `on` | The places of the parts that it goes on | Has to be there |
| `kinds`, `needs` | The kinds of material, and how many of it | Has to be there, `1` |
| `station`, `skill` | What it needs | Nothing |
| `hits by`, `digs by`, `lasts by`, `quicker` | Percent for the whole thing | `0` |
| `gives`, `when hit`, `strength`, `effect` | What it does whatever it is made of. `effect` is the text about `when hit` | Nothing |
| `model` | How it looks. Boxes with a position to the left stay on the left side | Nothing |

- An ornament is no item. Players choose *Decorate a part* at its station. A part can have one of each kind, and gives the materials back when they are taken off. What a gem or a rune does as an ornament is in its `[stuff]`, such as `gives as set_gem = 2 luck`.
- `makes = 8` in an `[assembly]` gives so many at once, such as arrows. Only so many together come apart again, and they cannot be worked over or honed.
- The first of the `parts` gives
- Armor is the same with a `[gear]` for the body, the head or the off hand, and plates that protect instead of blades that hit. It can be worked over where it is put together. Enchantments with a `when hit` only go on parts of what hits.
- `group = Armor` in an `[assembly]` puts its parts under that name in the list of parts.
- The first of the `parts` gives the thing its name, and cannot be missing. More than one part can dig, so a pick can have an axe at its back.
- `assembling workbench` opens the menu of that station, for `when used` of its block. Everything is in it: making parts, putting together, taking apart, working over, mending and honing.
- `weapon parts` does the `when hit` of all parts, so put it into the `when hit` of creatures, such as `when hit = add -damage life to this; weapon parts; weapon enchantments`.
- Parts can be [enchanted](#hands-clothes-and-jewelry) one by one before they are put together, and all enchantments work together. Whoever wants another one takes the thing apart first.
- Tools made of parts get blunt instead of breaking.
- `made worked_sword` is how many a player carries, whatever they are made of, for goals and rules. `item in main hand` is `worked_sword` as well.
- Items such as `curved_blade~steel.2` can be in recipes and chests: a part, its material and its quality. Two materials are `bronze+steel`, in the order of the alphabet. A whole weapon is `worked_sword~curved_blade.steel.2~plain_grip.board.0`, with its parts in the order of `parts`. Ornaments come after the quality, in the order of the alphabet: `round_pommel~gold.1.set_gem@ruby`.

## Alchemy

Players find out what plants and other things can do, and mix potions and poisons of their own. What two ingredients share goes into the bottle.

```
[alchemy]
station = cauldron
quality = alchemy
power = brew_power
potion = mixed_potion
poison = mixed_poison
needs = 1 glass_pane
hits = 3

[brew healing]
title = Healing
text = Gives {} health
adds = health
strength = 45

[brew might]
title = Might
text = {} more damage
gives = might
strength = 5
seconds = 60
most = 50

[brew venom]
title = Venom
text = Poisons for {}
when hit = add -brew_power life to this
strength = 4

[ingredient daisy]
brews = healing, might
```

| `[alchemy]` | What it does | If left out |
| --- | --- | --- |
| `station` | Where players mix | Anywhere |
| `quality` | A sum. It chooses one of the [qualities of food](#food), which says how much stronger it gets | A plain one |
| `luck` | How much better or worse the quality can turn out by chance | `0` |
| `power` | A `[value]` that has the strength during `does` and `when hit` | None |
| `potion`, `poison` | The items that come out. Their names get longer, such as `mixed_potion~fine~healing:60` | Has to be there |
| `needs` | What each mix takes besides, such as a bottle | Nothing |
| `hits`, `makes`, `tastes` | Sums: how many hits a poison lasts, how many come out of a mix, and how many effects tasting shows | `3`, `1`, `1` |
| `when mixed`, `when failed`, `when tasted` | Commands | Nothing |

| `[brew]`, something that a potion can do | What it does | If left out |
| --- | --- | --- |
| `title`, `text` | For players. `{}` is the strength | Its name, nothing |
| `adds` | A value that gets that much more right away | |
| `gives`, `seconds` | A value that is higher for so long | |
| `does` | Commands | |
| `when hit` | Makes it a poison: commands for what the weapon hits | |
| `strength` | Of a plain one | `10` |
| `stronger` | A value: how many percent stronger this player makes it | None |
| `most` | The most that all potions together add to the value of `gives` | No limit |

An `[ingredient]` has the name of an item, and up to four `brews`.

- `alchemy` opens the menu, for `when used` of a block. `mix herb, daisy`, `taste herb`, `drink mixed_potion~fine~healing:60` and `coat <poison>` do one thing.
- `weapon poison` does what the poison on the weapon does to `this`, and takes one of its hits. It goes next to `weapon enchantments`.
- `brew might 30 120` gives the player an effect with a strength of 30 for 120 seconds. It counts for the same limit, so that an item with a recipe of its own cannot go past it.
- `{brew might}` is how much of it the player has, and `{poison hits}` how many hits are left.

## Prices

Without this, each trade is a `[recipe]` with coins in it. With `[prices]`, the game knows what anything is worth, and traders buy and sell what players made: it follows the materials, and the strength and time of everything that it does.

```
[prices]
coins = coins
haggle = haggle
bargain = bargain
purse = 500+trading*15
market purse = 1500+trading*30

[worth iron]
coins = 7.5

[worth bleeding]
coins = 1.5

[offer iron_sword~1~flames:5~x40]
when = trading >= 20
```

| `[prices]` | What it does | If left out |
| --- | --- | --- |
| `coins` | The value that is money | Has to be there |
| `asks`, `pays` | What traders ask and pay, times what it is worth. They always ask more than they pay | `1.8`, `0.55` |
| `haggle`, `bargain` | Values: percent more when selling, and percent less when buying | None |
| `most more`, `most less` | The most percent that these can do | `40`, `20` |
| `purse`, `market purse` | Sums: what traders spend each day on things that players made, and on what `earn` is about | No limit |
| `craft`, `quality` | Something made is worth this much more than what went into it, and percent more for each step of a part | `1.05`, `12` |
| `plain` | How much of what a plain thing made of parts can do counts. Better work and enchantments count in full | `0.3` |
| `full`, `point` | A usual enchantment is worth `full`. So one point of the value that it gives is worth `full` divided by its strength. Any other value is worth `point` | `90`, `4` |
| `hits` | One damage | `1.6` |
| `growth` | More than `1` makes strong effects dearer, and weak ones cheaper | `1.15` |
| `blows`, `forever`, `pace` | How effects with each hit, and those with a time, are compared with the ones that stay | `10`, `300`, `0.5` |
| `also buys` | Other items that traders buy like gear | Nothing |
| `when sold`, `when bought` | Commands | Nothing |

- `[worth name]` with `coins` says it for one thing: an item, one point of a value, one of the strength of an enchantment, or one time of a status. Without it, an item is worth what its recipe needs, and everything new gets a price of its own.
- `selling` and `buying` open the menus, and `sell <item>` sells one. Each `[offer]` is something that traders have, and its price comes from the same sums.
- `earn 20 coins` and `pay 20 coins` are for recipes that trade: with haggling, and out of the purse of the market. Such a recipe needs `when = market purse >= 1`.
- `{worth of iron}`, `{price of iron}`, `{offer for iron}`, `{purse}` and `{market purse}` tell the numbers.

## Bows and arrows

```
[ammo arrow]
hits = 2
falls = 9
comes back = 60

[shooter bow]
ammo = arrow
speed = 34
when shot = train 3 fighting
```

| `[ammo]`, an item that flies | What it does | If left out |
| --- | --- | --- |
| `hits` | Damage, on top of that of the bow. The `hits` of its `[gear]` count too | `0` |
| `falls` | How fast it falls, in meters per second for each second | `9` |
| `comes back` | The chance in percent that it can be picked up where it hits | `0` |
| `model` | How it looks, with the point up. Those made of parts look like their parts | A plain stick |

| `[shooter]`, an item with a `[gear]` | What it does | If left out |
| --- | --- | --- |
| `ammo` | One item or more, and the first that the player has is taken. What is worn goes before the rest, so a slot can be a quiver | Has to be there |
| `speed` | Meters per second | `30` |
| `faster` | A value with percent that it flies faster | |
| `when shot` | Commands | Nothing |

- When it hits a creature, the `when hit` of that creature runs, with the damage of both together. `weapon parts` and `weapon enchantments` work for the arrow and for the bow.
- Both can be [made of parts](#tools-and-weapons-made-of-parts).

## What is in the hands

With `[holding]` in `game.txt`, players and NPCs show what they hold: the chosen block, the gear in their hands, the tool that digs, the spell on each hand, and a book that floats before the chest with the spell of its page in front of it. Other players see it too, and in first person it is in front of the eyes.

```
[holding]

[held blade]
model = held/blade
items = iron sword, steel sword
replaces = #FFFFFF
color = #C4C8CE
turn = -50, 0, 0

[held flame]
model = held/flame
schools = fire
takes color = yes
glows = yes
spins = 90
bobs = 0.03
light = 4
```

| `[held]` | What it does |
| --- | --- |
| `model` | From the folder `models`. The hand is at `0, 0, 0`, and the front looks along `-z` |
| `items`, `schools` | What looks like this: items, or the spells of a `[school]`. A spell without one is a small bright cube |
| `replaces`, `color` | Every part with the first color gets the second one, so many items can share a model |
| `takes color` | The model gets the color of the spell, or `color` for an NPC |
| `size`, `place`, `turn` | How large it is, and where it is, compared with the hand |
| `spins`, `bobs` | Degrees a second, and meters up and down |
| `glows`, `light` | Always bright, and how many meters it gives light |
| `floats` | `yes` for a book that floats before the chest |

`[holding]` can say which joints of a body are the `main hand`, the `off hand` and the `chest`, and `place in hand`, `place of spells`, `place of book` and `place of page`, in meters from there. Models name their sides as somebody sees them who stands before them, so the main hand is the `left arm` when it is left out.

An NPC holds what its `[object]` says, with the names of `[held]`: `holds main hand`, `holds off hand`, `holds main spell`, `holds off spell`, `holds book` and `holds page`.

## What the player looks like

With a `[look]` or more in `game.txt`, players choose what their character looks like. The menu opens by itself in each new world, and with the command `looks`. The body is always the model of the player's `[object]`.

```
[looks]
title = Your character
starts open = yes

[look skin]
replaces = #D8A47F
usual = Tan
colors = Pale #F3D3BC, Dark #6B4229

[look hat]
choice 1 = None
choice 2 = Wide hat: looks/wide hat
```

- `replaces` is a color of the body. Every pixel near it gets the new color, and keeps its light and dark spots. With `parts = head, left arm`, only those parts change. `usual` is the name of the body's own color.
- A choice can have models, with a comma between them. A choice without any leaves the body as it is.
- In such a model, a part with the name of a part of the body is only there to hold on to. When it has a skin, that is painted over the body, and clear pixels change nothing. All other parts are worn: `attached to = head` lets them move along with the head.
- `sizes = Broad 1.15 1 1.1, Short 0.95 0.9 0.95` instead has how wide, tall and deep the whole body is, with everything it wears. The feet stay on the ground, and what the player bumps into stays the same.
- `under clothes = yes` is for shapes of the body itself, such as a chest or a belly. Their models have a smooth part `attached to = torso` that comes out of the front. Whatever is in front of the body there goes over it, with its pattern: shirts, aprons and armor. `never shows = skin` leaves out the color of `[look skin]`, so that a hole in a shirt does not show there.
- `only with = gender: Woman` is for a look that is only there with one of those choices of another one. Otherwise it is not in the menu, and nothing of it shows.
- `usual = Medium` is the choice of whoever has not chosen, when that is not the first one. `players only = yes` keeps players from changing it for somebody else.
- `page = Head` puts a look under a tab with that name. The tabs are there from two pages on.
- `own colors = yes` in `[looks]` adds a tab where players mix a color from red, green and blue for each look that `replaces` one. It is saved as `#E0A478`, and `wear skin: #E0A478` works too.
- Looks are painted in the order of the file, so marks on the skin should come before the shirt.
- What is worn can have the colors of the body too, so hair in the color of the body's hair changes with it.
- `wear hat: Wide hat` changes one thing, and `look hat` is what it is now, in a text or a condition.
- The choices are saved with the world. Players of a shared game see each other's.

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
| `pool` | Plants only: a list of blocks and structures. Each spot has one of them, so a hundred kinds cost no more than one | |
| `every` | About how many meters are between two of them | `6`, or `48` for a structure |
| `chance` | From 0 to 1, how often one is really there | `1` |
| `biomes`, `on` | Only in these biomes, or only on this block | Everywhere |
| `sink` | How many meters it goes into the ground | `0` |
| `since version` | The `version` of the `[landscape]` that has it. Saved worlds get none where somebody was | `0` |
| `at` | One, at this place. The height is measured from the ground, unless `on ground = no` | |

These are for plants, so that a forest looks like one instead of like a field of trees:

| `[plant]` | What it does | If left out |
| --- | --- | --- |
| `clumps` | They stand in groups, about this many meters from one to the next. Plants with the same number share their groups | `0`, for evenly |
| `clearings` | How much of the land stays free between the groups, from 0 to 1 | `0.35` |
| `in clearings` | `yes`: only where others with the same `clumps` and `clearings` are not | `no` |
| `together` | How many meters one kind out of the `pool` goes on, before it is another one's turn | `0`, for all mixed |
| `forms` | Everything in the `pool` has several shapes: what comes after its name, such as `_young, _old`. A form can be there twice to be more frequent, and `usual` is the name alone | |
| `turns` | `yes`: each stands there another way around | `no` |
| `apart` | Meters between two of them that are always free | `0` |
| `steepest` | How many meters the ground can go up or down next to it | `0`, for any |
| `near pond` | Only this many meters from a pond, up to `8` | `0`, for anywhere |
| `water from`, `water to` | For something in an ocean or river: how many meters of water there are above it | Any |
| `coldest`, `hottest` | In degrees, such as for a line on a mountain above which no trees grow | Any |
| `since version`, `until version` | See below | |

A game that is played already can change what grows without breaking the worlds of its players. Count up `version` in the
`[landscape]`, give what is new `since version = 2`, and what was there before `until version = 1`. Worlds that are saved keep the
old plants around the places where somebody built or stood, and have the new ones everywhere else. Keep the old ones in their
order. New ones can be in any order, because where they grow follows from their name.

The same tree from other blocks needs no file of its own:

```
[variant birch]
of = tree
change = log > birch log, leaves > birch leaves
```

`birch` is then a structure like all others. With `forms = _young, _old`, it is made from `tree_young` and `tree_old`, and there are a
`birch_young` and a `birch_old`.

`biome size` at the top of a scene is about how many meters a biome is wide. A `[biome]` can also have:

| Setting | What it does | If left out |
| --- | --- | --- |
| `height` | How many meters higher the land is than usual. Below 0 is lower | `0` |
| `hills` | How much of the usual hills there is: `0` is flat, `2` is twice as high | `1` |
| `bumps`, `bump width` | More hills on top of that, in meters | `0`, `24` |
| `peaks`, `peak width` | Sharp mountains, in meters | `0`, `80` |
| `steps` | Level parts with cliffs of this height between them | `0`, for none |
| `pond`, `pond share`, `pond depth` | A fluid or block that lies in the ground here and there, how much of the land it covers, and how deep | None |
| `groups` | Names for several biomes together, such as `forest, wet` | None |

Land goes over from one biome to the next without a wall in between. Everywhere that a list of `biomes` is asked for, the name of a group or a climate works too.

`snow = snow block` at the top of a scene covers the ground wherever it is colder than `snow below`, which is `-2` degrees when left out. That gives high mountains white tops.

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
| `start climate` | Climates that the middle of the world can have, such as `cool, warm`, so that nobody starts on a glacier | Any |

Conditions and texts can use `temperature`, in degrees Celsius where the player is. This hurts players who dig too deep:

```
[rule too hot]
when = temperature > 60
every = 1
do = add -10 health
```

### Volcanoes

A volcano is a mountain with a lake of lava in its crater. It makes the land around it warm, so a volcano in the cold has a ring of hot land around it, then warm, then cool land. Write it into a scene with a `[landscape]`:

```
[volcano fire mountain]
biome = volcanic rock
lava = lava
wall = obsidian
every = 2000
warms = 560
```

| Setting | What it does | Without it |
| --- | --- | --- |
| `biome` | The `[biome]` that the mountain is | Needed |
| `lava`, `wall` | The fluid in the crater, and the block that keeps it there | Needed |
| `every`, `chance` | Each square of so many meters has one with this chance | `1600`, `0.6` |
| `radius`, `height` | Of the mountain, in meters | `80`, `60` |
| `crater`, `crater depth` | How far it is from its middle to its edge, and from there down to the lava | `12`, `9` |
| `lava depth` | How deep the lake is | `5` |
| `pipe` | Meters from the middle that are lava down to the core. `0` is none | `2` |
| `heat`, `warms` | Degrees more in the middle, and how many meters away nothing is left of that. It gets no hotter than the hottest climate | `60`, `450` |
| `since version` | The `version` of the `[landscape]` that has it. Saved worlds get none close to where somebody built or is | `0` |

The world never starts next to one, and no village stands on its side. For eruptions, see [natural disasters](#natural-disasters).

### Rare parts of the land

A `[rare]` is a round piece of land, far from the next one, with a biome that is nowhere else:

```
[rare storm lands]
every = 2200
chance = 0.6
radius = 190
height = 20
```

| Setting | What it does | Without it |
| --- | --- | --- |
| `biome` | The `[biome]` that is only there | The name of the section |
| `every`, `chance` | Meters from one place that can have it to the next, and how many of those do | `2400`, `0.5` |
| `radius` | Meters from the middle to its edge, which goes in and out a bit | `150` |
| `height`, `crags` | How many meters higher the middle is, and how high the rocks on it are | `0`, `0` |
| `since version` | The `version` of the `[landscape]` that has it | `0` |

Structures and weather can name its biome. With `always in`, a `[weather]` never ends there.

### Oceans, islands, lakes and rivers

Oceans with islands, beaches, lakes and rivers go through the land, with biomes that are only there. Write them into a scene with a `[landscape]`:

```
[waters]
fluid = water
ice = ice
level = -4

[ocean blue]
biomes = warm ocean, frozen ocean
beaches = beach, snowy beach
share = 0.3

[island green]
biomes = palm island

[lake small]
biomes = lake

[river long]
biomes = river, frozen river
```

| `[waters]` | What it does | Without it |
| --- | --- | --- |
| `fluid` | What is in all of them | Needed |
| `level` | How high the water stands, in meters. The usual height of the ground is 0 | `0` |
| `ice`, `ice below` | A block for the top of the water where it is colder than this, in degrees | None, `-2` |
| `since version` | The `version` of the `[landscape]` that has them. In saved worlds, the land around everything that was built, and around players, stays as it was | `0` |

| `[ocean]`, `[lake]` and `[river]` | What it does | Without it |
| --- | --- | --- |
| `biomes` | Each a `[biome]` of its own. With a `climate`, each place has one that fits | Needed |
| `beaches`, `beach` | Biomes for the shore, and how many meters wide that is at most | None, `14`, `4` and `3` |
| `size` | About how many meters it is from one to the next | `1800`, `260` and `700` |
| `share` | `[ocean]` and `[lake]`: how much of the world has them | `0.3` and `0.06` |
| `width` | `[river]`: in meters | `14` |
| `depth` | At the deepest, in meters | `24`, `9` and `4` |
| `slope` | `[ocean]` and `[lake]`: how many meters it is from the shore to where it is that deep | `90` and `30` |
| `valley` | How many meters from the water the land begins to go down to it | `70`, `50` and `45` |

| `[island]` | What it does | Without it |
| --- | --- | --- |
| `biomes` | Biomes that are only on islands. Around them is a beach of the ocean | Needed |
| `size`, `share` | About how many meters it is from one to the next, and how much of the open sea they take | `420`, `0.15` |
| `away` | Meters to other land at least | `40` |
| `height` | About how many meters high its hills are | `14` |

The world never starts in or next to water. No building stands in it, no cave opens into it, and only a `[plant]` with one of its biomes in `biomes` grows there. Let fish live there with [`[spawns]`](#creatures-that-appear-by-themselves) and `where = water`, and give them `swims = yes`. A scene can have eight of these sections in all.

### Caves

A `[landscape]` has simple caves. With a `[hollow]`, or more of them, you choose the shapes yourself:

```
[hollow tunnels]
wide = 5

[hollow way in]
shape = slopes

[hollow gorge]
shape = cracks
share = 0.1
```

| `shape` | What it is |
| --- | --- |
| `tunnels` | Winding ways in all directions |
| `halls` | Big rooms. They have a `tall` instead of a `wide` |
| `cracks` | Deep and narrow valleys, open at the top |
| `shafts` | Holes that go straight down |
| `slopes` | Ways in from the surface that can be walked down and up again. Without them, players may fall into a cave and not get out |

`size` is about how many meters it is from one to the next, `wide` how many meters it is across, and `share` how much of the world has them, from 0 to 1. `from` and `to` are how many meters below the surface they begin and end. None are open at the top close to the middle of the world, where players usually start.

A `[cave]` is a biome under the ground. It says what the caves in its part of the world look like:

```
[cave lush cave]
groups = green caves
from = 0
to = 60
floor = moss
grows = fern, glow flower
grows chance = 0.2
hangs = vine
pond = water
big = small tree
```

| Setting | What it does | If left out |
| --- | --- | --- |
| `from`, `to` | How many meters below the usual ground it can be | Everywhere |
| `biomes` | Only below these biomes, groups or climates | Any |
| `share` | How many of its turns it takes. With `0.25` it is four times as rare, and other caves take its place | `1` |
| `floor`, `walls`, `ceiling` | Blocks that take the place of bare rock. Ore stays | The rock |
| `grows`, `grows chance`, `grows length` | Blocks that stand on the floor, up to 4 high | None, `0.1`, `1` |
| `hangs`, `hangs chance`, `hangs length` | Blocks that hang down, up to 7 long | None, `0.08`, `3` |
| `pond`, `pond share` | A fluid or block that lies in the floor | None, `0.25` |
| `big`, `big every`, `big chance` | Structures that stand on the floor | None, `10`, `0.5` |
| `groups` | Names for several caves together | None |

`cave size`, `cave height` and `cave share` at the top of a scene are how many meters a part is wide and tall, and how much of the underground has a `[cave]` at all. They are `80`, `40` and `0.75` when left out. The caves that fit a place take turns in a shuffled order.

Creatures can have the name of a `[cave]` or its group in their `biomes`. `{cave}` is the name of the cave where the player is, or `none`. `cave background` is the [colour behind everything](making-a-game.md) for players below the ground.

### Ore

`[ore]` puts lumps of a block inside another one.

```
[ore iron]
block = iron ore
in = stone
every = 12
chance = 0.5
size = 2
from = 5
to = 60
```

There can be one lump in each cube of `every` blocks, with a radius of `size`. `from` and `to` are meters below the surface.

| More for `[ore]` | What it does | If left out |
| --- | --- | --- |
| `in` | Can be a list, such as `limestone, sandstone`, so that ore belongs to certain rocks | Needed |
| `thick` | The radius upwards, so that a lump can be flat | The same as `size` |
| `heart` | Another block in the middle of each lump, such as richer ore | |
| `sign` | A block that lies on the ground near ore that is not deep, so that players know where to dig | |
| `sign depth` | How many meters below the ground the ore under a sign can be | `20` |

The command `prospect 6` tells the player which ore is within 6 blocks, and `prospect below 8` what lies anywhere below them, 8 blocks to each side. An item can do it with `when used`. Players read the names of the `[ore]` sections, and `a trace`, `some`, `a good amount` or `a lot`.

### Layers of rock

`[rocks]` is one layer, and the first one in the file is the highest. Each region of the world has another rock from its `pool`, in a shuffled order where each gets its turn.

```
[rocks upper]
pool = limestone, sandstone, shale
thick = 0, 18
region = 170

[rocks middle]
pool = granite, diorite

[rocks bottom]
pool = basalt
thick = 8, 20
from core = yes
```

| Setting | What it does | If left out |
| --- | --- | --- |
| `pool` | The rocks. They take the place of the `deep` block of the landscape | Needed |
| `thick` | From how many to how many blocks. With `0` the layer is missing in some places | All that is left |
| `region` | About how many meters it is to the next rock | `256` |
| `from core` | Lies on the core, or on the bottom of the world, instead of below the ones above it | `no` |
| `biomes` | Only below these, such as volcanic rock below an ashland | Everywhere |

### Clay, gravel and other patches

```
[deposit clay]
in = dirt, grass
below = 1
every = 40
size = 6
thick = 3
biomes = meadow
```

A `[deposit]` is a flat patch along the ground, with a radius of `size`. `in` is what it takes the place of, `below` how many blocks of ground stay on top of it, and `over` a list of rocks that have to be below it, so that gravel can follow the rock. `every`, `chance` and `biomes` are the same as for a plant, and `block` can be another block than the name. Later ones in the file lie on top of earlier ones.

A block with an `item` can also give more of it to a lucky player:

```
[value fortune]

[block gold ore]
item = gold ore
bonus = fortune
when found = gain experience 10
```

`bonus` is a value. With 3 it gives up to 3 more. `when found` happens for each one it gave. Neither works for a block that a player put there.

### Day and night

With `[day]` in `game.txt`, or in one scene, the time goes on. The sun, the moon and the stars go over the sky, nights are dark, and deep in the ground it is always the same.

```
[day]
length = 1440
starts = 8
night light = 0.5
when morning = say The sun comes up
```

| Setting | What it does | Without it |
| --- | --- | --- |
| `length` | Seconds from one midnight to the next | `1200` |
| `starts` | The hour at which a new world begins | `8` |
| `night light` | How much of the daylight is left at night, from 0 to 1. A full moon gives more, and a new moon less | `0.25` |
| `night color`, `dusk color` | The color of the light at night, and around sunrise and sunset | Blue, orange |
| `night sky`, `dusk sky` | The same for the sky | Dark blue, orange |
| `moon days` | Days from one new moon to the next | `8` |
| `sun and stars` | Whether they are in the sky of a 3D scene | `yes` |
| `when morning`, `when evening` | Commands at 6 and at 19 o'clock | None |

`{time}`, `{hour}`, `{day number}`, `{night}` (`yes` or `no`), `{part of day}` (`morning`, `day`, `evening` or `night`) and `{moon}` (`new moon`, `waxing moon`, `full moon` or `waning moon`) can be used in texts and conditions, such as `when = night = yes` of a recipe or of `[spawns]`. `sleep until 7` goes on to the next time it is 7 o'clock, such as for a bed. People of villages go to bed at night. In a shared game, everybody has the time of the host.

### Weather

The world has one weather after the other, and each place shows what fits it:

```
[weather clear]
turns = 5
lasts = 400

[weather rain]
turns = 3
lasts = 240
above = 0
otherwise = snow
effect = drops
clouds = #7C8894
cloudy = 0.9
dark = 0.3
plants grow = 1.5

[weather snow]
turns = 0
below = 0
effect = flakes
covers = snow cover
```

| Setting | What it does | Without it |
| --- | --- | --- |
| `title` | Its name for players | The name |
| `turns` | How often it comes before all have had their turns and the next round starts. With `0` it never comes by itself | `1` |
| `lasts` | Seconds, a bit more or less each time | `300` |
| `where` | Climates, biomes or their groups, such as `cool, warm` | Everywhere |
| `always in` | Biomes where it is always this weather, whatever comes elsewhere | None |
| `above`, `below` | Degrees that it needs | Any |
| `otherwise` | Where it does not fit, the first of these that does is there instead | Nothing |
| `effect` | An `[effect]` with `each second`, around the player. Use `outside = yes`, so that roofs keep it off | None |
| `clouds`, `cloudy` | A color, and how much of the sky has it, from 0 to 1 | `0` |
| `dark` | How much of the daylight is gone, from 0 to 1 | `0` |
| `wind` | Meters per second. It takes along effects that are outside | `0` |
| `warmer` | Degrees that `temperature` has more above the ground. It can be below 0 | `0` |
| `plants grow` | How many times as fast, near players | `1` |
| `covers` | A block that comes to lie on the ground, and goes away again. Never where somebody built | None |
| `cover every`, `cover stays` | Seconds from one to the next, and until one is gone | `0.5`, `240` |
| `lightning every` | Seconds between two, around each player. It strikes what is high, and breaks nothing | `0` for none |
| `strike` | An `[effect]` where it strikes | None |
| `when struck`, `strike hits`, `strike hits player` | Commands: at the place, for each creature close to it, and for a player close to it | None |
| `when it starts`, `when it ends` | Commands, where the player is | None |

`weather rain` starts one, `weather rain 60` for so many seconds, and `lightning` strikes near where it is done. Conditions and texts can use `weather`, `weather title`, `wind` and `outside`, such as `when = weather = rain and outside = yes` in a `[rule]`. When people play together, the host decides.

### Natural disasters

```
[disaster quake]
kind = earthquake
every = 6000
cracks = 3
when it starts = say The ground shakes!

[disaster whirl]
kind = tornado
every = 1500
when = wind >= 6
```

An `earthquake` shakes the view and opens cracks in the ground. A `tornado` comes by near a player, takes flowers and grass with it, and throws around who gets close. An `eruption` (`kind = eruption`) needs a [volcano](#volcanoes) within 700 meters of a player. It throws glowing stones, and changes no blocks. Neither of the others touches anything that was built, dug or made as a structure, and inside a house the tornado cannot reach anybody.

| Setting | What it does | Without it |
| --- | --- | --- |
| `every` | About how many seconds there are between two. With `0` it never comes by itself | `3600` |
| `when` | A condition for that | Always |
| `lasts` | Seconds | `12`, or `40` for a tornado |
| `strength` | How much it shakes or pulls | `1` |
| `cracks` | How many, for an earthquake | `3` |
| `speed`, `color` | Of a tornado. An eruption has a `color` for its stones | `5`, dust |
| `effect` | An `[effect]` around the player, or around the tornado | None |
| `when near` | Commands, each second for a player who is close. An earthquake is close to everybody | None |
| `when it starts`, `when it ends` | Commands | None |
| `stones`, `stone effect` | For an `eruption`: how many glowing stones come out each second, and an `[effect]` where they land | `2`, none |
| `stone hits`, `stone hits player` | Commands for a creature and for a player who is hit by one | None |

`disaster quake` starts one, and `disaster` in a condition is the one that goes on now.

### Other dimensions

A dimension is a scene of its own that belongs to the main scene. It has its own land, biomes, plants, ores, structures, creatures and light. Friends can be in different dimensions at once, and everything goes on in all of them where somebody is.

`scenes/moon.txt`:

```
environment = 3D
region of = overworld
region = 1
title = The Moon
background = #020206
temperature = -60
pull = 0.17

[landscape]
surface = moon dust
deep = moon rock

[day]
always = 9
```

| At the top of the scene | What it does | If you leave it out |
|---|---|---|
| `region of` | The main scene | It is no dimension |
| `region` | A number from 1 to 1000, another one for each dimension. Do not change it later: what players built belongs to the number | Needed |
| `title` | Its name for players | The name of the scene |
| `scale` | Meters in the main scene for each meter here. With `8`, a walk of 100 meters here is 800 meters at home | `1` |
| `pull` | How much of the usual gravity there is | `1` |
| `temperature` | Degrees Celsius everywhere above the ground, instead of climates | Climates |

| In its `[landscape]` | What it does | If you leave it out |
|---|---|---|
| `roof` | Closes the world with a ceiling this many meters above the ground | None |
| `roof light` | A block that is in some places of the ceiling, such as one that glows | None |
| `islands` | Islands about this wide in a sky without a bottom | Land everywhere |
| `sea`, `sea level` | A fluid that fills everything below this height | None, `0` |

- `[object]`s belong in the main scene. `[spawns]` in the file of a dimension use them, and make them appear only there.
- `[day]` with `always` keeps it at one hour there, from 0 to 24. Without `[day]` there is no sun, and the `background` and `daylight` of the scene stay as they are.
- There is no weather, and nothing falls from the sky.
- Make a new world when you add `roof`, `islands` or `sea` to a dimension where somebody built already.

The command `travel moon` brings the player to the matching place there, and home when they are there already. `travel moon with moon gate` also puts a block there to come back with, or uses one that stands within 24 blocks:

```
[block moon gate]
when used = travel moon with moon gate
```

Conditions and texts can use `dimension`, the name of the scene where the player is, and `dimension title`.

### Structures on a grid

`[structures]` rolls a chance at every crossing of a grid over the whole world, such as 0, 0 and 0, 200 and 200, 0. When there is one, it is the next from the `pool`, in a shuffled order where each gets its turn before any comes again. Name one twice to see it twice as often. The same seed gives the same structures, whichever way a player walks.

```
[structures ruins]
pool = house, tower
every = 200
chance = 0.5
```

`biomes`, `on`, `sink` and `since version` work here too. With `height`, such as `height = -140`, the lowest layer is at that height, deep below the ground or high above it. The structures have to be smaller than the grid. There can be one at 0, 0, so let players start somewhere else.

A structure is a drawing in letters. `[blocks]` says what each letter is. `[layer]` is a piece seen from above, from the lowest one up. `[wall]` is a piece seen from the front, from the nearest one back. `.` is nothing, and `_` makes a hole. A turned block is written as `s = stairs turned 0, 90, 0`.

```
[blocks]
w = planks

[wall]
1 = www
2 = w_w
3 = w_w
```

#### Made from rooms

A `[dungeon]` and a `[building]` can be in a `pool` too. They are made from rooms by the seed, so there is another one at every place.

```
[dungeon crypt]
walls = brick, moss
floor = tile
lamp = lantern
treasure = gold, iron
rooms = 12
floors = 2
depth = 16

[building house]
walls = planks, brick
floor = planks
roof = slate
window = glass
floors = 2

[structures below]
pool = crypt
every = 280
chance = 0.6
```

| Setting | What it does | If left out |
|---|---|---|
| `walls` | Blocks. A dungeon mixes them, and a building picks one | Has to be there |
| `floor` | A block | The first of `walls` |
| `roof`, `window` | Blocks, for a building | The `floor`, and an opening |
| `lamp` | A block in the ceiling | None |
| `stairs` | A block of stairs, for the ways up and down and the steps at the door. Its front is the low side | Whole blocks |
| `themes` | What the rooms are, see below | Empty rooms, or `furniture` |
| `torch` | A block on the walls of corridors, and next to the door of a house | None |
| `called`, `after` | Names for it. `called = Tomb of, Crypt of` and `after = Ash, Bones` make four. An `after` that starts with `-` is joined to the first part | None |
| `treasure` | Blocks in the rooms at the end of a way of a dungeon, or one of them on the highest floor of a building, such as an [old chest](#stations-that-work-by-themselves) | None |
| `furniture` | Blocks along the walls inside a building, with their front to the room. The front of a model is the side of `-z` | None |
| `pieces` | How many of them on each floor | What suits the size |
| `smallest`, `biggest` | Of the inside of a room, or the outside of a building | `5` and `9`, or `7` and `13` |
| `height` | Of a room | `4`, or `3` |
| `floors` | A dungeon has up to this many, and a building picks from 1 to this | `1` |
| `fewest floors` | Of a building | `1` |
| `roof stairs`, `ridge` | For a building: a steep roof made of these stairs, with this block along the top | A roof of `roof` |
| `corners`, `foundation` | For a building: the blocks at its corners, and those below its floor | Its wall |
| `thin walls since version` | For a building: its walls are two [thin walls](#thin-walls) with room between them, in the parts of a world that have at least this `version` of the `[landscape]` | Whole blocks |
| `planned since version` | For a building, in the parts of a world that have at least this `version` of the `[landscape]`: it is [planned from its stairs](#planned-houses) | Older houses, where stairs only fit in wide ones |
| `basement from` | Of a planned building: how many blocks long its longest side is at least when it has a basement | No basements |
| `bed` | Of a planned building: at least one of these is in it, such as `bed head > bed foot` | None |
| `inside`, `beams` | Of such walls: what one sees in the rooms, and a row outside at each floor that stands out from the wall, as the corners do then | The wall, and none |
| `door`, `secret door` | For a building: two of this block above each other. The secret one closes a hidden room, with one of its `treasure` | An opening, and no hidden rooms |
| `hidden rooms` | The chance that a wide enough building has one | `0.3` with a `secret door` |
| `entrance` | `yes` puts a gate of stone where the stairs of a dungeon come out, with `pillar`, `lamp`, `roof stairs`, and a `sign` next to it | `no` |
| `rooms` | At most, for a dungeon | `10` |
| `depth` | From the surface to the floor of the highest rooms, for a dungeon | `16` |

#### Planned houses

With `planned since version`, a `[building]` keeps to these rules:

- Its stairs go along the wall across from the door, one flight above the other. There is a free place before the first step and after the last one, three free blocks above each step, and a free way next to them. In a large house they are in a hall of their own.
- Each room is at least 3 blocks wide both ways, and so is a hidden one.
- One can always walk from the door to every room and to what stands along the walls. Furniture that would block the way is left out.
- With `bed`, there is one in each room with a `[room]` that has it in its `furniture`, or somewhere else if there is no such room.
- With `basement from = 11`, houses of 11 blocks or more have a basement of their `foundation`, with stairs down to it. What is in it is a `[room]` with `level = basement`.

A planned building with more than one floor or a basement needs a `biggest` of 9 or more, and is at least 9 blocks wide. With `floors = 1` and no basement, it has no stairs.

**Of what there is around it.** With `local = rock, wood`, a `[building]` or `[village]` changes its blocks that are a [style](#styles-bricks-of-any-rock) of a substance in these groups into the same style of what is found there: the rock below it, and the wood of the trees of that biome. Where nothing grows, walls and floors that would be of wood are of rock. `local since version = 4` leaves the parts of saved worlds as they are where players were before the `[landscape]` had that `version`.

**What is in the rooms.** A `[room]` is a theme. The rooms of a building or dungeon with `themes` take turns with them, in a shuffled order, and each is filled in another way:

```
[room study]
level = ground
furniture = bookshelf, bookshelf, desk < chair, bed head > bed foot
middle = table ^ candle
around = chair
on walls = torch, painting
ceiling = web
scattered = paper, bone

[building house]
walls = planks
themes = study, kitchen, bedroom
```

| `[room]` | What it does | If left out |
|---|---|---|
| `level` | `ground`, `upstairs`, `basement` or `hidden`, for buildings. `any` is all but the last two | `any` |
| `furniture`, `pieces` | Along the walls, with its front to the room. How many there are | None, what suits the size |
| `middle`, `around` | One of these in the middle, with one of those on each side of it | None |
| `on walls`, `on walls chance` | Hangs on the walls | None, `0.14` |
| `ceiling`, `ceiling chance` | Hangs from the ceiling | None, `0.04` |
| `scattered`, `scattered chance` | Lies on the floor | None, `0.05` |
| `treasure` | In rooms of a dungeon at the end of a way, on top of its own | None |
| `floor` | Another floor | That of the building |
| `pillars` | Four of them in large rooms | None |
| `cells` | A block for bars, which makes cells along one side of a large room | None |

`a < b` puts b in front of a, looking at it. With `a > b` it looks the same way, and with `a ^ b` it stands on top.

**Doors** are two blocks that change into each other. `swap` does it for all of the same kind that touch:

```
[block door]
model = block/door
when used = swap open_door

[block open_door]
model = block/open_door
solid = no
when used = swap door
```

**Villages** have houses on both sides of a road, with their doors to it:

```
[village hamlet]
houses = inn, cottage, cottage, smithy
road = gravel
many = 8
streets = 1
middle = well
beside = lamp_post, bench
called = Oak, Ash
after = -ford, -ton
```

The first houses come in the order of `houses`, and any of them after that. `streets = 2` makes two that cross. `middle` and `beside` are structures. `reach` is how far it goes from its middle, `60` meters when left out, and the grid of its `[structures]` has to be more than twice as wide.

**Finding places.** `{place name}` is the name of the building, dungeon or village where the player is, from `called` and `after`, or `none`. With `[places]`, something happens the first time that a player gets there:

```
[places]
when found = say You found {place name}; gain experience 25
```

A dungeon has stairs up to the surface when it is not too deep for its grid. `{inside}` is the name of the dungeon or building where the player is, or `none`, and `{biome}` is the biome. `when = inside = crypt` works in a rule.

`build house` puts one where the player is, and `set block stone at 3, 0, 5` changes one block.

### Thin walls

In 3D, each place of 1 x 1 x 1 meters can have a thin wall of 0.25 meters at each of its six sides. It is made of any block that is solid and fills its whole place, so there is nothing to add for it. What is in the middle of the place stays, so a wire or a pipe can run between two thin walls, and is out of sight.

The Tab key, or the action `thin walls`, changes between whole blocks and thin walls. A thin wall lies flat against what the player points at, and near an edge it stands up there. Pointing at a wire closes the wall in front of it. One block gives four thin walls, and digging up four of the same gives the block back. A thin wall takes half as long to dig.

`set panel north stone at 3, 0, 5` puts one at a side of a place: `west`, `east`, `below`, `above`, `north` or `south`. With `nothing` it is gone. `{building thin}` is `yes` when the next one that the player builds is thin, so a text can show it.

What you [build by hand](model-editor.md#building-by-hand) in the editor is in the `[built]` of a scene. Each line is a block and its places, along x, up, and along z. `3..7` is a row, and `nothing` is a hole.

```
[built]
1 = planks at 3 0 5, 3..7 1 5
2 = nothing at 0..2 -1 8
```

### Fluids

There is a fixed amount of every fluid. It falls, spreads until it lies level, and is never made or lost.

Everyone sinks slowly in a fluid, and walks slower. Holding the key for `jump` swims up, and out onto the side. Creatures swim by themselves.

```
[fluid water]
color = #2F6FB5
frozen = ice
freezes at = 0

[fluid lava]
light = orange
wait = 0.6
endless = yes

[mix obsidian]
of = water, lava
```

| `[fluid]` | What it does | When left out |
| --- | --- | --- |
| `color`, `model`, `light` | As for a block | Blue |
| `wait` | Seconds from one move to the next, so thick fluids have more | `0.15` |
| `frozen`, `freezes at` | The block it is when it is cold, and how many degrees that is | It never freezes |
| `endless` | `yes` when it never runs out where the world is made of it | `no` |
| `filled`, `empty` | The item that holds one block of it, such as a full bucket, and the item that is left when it is poured out | It cannot be carried |

`[mix]` says what two fluids become where they touch: a block, or another fluid. When `makes` is one of the two, that one swallows the other and gets less itself, so a bucket of acid does not eat a whole sea. `pour water` fills the block where the player is, and `pour water at 3, 0, 5` another one. A condition can ask for the fluid that the player is in, such as `fluid = lava`, or `none`.

**Buckets.** `scoop` fills the `empty` item with the fluid that the player points at, and `pour out water` empties the `filled` one there. In a hand, a click does it:

```
[fluid water]
filled = water_bucket
empty = bucket

[gear bucket]
slot = main hand
when swung = scoop

[gear water_bucket]
slot = main hand
when swung = pour out water
```

A `[landscape]` with `core = lava` and `core depth = 12` is molten at the bottom.

Only places where something changed are looked at, in the order that they changed. A few hundred get a turn at once, so a flood takes longer instead of making the game slow. Players cannot swim yet, and fluids cannot be seen through.

### Meteorites and comets

```
[meteor comet]
core = rock
puddle = ice, frozen acid
crater = 5

[meteors]
pool = comet, iron
every = 1200
```

They never land where someone built or dug, or on a structure. When someone builds there while one is falling, it breaks up in the air.

| `[meteor]` | What it does | When left out |
| --- | --- | --- |
| `core` | The blocks of the lump in the middle | None |
| `puddle` | The blocks at the bottom of the crater. Frozen fluids melt there when it is warm enough | None |
| `size`, `crater` | Blocks from the middle to the edge of the lump, and of the crater | `1.5` and `4` |
| `speed`, `color` | How it falls | `45`, dark |
| `trail`, `crash` | The names of effects | None |
| `when landed` | Commands | Nothing |
| `title` | What it is called on the [map](#a-map) | Its name |
| `on map` | `no`: nobody is shown where it came down | `yes` |

`[meteors]` lets them fall by themselves, about `every` so many seconds, between `nearest` and `furthest` meters from the player. Those are 40 and 100 when left out. The ones in the `pool` take turns in a shuffled order. `meteor comet` lets one fall right away.

Each one that came down is marked on the map, in its own color, until somebody has dug up all of its `core`, or its `puddle` when it has no core. The last 40 are saved with the game. None falls by itself into an ocean or river.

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
- A choice can also decide where the player begins. `start near oaks in cold` looks for the nearest `oaks` in a cold place, up to 6400 blocks away, and puts the player next to it. They also come back there with `send back`. It works for everything in the pool of a `[structures]`, and `in` can be left out, or name a biome, a climate or a group. Several names with commas between them mean any of these.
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

`play together` is a command that opens a menu, to let others join, to find a game on the same network, or to open another window on this computer. `host`, `join 192.168.1.20`, `open window`, `leave game`, `nickname Ann` and `chat hello` are commands too. The host can send a guest away with `kick Ann`. `chat` alone opens a box to type in, which is nice for an `[ability]` with a key. A game with `[network]` also has "Play together" in its main menu. The first time you host for others on the network, Windows asks whether the game may use the network.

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
guests may store = yes
```

One computer is the host, and moves the NPCs. Everybody is always in the same scene. Blocks and objects are the same for everybody, and so are the values under `shared`. Each player has their own of everything else, such as items and quests. Both computers need the same files. A guest gets the seed and the choices of the host's world, and their own world stays as it is.

The host decides what guests may change. A guest can always walk, chat, choose a name, look different, hold something, and use storage. When `[network]` leaves the other settings out, guests may still move everybody to another scene, change blocks and panels, make and remove objects, and change shared values, as games did before. `--check` then prints which lines to add to lock that down. `guests may go`, `guests may build` and `guests may make` can be `yes` or `no`. `guests may store` is `yes` unless you say `no`. `guests may change` can be `yes`, `no`, or the names of values, such as `coins`. A refused message is ignored, the host is told at most once every few seconds for that guest, and the guest is shown what is really so. [Playing together, safely](multiplayer-security.md) has examples of the messages, and a table of the defaults.

When `reach` is left out, another computer can still join, as before. `reach = this computer` keeps the host on this computer. `reach = network` lets another computer join, and lets `play together` look for games on the same network. A server started with `--server` follows the same setting. `--only-here` still keeps it on this computer. `password` is optional. Guests of the same game files use that password. You can also type `password cave` before hosting or joining, or `join 192.168.1.20 cave`. A typed password wins over the one in the file, and stays when the files are read again. The password itself is not sent.

`[spawns]` makes creatures appear around every player, `most` for each of them, and creatures attack whoever is nearest.

### Several windows, and a server

```
accursed.exe --windows 3 my-game
accursed.exe --server my-game
```

The first line opens three players next to each other on this computer. They are connected to a server without a window, which keeps the world, saves it, and ends after the last one leaves. The second line starts only the server, for others to join. `--world Cave` is the world to make or go on with, and `--seed 12` is for a new one.

Everybody who joins has a name, from `nickname`, `--name` or the question "Who are you?". The host keeps what each of them carries, knows and wears in the saved game, under that name. Whoever comes back with the same name goes on where they were. Without a password, anybody who joins can choose any name that is not in use. A password keeps out those who do not know it, but it does not stop someone who already knows a name from using it.

Rules run on every computer. Start one with `when = network != guest` when only one of them should do it.

`port` is `47310`, unless you choose another. To play over the internet, leave `reach` out or set `reach = network`, and the host has to open that port in their router, and gives others their address. Messages are not encrypted, so do not use the chat for secrets.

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

## When something goes wrong

Every run of a game or of the engine writes a file in the folder `logs`, next to the program. It has the scenes, saves, menus, chat, mistakes and slow moments with their times, and the computer it ran on. After a crash, or when nothing happens for 5 seconds, it also says where in the code the program was. The last 30 are kept. The next start tells when the last one did not end well.

`log <text>` is a command that writes a line of your own, for example in `when touched`. Look through a log before you share it, because the chat is in it.

## Full screen

F11, Alt with Enter, or the settings make the window as large as the screen, without a border. The game remembers it.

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
