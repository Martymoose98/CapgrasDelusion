# What the program is made of

A census of every function of NieR Replicant ver.1.22474487139's PC program: which part of the game it belongs to, and how much of that part
is rebuilt here. Counted 2026-12-22 with [tools/function_census.py](../tools/function_census.py), which makes the whole table again from
your own copy of the game in seconds.

**43,183 functions, 10,918,367 bytes of code** (measured). 4,314 functions are rebuilt so far, 156 of them only in
part; together 25 % of the bytes. The first count, on 2026-12-22 at 1:00, found 885 functions and 4.4 %.

"Built" means that a comment in the sources names an address in the function as the one that the code follows. Lua and zstd are used as
their makers publish them and do not count as built.

## The layers

| Layer | Functions | Bytes | Share of the code | Not only inferred (bytes) | Built (functions) | Built (bytes) |
|---|---:|---:|---:|---:|---:|---:|
| game | 21,272 | 5,262,072 | 48 % | 47 % | 2,094 | 25 % |
| snow | 4,372 | 1,274,951 | 12 % | 52 % | 527 | 22 % |
| libtp | 6,054 | 1,587,015 | 15 % | 51 % | 847 | 36 % |
| middleware | 6,708 | 1,923,660 | 18 % | 15 % | 533 | 21 % |
| runtime | 2,168 | 406,335 | 3.7 % | 16 % | 2 | 0.6 % |
| unknown | 2,609 | 464,334 | 4.3 % | 11 % | 311 | 32 % |
| **all** | **43,183** | **10,918,367** | | 40 % | **4,314** | **25 %** |

- **game**: the code of the 2010 game and what was written for this version around it.
- **snow**: the part of the new code that stands in the namespace of that name.
- **libtp**: Toylogic's engine.
- **middleware**: Wwise, Enlighten, Lua, zstd, Dear ImGui and a text-input library.
- **runtime**: Microsoft's C, C++ and Concurrency runtime.

So about 60 % of the program is the game itself, and a third is engine and middleware.

## The parts, by priority

The order says what is built first, so that the story can be played to its end. It is our judgement; nothing here is measured but the numbers.

| Priority | What | Functions | Bytes | Built (functions) | Built (bytes) |
|---|---|---:|---:|---:|---:|
| 1 | The fights | 8,627 | 2,961,051 | 705 | 13 % |
| 2 | The way through the story | 10,698 | 1,763,121 | 868 | 24 % |
| 3 | The world beside the story | 2,074 | 765,800 | 321 | 42 % |
| 4 | What the parts above stand on | 10,281 | 2,621,706 | 1,176 | 31 % |
| 5 | Not to be rebuilt | 3,337 | 715,165 | 4 | 0.7 % |
| - | Not sorted yet | 8,166 | 2,091,524 | 1,240 | 36 % |

100 % is not the goal: a part counts all of its functions, whether the game ever needs them or not.

### 1. The fights

The story leads from one fight to the next, and whoever cannot be beaten ends it. This is the least built, and the largest part that is
left.

| Layer | Part | Functions | Bytes | Not only inferred (bytes) | Built (functions) | Built (bytes) |
|---|---|---:|---:|---:|---:|---:|
| snow | bosses | 1,183 | 408,991 | 76 % | 1 | 0.2 % |
| game | bosses | 1,016 | 393,251 | 72 % | 6 | 0.5 % |
| game | enemies | 2,944 | 1,086,447 | 77 % | 117 | 5.9 % |
| snow | combat (bullets, magic, damage) | 462 | 168,602 | 39 % | 62 | 23 % |
| game | combat (bullets, magic, damage) | 375 | 153,718 | 57 % | 30 | 16 % |
| snow | action commands | 792 | 166,140 | 22 % | 92 | 14 % |
| game | action commands | 12 | 1,496 | 42 % | 2 | 25 % |
| snow | player and partners | 1,415 | 410,315 | 53 % | 320 | 46 % |
| game | player and partners | 428 | 172,091 | 74 % | 75 | 25 % |

### 2. The way through the story

What brings the player from one place to the next: scripts and their scenes, films, the menus with shops, maps and quests, and saving.

| Layer | Part | Functions | Bytes | Not only inferred (bytes) | Built (functions) | Built (bytes) |
|---|---|---:|---:|---:|---:|---:|
| game | events and scripts | 317 | 116,430 | 29 % | 56 | 54 % |
| game | script commands | 1,933 | 181,528 | 92 % | 378 | 37 % |
| snow | world and stage | 92 | 15,518 | 100 % | 3 | 22 % |
| game | world and stage | 160 | 73,702 | 99 % | 33 | 85 % |
| game | menus | 7,504 | 1,214,199 | 34 % | 307 | 15 % |
| snow | menus | 44 | 11,282 | 13 % | 12 | 52 % |
| game | saving | 71 | 17,835 | 40 % | 17 | 41 % |
| game | camera | 186 | 58,457 | 55 % | 19 | 25 % |
| snow | camera | 2 | 86 | 100 % | - | - |
| game | application | 220 | 43,763 | 98 % | 41 | 38 % |
| snow | application | 28 | 4,912 | 100 % | 2 | 19 % |
| game | movies | 6 | 1,100 | 100 % | - | - |
| libtp | tp::movie | 135 | 24,309 | 33 % | - | - |

### 3. The world beside the story

The story goes on without it, but the world is poorer: animals, feet on slopes, fishing and the garden, effects and sounds of single
things.

| Layer | Part | Functions | Bytes | Not only inferred (bytes) | Built (functions) | Built (bytes) |
|---|---|---:|---:|---:|---:|---:|
| game | actors (base, objects, people) | 1,119 | 340,860 | 85 % | 190 | 53 % |
| game | minigames | 178 | 79,151 | 15 % | 23 | 29 % |
| game | effects | 62 | 21,474 | 100 % | 10 | 33 % |
| snow | effects | 26 | 2,589 | 100 % | - | - |
| libtp | tp::effect_lib | 489 | 297,703 | 66 % | 91 | 36 % |
| libtp | tp::eft | 107 | 11,550 | 100 % | 2 | 10 % |
| game | game sound | 49 | 7,424 | 100 % | 5 | 32 % |
| snow | game sound | 44 | 5,049 | 100 % | - | - |

### 4. What the parts above stand on

Engine and libraries. They carry the game already; more of them is built when a part above asks for it, and not for its own sake.

| Layer | Part | Functions | Bytes | Not only inferred (bytes) | Built (functions) | Built (bytes) |
|---|---|---:|---:|---:|---:|---:|
| game | parameters (xp) | 388 | 27,754 | 44 % | 2 | 0.3 % |
| game | collision (cgl) | 237 | 70,154 | 13 % | 70 | 46 % |
| game | cgl base | 45 | 5,910 | 29 % | - | - |
| game | legacy resource formats | 150 | 18,402 | 68 % | 6 | 22 % |
| libtp | tp::gx | 1,143 | 281,130 | 54 % | 137 | 33 % |
| libtp | tp::rs | 803 | 250,149 | 72 % | 107 | 58 % |
| libtp | tp::rhi | 469 | 90,213 | 67 % | 102 | 39 % |
| libtp | tp::fwk | 363 | 83,960 | 95 % | 62 | 52 % |
| libtp | tp::gi | 202 | 36,079 | 52 % | 16 | 41 % |
| libtp | tp::tanda | 178 | 28,343 | 49 % | 38 | 31 % |
| libtp | tp::mot | 82 | 23,583 | 100 % | 17 | 30 % |
| libtp | tp::res | 145 | 21,188 | 95 % | 32 | 53 % |
| libtp | tp::hid | 127 | 16,705 | 59 % | 24 | 39 % |
| libtp | tp platform services | 164 | 15,468 | 62 % | 1 | 2.9 % |
| libtp | tp::sound | 27 | 8,698 | 100 % | 7 | 56 % |
| libtp | tp base (fnd, mem, fs, thread, math) | 41 | 3,852 | 100 % | 17 | 42 % |
| libtp | tp::xon | 13 | 1,125 | 86 % | 5 | 11 % |
| middleware | Wwise | 4,341 | 1,144,941 | 14 % | 349 | 21 % |
| middleware | Enlighten | 1,363 | 494,052 | 19 % | 184 | 31 % |

### 5. Not to be rebuilt

Tools of the developers, which no player sees, and libraries that come from their makers.

| Layer | Part | Functions | Bytes | Not only inferred (bytes) | Built (functions) | Built (bytes) |
|---|---|---:|---:|---:|---:|---:|
| libtp | tp::debug | 165 | 24,163 | 52 % | 2 | 10 % |
| middleware | Dear ImGui | 363 | 146,719 | - | - | - |
| middleware | text input | 160 | 17,207 | 25 % | - | - |
| middleware | Lua 5.0.2 | 440 | 99,345 | 19 % | - | - |
| middleware | zstd | 41 | 21,396 | 19 % | - | - |
| runtime | C, C++ and Concurrency runtime | 2,168 | 406,335 | 16 % | 2 | 0.6 % |

### Not sorted yet

Nobody knows yet which part these belong to. Each goes to its place when it is read.

| Layer | Part | Functions | Bytes | Not only inferred (bytes) | Built (functions) | Built (bytes) |
|---|---|---:|---:|---:|---:|---:|
| game | unknown | 3,872 | 1,176,926 | - | 707 | 42 % |
| snow | unknown | 284 | 81,467 | - | 35 | 25 % |
| libtp | unknown | 1,401 | 368,797 | - | 187 | 25 % |
| unknown | folded (identical code of unrelated classes) | 716 | 50,619 | 98 % | 72 | 34 % |
| unknown | unknown | 1,893 | 413,715 | - | 239 | 31 % |

"Not only inferred" is the share of the bytes with evidence of its own: a class name from the program's type information, a name table, an
export, a source path (all *measured*), or a constructor or a name we gave after reading (*read*). The rest is *inferred* from the order of
the functions and from their callers.

## How it was done

1. **Where functions are.** The exception directory lists most of them; the small ones without an entry were found by disassembling the
   gaps.
2. **Proof.** The virtual tables in the program's type information name a class for about a quarter of all functions. Tables of names give
   the functions behind the script commands and Lua's own libraries. Exports, source paths and the magic number of zstd do the rest.
3. **The order of the code.** The linker lays object files down one after the other, and each library in one piece. A hidden Markov model
   walks along the functions, and callers and shared variables have their say.
4. **What belongs to nobody.** The linker keeps one copy of identical functions. Where unrelated classes share one, it is counted as folded.

## How far to trust it

Every proved function was hidden once and labelled without its proof (measured, three runs):

| What was hidden | Part right, all rows | Rows that would get a part | ... and right |
|---|---:|---:|---:|
| a random tenth of the functions | 96 % | 83 % | 99 % |
| all functions of a tenth of the classes | 89 % | 75 % | 97 % |
| 48 functions in a row | 89 % | 70 % | 97 % |

The first line flatters, since a hidden function usually still has its own class to both sides. A part that was not found again in about 90
of 100 cases gets no inferred functions at all: they are counted as "unknown". That is why the unknown rows are large, and why "actors",
"world and stage" and some of the engine's parts are really bigger than the table says.

## What is not known

- Where one part ends and the next begins, in many places.
- Quests and items: their code carries no class names.
- How much of "game" is from 2010 and how much is new. Type information does not say it.
