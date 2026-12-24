# 2D compositions: .tanda (tpTandaParam)

The whole user interface is made of these: compositions of layers whose properties change over time, in the manner of After Effects.
146 files under `ui/` (census). In C++: `src/libtp/tanda/TandaParam.h` (the file), `Node.h` (the playback),
`src/libtp/fwk/tanda/RenderProcessDefault.h` (the drawing). Status: **sprites, shapes, compositions, markers and tracks are decoded**
(measured on `title_menu`, `logo` and `filter`, read in the functions named below); texts too, and all effects that the files have.

A PACK holds one `.tanda` file, often the `.rtex` atlas its sprites are cut from, and nothing says so but the names: a sprite carries
the file name of its texture. A sprite whose name has a dot, such as `loading_yona.anim_yo_run_01`, is in the document of that name in
`ui/system` (measured for the loading screen; how the game finds it was not read). All pointers are relative to their own address; "table" is `u32 count, rel -> first`.

## Payload

```
+0x00 table -> compositions (36 bytes)      +0x08 table -> sprites (48 bytes)

composition: u32 hash, rel name | float start, float end | u16 width, height | table -> markers | table -> rel -> layers
marker (20): u32 hash, rel name | u32 hash, rel name of the marker that follows | float time
sprite (48): u32 hash, rel name | u32 hash, rel name of the texture file | float u0, v0, u1, v1 | float advance, float[2] origin | u16 width, height
```

Layer (48 bytes, then what it shows). The first layer of a composition is the topmost.

```
+0x00 u32       kind: 1 sprite, 2 sprite shape, 3 text, 4 composition, 5 shape
+0x04 u32, rel  name
+0x0C u32, rel  name of the layer it moves with (hash 0: none)
+0x14 float[2]  it exists between these two times of its composition
+0x1C u16[2]    width, height
+0x20 u8        blend mode: 4 multiply; 9, 12, 14 add; 26 subtract; anything else normal (0x1400643E0). 32 makes a mask of it
+0x24 rel       properties
+0x28 table     -> rel -> effects, each starting with its kind
+0x30           sprite and composition: u32 hash, rel name in this file
                text: 72 bytes, see [audio_movies_text.md](audio_movies_text.md)
                sprite shape: u32 hash, rel name of a sprite, table -> (float time, table -> float[2] corners), 12 bytes each: of the
                picture only what lies inside the corners is seen (measured in `decision_line`; the line below a chosen answer)
                shape: u32 kind, table -> outlines, table -> outline colours, table -> outline widths, table -> fill colours
```

Properties (60 bytes): a `u32`, then seven tables of keys: anchor, position, position x, position y (these two when "position" is empty),
scale, rotation in radians, opacity from 0 to 1 (0x1408DEAE0 and the five functions from 0x1408DEE40 on).

```
number key (20): float time, value, control before, control after | u8 interpolation
pair key   (32): float time, float[2] value, float[2] control before, float[2] control after | u8 interpolation
colour key (20): float time, float[3] value | u8 interpolation
outline key(12): float time, table -> float[2] corners
mode key    (8): float time, u8 mode
```

Interpolation 0 and 3 hold the value until the next key, 1 is a straight line, 2 a cubic Bezier curve whose inner points are this key's
"control after" and the next one's "control before" (0x140064130, 0x1408DEB60). Colours only hold or go straight (0x140063F30).

A sprite's advance and origin are for pictures inside a text: how far the pen goes on, and which point of the picture lies on the line at
the pen (0x14005BD90 and 0x140059690, read). They are 0 in all others. A pad's button is 40 by 40, with 38 and (0, 28) (measured).

**Effects.** Their numbers are in the game's own type information (0x14003A640, read), as those of the layers are:

| Kind | Name | Built |
|---|---|---|
| 1 | Mask: outline keys, the layer is cut along them | yes, along straight edges |
| 2 | HueSaturation | no file has one |
| 3 | ColorOverlay: tables of mode keys, colour keys and number keys, the last for its strength | yes |
| 4 | OuterGlow: tables of mode keys, number keys for its strength, colour keys, number keys for spread and size | yes, only texts have it: 36 |
| 5 | Gradient | no file has one |
| 6 | DropShadow: the same, then distance and angle | yes, only texts have it: 230 |

(Counted in all files under `ui/tanda`.)

A colour overlay lies over the layer's picture; if the layer is a composition, over the pictures right in it, and none further in
(0x14083A420). Where a composition of another file is put into an empty one, the overlay of that place goes for all in it: the files have dark
ones for white arrows on light paper (inferred). Mode 4 at its full strength multiplies the picture by the colour. In every other case the colour covers the picture by its
strength, whatever the mode (0x140060830, read). The bars of the [gauges](../gauges.md) are one grey picture, coloured in this way.

**Texts** are drawn once for each of their effects: the shadow, the glow, the letters themselves, the gradient, and last the letters again
in the colour of the overlay, blended by its mode (0x140058FC0 with 0x140065C10, read). So a file can have a text that is dark on one
marker and white on another. When the program gives a text a colour, the overlay takes that one too (0x14083C640 with 0x140091250, read).
Such colours have names, in `font_color_set.bxon` of the PACK `param/xon/font_color_set`: seven records of 40 bytes with the hash and the
name, then red, green, blue and alpha for the letters and for their shadow (0x14048B110, 0x140091130, read), to be raised to the power of 2.2
(`src/game/UiColors.h`).

Shadow and glow are the letters themselves once more, with flag 0x10: in the distance field, where 0.5 is the edge of a letter, there is
nothing outside of `(1 - (outline + size) / r) / 2`, `r` being the pixels that the distances reach over (+0x14 of the font), and a smooth step
from there to where it is whole. That is for a glow the outer edge of the outline, for a shadow 0.7, so well inside the letter; a spread above 0 moves
it towards the outside. A shadow goes by its distance away from the angle at which the light stands, 120 degrees in all files: to the right and
down (0x140065C10, 0x1400669C0 and the bytecode of `tanda_2d_p`, read).

A mask goes for everything in the layer, also for compositions further in (inferred). Its corners are in the layer's own coordinates, as in the
frame of the small map (measured). Retail's shader leaves the points outside away; ours cuts the pictures along the edges before they are drawn.

## Playback

- An instance of a composition is a `CompositionNode` with its own time (0x1407F2030). Without a marker it repeats from start to end.
- A widget can take the time into its own hands: then it says how far the composition is, from 0 to 1 (0x140437720). Gauges do this.
- `PlayMarker` (0x1407F1BE0) sets the time to the marker's, unless that marker is playing already and the call does not force it.
- When the time reaches the next marker, the marker named as follower takes over; if that is the same marker, the stretch starts again. So
  `open` leads to `show`, and `select` pulses for as long as nobody asks for something else.
- Per frame (0x140838720): times, then properties, then which layers show, then positions.
  - Shown: switched on, inside its two times, opacity above 0, scale not 0 (0x14083AD20). The opacity is multiplied with that of the
    composition around it, not with that of the layer it moves with.
  - Position (0x14083AE20): `parent * translate(position) * rotate * scale * translate(-anchor)`.

- A widget can put a composition of another file into a layer: the files have an empty composition of the same size in that place
  (`mark` in `select.tanda`, `select_yesno_list` in `info.tanda`). Which file goes where is in the widgets' parameters.

## Drawing

`tp::fwk::tanda::RenderProcessDefault` (0x140D4EBF0) writes four vertices of 72 bytes per picture (0x140065680) and joins neighbours with
the same texture and blending into one draw. The four shaders are in the PACK `system/graphic/libtp/tanda_shader`; ours uses the player's
copies. What they do was read in their bytecode:

- `tanda_2d_vv` applies a matrix and passes everything on.
- `tanda_simple_2d_p`: texture times vertex colour, nothing where alpha is 0. For pictures without effects.
- `tanda_2d_p` takes flags from the vertex: 2 the vertex colour instead of the texture's, 4 hue, saturation and lightness, 0x10 the soft
  edge of shadows and glows, 0x20 and 0x40 masks (0x20 reads `tex_alpha` at the pixel's place on the screen, which is `cbScreen`), 0x20000 to 0x200000 distance fields for texts, their outlines and glows.

Colours are linear: the UI is drawn into a linear picture, which PassOETF encodes at the end (inferred from the order of the passes and
the sRGB formats of the atlases). Ours draws through an sRGB view of the back buffer.

## Open

- The `u32` before the properties.
