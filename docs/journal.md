# Journal

What works, in the order in which it began to, newest first. The pictures are screenshots of this program, scaled down; everything that can be
seen in them is loaded from the player's own copy of the game when it runs.

## 2026-12-22 - Water, lamps and the light of the sky

![A harbour with ships in front of white cliffs](journal/2026_12_22_harbour.jpg)
![A hall with moonlight falling through its windows](journal/2026_12_22_hall.jpg)
![A long hall, lit by two rows of lamps with beams of light, and the sun on its floor](journal/2026_12_22_lamps.jpg)

- Water, glass, beams of light and glowing lamps are drawn, each in the pass that the game has for it, from the farthest to the nearest.
- The sky gives its light and is reflected; rooms have reflections of their own. The sky itself is still black.
- The picture goes through the game's chain of effects: smoothing of edges over time, bloom, and an exposure that follows the brightness
  within the limits that each level sets.
- Checked: the settings of all 76 stages, blended from area to area, are equal to the game's own in a million numbers.
- Found on the way: a shadow mask that was still being written when the next shader wanted to read it. Direct3D hides such a mistake and
  hands out black; only its debug layer says so.

## 2026-12-22 - Characters that move

![The player's character, leaning forward](journal/2026_12_22_characters.jpg)

- The game's characters and weapons can be shown with their motions: mesh, materials, a skeleton of up to 234 bones, and up to four bones
  for each vertex. In this picture a simple lamp of ours stands in for the light.
- The two motion systems of the game are both there: that of the 2010 game, which still moves most characters, and libtp's.
- Hair, cloth and belts do not swing yet.

## 2026-12-22 - Sun and shadows

![A canyon and a factory in the sun, with shadows on the cliffs](journal/2026_12_22_sun_and_shadows.jpg)
![Mountains with snow and grass, lit from one side](journal/2026_12_22_mountains.jpg)

- The levels are lit by the game's own lamps and suns, with its own shaders. Where the sun stands, how bright it is and how soft its
  shadows are comes from the level's settings.
- What faces away from the sun is black: the light of the sky and the light that surfaces pass on to each other come next.
- Checked: the places of the shadow maps and all constants of a frame against the game's own code in an emulator, on thousands of random
  cases; no message from Direct3D's debug layer in any of the 63 levels.

## 2026-12-22 - The first levels

![The same canyon, evenly lit by a lamp of our own](journal/2026_12_22_first_level.jpg)

- All 63 levels load, and a free camera flies through them. In this picture a simple lamp of ours stands in for the light.
- The game picks a shader for each material from thousands of variants, by numbers worked out from the material's switches. The 4,426
  materials of the levels all get theirs in every pass that they take part in.
- Skeletons and motions play. Compared with the game's own code bone by bone, on 642,296 matrices, they differ by the rounding of floats.

## 2026-12-21 - The main menu

![The title screen with the menu, and a flower on water behind it](journal/2026_12_21_main_menu.jpg)

- The program starts, shows the logos and comes to the main menu, with its animation, texts in nine languages, sounds and music. Keyboard
  and pad work, and the menu follows the player's save, which is only read.
- The scene behind the menu depends on the endings that the save has seen.
- The sound engine is rebuilt from the game's code as well: banks, events, containers, the music system, buses and eight effects.
