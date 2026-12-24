# What the program is made of

A census of every function of NieR Replicant ver.1.22474487139's PC program: which part of the game it belongs to, and how much of that part
is rebuilt here. Counted 2026-12-22 with [tools/function_census.py](../tools/function_census.py), which counts the functions again from your
own copy of the game in seconds. What it leaves as "unknown" was sorted on 2026-12-23, a part of it only by a guess (see below).

**43,183 functions, 10,918,367 bytes of code** (measured). 5,293 functions are rebuilt so far, 192 of them only in
part; together 29 % of the bytes. The first count, on 2026-12-22 at 1:00, found 885 functions and 4.4 %.

"Built" means that a comment in the sources names an address in the function as the one that the code follows. Lua and zstd are used as
their makers publish them and do not count as built.

## The layers

| Layer | Functions | Bytes | Share of the code | Not only inferred (bytes) | Built (functions) | Built (bytes) |
|---|---:|---:|---:|---:|---:|---:|
| game | 21,325 | 5,338,877 | 49 % | 58 % | 3,036 | 33 % |
| snow | 4,934 | 1,450,800 | 13 % | 52 % | 742 | 27 % |
| libtp | 5,987 | 1,608,581 | 15 % | 58 % | 895 | 37 % |
| middleware | 6,799 | 1,962,613 | 18 % | 15 % | 536 | 20 % |
| runtime | 2,283 | 425,862 | 3.9 % | 15 % | 2 | 0.5 % |
| unknown | 1,855 | 131,634 | 1.2 % | 37 % | 82 | 15 % |
| **all** | **43,183** | **10,918,367** | | 47 % | **5,293** | **29 %** |

- **game**: the code of the 2010 game and what was written for this version around it.
- **snow**: the part of the new code that stands in the namespace of that name.
- **libtp**: Toylogic's engine.
- **middleware**: Wwise, Enlighten, Lua, zstd, Dear ImGui and a text-input library.
- **runtime**: Microsoft's C, C++ and Concurrency runtime.

So about 60 % of the program is the game itself, and a third is engine and middleware.

## The parts, by priority

The order says what is built first, so that the story can be played to its end. It is our judgement; nothing here is measured but the numbers.

| Priority | What | Functions | Bytes | Only guessed (bytes) | Built (functions) | Built (bytes) |
|---|---|---:|---:|---:|---:|---:|
| 1 | The fights | 9,591 | 3,273,735 | 5.6 % | 1,166 | 20 % |
| 2 | The way through the story | 13,096 | 2,508,998 | 14 % | 1,966 | 41 % |
| 3 | The world beside the story | 3,528 | 1,200,884 | 26 % | 644 | 40 % |
| 4 | What the parts above stand on | 12,274 | 3,086,137 | 7.7 % | 1,513 | 32 % |
| 5 | Not to be rebuilt | 4,694 | 848,613 | 16 % | 4 | 0.6 % |

100 % is not the goal: a part counts all of its functions, whether the game ever needs them or not.

### 1. The fights

The story leads from one fight to the next, and whoever cannot be beaten ends it. This is the least built, and the largest part that is
left.

| Layer | Part | Functions | Bytes | Not only inferred (bytes) | Built (functions) | Built (bytes) |
|---|---|---:|---:|---:|---:|---:|
| snow | bosses | 1,196 | 410,204 | 76 % | 1 | 0.2 % |
| game | bosses | 1,045 | 401,474 | 71 % | 91 | 15 % |
| game | enemies | 3,037 | 1,111,344 | 77 % | 172 | 8.0 % |
| snow | combat (bullets, magic, damage) | 693 | 250,533 | 37 % | 115 | 29 % |
| game | combat (bullets, magic, damage) | 479 | 205,735 | 57 % | 72 | 28 % |
| snow | action commands | 975 | 212,571 | 24 % | 121 | 18 % |
| game | action commands | 22 | 5,351 | 12 % | 2 | 7.0 % |
| snow | player and partners | 1,703 | 497,410 | 53 % | 486 | 54 % |
| game | player and partners | 441 | 179,113 | 71 % | 106 | 36 % |

### 2. The way through the story

What brings the player from one place to the next: scripts and their scenes, films, the menus with shops, maps and quests, and saving.

| Layer | Part | Functions | Bytes | Not only inferred (bytes) | Built (functions) | Built (bytes) |
|---|---|---:|---:|---:|---:|---:|
| game | events and scripts | 919 | 357,632 | 58 % | 254 | 67 % |
| game | script commands | 1,946 | 184,799 | 92 % | 663 | 67 % |
| game | items and quests | 120 | 15,488 | 27 % | 49 | 54 % |
| snow | world and stage | 161 | 39,302 | 43 % | 3 | 8.7 % |
| game | world and stage | 517 | 177,044 | 74 % | 143 | 64 % |
| game | menus | 7,989 | 1,350,423 | 33 % | 588 | 29 % |
| snow | menus | 46 | 11,400 | 13 % | 14 | 62 % |
| game | saving | 152 | 33,218 | 45 % | 40 | 46 % |
| game | camera | 513 | 202,713 | 49 % | 128 | 46 % |
| snow | camera | 2 | 86 | 100 % | - | - |
| game | application | 539 | 98,929 | 51 % | 75 | 29 % |
| snow | application | 33 | 7,934 | 62 % | 2 | 12 % |
| game | movies | 22 | 5,383 | 20 % | 7 | 65 % |
| libtp | tp::movie | 137 | 24,647 | 33 % | - | - |

### 3. The world beside the story

The story goes on without it, but the world is poorer: animals, feet on slopes, fishing and the garden, effects and sounds of single
things.

| Layer | Part | Functions | Bytes | Not only inferred (bytes) | Built (functions) | Built (bytes) |
|---|---|---:|---:|---:|---:|---:|
| game | actors (base, objects, people) | 1,862 | 590,532 | 67 % | 408 | 53 % |
| game | minigames | 247 | 86,625 | 7.1 % | 9 | 9.7 % |
| game | effects | 227 | 70,238 | 59 % | 46 | 33 % |
| snow | effects | 40 | 4,567 | 71 % | - | - |
| libtp | tp::effect_lib | 548 | 319,431 | 65 % | 115 | 37 % |
| libtp | tp::eft | 190 | 48,083 | 36 % | 3 | 2.8 % |
| game | game sound | 329 | 64,615 | 40 % | 63 | 27 % |
| snow | game sound | 85 | 16,793 | 37 % | - | - |

### 4. What the parts above stand on

Engine and libraries. They carry the game already; more of them is built when a part above asks for it, and not for its own sake.

| Layer | Part | Functions | Bytes | Not only inferred (bytes) | Built (functions) | Built (bytes) |
|---|---|---:|---:|---:|---:|---:|
| game | parameters (xp) | 410 | 31,052 | 45 % | 6 | 5.9 % |
| game | collision (cgl) | 301 | 141,618 | 50 % | 108 | 60 % |
| game | cgl base | 48 | 6,519 | 26 % | - | - |
| game | legacy resource formats | 160 | 19,032 | 65 % | 6 | 21 % |
| libtp | tp::gx | 1,271 | 322,585 | 53 % | 156 | 34 % |
| libtp | tp::rs | 857 | 265,756 | 72 % | 119 | 57 % |
| libtp | tp::rhi | 488 | 92,523 | 65 % | 102 | 38 % |
| libtp | tp::fwk | 548 | 132,727 | 66 % | 78 | 38 % |
| libtp | tp::gi | 276 | 42,771 | 53 % | 18 | 39 % |
| libtp | tp::tanda | 246 | 45,221 | 32 % | 40 | 21 % |
| libtp | tp::mot | 352 | 116,885 | 65 % | 133 | 49 % |
| libtp | tp::res | 328 | 90,008 | 27 % | 51 | 17 % |
| libtp | tp::hid | 138 | 17,386 | 59 % | 28 | 40 % |
| libtp | tp platform services | 174 | 17,275 | 55 % | 2 | 2.9 % |
| libtp | tp::sound | 35 | 10,305 | 85 % | 7 | 47 % |
| libtp | tp base (fnd, mem, fs, thread, math) | 171 | 30,333 | 56 % | 36 | 46 % |
| libtp | tp::xon | 16 | 1,650 | 59 % | 5 | 7.3 % |
| middleware | Wwise | 4,361 | 1,146,526 | 14 % | 351 | 21 % |
| middleware | Enlighten | 1,378 | 505,346 | 19 % | 185 | 30 % |
| unknown | folded (identical code of unrelated classes) | 716 | 50,619 | 96 % | 82 | 39 % |

### 5. Not to be rebuilt

Tools of the developers, which no player sees, and libraries that come from their makers.

| Layer | Part | Functions | Bytes | Not only inferred (bytes) | Built (functions) | Built (bytes) |
|---|---|---:|---:|---:|---:|---:|
| libtp | tp::debug | 212 | 30,995 | 41 % | 2 | 8.2 % |
| middleware | Dear ImGui | 384 | 155,256 | - | - | - |
| middleware | text input | 176 | 19,779 | 22 % | - | - |
| middleware | Lua 5.0.2 | 443 | 99,755 | 19 % | - | - |
| middleware | zstd | 57 | 35,951 | 12 % | - | - |
| runtime | C, C++ and Concurrency runtime | 2,283 | 425,862 | 15 % | 2 | 0.5 % |
| unknown | start and exit of variables whose owner is not known | 1,139 | 81,015 | - | - | - |

"Not only inferred" is the share of the bytes with evidence of its own: a class name from the program's type information, a name table, an
export, a source path (all *measured*), or a constructor, a name we gave after reading, or the source file here that rebuilds it (*read*).
The rest is *inferred* from the order of the functions and from their callers. "Only guessed" is what is left of that when the evidence to
both sides does not agree.

## How it was done

1. **Where functions are.** The exception directory lists most of them; the small ones without an entry were found by disassembling the
   gaps.
2. **Proof.** The virtual tables in the program's type information name a class for about a quarter of all functions. Tables of names give
   the functions behind the script commands and Lua's own libraries. Exports, source paths and the magic number of zstd do the rest.
3. **The order of the code.** The linker lays object files down one after the other, and each library in one piece. A hidden Markov model
   walks along the functions, and callers and shared variables have their say.
4. **What belongs to nobody.** The linker keeps one copy of identical functions. Where unrelated classes share one, it is counted as folded.
5. **The rest** (2026-12-23). 7,450 functions had no part yet. 1,425 of them have been read since, and belong where their source file here or
   their name says. With these as new evidence the model ran again, and its best guess counts for 4,886 more, 10 % of all bytes. 1,139 small
   pieces that the compiler writes, for variables whose owner is not known, are counted by themselves.

## How far to trust it

Every proved function was hidden once and labelled without its proof (measured, three runs):

| What was hidden | Part right, all rows | Rows that would get a part | ... and right |
|---|---:|---:|---:|
| a random tenth of the functions | 96 % | 83 % | 99 % |
| all functions of a tenth of the classes | 89 % | 75 % | 97 % |
| 48 functions in a row | 89 % | 70 % | 97 % |

The first line flatters, since a hidden function usually still has its own class to both sides. A part that was not found again in about 90
of 100 cases gets no inferred functions from the tool: it calls them "unknown".

**The guesses are worth less.** Checked on 1,243 of those functions that have been read since, each time with the whole source file hidden
(measured): the guess names the right priority for 71 % of the functions and 82 % of the bytes, but the right part for only 54 % of the
functions. So the sums by priority can be used, and a single guessed function proves nothing.

## What is not known

- Where one part ends and the next begins, in many places.
- Quests and items: their code carries no class names, so their row is surely too small.
- How much of "game" is from 2010 and how much is new. Type information does not say it.
