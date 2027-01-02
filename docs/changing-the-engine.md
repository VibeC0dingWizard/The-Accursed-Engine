# Changing the engine

Each module has an `include` folder with its contract, which is what other modules may use, and a `src` folder with the code behind it. You can change anything in `src` without touching another module, as long as the contract stays the same.

## Where to go for common changes

| To change | Open |
| --- | --- |
| How far the end of a wave is behind, in a tail | `waveLength` in `engine/animation/src/clip.cpp` |
| What soft parts can be made of, how fast things fall in animations, and how heavy the ball is | `engine/rigging/src/soft.cpp` |
| Which words make numbered parts a chain | `chainWords` in `engine/project/src/joints.cpp` |
| Which names a part can have in the Rig layer | `partRoles` in `engine/editor/src/rig_layer.cpp` |
| How close or how high a camera sits, and where the daylight comes from | `addDefaultCameras` in `engine/rendering/src/cameras.cpp` |
| How lights fade, mix and shine on things | `lightAt` in the shader at the top of `engine/rendering/src/direct3d11_backend.cpp` |
| What light comes from glowing paint, and the colors for it in files | `engine/project/src/glow.cpp` |
| How many lights can be drawn | `mostLights` and `mostLightsOnBox` in `engine/rendering/include/accursed/rendering/backend.hpp`, and the same numbers in that shader |
| How far and how sharp shadows are | `shadowReach` in `engine/rendering/src/rendering_module.cpp`, and `lightsWithShadows`, `daylightPixels` and `lightPixels` in `backend.hpp` |
| How daylight fades in the ground of 2D worlds | `BlockGrid::daylightIn` in `engine/blocks/src/block_grid.cpp` |
| How boxes are shaded | the shader at the top of `engine/rendering/src/direct3d11_backend.cpp` |
| What an object can look like | `Look` in `engine/rendering/include/accursed/rendering/rendering.hpp` |
| Gravity, and which directions things move in, for each environment | the `PhysicsModule` constructor in `engine/physics/src/physics_module.cpp` |
| Top speed and how small a bounce still counts | the numbers at the top of the same file |
| How physics finds what is near, which decides how many bodies it can handle | `engine/physics/src/body_grid.hpp` |
| What a solid object can do | `Body` in `engine/physics/include/accursed/physics/physics.hpp` |
| How fast the demo's player walks and jumps | `DemoGame::update` in `examples/window_demo.cpp` |
| Which settings a game's text files can use | `engine/project/src/game_files.cpp` |
| What a player can do, and what happens when things are touched | `engine/project/src/project_module.cpp` |
| How skins are laid out, and how many pixels they start with | `engine/project/src/skin.cpp` |
| What inventory pictures look like | `inventoryPicture` in the same file |
| How grids on single faces are stored and drawn | `engine/project/src/face_grids.cpp` |
| The steps players and NPCs turn in, and how far they can look up and down | `facingStep` and `furthestLook` in `engine/rigging/include/accursed/rigging/rig.hpp` |
| How NPCs rest, wander, chase and give up | the minds in `engine/ai/src/ai_module.cpp` |
| How NPCs find their way | `findPath` in the same file |
| Which modules every game has, and their order | `engine/game/src/engine_modules.cpp` |
| How lines of commands are read | `engine/commands/src/commands_module.cpp` |
| What `[value]`, `[item]`, `[recipe]`, `[quest]`, `[talk]`, `[ability]` and `[carrying]` do | `engine/gameplay/src/gameplay_module.cpp` |
| Texts, bars, buttons and menus | `engine/interface/src/interface_module.cpp`, and how letters are drawn in the painter next to it |
| Particles, materials and the look of the screen | `engine/effects/src/effects_module.cpp` |
| Flat pictures with frames | `engine/effects/src/sprites_module.cpp` |
| Names and keys above what the mouse points at | `engine/names/src/names_module.cpp` |
| What the player can use, and from how far | `pointedToUse` and `nearestToUse` in `engine/project/src/project_module.cpp` |
| How blocks join what is next to them | `rulesAt` in `engine/blocks/src/block_grid.cpp` |
| Music | `engine/music/src/music_module.cpp` |
| Saved games, and where they are kept | `engine/saves/src/saves_module.cpp` |
| Plants, structures and biomes | `engine/building/src/building_module.cpp` |
| The shapes of houses, dungeons, their gates and villages | `engine/building/src/makers.hpp` |
| How rooms are filled with furniture, torches and cells | `engine/building/src/rooms.hpp` |
| How fluids flow, freeze and mix, and how many places get a turn | `engine/fluids/src/fluids_module.cpp` |
| Creatures that appear by themselves, and their attacks | `engine/creatures/src/creatures_module.cpp` |
| Machines, the order of their parts, and the time they get in each frame | `engine/machines/src/machines_module.cpp` |
| Tabs, categories and details in menus | `drawLists` in `engine/interface/src/interface_module.cpp` |
| Crafting stations and their shapes | `engine/stations/src/stations_module.cpp` |
| What is in the hands of players and NPCs | `engine/holding/src/holding_module.cpp` |
| Creatures that each look different, and what they wear | `engine/outfits/src/outfits_module.cpp` |
| Factions that fight each other | `engine/factions/src/factions_module.cpp` |
| How they move when they attack or cast | `engine/gestures/src/gestures_module.cpp`, `engine/animation/src/usual_clips.cpp` |
| Buildings, ranks and laws of villages | `engine/towns/src/towns_module.cpp`, `room_search.cpp` |
| Marriage, children and family trees | `engine/families/src/families_module.cpp` |
| Death, graves, sickness and coming back | `engine/graves/src/graves_module.cpp` |
| What people of villages ask of the player | `engine/errands/src/errands_module.cpp` |
| Buildings that are put up block by block | `engine/builders/src/builders_module.cpp` |
| What people of villages do at work, and what a village has | `engine/labor/src/labor_module.cpp` |
| Growing older, and birthdays | `engine/birthdays/src/birthdays_module.cpp` |
| Races of players, and what goes on top of them | `engine/races/src/races_module.cpp` |
| The map | `engine/map/src/map_module.cpp` |
| Totems of villages, and raids | `engine/raids/src/raids_module.cpp` |
| Bands who roam the land, for hire or against you | `engine/bands/src/bands_module.cpp` |
| What creatures see, hear and smell, and sneaking | `engine/senses/src/senses_module.cpp` |
| Blocks that hurt, and who avoids what | `engine/dangers/src/dangers_module.cpp` |
| How creatures find their way | `findPath` in `engine/ai/src/ai_module.cpp`, and `nextPlace`, `haunt` and `squeeze` in `engine/project/src/project_module.cpp` |
| Tamed creatures, golems and their parts | `engine/companions/src/companions_module.cpp` |
| The guide book with goals and pages | `engine/guide/src/guide_module.cpp` |
| Tools, weapons and armor that players put together from parts | `engine/assembly/src/assembly_module.cpp` |
| Bows, and arrows that fly and are picked up again | `engine/shooting/src/shooting_module.cpp` |
| Improving and enchanting gear | `engine/workmanship/src/workmanship_module.cpp` |
| Potions and poisons that players mix | `engine/alchemy/src/alchemy_module.cpp` |
| What things are worth, and selling what players made | `engine/prices/src/prices_module.cpp` |
| Dragons and others who sleep in a lair | `engine/lairs/src/lairs_module.cpp` |
| Rare parts of the land | `engine/building/src/rares.hpp` |
| Moves of bosses, and rites | `engine/bosses/src/bosses_module.cpp` |
| Day and night, and what is in the sky | `engine/day/src/day_module.cpp` |
| Weather and lightning | `engine/weather/src/weather_module.cpp` |
| Earthquakes and tornadoes, and eruptions | `engine/disasters/src/disasters_module.cpp` |
| Volcanoes, and how they warm the land | `engine/building/src/volcano.hpp` |
| Who lives in villages, what they say, and what they think of players | `engine/people/src/people_module.cpp`, `people_files.cpp` |
| What players choose for their character, and how a body is dressed | `engine/looks/src/looks_module.cpp`, `dressing.cpp` |
| Stations that work by themselves, power, and lines between them | `engine/processing/src/processing_module.cpp` |
| Pistons, lifts and trains | `engine/motion/src/motion_module.cpp` |
| Conveyors, and how wires hang between poles | `engine/belts/src/belts_module.cpp` |
| Depots, funnels, arms, and presses that work on what lies on a belt | `engine/handling/src/handling_module.cpp` |
| Traveling to other dimensions | `engine/travel/src/travel_module.cpp`, and `makeRegions` in `engine/blocks/src/landscapes.cpp` |
| Shafts, cogwheels and what turns them | `engine/rotation/src/rotation_module.cpp` |
| Vehicles and animals to ride | `engine/vehicles/src/vehicles_module.cpp` |
| Skills and perks | `engine/skills/src/skills_module.cpp` |
| Food, its quality and its bonuses | `engine/food/src/food_module.cpp` |
| Tools, and how long digging takes | `engine/tools/src/tools_module.cpp` |
| Fishing: rods, bites and what is caught | `engine/fishing/src/fishing_module.cpp` |
| Attributes, and their page | `engine/attributes/src/attributes_module.cpp` |
| Slots, gear, fighting with two hands, and runes | `engine/equipment/src/equipment_module.cpp` |
| Plants and other blocks that grow | `engine/growing/src/growing_module.cpp` |
| Spells, pools and statuses | `engine/magic/src/magic_module.cpp`, and what files can say about them in `engine/magic/src/spell_files.cpp` |
| Meteorites and comets | `engine/sky/src/sky_module.cpp` |
| What computers tell each other, and how often | `engine/network/src/network_module.cpp` |
| How messages get from one computer to another | `engine/network/src/tcp_transport.cpp`, or add your own to `Network::transports()` |
| How mods are found and ordered | `engine/modding/src/mods.cpp` |
| What scripts and rules can do | `engine/modding/src/scripts.cpp`, or add another language with `Scripts::addLanguage` |
| The console, and what it shows | `engine/console/src/console_module.cpp` |
| What is in a packed game | `engine/game/src/packing.cpp` |
| How fast an NPC turns | `npcTurnSpeed` in `engine/project/src/project_module.cpp` |
| How joints are made from the names of parts | `engine/project/src/joints.cpp` |
| How standing, walking, jumping and falling look | `engine/animation/src/usual_clips.cpp` |
| When each animation plays | `animate` in `engine/project/src/project_module.cpp` |
| How a sound fades with distance | `loudnessAt` in `engine/audio/src/audio_module.cpp` |
| How sounds are played on the speakers | `engine/audio/src/speakers.cpp`, or add your own way to `Audio::outputs()` and name it in `makeAudio` |
| Which sound files can be read | `engine/audio/src/wav.cpp` |
| How many captions there are and how long they stay | the numbers at the top of `engine/captions/src/captions_module.cpp` |
| What captions look like | `engine/captions/src/caption_picture.cpp` |
| When footsteps and other sounds play | the part named Sounds in `engine/project/src/project_module.cpp` |
| Flat pictures over the game, such as text | `Rendering::setPicture` |
| How blocks turn | `engine/blocks/src/block_turn.cpp` |
| How hills and caves are shaped | `engine/blocks/src/landscapes.cpp` |
| How much of a world is drawn at once, and how fast new land appears | the numbers at the top of `engine/blocks/src/blocks_module.cpp` |
| How round trunks are shaped, and how thick branches are | `roundFaces` and `branchFaces` in `engine/blocks/src/block_kinds.cpp` |
| How thick thin walls are | `panelThick` in `engine/blocks/include/accursed/blocks/block_grid.hpp` |
| How many thin walls a block gives | `panelsOfBlock` in `engine/project/src/project_module.cpp` |
| How houses get thin walls | `makeThin` in `engine/building/src/makers.hpp` |
| Houses planned from their stairs, with basements and beds | `makeHouse` in `engine/building/src/makers.hpp`, and `stillOpen` in `rooms.hpp` |
| How far the player can dig and build | `buildReach` in `engine/project/src/project_module.cpp` |
| What is in the bar of the engine's window, and what opens first | `Place` and `go` in `engine/editor/app/main.cpp` |
| What the blank scene looks like | `showBlank` and `blankOrbit` in `engine/editor/src/viewport.cpp` |
| Base models, modes and tools in the model editor | see [the model editor](model-editor.md#for-modders) |
| What the Code window lists, which engine file it opens for each thing, and its colors for words | `engine/editor/src/game_code.cpp` |
| What is in the test world | `engine/editor/src/test_world.cpp` |
| How a game runs in the editor, with its modules and camera | `engine/editor/src/test_view.cpp` |
| How the Code window looks | `engine/editor/app/code_window.cpp` |
| What players can do, and the keys for it at first | `usualActions` in `engine/project/src/controls.cpp` |
| What an action does | `act` and `control` in `engine/project/src/project_module.cpp` |
| How keyboards are told apart | `markOf` in `engine/platform/src/windows_platform.cpp` and `linux_platform.cpp`, and `exactly` and `doneWith` in `engine/input/src/input_module.cpp` |
| Which controllers work | `engine/input/src/windows_controllers.cpp` and `linux_controllers.cpp`, or add your own reader to `Input::controllers()` |
| The settings that Escape opens | `engine/controls/src/controls_menu.cpp`, and its look in `menu_picture.cpp` next to it |
| Which keys are reported | `namesOfKeys` in `engine/platform/src/windows_platform.cpp` and `linux_platform.cpp` |
| The window's title and size | `WindowSettings`, passed to `makePlatform` |
| Tile size, depth limit and defaults for 2D, 2.5D and 3D | `engine/world/src/default_environments.cpp` |
| The demo's levels, colours and controls | `examples/window_demo.cpp` |

## Windows and Linux

What a module uses of the operating system is in files of its own, that start with `windows_` or `linux_` and do the same thing:

| What | Windows | Linux |
| --- | --- | --- |
| Window, keys and mouse (`engine/platform`) | Win32 | X11 |
| Graphics (`engine/rendering`) | `direct3d11_backend.cpp` | `opengl_backend.cpp` |
| Letters and picture files (`engine/rendering`) | GDI, WIC | Pango, libpng, libjpeg-turbo |
| Speakers (`engine/audio`) | XAudio2 | ALSA |
| Controllers (`engine/input`) | XInput | `/dev/input` |
| Questions of the launcher (`engine/launcher`) | Windows | zenity or kdialog |

Whoever adds another system writes these files for it, and sets `ACCURSED_SYSTEM` in the `CMakeLists.txt` at the top. A change to how one graphics backend draws belongs in the other as well. `.github/linux.sh` builds and tests everything on Linux after each push, and puts pictures of the sample games in the branch `linux-build`, to compare them.

## Adding or swapping a sub-module

Cameras, spaces, layouts, regions and lookups each sit on a shelf, by name. Add yours to the shelf, then ask for it by name. Nothing in the engine has to change:

```cpp
class CloseCamera final : public accursed::Camera { /* implement look() */ };

rendering.cameras().add("close-camera", [] { return std::make_unique<CloseCamera>(); });
rendering.show("my scene", "close-camera");
```

A new environment can bring its own physics too. Add its rules with `physics.addRules(name, ...)` and use that name in the environment's `physics` setting.

To play a game with scenes or models that are not in its files, give `makeProject` a function that returns `GameExtras`. In 3D, players walk away from the camera when they press up, so a camera that turns works right away.

A light with `towards` is a beam, and `angle` is how wide it is. Any object can carry lights. Call `rendering.setLights(scene, object, {light, light})` again to change them, for a lamp that flickers for example. `rendering.setDaylight({.color = color, .strength = 0.5})` can turn day into night while playing.

Rigging and Animation are modules of their own. `rigging.setRig(scene, object, rig, look)` gives an object joints, `rigging.turnTo(scene, object, facing)` turns it step by step, and `rigging.setPose(...)` bends it. `animation.setClip(clip)` adds an animation and `animation.play(scene, object, "wave")` starts it. `rigging.happen(scene, object, {.fall = 2})` lets a model fall from 2 meters, and `rigging.push(scene, object, speed)` gives its soft parts a blow. To use a physics solver of your own for soft parts, write a class based on `SoftSolver`, add it with `rigging.softSolvers().add("mine", ...)` and choose it with `rigging.useSoftSolver("mine")`.

A new kind of landscape works the same way. Write a class based on `Landscape`, which says what block is where, and add it with `blocks.addShape("islands", ...)` before the game starts. Scenes can then use `shape = islands`. The model editor does not know about shapes from mods yet.

To use another graphics system, write a class based on `GraphicsBackend` and pass a function that makes it to `makeRendering`. It only has to do two things: start on a window and draw a list of boxes and other shapes, with flat pictures over them.

### Actions of your own

`kernel.get<Input>().setAction({"wave", "Wave", {"v", "pad x"}})` adds an action that players find in the settings. Listen to `ActionChanged` for the moment it is pressed, which also says on which keyboard or controller, or ask `held("wave")` while the game runs.

## Adding something to game files

A `GamePart` gives text files new `[sections]`, new settings for objects and scenes, and something that happens every frame. The values, menus, particles and mods of the engine are all made this way, so any of them is an example. Write a class based on `Module` and `GamePart`, and add it with `kernel.get<GameParts>().add(*this)`:

```cpp
std::vector<std::string> sections() const override { return {"weather"}; }
void load(const GameData& game) override { /* read each [weather] */ }
void tick(double seconds) override { /* every frame */ }
```

A new command works everywhere at once: in buttons, rules, scripts, conversations and the console.

```cpp
kernel.get<Commands>().add({"rain", "rain <0 to 1>: how hard it rains", [this](const std::string& rest, const Doer&) { setRain(rest); }});
```

`addReader` does the same for words that stand for a value, such as `{weather}`.

These shelves take parts of your own by name: `Ai::minds()`, `Interface::painters()`, `Saves::storages()`, `Network::transports()`, `Rendering::cameras()`, `Audio::outputs()` and `Input::controllers()`. `Assets` takes importers, such as `addModelImporter(".obj", ...)`, and the same for pictures and sounds.

## A mod with C++ modules

A mod can bring modules in a DLL, so that neither the game nor the engine has to be built again. Link it with the engine's libraries, and build it with the same compiler and settings:

```cpp
#include "accursed/modding/native.hpp"
ACCURSED_MODULE { kernel.add(std::make_unique<MyModule>()); }
```

Put the DLL next to the mod's `mod.txt`, with `module = my-mod.dll`. [tests/test_mod.cpp](../tests/test_mod.cpp) is a whole one.

A DLL can do anything that the player can. That is why the engine asks before it loads one, and remembers the answer only for exactly that file. To take a yes back, delete its line in `allowed-modules.txt`, next to the program.

## Swapping a whole module

Write a class based on `Module` that provides the same contract, such as `"rendering"` 1.0, and offers the same interface in `start()`. Then add it to the kernel instead of the old one. If you add both, pick one with `kernel.choose("rendering", "your-module-name")`.

## Directions

`x` is right and `y` is up. `z` depends on the environment:

| Environment | What z means |
| --- | --- |
| 2D | Not used. `Look::layer` decides what is in front |
| 2.5D side view | Depth, from 0 (near) to 16 (far) |
| 2.5D angled view | Height above the ground, from 0 to 16. Here `y` runs along the ground, away from you |
| 3D | Depth, with larger numbers further from the starting camera |

## What is basic on purpose

- Everything is drawn as boxes and other shapes with flat sides, each in one color or with a skin. Only the 8 lights nearest to the player cast shadows, and there are none in 2D.
- Things that one sees through are drawn after the others, the furthest one first, going by their middle. Within one thing, such as a chunk of blocks, the sides are put in that order as well, again whenever the camera has moved half a block.
- Each box or shape is drawn on its own, which is simple but will be slow with many thousands of them. Worlds of blocks avoid this by drawing 16 x 16 x 16 blocks as one shape.
- The 3D camera does not turn or move out of the way, so hills and tunnels can hide the player.
- An object's look is kept by Rendering. It should move into World once objects can be made of parts.
- Every solid object is a box that does not turn, so a player who leans over still takes up the same room, and all moving objects weigh the same.
- Only Xbox controllers and ones that work like them can be used. The game does not pause while the settings are open.
- Only `.wav` files can be played, and walls do not make sounds quieter. There are no effects for sounds, such as an echo.
- Feet and hands do not reach for stairs or handles.
- When playing together, each computer moves its own player and is believed about that, so somebody with a changed program can cheat about where they stand. The host decides scene changes, blocks, panels, objects and shared values. When `[network]` leaves those settings out, guests may still change them, as games did before, and the host says which lines to add to lock that down. Nothing is encrypted, and there is no voice.
- Values that objects change by themselves, with `each second`, are not the same for everybody who plays together.
- Levels are loaded as a whole. Only worlds of blocks load a piece at a time.
- There is no input for touch screens.
- The engine's own window only runs on Windows. Everything else also runs on Linux.
- On Linux, a desktop with Wayland shows the game through XWayland, where several keyboards can look like one.
