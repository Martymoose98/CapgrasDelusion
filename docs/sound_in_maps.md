# How a map sounds

What the game asks its sound engine for while it is in a map, and from where all that is heard. The engine itself, banks and curves over
distance: [formats/sound_banks.md](formats/sound_banks.md). In C++: `src/game/CAudioMan.h`, `ScriptSounds.h`, `PathSounds.h`,
`GroundMaterials.h`, and `MapSoundPreview.h` for maps whose script does not run. How sure each claim is:
[README](../README.md#how-to-read-the-notes).

`capgras --view a_center_village_01 --sound-file out.wav` writes what would be heard to a file (32 bit floats) in place of the speakers.

## 1. Who plays

`CAudioMan` (class name from RTTI, the one object at 0x1415B2070) stands between Cavia's code and libtp's `tp::sound`. It has 256 sounds,
16 voices for talks, 4 for scenes, and the music (read: 0x1403C6FD0). A sound is asked for by its number, and needs an **object** in Wwise
to be somewhere: `snow::SoundPool` keeps those and lends them out (0x1403C8B40). An actor has one of its own, which follows it
(`ActorSoundObject`, 0x1400E4290).

The game asks Wwise for little: places of objects, one listener, values, events. It never sets obstruction, several places for one object,
or sends to auxiliary buses (measured: nothing calls those functions).

| What | Asked for by | Where it is |
|---|---|---|
| the level's sounds: birds, fires, water wheels | records of type 13 in the level, 330 in 63 levels | at the record's place |
| brooks and the like | the script's `_StartPathSound(line, number, how many)` | on the nearest stretches of a line |
| one or more for the whole map | the script's `_PlaySe(number, slot, volume, seconds)` | nowhere: the object is not given a place |
| music | the script's `_PlayBgm(number)` | nowhere |
| steps | the motion's command, and the floor | at the player |

- The level's sounds all begin at once, when the map does, and play for as long as it lasts (0x1403C7CC0). At its end everything fades out
  in 1.25 s, then the event `exit_game` stops the rest (0x1403C9A50).
- Winds are heard in space, but a script's `_PlaySe` does not say where; they lie wherever the lent object was last. Retail does the same
  (read). Most of the ambience numbers of the first game, 1200xx, are there still, but their events are empty (measured).

## 2. The scripts

`_PlayBgm` and its like are called from two functions, `SET_DEFAULT_BGM` and `Set_Env_Sound` (measured: all maps with sounds of their own
have both). They ask the story's flags first. As long as no script runs, `capgras` carries out only these two and says that no flag is set,
which is how a map sounds at the beginning of the story. The programs are Lua 5.0, compiled. These functions need 10 of its 35
instructions in all 98 scripts (measured), and `LuaProgram` knows only those.

- **Places.** Much is set off when the player comes into a place that the script watches: the wind on a bridge, the music at a door, a
  brook. A map whose script does not run has none of that.
- **Layers.** A piece of music can have up to four voices that are turned up one by one: `_SetBgmLayerVolume` 0 to 3 are the values `OCHE`,
  `RYTHM`, `VOCAL_A` and `VOCAL_B` (0x1403CA450).

## 3. Lines

A line lies in a file "CPFd" (0x140408DE0, read):

```
"CPFd", u32 count, u32 offset of each point from the start of the file
point: f32 x, y, z   f32 a radius (inferred)   i32 number, by which it is asked for   u32 neighbours   u32 each neighbour
```

Of every stretch between two neighbours the point nearest to the listener is taken, and the nearest stretches get a sound each. One that
has a stretch keeps it, the others change places (0x140420D10, read). The PACK `snow/path/ai_path_all` has up to three such files for a map,
and sounds take number 2 (0x140421710, read), which is `<map>_ai_path002.scrl` (inferred). Of the maps whose scripts ask for lines of their
own all but two levels, `B_CLIFF_VILLAGE_21` and `E_NORTH_FIELD_01`, have that file (measured; a function for the village's tavern, which
ten scripts carry along, asks for one everywhere).

## 4. The ears

The listener is at the camera (0x140710F60, read). A script can bring it nearer to the player (`_SetListenerPoint`): then it lies on the way
from the player to the camera, 7 m away at most. Its directions are the camera's in both cases. Wwise's world is left-handed and the game's
is not, so x changes its sign on the way (0x1407CB020).

## 5. Steps

A motion's command `FootStepReserve` names a set, `nier010_foot_se_walk` for example, and the floor under the foot one of 15 materials.
`param/xon/player_param` has a table with a sound for both (`ground_material_app.bxon`, 0x14063CA60, read): a hash, a name and 15 names
of sounds, 68 bytes. `GroundMaterials::PlayStep` does that; nothing calls it until motions carry out their commands.

## 6. Voices

Voices have no numbers. The name of one is `ra_` and that of the line in the texts, all in small letters, and the hash of that name is the
event (0x1400C8C00, 0x1403CBA00, read). So the line's name is all that is needed: `CAudioMan::PlayVoice`.

Measured: 11,701 names; 8,681 of them have an event, the other 3,020 have none, so nobody speaks them. 8,630 have a file in English, and
there are as many in Japanese (8,694 and 8,693 files). All but about 150 are heard as they are, without a place in space. The language is a
word of the packages, `english(us)` or `japanese(jp)`, and is set before the banks are loaded.

## Open

- Steps, voices and the sounds of motions and scripts wait for the parts of the game that ask for them.
- `_StartPointSound`, which some maps call at their start with the numbers 801 and 8.
- What the flags of an effect in `sound_param.bxon` mean, and `snow::SoundReflection` (0x1403C8BE0).
