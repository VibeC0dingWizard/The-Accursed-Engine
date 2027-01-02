# The engine's window and the model editor

The Accursed Engine is one program, `accursed_engine.exe`. It opens on a blank scene, and everything with a window of its own is a click away in the bar at the top.

![The blank scene that the engine opens with](images/start.png)

| In the bar | What it opens |
| --- | --- |
| Scene | A blank scene at first. Choose one of your scenes at the top left to [build it](#building-a-scene), or make a new one |
| Models | The model editor below, with its layers for models, textures, rigs and animations |
| Code | [The text behind everything](#the-code-of-anything) in the game. Shift+F11 does the same |
| View in editor | [A test world or a scene](#viewing-a-world-in-the-editor) to walk around in, with tools for sounds. F5 starts and stops it |
| Play game | The whole game, in a window of its own |
| Main menu | [What players see first](game-rules.md#a-main-menu-and-making-worlds), and which worlds they can make |
| Export | Makes [a program of your game](game-rules.md#giving-your-game-to-others) to give to players |
| Game | Which game you are working on. The last lines make a **new game** and open another one |
| Settings | Dark mode, captions and keys |

You can go back and forth as you like. The open model stays open, and so does text you have not saved.

## Building a scene

![Building a scene](images/scene-editor.png)

Choose a scene at the top left. **New scene** in the same list makes one, in 2D, 2.5D or 3D, with a landscape or a floor to start from.

**To add something**, choose it on the left and click where it should go. Each click adds one more, and Escape stops. The list has simple shapes, lights, the game's templates and every model you saved. Things land on the ground, or on top of what is under the mouse.

**To change something**, click it in the picture or in the list on the right.

| Key | What it does |
| --- | --- |
| Drag, or G | Move it along the ground. The colored handles go one way only |
| R | Turn it, in steps of 15 degrees |
| S | Make it larger or smaller |
| X, Y or Z after one of these | Only that way |
| Shift+D | Copy it, and move the copy |
| X or Delete | Take it away |
| Shift and click | Select one more, or leave it out again |
| B, and drag a box | Select everything in the box |
| A | Select everything |
| Ctrl+G, Ctrl+Shift+G | Make a group of what is selected, or take the group apart |
| The arrow keys | Move it one step |
| F, or the period key | Look at it |
| Hold Ctrl | Leave out the steps |
| Ctrl+Z, Ctrl+Y, Ctrl+S | Undo, redo, save |

The middle mouse button turns the view, with Shift it slides, and the wheel goes nearer.

On the right are the name, position, turn, size, body, color and what happens when a player touches it. **The scene itself** in the list has the colors of the sky and the daylight. **See the code** goes to the same thing in the scene's text file. That file keeps your notes and everything the editor does not know, so you can change a scene both ways.

A change that the game cannot use is taken back, and the line at the bottom says why. **View in editor** can play the scene right away, also before you save it.

**Several things** move, turn, grow, copy and go away together, and what you type on the right counts for all of them. Things in a group are always selected together by a click in the picture. The list still selects one of them alone.

**Locked** things stay as they are, and the mouse goes through them. That helps with a floor that is always in the way.

### Building by hand

In a scene with a landscape, the list on the left starts with its blocks or tiles. Choose one, and click or drag in the picture to build. Hold Shift to dig, or choose **Dig**. R turns the block in 3D.

**Build** at the top says what a drag makes: one block after the other, a filled box, walls around a place, or a ball. While you drag a box or walls, the mouse wheel makes them higher. Each drag is one step to undo.

**Save what I built...** turns something into a building. Drag over it, and give it a name. Only what you built or dug by hand is taken along, and not the ground. It is then in the list to put down again, and [landscapes can grow it](game-rules.md#trees-houses-and-biomes) too.

In a game where every world has another seed, the hills change and what you built stays at its height. Use `seeds = no`, or make a building of it and let the landscape place that.

In the 2.5D and 2D kinds, things move the way that environment does.

## The model editor

The model editor makes the players, enemies, items, blocks and tiles for a game, with no code. Each model is a set of parts. A part starts as a box or another simple shape, and can be edited into any shape. The tools and their keys work like Blender's.

![The model editor](images/model-editor.png)

## Starting

Press **Models** in the bar. It opens with an empty scene.

![The editor with an empty scene](images/empty-scene.png)

**To open something you saved**, double-click its picture under **Saved models**. The list has every player, enemy, item, block and tile of the game. **Empty scene** closes the model again.

**To use a model from another program**, press **Import...** and choose an `.obj` file. Blender and most other 3D programs can export those. Its shapes, colors and names come along, and one picture for each material, made smaller when it is larger than 256 pixels. Bones and animations do not, because OBJ files have none. Give it a **Type** and press **Save**, and from then on it is a model like any other. Keep the `.mtl` file and the pictures in the same folder, or the colors are missing.

![A lamp from an OBJ file](images/AI_import.png)

**To make something new:**

1. Under **Make a**, choose Player, Enemy, Item, Block or Tile.
2. Under **Start from**, double-click a base model. The number at the end of its name is how many parts it has. `AI_` in front means that it was made by AI. What you save gets the name you give it. `AI_Block_Base_Model_6` has a head, a torso, two arms and two legs.
3. Change it, type a name at the top right and press **Save**.

Models are saved in the `models` folder of the game chosen under **Game** in the bar. The list has the games in the nearest `games` folder, and **Another game...** opens any other `game.txt`. The editor remembers your choice for next time, in `editor-settings.txt` next to the program.

**Made something as the wrong type?** A block that was made as a player, for example, can be changed in two ways:

- **While it is open:** choose another **Type** under its name, and press **Save**. With the same name it moves to the new type. With a new name, the old one stays as well.
- **From the list:** right-click it under **Saved models** and choose **Move to another type**.

Its picture goes along, and so does every `model = ...` in the game's files that names it. A block or tile has to stay inside its own space of 1 x 1 x 1 meters. A model that sticks out of that but would fit is moved inside.

To build with a block, the game also needs a few words about it. See [worlds of blocks and tiles](making-a-game.md#worlds-of-blocks-and-tiles).

One unit is one meter, which is one block or tile. The full block is 1 x 1 x 1 meters, the full tile is 1 x 1 meters, and every base player is 2 meters tall. The front of a model faces you in the **Front** view.

## Tools

| Tool | What it does |
| --- | --- |
| Move | Drag a part to move it, or drag a colored handle to move it in one direction |
| Rotate | Drag a part to turn it, or drag a colored ring to turn it around one direction |
| Resize | Drag a side of a part to stretch it. Looking straight at a part, drag near an edge |
| Paint | Pick a color, then click parts |

- **Step** sets how far each drag jumps. A step of 1/16 block matches one pixel of a 16 by 16 block. **Free** turns the jumps off.
- **Add** adds the shape chosen next to it: a box, cylinder, cone, ball or wedge.
- **Copy**, **Mirror** and **Delete** work on every selected part. Mirror adds the same part on the other side, so you only need to make one arm.
- Hold Shift and click to select several parts. The boxes on the right show the last one.
- The boxes on the right take exact numbers. Turn is in degrees.
- **Transparency**, below the colors, is how much one sees through the selected parts, from 0 to 100. It is for glass, ice and water, for example. Such parts cast no shadow, and between two blocks of the same kind one sees no sides.
- Drag the background, or use the middle or right mouse button, to turn the view. Hold Shift to slide it instead. The wheel zooms.
- **Grid** shows the floor. One square is one block. Red is left and right, blue is front and back, and green is up and down.

## The right-click menu

Right-click the picture for a menu, as in Blender. It selects what you clicked, unless that was already selected, and shows what you can do with it. The key that does the same is next to each line.

![The menu of a part](images/right-click-menu.png)

- **On a part:** edit its shape, paint its skin, move, rotate, scale, duplicate, mirror, rename, delete and more.
- **While editing a shape:** the tools for the selected points, edges or faces.
- **In the texture layer:** pick the color or fill right where you clicked, or insert a grid on that face.
- **In the rig and animate layers:** their tools, and what can be done with the pose.
- **With nothing selected:** add a shape or change the view.
- **On the lists:** the names under **Parts** have the same menu. Those under **Saved models** can be opened, shown next to the open model, moved to another type, or found on your computer.
- **Layer** goes to another layer.
- **See its code** shows the text behind a part, a model or the game. See [the code of anything](#the-code-of-anything).

Holding the right button and dragging still turns the view. The menu key on the keyboard opens the menu too.

## Dark mode

The editor starts in dark mode. To make it light, press **Settings** at the top right and choose **Dark mode** to turn it off. The editor remembers your choice for next time. If you chose a color for title bars in Windows, the title bar keeps that color.

## Keys, as in Blender

Press a key, move the mouse, then click to finish. A right click or Esc puts everything back.

| Key | |
| --- | --- |
| G, R, S | Move, rotate, scale what is selected |
| then X, Y or Z | Only in that direction. With Shift, in every direction but that one. Unlike in Blender, **Y is up** |
| then a number | An exact amount, such as `G` `X` `1.5` `Enter` |
| Shift+D | Copy the parts and move the copies |
| A, Alt+A | Select everything, or nothing |
| B | Drag a box around what to select |
| X or Delete | Delete |
| Tab | Start or stop editing the part's shape |
| 1, 3, 7 on the number pad | Look from the front, the side or the top. With Ctrl, from the opposite side |
| 5 on the number pad | Turn perspective on or off |
| . and Home | Look at what is selected, or at everything |
| Ctrl+S, Ctrl+Z, Ctrl+Y | Save, undo, redo |
| Ctrl+C, Ctrl+V | In the texture layer: copy the paint of the face under the mouse, and paste it on another |
| Ctrl+D, Ctrl+M | Copy next to it, mirror |
| F2 | Rename the part |
| Shift+F11 | Go to the code |
| F5 | View a world in the editor |

## Editing a shape

Select a part and press **Edit shape** or Tab. Then choose **Points**, **Edges** or **Faces** (keys 1, 2 and 3), click some, and use the tools above on them. These work only here:

| Tool | Key | What it does |
| --- | --- | --- |
| Extrude | E | Pulls new sides out of the selected faces or edges |
| Inset | I | Makes a smaller face inside each selected face |
| Loop cut | Ctrl+R | Cuts all the way around. Point at an edge, and turn the wheel for more cuts |
| Subdivide | | Cuts each selected face into smaller ones |
| Bevel | Ctrl+B | Cuts the selected edges off, or those around the selected faces. Turn the wheel to make them round |
| Knife | K | Click where a cut starts and where it ends. It snaps to corners and to the middle of edges |
| Merge | M | Makes one point of everything selected, in the middle |
| Merge close | | Joins points that are less than 1 centimeter apart: the selected ones, or all of them when nothing is selected |
| Separate | P | Makes the selected faces a part of their own |

For example, to put a spike on a box: select its top face, press I and click, press E and click, then press S and make it small.

![Cutting a face with the knife](images/AI_knife.png)

The knife cuts the faces that you see under the line, each from one side to the other. Press C before the second click to cut through the back as well.

**Join** makes one part of several. Select them with Shift, the one that should keep its name last, and press **Join** or Ctrl+J outside of Edit shape. Their paint comes along, but its layers become one, and parts with another color get grids in that color. Joining does not close the space between them. To do that, make their edges meet, and use **Merge close**.

### Smooth

**Smooth** makes the light go softly over a part, so that a ball looks round instead of made of flat pieces. Edges sharper than 50 degrees stay sharp. It only changes how the part looks, not its shape, and it works in 2D, 2.5D and 3D.

### A mirror that keeps working

The list next to **Smooth** keeps two sides the same while you work:

- **Both halves alike** is for a part in the middle, such as a head. Whatever you do to its left half also happens to its right half, and the other way around. When you turn it on, the half you selected something in is kept. With nothing selected, that is the half on the side of the red handle.
- **Copy on other side** is for parts that come in pairs, such as arms. Shape, place, turn, color and paint of the two stay mirror images, whichever one you change. A part with left or right in its name uses the one with the other name if there is one, and that one then becomes like the selected part.
- **No live mirror** lets go again. Both sides stay as they are.

The **Mirror** button makes a copy on the other side just once.

### Sculpting

![Shaping a box with a brush](images/AI_sculpt.png)

**Sculpt** shapes a part with a round brush, as if it were clay. A brush can only move points that are there, so press **More detail** a few times first. Each time cuts every face into smaller ones.

| Brush | What it does |
| --- | --- |
| Pull out, Push in | Raises the surface, or presses it in |
| Smooth | Evens out bumps. Holding Shift does this with any brush |
| Flatten | Makes a flat place |
| Grab | Takes hold of the surface and pulls it along with the mouse |

The brush stays the same size on the screen, so zoom in for small details. Each stroke is one step to undo. Esc goes back, and Tab goes to the points. With **Both halves alike** on, the brush works on both sides at once.

More points take more work to draw, so a part stops taking more detail at about 6000 faces. For blocks and tiles that fill a world, stay far below that.

### Clothes, hoods and cloaks

Clothes made of flat boxes around a figure look like boxes. These habits help:

- **Start from a figure with good proportions**, such as `AI_villager_woman` in `block-worlds`, and give it new clothes. Arms and legs in two parts bend when it walks.
- **Make a shirt or trousers from the body.** Copy the torso, keep the rings you need, and make them about 1 centimeter larger. The cloth then follows the body, and nothing sticks out of it.
- **Do not pull single points far out.** One moved point gives a spike. Move whole rings, or make a shape of its own with 16 points or more around it.
- **Make a hood as an arch** that goes over the head from one side to the other, with a thickness of 2 or 3 centimeters, and not as five flat boards.
- **Let a cloak get wider to the bottom**, bend around the back, and move in and out by 2 centimeters for folds.
- **Use one bright color for the edges**, such as gold on a purple cloak. Very dark colors next to each other hide the shape.
- **Look from the front, the side and the back, and while it walks.** Most mistakes only show from the side.

`games/village/tools/AI_make_people.pl` makes `AI_hooded_wanderer_2` and `AI_block_woman_2` this way. If a part looks dark from outside, its faces go around the wrong way: turn their points around.

## Painting skins

Press **Texture** under **Layer** on the left. The tools for shapes make way for a brush, and dragging on the model now paints.

![Painting a skin](images/skins.png)

Every part has its own skin, made of pixels:

| Part | Pixels at first | Can be changed to |
| --- | --- | --- |
| A cube, such as a full block | 16 x 16 on each side | 8, 16, 32 or 64 |
| Any other box, such as an arm | 32 x 32 on each side | 8, 16, 32 or 64 |
| A box in a tile | 8 x 8 on each side | 8, 16, 32 or 64 |
| Any other shape | 256 x 256 or more for the whole part | 128 to 2048 |

The sides of a box are called **front, back, top, bottom, left and right**. Left is the side of the left arm. The names and the lines between pixels are drawn on the part until you turn off **Guides**. The panel on the right shows all six sides flat, and you can paint there as well.

Balls, cylinders and other shapes have no such sides. There you paint straight onto the surface with a round brush. It crosses from face to face, and does not reach through to the back of something thin. To paint sharp pixels on them instead, insert grids.

### Grids on any face

A grid gives one face of a shape its own pixels, just like the side of a block.

![Grids on the faces of a shape](images/face-grids.png)

- **In the texture layer:** press **Insert grid** (or T) and click a face. Hold Shift and click to give every face one.
- **While editing a shape:** select one or more faces and press **Insert grid**. Faces that lie flat next to each other share one grid. You are then in the texture layer, ready to paint.
- Grids start at 16 x 16, or 8 x 8 for tiles. Pick another size from **Pixels**, or type any **Width** and **Height** from 1 to 256, such as 8 and 24. Press Enter, or click a face, to use what you typed.
- A new size is for the grid with the yellow border, which is the last one you clicked. When there is none, it is for the next grid you insert.
- Each grid is stretched to fit its face. On a face that is not a rectangle, the grid covers the smallest rectangle around it.
- The panel on the right shows that grid flat, and you can paint there too.
- **Remove** takes the grid with the yellow border off again.

![A block with a grid of 8 x 24 on each side](images/grid-size.png)

Grids keep their pixels when you cut, extrude or mirror the shape. New walls from an extrude start without a grid.

| Tool | Key | What it does |
| --- | --- | --- |
| Brush | B | Paints with the chosen color |
| Erase | E | Brings back the part's own color |
| Fill | G | Fills a patch of one color on a box or a grid. Elsewhere, the whole part except its grids |
| Pick | I | Takes a color from the model, then goes back to the brush |

- **Brush size** counts pixels on a box or a grid. On other shapes, 32 is one meter wide.
- **Strength** mixes the paint with what is there. **Soft** fades the brush out at its edge, on shapes that are not boxes.
- **Paint one face** can be changed to **Matching, this part** or **Matching, all parts**. See [Copying paint between faces](#copying-paint-between-faces).
- **Both sides** paints the other half of the model at the same time.
- **Width** and **Height** also work on a box. A size that is not in the **Pixels** list gives each of its six sides a grid of that size. You can then change each side on its own, but the sides no longer have names.
- **Pixels** changes how detailed the part is. Fewer pixels lose detail that more pixels do not bring back, except with Undo.
- Drag the background, or use the right mouse button, to turn the view.

### Lines and boxes

The list next to **Remove** chooses what a drag draws on a face with pixels: **Free hand** (B), a **Line** (L), a **Box** (U) or a **Filled box** (Shift+U). It shows while you drag, stays on the face where it began, and works with Erase as well.

### Turning and flipping a face

Point at a face and press **R** to turn its paint a quarter, **F** to flip it left to right, or **Shift+F** to flip it upside down. A face that is not square turns halfway. These are in the right-click menu too, and also change the faces that are [painted together](#copying-paint-between-faces).

### Copying paint between faces

This works on the sides of a box and on grids, with the glow as well.

**Copy and paste:** point at a face and press **Ctrl+C**. Point at another face and press **Ctrl+V**. Both are also in the right-click menu, and you can point at the flat sides on the right too.

- What you copied stays copied when you open another model.
- A face with another number of pixels gets the picture fitted to it. Fewer pixels lose detail.
- A face of a shape that has no grid yet gets one with as many pixels as the copy.

**One face to all that match:** right-click a face and choose **Put this face on all that match**.

**Painting them together:** choose what to paint in the list next to **Guides**. The brush, Erase, Fill and Ctrl+V then change all matching faces at once.

| Choice | What a stroke paints |
| --- | --- |
| Paint one face | Only the face you paint on |
| Matching, this part | Also the matching faces of the same part, such as all six sides of a block |
| Matching, all parts | Also the matching faces of the other parts, such as both arms |

![Painting all six sides of a block at once](images/matching-faces.png)

Faces match when they have as many pixels both ways, and are about as wide and as high, give or take 5%. Only new paint is shared, so what was already different stays different.

### Layers of paint

![A block with three layers of paint, a stamp and raised metal](images/AI_paint_layers.png)

A part can have up to 16 layers of paint, like clear sheets on top of each other. The list is on the right, with the top one first. You paint on the layer that is chosen there, so a scratch or a sign can be changed later without touching what is under it.

| Button | What it does |
| --- | --- |
| New | Puts an empty layer above this one |
| Copy | Makes a second one with the same paint |
| Merge | Joins it with the one below |
| Delete | Takes it away, with its paint |
| Up, Down | Changes which one lies on top |
| Shown | Hides it, or shows it again. A hidden layer cannot be painted on |
| The percentage | How strong its paint is. At 50% you see half of what is under it |

Type in the box under the list to give a layer a name. **Erase** and **Clear skin** only change the chosen layer. **Pick** takes the color that you see. Games only use how all layers look together, so more layers do not make a game slower to draw.

### Materials and height

Choose what the paint is made of before you paint:

- **Material** is plain, shiny, like glass, or metal. Shiny paint shows the lights as bright spots, and metal also shows a little of the sky and the ground in its own color.
- The list next to it makes pixels **raised** or **sunken**, so their edges catch the light. The shape itself stays the same.

Plain and Level paint them away again. Both are seen in 3D and 2.5D, and not in flat 2D pictures.

### Patterns and stamps

A **pattern** makes the color lighter and darker as you paint or fill: speckled, bricks, planks, checks, stripes or dots. It lines up across a face, so you can stop and go on later.

A **stamp** is a small picture. Choose one in the list and click a face with a grid to put it there. To make your own, right-click a painted face and choose **Keep this face as a stamp**, or put any .png picture of at most 256 x 256 pixels in the folder `stamps` of your game. Clear pixels leave what is under them. **The copied face** in the list uses what you copied with Ctrl+C.

### Glowing paint

Painted pixels can glow and light up what is around them. Choose how under **Glow** before you paint:

![A box with glowing paint, seen in the dark](images/glowing-paint.png)

| Glow | What the pixels do |
| --- | --- |
| No glow | Nothing. Painting with this over glowing pixels takes their glow away |
| Glowing light | Shine all around, like a lantern |
| Directional light | Shine one way, like a flashlight: **straight out** of the side they are on, or **up, down, left, right, front** or **back**. Left and right are as you see them in the Front view. The light turns along with the model |

- **See it in the dark** shows the model at night, on a floor, so you can see its light.
- The color of each painted pixel decides the color of its light. A red and a blue pixel next to each other give a red and a blue light. Bright colors give more light than dark ones.
- **Light strength** and **Reach** are for all glowing pixels of the part. Strength 2 is twice as bright, and reach is how many meters the light goes.
- **Fill** makes the whole patch glow. **Erase** takes away the paint and its glow. **Pick** takes over both.
- In the panel on the right, glowing pixels have a yellow line around them, or a blue one if they shine one way.
- Pixels of a part with about the same color that glow the same way share one light, from the middle of them. For two separate lamps of one color, use two parts. A part has at most 8 lights. With more colors than that, the ones with the fewest pixels blend with the most similar ones.

A skin stays in place when you change the shape later. When you edit the shape of a painted box, its six sides become grids, so they stay sharp. They no longer have names such as front and top.

**Inventory** shows the picture for an inventory: the front side of a block or item. For a model with several parts, it is the whole model seen from the front. Games do not have an inventory yet, so for now this is only shown here.

## Rigging

Rigging decides how a model bends. Press **Rig** under **Layer** on the left.

![An arm that is bent to try its joint](images/rigging.png)

1. Open a model and press **Rig it for me**. Every part gets a **joint**, which is a blue dot where it bends. A line shows which part carries it.
2. Drag an arm or a leg. It bends around its joint, and everything it carries goes along. This is only to try it. **Stand straight** puts it back.
3. If something bends in the wrong place, press **Move joints** and drag its blue dot. **Top**, **Middle** and **Bottom** put the joint of the chosen part there, and **Usual** puts it where the engine would.

Press **Save** when you like it. The joints are saved with the model.

Animations find parts by their names. If you made your own model, its parts may be called something like `box 3`. Click the part and choose what it is under **This part is**, such as `left arm`. That gives it the right name and joint.

- **Attach:** drag a part onto the one that carries it, such as a hat onto the head. **Goes along with** does the same with a list.
- **Step** sets how far a joint jumps while you drag it. The three boxes under **Joint** take exact numbers, in meters.
- **See it move** plays an animation, and says how many parts of the model it moves.
- **See it turn** faces the model up or down, around and leaning, in the steps of 1.5 degrees that players and NPCs use. Up stops at 90 and down stops at 270.
- **Undo** works for all of this, apart from bending, which changes nothing.

### Tails, tentacles and other chains

A chain is a row of joints where each one carries all the ones after it. The first one goes along with the part that carries it, such as the body. Bending one joint takes the rest along, but they do not bend themselves unless you say so.

- **One long part:** click it, press **Chain...** and choose how many joints it should have, from 2 to 12. It is cut into that many pieces and keeps its skin. The base is the end where it is attached.
- **Parts that are there already:** click the one at the base, then the next ones in order while holding Shift. Press **Chain...** and choose **Make a chain of these parts**.

The pieces get names such as `tail`, `tail joint 2` and `tail joint 3`, and **Rig it for me** finds the chain again by those names. You can move the joints and attach other parts to any piece, so a chain can have branches.

### Joints that bend with each other

Click the joint that should lead, then the others while holding Shift. Choose how they bend in the list above the picture:

- **Each joint on its own** is the usual way. No joint bends another one.
- **Together, like a fist:** all of them turn as far as the first one, at the same moment.
- **In a wave, like a fish tail:** each joint does what the first one does, a little later than the one before it. Held still, it has the shape of an S.

Then drag the first one. The others copy it on top of their own bending, so you can still change one of them by itself, such as a finger that is a bit straighter. In the Animate layer you only make keys for the first one.

![A hand that makes a fist](images/fist.png)
![A tail that moves in a wave](images/chains.png)

A part named `tail` that is split, or whose pieces have the names above, flows in a wave from the start. It does so when the model stands and walks. Any other part begins with each joint on its own. Under **Enemy**, `AI_Block_Base_Hand_15` and `AI_Block_Base_Lizard_11` are examples to start from.

## Animating

Press **Animate** under **Layer** to make a model move.

![Making a wave with keys](images/animating.png)

1. Drag an arm or a leg to bend it. That makes a **key**: a time when something is bent.
2. Move the slider above the picture to a later time, and bend it another way.
3. Press **Play**, or Space. The model moves smoothly from key to key.
4. Give the animation a name and press the **Save** next to it. Use it in a scene with `animation = ` and that name.

- **Animation** opens one that is there already. When you change `walk`, `stand`, `jump`, `fall` or `wave` and save it with the same name, your game uses yours instead of the one that comes with the engine.
- **Keys** lists the times when something is bent. Click one to go there. The buttons **<** and **>** go to the one before and after.
- **Copy pose** and **Paste pose** bend everything the same way at another time. **Stand straight** makes a key where nothing is bent, and **Delete key** removes one.
- **Seconds** is how long it takes. A shorter time squeezes the keys when they would not fit.
- **Repeat** starts it over at the end. Then the start and the end are always the same pose, so it goes around without a jump.
- **Undo** and **Redo** work for the animation here, and Ctrl+S saves it.

One animation works for every model with parts of the same names. Bending turns a part the way you look at it, so turn the view to the **Side** to swing an arm forwards. Animations are text files, and [can be written by hand](making-a-game.md#animations) as well. Moving a part away from its joint can only be done there.

### Physics

In the Animate layer, press **Physics** to say what each part is made of, and to let the model fall or get hit. **Paint** is for parts that are only soft in some [spots](#painting-physics), and **Keys** goes back to bending parts.

![A figure of jelly is hit by a ball](images/AI_physics.png)

1. Click a part, or choose it under **Parts**. Hold Shift for more.
2. Choose what it is made of. The three sliders below change that further.
3. Let it fall from a height, or let a heavy ball hit it.
4. Press **Play**, or move the slider above the picture to see any moment.

| Slider | At 0 | At 100 |
| --- | --- | --- |
| **Softness** | Firm, and never bends | So soft that only a puddle is left |
| **Springs back** | Keeps every dent, like clay | Takes its own shape again |
| **Wobble** | Is still at once | Goes on wobbling for a long time |

**One ripple for each step** makes a soft part keep still, except for one ripple that goes up through it each time a foot comes down or the model lands. A harder landing gives a larger ripple, and so does a softer part. It then does not use **Springs back** and **Wobble**. This works with any animation in which the body goes down a little with each step, like the walk that comes with the engine. A fall or a ball still squashes the part as usual, and so does hanging it on something that swings.

**Its joint is** says how a part is held. A stiff joint does what the animation says. A springy one follows it late and swings on, such as an antenna or long hair. A loose one hangs down, such as a rope or an arm of someone who fell asleep. When the model falls, make its joints loose to let it collapse.

Up to about 75, a soft part keeps its shape and jiggles around it: rubber is 30, flesh 49 and jelly 70. Above that it sinks down more and more, until it is a puddle on the ground at 100. Firm parts that sit on it, such as eyes, stay on top.

![The same figure with a softness of 0, 70, 85, 95 and 100](images/AI_softness.png)

Physics works on top of the keys, so a walking figure with a soft belly wobbles with every step. What the parts are made of is saved with the model. The fall and the ball are saved with the animation, so press both **Save** buttons.

Only the parts that you choose are soft. All others keep following the animation exactly. In the game `block-worlds`, open these to see how it is done, or start its scene `jiggle` to watch them:

![A slime, a brute and a villager in a game](images/AI_jiggle.gif)

- **AI_slime:** its whole body is soft, and a ripple goes up through it each time it lands. It [hops](making-a-game.md) to get around, and its eyes and mouth are hard parts that sit on it.
- **AI_brute:** its double chin is soft. Its belly and torso are one smooth part, painted soft in front and firm at the back and the shoulders. Each step sends one ripple up through both, and so does something that runs into it.
- **AI_villager_woman:** her thighs, belly and chest are painted a little soft, and the rest of her body and legs is firm.

To make only a region jiggle, paint it. Or make it a part of its own, and attach it to the part behind it in the Rig layer, with its joint where it is fastened.

Parts of one model go through each other, and a loose joint can turn any way, also where a real elbow would stop.

### Painting physics

Press **Paint** in the Animate layer to give each spot of a part its own softness and wobble. The model is then shown in colors: blue is 0, green is 50 and red is 100.

![The belly, chest and thighs of a villager are painted](images/AI_physics_paint.png)

1. Choose whether the brush paints how soft a spot is, or how much it wobbles.
2. Set the amount. 60 is a good start for a belly.
3. Drag over the spots that should move. They need no parts of their own.
4. Press **Play**. A press on the model goes back to the paint.

- **Each touch** says how much of the color stays each time the brush passes.
- **Smooth**, or holding Shift, makes the edge of a spot softer, so that it moves more naturally.
- **Both sides** paints the other half of the model as well.
- **Fill the part** gives the whole part the same amount, and **Clear paint** takes the paint away.

A painted part does not use the sliders for softness and wobble of the Physics page, but it does use **Springs back**. Spots that are blue follow the animation exactly. The brush also reaches a little under the surface, as deep as it is wide. Paint makes no puddles: at 100 a spot is only very floppy. Each part holds 9 values in each direction, so details that are smaller than an eighth of the part cannot be painted.

## Comparing sizes

A model is shown alone at first. **Next to** puts it beside a plain block, a plain tile or any model you have saved, or stands it in one of your scenes where the player starts.

## Viewing a world in the editor

**View in editor**, or F5, runs the game right in the engine's window. It asks what to view:

- **This scene, as it is now**, when one is open in the Scene place. It does not have to be saved.
- **Whole game**, from its main menu or its first scene.
- **A test world**, in 3D or 2D, by day or at night. It has one of everything in the game: its items, blocks, characters, enemies and other templates, and each animation. There are also crates to push, a ball that bounces, steps to climb and a coin to pick up. At night there are colored lights. Nothing is added to the game's own files.
- **One of the game's scenes.**

![The test world](images/test-world.png)

The model you are working on is in it too, also when you have not saved it. A player model is the one you play, and anything else stands right in front of you.

| Key | What it does |
| --- | --- |
| WASD or the arrows, Space | Walk and jump |
| Mouse, 1 to 9, R, T, F | Dig, build, choose a block and turn it |
| Q and E, or drag with the middle button | Turn the camera in 3D |
| Wheel | Zoom |
| C | Turn captions on or off |
| Escape | Open the [settings](making-a-game.md#keys-and-controllers), to change keys or the default keyboard |
| F5 | Stop |

Everything really runs, so what works here works in the game. When a file of the game is saved, such as in the Code window, the world starts again with the change. **Stop viewing** or F5 goes back to where you were, and going anywhere else in the bar stops it too. There is no test world for 2.5D, but the 2.5D scenes of a game can be viewed.

### Testing sounds

While you view a world, the row of tools above it is for sounds:

- **Sound** chooses one of the game's sounds.
- **Volume** sets how many meters away it can be heard, right while the game runs. To keep it, write the number in the game's text, as the line at the bottom says.
- **Captions** turns captions on or off, also for the next time. It is in the Settings menu as well.
- **Show range** draws a yellow ring around everything that makes the chosen sound, for a few seconds after each time it plays. Past the ring it cannot be heard. Sounds of digging and building have no ring.

![Testing how far a sound reaches](images/sounds.png)

Captions tell more here than in a game: how far away each sound is, how far it reaches, and how loud it is for you. Sounds that are too far away are listed in gray. The test world has a yellow box to the right of the player that makes a test sound all the time. None of this needs sound files. [Sounds](making-a-game.md#sounds) explains how to add your own.

## The code of anything

Everything in a level is made of text, and the **Code** button shows it. Shift+F11 does the same, and so does **See its code** in the right-click menus.

![The Code window](images/code-window.png)

The list on the left has the whole game: its scenes with their environment, landscape, objects, players, NPCs and lights, and also its templates, blocks, models and animations. Choose one, and the lines that make it stand out on the right. Under each thing are links to what it uses, such as the template of an NPC and the model of that template. **Back** returns to where you were, and the box above the list searches it.

- **Changing it:** type in the text and press **Save** or Ctrl+S. Saving checks the whole game. When there is a mistake, the window says what is wrong and goes to the line. The text is saved also when it has a mistake, so nothing you typed is lost.
- **Seeing it:** the open model, and a terrain chosen under **Next to**, change when you save. So does a game that is running.
- **How the engine does it** opens the C++ file that makes this kind of thing work. The list also has the engine's most useful files at the end. They can only be looked at here, because the engine has to be built again after a change. They are there when the editor is somewhere inside the engine's own folder.
- **Open in text editor** uses the program that Windows opens the file with, such as Notepad++.

A model with changes that are not saved yet shows its code to look at. Save the model to change its code.

## Using a model in a game

Name it in a scene or a template:

```
[object player]
model = player/hero
controls = player
```

The object's size comes from the model unless you set `size`. That changes only the space it takes up, and does not stretch the model. If the game is open, it updates when you save.

## For modders

- **More base models:** put model files in `base-models`, in the folder for their mode. A game can also have its own `base-models` folder.
- **More modes:** add a line to `modelKinds()` in [model_editor.cpp](../engine/editor/src/model_editor.cpp) and a folder of base models with the same name.
- **More shapes to add:** add a line to `shapeKinds()` in [mesh_tools.cpp](../engine/editor/src/mesh_tools.cpp). The tools that change shapes are in the same file.
- **Shapes in model files:** a part can have `points` and `faces`. Points go from -0.5 to 0.5 and are stretched to the part's size. Each face lists its points by number, starting at 0.
- **Skins in model files:** a model's skins are in one picture next to it, such as `hero.png` next to `hero.txt`. You can change it in any paint program that keeps transparency. In the model file, `skin = 0, 64, 32` means that a part's skin starts 0 pixels from the left and 64 from the top, with 32 x 32 pixels on each side. A box has its sides in two rows: front, back, top, then bottom, left, right.
- **Grids in model files:** `grids = 0, 64, 16` means that the part's first grid starts 0 pixels from the left and 64 from the top of the picture, with 16 x 16 pixels. `grids = 0, 64, 8, 24` is 8 pixels wide and 24 high. `grid faces = 2, 0, 0, 0, 1, 0, 1, 1, 0, 1` puts grid 0 on face 2, followed by where each corner of the face is in the grid, from 0 to 1. Both start counting at 0, and `;` separates several. Grids are made in [face_grids.cpp](../engine/project/src/face_grids.cpp), and the tools for them are in [grid_tools.cpp](../engine/editor/src/grid_tools.cpp).
- **Glow in model files:** `skin glow = 32` means that the glow of the part's skin is in the same picture, 32 pixels below its colors. `grid glow` does the same for grids. Each kind of glow has its own color there: white is all around, yellow is straight out, green is up, magenta is down, red is left, cyan is right, blue is front and orange is back. `glow strength` and `glow reach` set the light. How it is made from the pixels is in [glow.cpp](../engine/project/src/glow.cpp).
- **Materials in model files:** `skin material = 64` and `grid material` work the same way as the glow. In that part of the picture red is how shiny a pixel is, green is how much it is metal, and blue is its height, with 128 for level.
- **Layers in model files:** `layer 1 = Base` names the bottom layer. `layer 1 skin = 0, 128` says that its pixels are 0 to the right and 128 below those of the skin, and `layer 1 grids` does that for grids. `shown = no` and `strength = 0.5` go with it in the same way, such as `layer 1 shown = no`. When you change the skin itself in a paint program, those pixels get a layer of their own called Changed outside. This is in [paint_layers.cpp](../engine/project/src/paint_layers.cpp).
- **More materials, patterns and stamps:** add a line to `materialKinds()` or a case to `patterned()` in [skin_tools.cpp](../engine/editor/src/skin_tools.cpp). Pictures in `base-stamps` are stamps for every game.
- **Smooth and mirrored parts in model files:** `smooth = yes`, `symmetric = yes` for both halves alike, and `mirror of = left arm` for a part that follows another.
- **Joints in model files:** `joint = 0, 0.375, 0` is where a part's joint is, measured from the middle of the part, and `attached to = torso` is the part it goes along with. `bends with = tail` makes it copy the bending of another part, and `bend style` is `together` or `wave`. Without these, they are made from the names, in [joints.cpp](../engine/project/src/joints.cpp). The Rig layer is in [rig_layer.cpp](../engine/editor/src/rig_layer.cpp).
- **Skin tools:** what a brush does is in [skin_tools.cpp](../engine/editor/src/skin_tools.cpp), and how the mouse uses it is in [skin_layer.cpp](../engine/editor/src/skin_layer.cpp). The number of pixels each part starts with is in [skin.cpp](../engine/project/src/skin.cpp).
- **Rig and animate layers:** bending with the mouse is in [rig_layer.cpp](../engine/editor/src/rig_layer.cpp), and what happens to the keys is in [clip_editor.cpp](../engine/editor/src/clip_editor.cpp), and how a part is split into a chain is in [chain_tools.cpp](../engine/editor/src/chain_tools.cpp). Physics is in [soft.cpp](../engine/rigging/src/soft.cpp), and what a part can be made of is `usualSubstances` in there. The brush for it is in [soft_paint.cpp](../engine/editor/src/soft_paint.cpp). A new layer gets its button from `layerNames` in [main.cpp](../engine/editor/app/main.cpp).
- **The scene editor:** what the mouse does is in [scene_view.cpp](../engine/editor/src/scene_view.cpp), how the text file is changed is in [scene_text.cpp](../engine/editor/src/scene_text.cpp), and the lists and boxes are in [scene_window.cpp](../engine/editor/app/scene_window.cpp). What can be added is in `thingsToPlace`.
- **New games and scenes:** the kinds to start from are in [game_maker.cpp](../engine/editor/src/game_maker.cpp).
- **Places in the bar:** the top of [main.cpp](../engine/editor/app/main.cpp) says how to add one, such as a window for a module of your own.
- **Tools:** what the mouse and the keys do is in [viewport.cpp](../engine/editor/src/viewport.cpp). The window itself is in [main.cpp](../engine/editor/app/main.cpp).
- **Menus:** the lines of the right-click menu are in `showMenu` in [main.cpp](../engine/editor/app/main.cpp), and what they do is in `command`.
- **Importing other kinds of files:** write a function like `readObj` in [importers.cpp](../engine/project/src/importers.cpp), and give it a line in `modelImporters`. The Import button and the games then know it too.
- **Colors of dark mode:** change `darkColors` in [theme.cpp](../engine/editor/app/theme.cpp).

## Not built yet

- **More of Blender:** modifiers other than the mirror, and more sculpting brushes.
- **Importing:** glTF and FBX files, and bones and animations from other programs.
- **Landscapes:** a window for the settings of [block and tile worlds](making-a-game.md#worlds-of-blocks-and-tiles), such as how high the hills are.
