"""function_census.py - list every function of the game's program with the part of the game it belongs to.

    python function_census.py <game.exe> <out.csv> [--names names.json] [--src <our src folder>] [--leaning leaning.json]
    python function_census.py <game.exe> --check [--names names.json]

Writes one line per function: address, size, name, layer, part, basis, sure, built. Needs no disassembler database.

Where functions begin and end: the exception directory (.pdata), chained entries joined to the entry they continue, and
the leaf functions in the gaps between them, found by disassembly (padding, switch tables and alignment are left out).

What a function belongs to, strongest evidence first:

    rtti            it stands in the virtual table of a class, and the class name says the part      measured
    source_string   it names a source file of a library                                               measured
    export          the program exports it by name                                                    measured
    name_table      a table in the program gives its name: script commands, Lua's own functions       measured
    constant        it holds a number only one library uses (the magic number of a zstd frame)        measured
    import          a stub that jumps to a function of the system                                     measured
    folded          the linker merged identical functions of unrelated classes: it belongs to nobody  measured
    name            a name from --names                                                               read
    vtable          it puts the virtual table of a class into an object                               read
    funclet, exit_routine, initialiser   it belongs to the function, or the data, it serves           as that function
    neighbours      object files lie in one piece, so the evidence on both sides carries over         inferred
    callers         the evidence on one side, and every function linked to it by calls or data; or
                    only the functions of one library call it                                         inferred

The last two rest on a model of the order of the functions (a hidden Markov model whose states are the parts). --check
measures how good it is: it hides what is proved for whole classes, and for 48 functions in a row, and counts how often
the model finds it again. Parts it does not find in about 90 of 100 cases are listed in UNRELIABLE_PARTS, and rows that
only the model puts there are written as "unknown", with the layer where that is safe.

--leaning writes what the model thinks of every function, the "unknown" ones too: a guess, good for sizing work only.

"built" is "yes" when a comment in our sources cites an address inside the function as rebuilt, "partly" when it says so.

Written 2026-12-22. Needs capstone and numpy, and rtti_vtables.py beside it.
"""
import argparse
import bisect
import collections
import csv
import json
import math
import os
import random
import re
import struct
import sys

import capstone
import numpy

import rtti_vtables

# --- the file format -------------------------------------------------------------------------------------------------

DATA_DIRECTORY_OFFSET = 112
EXPORT_DIRECTORY = 0
IMPORT_DIRECTORY = 1
EXCEPTION_DIRECTORY = 3
RELOCATION_DIRECTORY = 5
DIRECTORY_ENTRY_SIZE = 8
RUNTIME_FUNCTION_SIZE = 12
IMPORT_DESCRIPTOR_SIZE = 20
RELOCATION_DIR64 = 10
UNWIND_HAS_HANDLER = 3          # the exception handler and the termination handler bits
UNWIND_CHAINED = 4
CXX_FUNCTION_INFO_MAGIC = 0x19930522
CXX_MAGIC_MASK = 0x1FFFFFFF
CXX_TRY_BLOCK_SIZE = 20
CXX_HANDLER_SIZE = 20
MAX_SCOPES = 64
IMPORT_STUB_SIZE = 6
PADDING = 0xCC
FUNCTION_ALIGNMENT = 16
LONGEST_FORWARD_JUMP = 0x400
MAX_STRING = 300
POINTER_SIZE = rtti_vtables.POINTER_SIZE
NAME_ROW_SIZE = 2 * POINTER_SIZE
SCOPE_SIZE = 16
ZSTD_FRAME_MAGIC = struct.pack('<I', 0xFD2FB528)
XXH64_PRIME_2 = struct.pack('<Q', 0xC2B2AE3D27D4EB4F)

# --- what the names say ----------------------------------------------------------------------------------------------

UNKNOWN = ('unknown', 'unknown')
FOLDED = ('unknown', 'folded (identical code of unrelated classes)')
RUNTIME = ('runtime', 'C, C++ and Concurrency runtime')
WWISE = ('middleware', 'Wwise')
ENLIGHTEN = ('middleware', 'Enlighten')
LUA = ('middleware', 'Lua 5.0.2')
IMGUI = ('middleware', 'Dear ImGui')
ZSTD = ('middleware', 'zstd')
TP_BASE = ('libtp', 'tp base (fnd, mem, fs, thread, math)')
TP_SERVICES = ('libtp', 'tp platform services')
SCRIPT_COMMANDS = ('game', 'script commands')
LIBRARIES = (WWISE, ENLIGHTEN, LUA, IMGUI, ZSTD)

ACTORS = 'actors (base, objects, people)'
PLAYER = 'player and partners'
SCRIPTS = 'events and scripts'
WORLD = 'world and stage'
SOUND = 'game sound'
COMBAT = 'combat (bullets, magic, damage)'
LEGACY = 'legacy resource formats'

# The first pattern that fits a class name decides. None: the namespace itself is the part.
CLASS_RULES = [(re.compile(pattern), layer, part) for pattern, layer, part in [
    (r'^tp::(rhi|rs|gx|gi|mot|tanda|fwk|res|xon|hid|sound|movie|eft|effect_lib|debug)\b', 'libtp', None),
    (r'^tp::(user|presence|dlc|commerce|achievement|storage|err)\b', *TP_SERVICES),
    (r'^tp::(fnd|fs|mem|thread|math)\b', *TP_BASE),
    (r'^(Enlighten|Geo)::', *ENLIGHTEN),
    (r'^(AK::|CAk|IAk|Ak[A-Z])', *WWISE),
    (r'^Hw::Ime', 'middleware', 'Hw::Ime'),
    (r'^(Concurrency\b|std::|type_info$|__)', *RUNTIME),
    (r'^snow::command::|^snow::ActionCommandExecutor', 'snow', 'action commands'),
    (r'^GameActionCommand', 'game', 'action commands'),
    (r'^snow::(ActorAi|AiStateEnv|ActorMermaid|StateMermaid|ActorData|StateData)', 'snow', 'bosses'),
    (r'^snow::(ActionMagic|ActorBlack|Black|ActionDamage|DamageSpec|magic_charge)', 'snow', COMBAT),
    (r'^snow::(Reticle|ActionTarget|BattleStatus|enemy_spec|GameDifficult)', 'snow', COMBAT),
    (r'^snow::(StateAction|ActorPlayable|AutoBattle|Playable|PlayerSpec|RunnerSpec|ActorWhiteBook|ActorAction|'
     r'ActionStateEnv|StateEnv|MotionWork|PadShake|StateMessenger|Lantern|ActorFishingRod|player_)', 'snow', PLAYER),
    (r'^snow::(MeshRender|InstanceMeshRender|ActorAnim|ActorSnowModel|ActorHatch|WindArea|point_wind|app_physics|'
     r'CurveManager|ModelPointLight|ModelSpotLight|InvisibleWall|phy_bone)', 'snow', WORLD),
    (r'^snow::(FootStep|effect_thin)', 'snow', 'effects'),
    (r'^snow::camera_option', 'snow', 'camera'),
    (r'^snow::(MagicLog|ModelRim|TitleBG|VirtualKeyboard)', 'snow', 'menus'),
    (r'^snow::Sound', 'snow', SOUND),
    (r'^snow::(GameAchievement|GamePresence|DataInstall|resource|util)', 'snow', 'application'),
    (r'^cgl::collision', 'game', 'collision (cgl)'),
    (r'^(cgl::CEmt|SnowEffect|CEffect|AppDecal|LoopEffect|CEmt|CSceneEmt|ActorClusterBlock|enemy_bullet_light)',
     'game', 'effects'),
    (r'^(cgl|cglu)(::|$)', 'game', 'cgl base'),
    (r'^xp::', 'game', 'parameters (xp)'),
    (r'^fishing::|^(CFarm|CFishing|CSnowCamera)', 'game', 'minigames'),
    (r'^(actor_state::|state_util::|ActorStateBase|NierState|IStateManager|AiState|AI::)', 'game', ACTORS),
    (r'^(bullet_state::|Bullet|C\w*Bullet|CPanBullet|CAttacker|DamageMan|SnowWallMagic|SnowTrap|SnowEnvironmentTrap|'
     r'CSwordTrace)', 'game', COMBAT),
    (r'Camera\w*$|^camera_shaker', 'game', 'camera'),
    (r'^(CSaveDataMan|GameSaveData|SystemSaveData|SaveSlot)', 'game', 'saving'),
    (r'^(CMovie|CStaffRoll)', 'game', 'movies'),
    (r'^(CEvent|Script|CScript|PhaseScript|GameScript|RootScript|TagScript|tagscript|CSystemEvent|CSceneP|'
     r'CGlobalState_H_NPC)', 'game', SCRIPTS),
    (r'^(CAudioMan|SoundMap|CSeHandle|VoiceObject|LoopSe|ActorSound|GameSound)', 'game', SOUND),
    (r'^(BgManager|AreaActor|AppSceneEnv|StageEnvironment|ResLevel|MeshLod|SnowBone|CPhysicalChain|CChainCollision|'
     r'CHumanRagDoll|CLightMan|LightManager|ReadLevel)', 'game', WORLD),
    (r'^(Res[A-Z]\w+$|CModelPack|CNierModelPack)', 'game', LEGACY),
    (r'^(CTitleTask|C\w+ViewerTask|UI\w+|InfoWindow|SystemMessage|CTextSelector|CTextDataMan|ButtonSelection)',
     'game', 'menus'),
    (r'^(Game(Application|Randomizer)|\w*Task$|CTaskMenu|CTaskList|Scene[A-Z]\w+$|TaskAppRender|TaskResource|CSceneBase|'
     r'InputManager|\w*WindowMessageHoo|AssetManager|CFuncThread|CMemory|DHeap|MemoryManager|CRunner$|MotionBinder|'
     r'ControlPointOffset|WinMain|GraphicsSettings)', 'game', 'application'),
    (r'(Widget\w*|Sequence|Context|_widget|2dItem|Gauge\w*|Image|Selector|Window\w*|Dialog)$', 'game', 'menus'),
    (r'^(Common|Loading|EventFlash|EventCore|EventLevel|EventMantion|WidgetRoot|Menu|NameEntry|CWidget|CLevelUp|CKeyHelp|'
     r'CShop|CCaptionText|CTextIcon|CFade|CSmallList|CBase2d|CCaBall|CItemGet|Param::)', 'game', 'menus'),
    (r'^(CPlayerParam|CParamSetForVehicle)', 'game', PLAYER),
    (r'_(DupKaine|HANSEL|GRETEL|Hansel|ROC|Roc|WAW|P32|VIER)$', 'game', 'bosses'),
    (r'^CState\w*_(Eagle|Pigeon)$', 'game', ACTORS),
    (r'^(CSteering|CState|CMainState|CSubState|CGlobalState)', 'game', 'enemies'),
    (r'^(CHandleMan|ActorMan)', 'game', ACTORS),
]]

BOSS_ACTORS = re.compile(r'^CActor(Hansel|Gretel|DuplicateKaine|Roc|P32|Vier|Boss\w+)$')
PEACEFUL_ACTORS = re.compile(r'^CActor(\w*Npc|Dancer|Bird|Eagle|Pigeon|Mammalia|Dolphin|Casket\w*|Human|Vehicle)$')
AI_ACTOR_BASE = 'CActorVehicle'
PARTNER_BASE = 'CActorPartner'

# Helper bases say nothing about who owns a function that two of their children share.
GENERIC_BASE = re.compile(r'^tp::(mem|fnd)::|noncopyable|^std::')

CONTAINERS = ('FixedList', 'FixedListBase', 'Singleton', 'SafeHandle', 'AutoList', 'lerp_parameter')
WIDGET_TEMPLATES = ('WidgetClassInfo', 'WidgetRootOf', 'UIThreadWorkOf')
STATE_TEMPLATES = ('CState', 'CMainState', 'CSubState')

# Words in the strings a function uses. Weak on their own: the model weighs them.
STRING_RULES = [(re.compile(pattern), label) for pattern, label in [
    (r'enlightensdk|PppiProbe|RadSystem|: %s is NULL|Workspace|Input is NULL|ProbeSet|Input Lighting', ENLIGHTEN),
    (r'libtp\\src\\gi|enl_|EnlRecreate|EnlUpdate', ('libtp', 'tp::gi')),
    (r'^\$Lua|lua_|LUA_PATH|__fenv|__pow|bad argument #|<name> or|for generator|unfinished long|table too big', LUA),
    (r'##|#MOVE|#%02X%02X%02X|Dear ImGui|#SCROLL|#RESIZE|_COL3F', IMGUI),
    (r'^(_max|_undefined|invalid|null)$', ('game', 'parameters (xp)')),
    (r'CItemDatabase|\.itdll|[qQ]uest_param|QuestFlag', ('game', 'items and quests')),
    (r'white_book|_widget$|option_|SCROLL_|SCRL_|window_|record_|common_|event_caption|book_|LINE_GAUGE|name_input|_TXT$|'
     r'saveload|unselected|shop_list|KEY_ICON|minimap|loading_|DISACTIVE_TEXT|MAP_|font_color|menu_', ('game', 'menus')),
    (r'Fishing|FARMING|Watering|CROPS', ('game', 'minigames')),
    (r'game_camera|lock_on_|camera_dither|snow_camera_base|lookat_', ('game', 'camera')),
    (r'glitch_param|_wind\.bxon', ('game', WORLD)),
    (r'CEventMan|event\.bact|eventmodel|\.settbll|snow/script|__lib__|npc_base|enemy_base', ('game', SCRIPTS)),
    (r'SE_info|SE_media|VC_info|BGM_|RYTHM|VOCAL_|radio_B|pause_in_dp', ('game', SOUND)),
    (r'effect_num_table|emt_all|\.emtl', ('game', 'effects')),
    (r'My Games|GAMEDATA|keyconf_param', ('game', 'saving')),
    (r'movie_fade|MOVIE_', ('game', 'movies')),
    (r'snow_enemy', ('game', 'enemies')),
    (r'PlayerMan|PlayerExecute|BookExecute|BOOKW0', ('snow', PLAYER)),
    (r'gx_|rs_index|compute_rw|pfx_|shadowmap_|clear_lump|clear_desc|cbClear|GxWorker|upload_tex', ('libtp', 'tp::gx')),
    (r'mscoree\.dll|FlsAlloc|api-ms-win|InitializeCriticalSectionEx', RUNTIME),
]]

NAME_RULES = [(re.compile(pattern), label) for pattern, label in [
    (r'^(BulletMan|DamageMan)', ('game', COMBAT)),
    (r'^CameraManager', ('game', 'camera')),
    (r'^(FindStageEnv|GetBloom|GetDisplayMap)', ('game', WORLD)),
    (r'^PostGlobalSound', ('game', SOUND)),
    (r'^(MenuSequence|MenuRoot|Widget)', ('game', 'menus')),
    (r'^(CreateEffect|LoadEffectPack)$', ('game', 'effects')),
    (r'^Create\w+FX|^Compute(Biquad|FDN|Diffusion)', WWISE),
    (r'^ZSTD', ZSTD),
    (r'^((str|wcs|mem)[a-z]+(_s)?|is(alnum|alpha|cntrl|digit|lower|print|punct|space|upper|xdigit)|to(lower|upper)|'
     r'(a?(sin|cos|tan)|atan2|exp|log(10|2)?|pow|sqrt|floor|ceil|fmod|ldexp|frexp)f?|setlocale|qsort|bsearch|s?rand|clock|'
     r'f(open|close|read|write|seek|flush|puts|getc|eof|error)|free|abort|exit|raise|terminate)$', RUNTIME),
]]

LUA_LIBRARY_WORDS = {'error', 'print', 'asin', 'byte', 'char', 'concat', 'create', 'getinfo', 'getlocal', 'lines', 'read',
                     'frexp', 'sqrt', 'lower', 'clock', 'time', 'input', 'flush'}
SCRIPT_TABLE_MIN = 30

# --- the model -------------------------------------------------------------------------------------------------------

SWITCH_CHANCE = 1 / 120         # how often the next function belongs to another part
ROUNDS = 3                      # how often what callers say is fed back
WEIGHT_PROOF = 14.0
WEIGHT_NAME = 10.0
WEIGHT_VTABLE = 5.0
WEIGHT_STRING = 2.5
MAX_STRING_WEIGHT = 5.0
WEIGHT_CALLERS = 1.5
WEIGHT_CALLEES = 1.0
WEIGHT_DATA = 1.5
WEIGHT_CROWD = 4.0              # many proved callers, nearly all of one part
CROWD_MIN = 5
CROWD_SHARE = 0.9
LINKS_BASE = 0.5                # one link counts half, every further one a quarter more
LINKS_STEP = 0.25
MAX_DATA_LINKS = 12
MANY_CALLERS = 10               # a function with more serves everybody, and says nothing
MANY_USERS = 8                  # the same for a variable
SURE_ENOUGH = 0.97
FOLDED_MAX_SIZE = 16
FOLDED_MIN_PARTS = 3
EXIT_ROUTINE_MAX_SIZE = 256
INITIALISER_REGION = 16         # the initialisers lie in the first sixteenth of the code
INITIALISER_SHARE = 0.8         # so much of what uses its variable must be of one part
SCRIPT_NAME_SHARE = 0.9         # so many names of the table of script commands begin with an underscore

# --check with three seeds: right in fewer than 88 of 100 cases when only the model says so, or too few cases to tell.
UNRELIABLE_PARTS = {
    ACTORS, 'application', 'effects', SOUND, WORLD, 'movies', TP_BASE[1],
    'tp::eft', 'tp::fwk', 'tp::mot', 'tp::res', 'tp::sound',
}

CHECK_FOLDS = 10
CHECK_STRETCH = 48

RIP_OPERAND = re.compile(r'\[rip(?: ([+-]) (0x[0-9a-f]+|\d+))?\]')
TABLE_OPERAND = re.compile(r'\+ (0x[0-9a-f]{4,8})\]')
LONG_NOP = re.compile(rb'\x66*\x2e?\x0f\x1f(?:\x00|\x40.|\x44..|\x80....|\x84.....)|\x66?\x90', re.S)
END_OF_CODE = ('ret', 'jmp', 'int3', 'ud2')

Function = collections.namedtuple('Function', 'start end handler')
References = collections.namedtuple('References', 'calls jumps data tables count')


class Program(rtti_vtables.Image):
    """The game's program with its functions, their references and its tables. Addresses in here are relative (RVAs)."""

    def __init__(self, path):
        with open(path, 'rb') as f:
            super().__init__(f.read())

        self.disassembler = capstone.Cs(capstone.CS_ARCH_X86, capstone.CS_MODE_64)
        text = next(section for section in self.sections if section[0] == '.text')
        self.text = (text[1], text[1] + text[2])
        self.read_pointers()
        self.read_imports_and_exports()
        self.read_functions()
        self.read_leaf_functions()
        self.functions.sort()
        self.starts = [function.start for function in self.functions]
        self.end_of = {function.start: function.end for function in self.functions}

    def directory(self, index):
        pe = struct.unpack_from('<I', self.data, 0x3C)[0]
        return struct.unpack_from('<II', self.data, pe + 24 + DATA_DIRECTORY_OFFSET + index * DIRECTORY_ENTRY_SIZE)

    def in_text(self, rva):
        return self.text[0] <= rva < self.text[1]

    def bytes_of(self, start, end):
        offset = self.offset_of(start)
        return self.data[offset:offset + end - start]

    def read_pointers(self):
        """Every 64-bit pointer in the data, from the relocations: slot -> target."""
        rva, size = self.directory(RELOCATION_DIRECTORY)
        offset = self.offset_of(rva)
        end = offset + size
        self.pointers = {}

        while offset < end:
            page, block_size = struct.unpack_from('<II', self.data, offset)
            if block_size == 0:
                break

            for (entry,) in struct.iter_unpack('<H', self.data[offset + 8:offset + block_size]):
                if entry >> 12 == RELOCATION_DIR64:
                    slot = page + (entry & 0xFFF)
                    self.pointers[slot] = self.u64(slot) - self.image_base

            offset += block_size

    def read_imports_and_exports(self):
        self.import_slots = set()
        offset = self.offset_of(self.directory(IMPORT_DIRECTORY)[0])

        while True:
            names, _, _, library, slots = struct.unpack_from('<IIIII', self.data, offset)
            if library == 0:
                break

            index = 0
            while self.u64((names or slots) + POINTER_SIZE * index):
                self.import_slots.add(slots + POINTER_SIZE * index)
                index += 1

            offset += IMPORT_DESCRIPTOR_SIZE

        self.exports = {}
        offset = self.offset_of(self.directory(EXPORT_DIRECTORY)[0])
        _, _, count, functions, names, ordinals = struct.unpack_from('<IIIIII', self.data, offset + 16)

        for i in range(count):
            ordinal = struct.unpack_from('<H', self.data, self.offset_of(ordinals) + 2 * i)[0]
            self.exports[self.u32(functions + 4 * ordinal)] = self.c_string(self.u32(names + 4 * i))

    def scan(self, start, end):
        """The references of one piece of code."""
        calls, jumps, data, tables, count = [], [], [], [], 0

        for address, size, mnemonic, operands in self.disassembler.disasm_lite(self.bytes_of(start, end), start):
            count += 1

            if mnemonic == 'call' or mnemonic[0] == 'j':
                if operands.startswith('0x'):
                    (calls if mnemonic == 'call' else jumps).append(int(operands, 16))
                    continue

            if 'rip' in operands:
                match = RIP_OPERAND.search(operands)
                if match:
                    distance = int(match.group(2), 0) if match.group(2) else 0
                    data.append((address + size + (-distance if match.group(1) == '-' else distance), mnemonic))
            elif '+ 0x' in operands:
                match = TABLE_OPERAND.search(operands)
                if match:
                    tables.append(int(match.group(1), 16))

        return References(calls, jumps, data, tables, count)

    def read_functions(self):
        """The functions of the exception directory, chained entries joined."""
        rva, size = self.directory(EXCEPTION_DIRECTORY)
        offset = self.offset_of(rva)
        entries = sorted(struct.unpack_from('<III', self.data, offset + i * RUNTIME_FUNCTION_SIZE)
                         for i in range(size // RUNTIME_FUNCTION_SIZE))
        joined = []

        for start, end, unwind in entries:
            if start == 0:
                continue

            at = self.offset_of(unwind)
            flags = self.data[at] >> 3
            codes = self.data[at + 2]

            if flags & UNWIND_CHAINED and joined:
                joined[-1][1] = end
                continue

            handler = unwind + 4 + 2 * ((codes + 1) & ~1) if flags & UNWIND_HAS_HANDLER else 0
            joined.append([start, end, handler])

        self.functions = [Function(*entry) for entry in joined]
        self.references = {function.start: self.scan(function.start, function.end) for function in self.functions}

    def read_leaf_functions(self):
        """The functions without an entry there: they lie in the gaps, between padding and switch tables."""
        self.entered = {target for target in self.pointers.values() if self.in_text(target)}
        for refs in self.references.values():
            self.entered.update(refs.calls)
            self.entered.update(refs.jumps)

        known = set(self.entered)
        for refs in self.references.values():
            known.update(target for target, mnemonic in refs.data if mnemonic == 'lea')

        self.switch_tables = []
        for refs in self.references.values():
            self.note_tables(refs, *self.text)

        gaps, position = [], self.text[0]
        for start, end, _ in self.functions:
            if start > position:
                gaps.append((position, start))
            position = max(position, end)
        gaps.append((position, self.text[1]))

        for start, end in gaps:
            self.read_gap(start, end, known)

    def note_tables(self, refs, low, high):
        """An image-relative operand is a switch table when the code also loads the image base."""
        if any(target == 0 for target, _ in refs.data):
            for table in refs.tables:
                if low <= table < high:
                    index = bisect.bisect_left(self.switch_tables, table)
                    if index == len(self.switch_tables) or self.switch_tables[index] != table:
                        self.switch_tables.insert(index, table)

    def read_gap(self, start, end, known):
        code = self.bytes_of(start, end)
        position = start

        while position < end:
            rest = code[position - start:]
            index = bisect.bisect_left(self.switch_tables, position)
            table = self.switch_tables[index] if index < len(self.switch_tables) else end

            if rest[0] == PADDING:
                position += 1
            elif table < end and table - position < FUNCTION_ALIGNMENT and position not in known:
                position = self.end_of_table(code, start, table, end, known)
            elif position not in known and LONG_NOP.match(rest):
                position += LONG_NOP.match(rest).end()
            elif position not in known and rest[0] == 0:
                position += 1
            else:
                stop = max(self.end_of_leaf(code, start, position, end, known), position + 1)
                refs = self.scan(position, stop)
                self.note_tables(refs, start, end + FUNCTION_ALIGNMENT)

                # A piece that only an address computation of the code before it reaches is a label in that code.
                previous = self.functions[-1] if 0 <= position - self.functions[-1].end < FUNCTION_ALIGNMENT // 2 else None
                if position % FUNCTION_ALIGNMENT and previous and position not in self.entered:
                    self.functions[-1] = Function(previous.start, stop, previous.handler)
                else:
                    self.functions.append(Function(position, stop, 0))
                    self.references[position] = refs

                position = stop

    def end_of_table(self, code, start, table, end, known):
        position = table

        while position + 4 <= end and self.in_text(struct.unpack_from('<I', code, position - start)[0]):
            position += 4
        if position > table:
            return position

        while position < end and code[position - start] != PADDING and (position == table or position not in known):
            position += 1
        return position

    def end_of_leaf(self, code, start, position, end, known):
        farthest = stop = position
        loads_base = False

        for address, size, mnemonic, operands in self.disassembler.disasm_lite(code[position - start:], position):
            stop = address + size
            if mnemonic == 'lea' and 'rip' in operands:
                match = RIP_OPERAND.search(operands)
                loads_base |= bool(match and match.group(1) == '-' and stop == int(match.group(2), 0))

            table = TABLE_OPERAND.search(operands) if loads_base and '*4 + 0x' in operands else None
            if table:
                entry = int(table.group(1), 16)
                while start <= entry <= end - 4:
                    target = struct.unpack_from('<I', code, entry - start)[0]
                    if not position < target < end:
                        break
                    farthest = max(farthest, target)
                    entry += 4

            if mnemonic[0] == 'j' and operands.startswith('0x'):
                target = int(operands, 16)
                if position < target < end and (mnemonic != 'jmp' or target - stop < LONGEST_FORWARD_JUMP):
                    farthest = max(farthest, target)

            if stop > farthest and (mnemonic in END_OF_CODE or stop in known):
                break

        return stop

    def text_at(self, rva):
        """The string at an address, in bytes or in 16-bit characters, or None."""
        offset = self.offset_of(rva)
        if offset is None:
            return None

        raw = self.data[offset:offset + MAX_STRING].split(b'\0')[0]
        if len(raw) >= 4 and all(32 <= byte < 127 or byte in b'\t\r\n' for byte in raw):
            return raw.decode('ascii')

        wide = re.match(rb'(?:[\x20-\x7e]\0){4,}', self.data[offset:offset + MAX_STRING])
        return wide.group(0).decode('utf-16-le') if wide else None


class Classes:
    """The classes of the program's run-time type information, their virtual tables and what they say."""

    def __init__(self, program):
        locators = rtti_vtables.find_locators(program)
        base = program.image_base
        slots = {slot: locators[target + base] for slot, target in program.pointers.items() if target + base in locators}
        self.class_at, self.bases, self.members = {}, {}, collections.defaultdict(set)

        for slot in slots:
            _, type_rva, class_rva = slots[slot]
            name = rtti_vtables.read_type_name(program, type_rva)
            self.class_at[slot + POINTER_SIZE] = name
            self.bases.setdefault(name, [other for other in rtti_vtables.read_bases(program, class_rva)[1:] if other])
            entry = slot + POINTER_SIZE

            while entry not in slots and program.in_text(program.pointers.get(entry, 0)):
                self.members[program.pointers[entry]].add(name)
                entry += POINTER_SIZE

        self.cache = {}

    def owners(self, function):
        """The classes that brought a virtual function in: those of its classes that did not inherit it."""
        classes = sorted(self.members[function])
        top = [name for name in classes if not any(base in classes and base != name for base in self.bases[name])]
        if len(top) < 2:
            return top

        common = set.intersection(*(set(self.bases[name]) for name in top))
        common = [base for base in self.bases[top[0]] if base in common and not GENERIC_BASE.search(base)]
        return common[:1] or top

    def label(self, name):
        if name not in self.cache:
            self.cache[name] = self.label_of_template(name) if name.startswith('.?A') else self.label_of_class(name)
        return self.cache[name]

    def label_of_class(self, name):
        if name.startswith('CActor'):
            chain = [name] + self.bases.get(name, [])
            if BOSS_ACTORS.match(name):
                return 'game', 'bosses'
            if PARTNER_BASE in chain or name in ('CActorStatus', 'CActorWeapon'):
                return 'game', PLAYER
            if AI_ACTOR_BASE in chain and not PEACEFUL_ACTORS.match(name):
                return 'game', 'enemies'
            if name != 'CActorInfo':
                return 'game', ACTORS

        for pattern, layer, part in CLASS_RULES:
            match = pattern.search(name)
            if match:
                return layer, part or 'tp::' + match.group(1)
        return None

    def label_of_template(self, raw):
        """A template belongs to the class it is made for, or else to the namespace it lives in."""
        match = re.match(r'\.\?A[UVW]\?\$(\w+)@', raw)
        template = match.group(1) if match else ''
        arguments = ['::'.join(reversed(text.split('@'))) for text in re.findall(r'[VU]([A-Za-z_]\w*(?:@[A-Za-z_]\w*)*)@@', raw)]

        if template.startswith('_Func_impl'):
            return None
        if template in WIDGET_TEMPLATES:
            return 'game', 'menus'
        if template.startswith(STATE_TEMPLATES):
            actor = next((name for name in arguments if name.startswith('CActor')), None)
            return self.label_of_class(actor) if actor else ('game', ACTORS)

        labels = [self.label_of_class(name) for name in arguments if not name.startswith(('tp::fnd', 'std'))]
        labels = [label for label in labels if label]
        if template in CONTAINERS or 'InstanceOfDerived' in raw:
            return labels[0] if labels else None

        home = re.search(r'@((?:\w+@)*)(tp|snow|Enlighten|Geo|Concurrency|std|cgl|cglu)@@$', raw)
        if home:
            path = '::'.join([home.group(2)] + [part for part in reversed(home.group(1).split('@')) if part] + ['T'])
            label = self.label_of_class(path)
            if label and label not in (TP_BASE, RUNTIME):
                return label

        return labels[0] if labels else self.label_of_class(template) if template else None


def read_name_tables(program):
    """Tables of a name and a function: the game's script commands and the libraries of Lua. function -> (label, names)"""
    found, seen = collections.defaultdict(lambda: [None, set()]), set()

    for slot in sorted(program.pointers):
        if slot in seen:
            continue

        rows, at = [], slot
        while at in program.pointers and program.in_text(program.pointers.get(at + POINTER_SIZE, 0)):
            name = None if program.in_text(program.pointers[at]) else program.c_string(program.pointers[at])
            if not name or not re.fullmatch(r'\w{1,64}', name):
                break
            rows.append((name, program.pointers[at + POINTER_SIZE]))
            seen.add(at)
            at += NAME_ROW_SIZE

        if len(rows) >= SCRIPT_TABLE_MIN and sum(name[0] == '_' for name, _ in rows) > SCRIPT_NAME_SHARE * len(rows):
            label = SCRIPT_COMMANDS
        elif len(rows) >= 3 and len({name for name, _ in rows} & LUA_LIBRARY_WORDS) >= 1:
            label = LUA
        else:
            continue

        for name, function in rows:
            found[function][0] = label
            found[function][1].add(name)

            # A script command is reached through a stub: load the command's address, jump to the helper that calls it.
            refs = program.references.get(function)
            if label == SCRIPT_COMMANDS and refs and refs.jumps:
                for target, mnemonic in refs.data:
                    if mnemonic == 'lea' and target in program.end_of:
                        found[target][0] = label
                        found[target][1].add(name)

    return found


def read_funclets(program):
    """The pieces of functions that handle exceptions: piece -> the functions it belongs to."""
    pieces, by_info = collections.defaultdict(set), collections.defaultdict(list)

    for start, _, handler in program.functions:
        if not handler:
            continue

        info = program.u32(handler + 4)
        if info and (program.u32(info) or 0) & CXX_MAGIC_MASK == CXX_FUNCTION_INFO_MAGIC and not program.in_text(info):
            by_info[info].append(start)
        elif info and info <= MAX_SCOPES:
            for i in range(info):
                filter_rva, target = program.u32(handler + 16 + SCOPE_SIZE * i), program.u32(handler + 20 + SCOPE_SIZE * i)
                for piece in (filter_rva, target):
                    if piece in program.end_of and piece != start:
                        pieces[piece].add(start)

    for info, users in by_info.items():
        parent = min(users)
        _, states, unwind_map, tries, try_map = struct.unpack_from('<IIIII', program.data, program.offset_of(info))
        found = [program.u32(unwind_map + 8 * i + 4) for i in range(states)] + users

        for i in range(tries):
            _, _, _, catches, handlers = struct.unpack_from('<iiiII', program.data,
                                                            program.offset_of(try_map + CXX_TRY_BLOCK_SIZE * i))
            found += [program.u32(handlers + CXX_HANDLER_SIZE * j + 12) for j in range(catches)]

        for piece in found:
            if piece and piece != parent and piece in program.end_of:
                pieces[piece].add(parent)

    return pieces


def find_initialisers(program):
    """The functions the runtime calls before WinMain: the longest table of pointers to the start of the code."""
    best, run = [], []

    for slot in sorted(program.pointers):
        if not program.in_text(program.pointers[slot]):
            continue
        if run and slot != run[-1] + POINTER_SIZE:
            best, run = max(best, run, key=len), []
        if program.pointers[slot] - program.text[0] < (program.text[1] - program.text[0]) // INITIALISER_REGION:
            run.append(slot)

    return {program.pointers[slot] for slot in max(best, run, key=len)}


class Census:
    """All evidence, the model and the labels."""

    def __init__(self, program, names):
        self.program = program
        self.classes = Classes(program)
        self.names = names
        self.tables = read_name_tables(program)
        self.funclets = read_funclets(program)
        self.initialisers = find_initialisers(program)
        self.first_main = program.starts[bisect.bisect_right(program.starts, max(self.initialisers))]
        self.taken_by = collections.defaultdict(set)

        for start, refs in program.references.items():
            for target, mnemonic in refs.data:
                if mnemonic == 'lea' and target in program.end_of:
                    self.taken_by[target].add(start)

        self.split_regions()
        self.collect_proof()
        self.collect_hints()
        self.collect_links()

    def split_regions(self):
        """Initialisers first, then the program, then the pieces that handle exceptions and the exit routines."""
        starts = self.program.starts
        last = len(starts)

        def is_outer(start):
            return start in self.funclets or start in self.taken_by and self.program.end_of[start] - start <= EXIT_ROUTINE_MAX_SIZE \
                and start not in self.program.exports

        # The last function of the program proper: the last one that is called, exported or in a virtual table.
        called = {target for refs in self.program.references.values() for target in refs.calls}
        while last and (is_outer(starts[last - 1]) or starts[last - 1] not in called
                        and starts[last - 1] not in self.classes.members and starts[last - 1] not in self.program.exports):
            last -= 1

        first = bisect.bisect_left(starts, self.first_main)
        self.main = starts[first:last]
        self.before = starts[:first]
        self.after = starts[last:]
        self.index = {start: i for i, start in enumerate(self.main)}

    def strings_of(self, start):
        for target, mnemonic in self.program.references[start].data:
            if mnemonic == 'lea' and not self.program.in_text(target):
                text = self.program.text_at(target)
                if text:
                    yield text

    def collect_proof(self):
        program = self.program
        self.proof, self.owner, self.folded = {}, {}, {}
        first_export = min(start for start, name in program.exports.items()
                           if '@SoundEngine@AK@@' in name and self.neighbour_exports(start) > 1)

        for start in self.main:
            refs = program.references[start]
            size = program.end_of[start] - start

            if start in self.classes.members:
                owners = self.classes.owners(start)
                labels = {self.classes.label(name) for name in owners} - {None}
                if len(labels) > 1 or len(owners) > FOLDED_MIN_PARTS and len(labels) != 1:
                    self.folded[start] = 'rtti'
                elif labels:
                    self.proof[start] = (labels.pop(), 'rtti')
                    self.owner[start] = owners[0]

            if start in program.exports:
                if start >= first_export:
                    self.proof[start] = (WWISE, 'export')
                else:
                    self.folded[start] = 'export'
            if start in self.tables:
                if len(self.tables[start][1]) > FOLDED_MIN_PARTS:
                    self.folded[start] = 'name_table'
                else:
                    self.proof.setdefault(start, (self.tables[start][0], 'name_table'))
            if start in self.folded:
                self.proof.pop(start, None)
                continue
            if start in self.proof:
                continue

            for text in self.strings_of(start):
                if re.search(r'enlightensdk', text, re.I):
                    self.proof[start] = (ENLIGHTEN, 'source_string')
                elif 'libtp\\src\\gi' in text:
                    self.proof[start] = (('libtp', 'tp::gi'), 'source_string')

            if size == IMPORT_STUB_SIZE and refs.count == 1 and refs.data and refs.data[0][0] in program.import_slots:
                self.proof[start] = (RUNTIME, 'import')

        low, high = self.main[0], program.end_of[self.main[-1]]
        code = program.bytes_of(low, high)
        for constant in (ZSTD_FRAME_MAGIC, XXH64_PRIME_2):
            for match in re.finditer(re.escape(constant), code):
                self.proof[self.function_at(low + match.start())] = (ZSTD, 'constant')

        self.fold_strays()

    def fold_strays(self):
        """A few bytes proved to be of one part, in the middle of another: identical code, merged into the first copy."""
        proved = [start for start in self.main if start in self.proof]
        large = [start for start in proved if self.program.end_of[start] - start > FOLDED_MAX_SIZE]

        for start in proved:
            i = bisect.bisect_left(large, start)
            if self.program.end_of[start] - start > FOLDED_MAX_SIZE or not 0 < i < len(large):
                continue
            around = {self.proof[large[i - 1]][0], self.proof[large[i]][0]}
            if len(around) == 1 and self.proof[start][0] not in around and self.proof[start][1] == 'rtti':
                self.folded[start] = 'order'
                del self.proof[start]

    def neighbour_exports(self, start):
        i = bisect.bisect_left(self.program.starts, start)
        return sum(near in self.program.exports for near in self.program.starts[max(0, i - 10):i + 10])

    def function_at(self, address):
        return self.program.starts[bisect.bisect_right(self.program.starts, address) - 1]

    def label_of_name(self, start):
        name = self.names.get(start, '')
        name = name[2:] if name.startswith('j_') else name
        if not name or name[0] in '?_$' or name.startswith('unknown_libname'):
            return None
        return next((label for pattern, label in NAME_RULES if pattern.search(name)), None) or self.classes.label_of_class(name)

    def hints_of(self, start, hidden_classes=frozenset()):
        """What a function without proof shows: (label, weight, basis)."""
        hints = []
        label = self.label_of_name(start)
        if label:
            hints.append((label, WEIGHT_NAME, 'name'))

        classes = {self.classes.class_at[target] for target, mnemonic in self.program.references[start].data
                   if mnemonic == 'lea' and target in self.classes.class_at}
        labels = {self.classes.label(name) for name in classes - hidden_classes} - {None, TP_BASE, RUNTIME}
        labels = {label for label in labels if label[0] in ('game', 'snow')} or labels   # the game builds engine objects
        hints += [(label, WEIGHT_VTABLE / len(labels), 'vtable') for label in sorted(labels)]

        words = collections.Counter()
        for text in self.strings_of(start):
            label = next((label for pattern, label in STRING_RULES if pattern.search(text)), None)
            if label:
                words[label] += 1
        hints += [(label, min(MAX_STRING_WEIGHT, WEIGHT_STRING * count), 'string') for label, count in words.items()]
        return hints

    def collect_hints(self):
        self.hints, self.best_hint = {}, {}
        for start in self.main:
            if start in self.proof or start in self.folded:
                continue
            hints = self.hints_of(start)
            if hints:
                self.hints[start] = hints
                self.best_hint[start] = max(hints, key=lambda hint: (hint[1], hint[0]))

    def collect_links(self):
        references, writable = self.program.references, next(s for s in self.program.sections if s[0] == '.data')
        self.callers, self.callees = collections.defaultdict(set), collections.defaultdict(set)
        users = collections.defaultdict(set)

        for start in self.main:
            refs = references[start]
            taken = [target for target, mnemonic in refs.data if mnemonic == 'lea' and target in self.index]
            for target in refs.calls + refs.jumps + taken:
                if target in self.index and target != start:
                    self.callers[target].add(start)
                    self.callees[start].add(target)
            for target, _ in refs.data:
                if writable[1] <= target < writable[1] + writable[2]:
                    users[target].add(start)

        self.users = users
        self.shares_data = collections.defaultdict(collections.Counter)
        for functions in users.values():
            if 2 <= len(functions) <= MANY_USERS:
                for one in sorted(functions):
                    for other in sorted(functions - {one}):
                        self.shares_data[one][other] += 1 / (len(functions) - 1)

    # --- the model ---------------------------------------------------------------------------------------------------

    def run_model(self, hidden=frozenset(), hidden_classes=frozenset()):
        """The chance of every part for every function of the program, from evidence, links and order."""
        labels = sorted({label for label, _ in self.proof.values()} | {hint[0] for hint in self.best_hint.values()}
                        | {label for _, label in STRING_RULES})
        column = {label: i for i, label in enumerate(labels)}
        size, parts = len(self.main), len(labels)
        evidence = numpy.zeros((size, parts))
        self.crowds = self.find_crowds(hidden)

        for i, start in enumerate(self.main):
            if start in hidden or start in self.folded:
                continue
            if start in self.proof:
                evidence[i, column[self.proof[start][0]]] = WEIGHT_PROOF
                continue
            for label, weight, _ in self.hints_of(start, hidden_classes) if hidden_classes else self.hints.get(start, ()):
                if label in column:
                    evidence[i, column[label]] += weight
            if start in self.crowds:
                evidence[i, column[self.crowds[start]]] += WEIGHT_CROWD

        serves_all = numpy.array([0.0 if label in (RUNTIME, TP_BASE) else 1.0 for label in labels])
        links = []
        for start in self.main:
            callers = [self.index[x] for x in self.callers[start]]
            callees = [self.index[x] for x in self.callees[start] if len(self.callers[x]) <= MANY_CALLERS]
            data = [(self.index[x], weight) for x, weight in self.shares_data[start].items()]
            links.append((callers if len(callers) <= MANY_CALLERS else [], callees, data[:MAX_DATA_LINKS]))

        chances = self.smooth(evidence)
        for _ in range(ROUNDS):
            fed = evidence.copy()
            for i, (callers, callees, data) in enumerate(links):
                if callers:
                    fed[i] += WEIGHT_CALLERS * chances[callers].mean(0) * min(1.0, LINKS_BASE + LINKS_STEP * len(callers))
                if callees:
                    fed[i] += WEIGHT_CALLEES * serves_all * chances[callees].mean(0) * min(1.0, LINKS_BASE + LINKS_STEP * len(callees))
                if data:
                    fed[i] += WEIGHT_DATA * numpy.minimum(1.0, sum(weight * chances[j] for j, weight in data))
            chances = self.smooth(fed)

        return labels, chances

    def find_crowds(self, hidden):
        """The functions with many proved callers, nearly all of one part."""
        crowds = {}

        for start, callers in self.callers.items():
            votes = collections.Counter(self.proof[x][0] for x in callers if x in self.proof and x not in hidden)
            if sum(votes.values()) >= CROWD_MIN:
                label, count = max(votes.items(), key=lambda vote: (vote[1], vote[0]))
                if count >= CROWD_SHARE * sum(votes.values()) and label not in (RUNTIME, TP_BASE):
                    crowds[start] = label

        return crowds

    @staticmethod
    def smooth(evidence):
        """Forward and backward over the order of the functions, with one chance for a change of part."""
        size, parts = evidence.shape
        likely = numpy.exp(evidence - evidence.max(1, keepdims=True))
        switch = SWITCH_CHANCE / (parts - 1)
        stay = 1 - SWITCH_CHANCE - switch
        forward, backward = numpy.empty((size, parts)), numpy.empty((size, parts))
        forward[0] = likely[0] / likely[0].sum()
        backward[-1] = 1 / parts

        for i in range(1, size):
            row = (forward[i - 1] * stay + switch) * likely[i]
            forward[i] = row / row.sum()
        for i in range(size - 2, -1, -1):
            row = backward[i + 1] * likely[i + 1]
            row = row * stay + switch * row.sum()
            backward[i] = row / row.sum()

        chances = forward * backward
        return chances / chances.sum(1, keepdims=True)

    def evidence_of(self, start, said, hidden=frozenset()):
        """Proof, or a hint. A weak hint that the model did not follow counts for nothing."""
        if start in hidden:
            return None
        if start not in self.proof and self.crowds.get(start) == said[self.index[start]]:
            return self.crowds[start]
        if start in self.proof:
            return self.proof[start][0]
        hint = self.best_hint.get(start)
        return hint[0] if hint and (hint[1] >= WEIGHT_VTABLE or hint[0] == said[self.index[start]]) else None

    def nearest_evidence(self, said, hidden=frozenset()):
        """For every function the nearest evidence before it and after it."""
        evidence = [self.evidence_of(start, said, hidden) for start in self.main]
        before, after, last = [None] * len(evidence), [None] * len(evidence), None

        for i, label in enumerate(evidence):
            before[i], last = last, label or last
        last = None
        for i in range(len(evidence) - 1, -1, -1):
            after[i], last = last, evidence[i] or last

        return before, after

    def grade(self, start, said, chance, before, after, hidden=frozenset()):
        """neighbours: both sides say so. callers: one side and the links. layer: only the layer is safe. app: only that it is
        the game's own code, of one layer or the other. None: nothing is."""
        label = said[self.index[start]]
        sides = (before == label) + (after == label)
        if sides == 2:
            return 'neighbours'

        if sides == 1:
            callers = self.callers[start] if len(self.callers[start]) <= MANY_CALLERS else ()
            linked = list(callers) + list(self.shares_data[start])[:MAX_DATA_LINKS] + \
                [x for x in self.callees[start] if len(self.callers[x]) <= MANY_CALLERS // 2]
            says = [self.evidence_of(x, said, hidden) for x in linked]
            says = [x for x in says if x and x not in (RUNTIME, TP_BASE)]
            agree = says.count(label)
            if says and (agree == len(says) or 2 * agree > len(says) and chance >= SURE_ENOUGH):
                return 'callers'

        if before and after and before[0] == after[0] == label[0]:
            return 'layer'
        if before and after and {before[0], after[0], label[0]} == {'game', 'snow'}:
            return 'app'
        return None

    # --- the result --------------------------------------------------------------------------------------------------

    def label_everything(self):
        """start -> (label, basis, sure, what the model leans to)"""
        labels, chances = self.run_model()
        said = [labels[int(best)] for best in chances.argmax(1)]
        before, after = self.nearest_evidence(said)
        result = {}

        for i, start in enumerate(self.main):
            leaning = said[i]
            if start in self.folded:
                result[start] = (FOLDED, 'folded', 'inferred' if self.folded[start] == 'order' else 'measured', FOLDED)
            elif start in self.proof:
                result[start] = (*self.proof[start], 'measured', self.proof[start][0])
            elif self.is_shared_scrap(start, said):
                result[start] = (FOLDED, 'folded', 'inferred', FOLDED)
            else:
                result[start] = self.label_one(start, said, chances[i].max(), before[i], after[i])

        self.close_libraries(result)
        self.label_outer(result)
        return result

    def close_libraries(self, result):
        """What only a library's own functions enter is the library's, where the model says so too."""
        changed = True

        while changed:
            changed = False
            for start in self.main:
                (_, part), _, _, leaning = result[start]
                if part == 'unknown' and leaning in LIBRARIES and self.callers[start] and \
                        all(result[caller][0] == leaning for caller in self.callers[start]):
                    result[start] = (leaning, 'callers', 'inferred', leaning)
                    changed = True

    def is_shared_scrap(self, start, said):
        """A few bytes that unrelated parts call: the linker kept one of many identical copies."""
        if self.program.end_of[start] - start > FOLDED_MAX_SIZE or start in self.best_hint:
            return False
        parts = {self.evidence_of(x, said) for x in self.callers[start]} - {None}
        return len(parts) >= FOLDED_MIN_PARTS and any(label[0] in ('game', 'snow') for label in parts)

    def label_one(self, start, said, chance, before, after):
        leaning = said[self.index[start]]
        hint = self.best_hint.get(start)
        if hint and hint[2] in ('name', 'vtable') and hint[1] >= WEIGHT_VTABLE and (hint[2] == 'name' or hint[0] == leaning):
            return hint[0], hint[2], 'read', hint[0]

        basis = self.grade(start, said, chance, before, after)
        if basis in ('neighbours', 'callers'):
            part = 'unknown' if leaning[1] in UNRELIABLE_PARTS else leaning[1]
            return (leaning[0], part), basis, 'inferred', leaning
        if basis == 'layer':
            return (leaning[0], 'unknown'), 'neighbours', 'inferred', leaning
        if basis == 'app':
            return ('game', 'unknown'), 'neighbours', 'inferred', leaning
        return UNKNOWN, 'none', 'inferred', leaning

    def label_outer(self, result):
        """Initialisers, exit routines and exception pieces belong to what they serve."""
        def inherit(start, parents, basis):
            known = [result[parent] for parent in parents if parent in result]
            found = {entry[0] for entry in known}
            leaning = {entry[3] for entry in known}
            if len(found) == 1:
                label = found.pop()
                sure = 'inferred' if any(entry[2] == 'inferred' for entry in known) else known[0][2]
                result[start] = (label, basis, sure, leaning.pop() if len(leaning) == 1 else label)
            elif found:
                layers = {label[0] for label in found}
                label = (layers.pop(), 'unknown') if len(layers) == 1 else FOLDED
                result[start] = (label, 'folded' if label == FOLDED else basis, 'measured' if label == FOLDED else 'inferred', label)
            else:
                result[start] = (UNKNOWN, 'none', 'inferred', UNKNOWN)

        for start in self.before:
            result[start] = self.label_initialiser(start, result)
        self.fill_initialisers(result)

        for start in self.after:
            if start in self.funclets:
                inherit(start, self.funclets[start], 'funclet')
            elif start in self.taken_by:
                inherit(start, self.taken_by[start], 'exit_routine')
            else:
                result[start] = (RUNTIME, 'neighbours', 'inferred', RUNTIME)

    def label_initialiser(self, start, result):
        refs = self.program.references[start]
        hint = max(self.hints_of(start), key=lambda hint: (hint[1], hint[0]), default=None)
        if hint and hint[2] == 'vtable' and hint[1] >= WEIGHT_VTABLE:
            return hint[0], 'vtable', 'read', hint[0]

        votes = collections.Counter()
        for target in {target for target, _ in refs.data}:
            users = self.users.get(target, ())
            for user in users if len(users) <= MANY_USERS else ():
                if user in result and result[user][0][1] != 'unknown' and result[user][0] != FOLDED:
                    votes[result[user][0]] += 1 / len(users)

        if votes:
            label, count = max(votes.items(), key=lambda vote: (vote[1], vote[0]))
            if count >= INITIALISER_SHARE * sum(votes.values()):
                return label, 'initialiser', 'inferred', label
        return UNKNOWN, 'none', 'inferred', UNKNOWN

    def fill_initialisers(self, result):
        """They lie in the order of the object files too: between two of one part, all are of that part."""
        known = [start for start in self.before if result[start][0] != UNKNOWN]

        for start in self.before:
            if result[start][0] != UNKNOWN:
                continue
            i = bisect.bisect_left(known, start)
            sides = {result[x][0] for x in known[max(0, i - 1):i + 1]}
            layers = {label[0] for label in sides}
            if 0 < i < len(known) and len(layers) == 1:
                label = sides.pop() if len(sides) == 1 else (layers.pop(), 'unknown')
                result[start] = (label, 'neighbours', 'inferred', label)

    # --- the check ---------------------------------------------------------------------------------------------------

    def hold_out(self, kind, seed):
        """Hides proof in ten turns: a tenth of the functions, of the classes, or of the stretches of 48 functions."""
        chance = random.Random(seed)
        proved = [start for start in self.main if start in self.proof]

        if kind == 'functions':
            chance.shuffle(proved)
            for k in range(CHECK_FOLDS):
                yield frozenset(proved[k::CHECK_FOLDS]), frozenset(), proved[k::CHECK_FOLDS]
        elif kind == 'classes':
            classes = sorted(set(self.owner.values()))
            chance.shuffle(classes)
            for k in range(CHECK_FOLDS):
                hidden = frozenset(classes[k::CHECK_FOLDS])
                tested = [start for start in proved if self.owner.get(start) in hidden]
                yield frozenset(tested), hidden, tested
        else:
            stretches = [self.main[i:i + CHECK_STRETCH] for i in range(0, len(self.main), CHECK_STRETCH)]
            chance.shuffle(stretches)
            for k in range(CHECK_FOLDS):
                hidden = frozenset(start for stretch in stretches[k::CHECK_FOLDS] for start in stretch)
                yield hidden, frozenset(), [start for start in proved if start in hidden]

    def check(self, kind, seed=1):
        """(function, truth, what the model says, grade) for everything that is proved."""
        outcome = []
        for hidden, hidden_classes, tested in self.hold_out(kind, seed):
            labels, chances = self.run_model(hidden, hidden_classes)
            said = [labels[int(best)] for best in chances.argmax(1)]
            before, after = self.nearest_evidence(said, hidden)
            for start in tested:
                i = self.index[start]
                outcome.append((start, self.proof[start][0], said[i],
                                self.grade(start, said, chances[i].max(), before[i], after[i], hidden)))
        return outcome


ADDRESS_IN_SOURCE = re.compile(r'0x([0-9A-Fa-f]{9})\b')
COMMENT = re.compile(r'/\*.*?\*/|//[^\n]*(?:\n\s*//[^\n]*)*', re.S)
SAYS_PARTLY = re.compile(r'not built|not here|in part|the part of|partly|only the|left out|unfinished|missing|not yet', re.I)
SAYS_OTHERWISE = re.compile(r'\bOurs\b|not built|in place of retail|unlike|instead of')


def read_built(program, folder):
    """Which functions our sources cite as rebuilt: start -> yes or partly. An address that only gives a value does not count."""
    cited = {}

    def cite(address, how):
        index = bisect.bisect_right(program.starts, address - program.image_base) - 1
        if index >= 0 and address - program.image_base < program.functions[index].end:
            start = program.starts[index]
            if cited.get(start) != 'yes':
                cited[start] = how

    for root, _, files in os.walk(folder):
        for file in files:
            if not file.endswith(('.cpp', '.h')):
                continue
            with open(os.path.join(root, file), encoding='utf-8', errors='replace') as f:
                text = f.read()

            for comment in COMMENT.finditer(text):
                body = comment.group(0)
                following = text[comment.end():comment.end() + 200].lstrip()
                before = text[text.rfind('\n', 0, comment.start()) + 1:comment.start()].strip()

                for match in ADDRESS_IN_SOURCE.finditer(body):
                    first = max(body.rfind('. ', 0, match.start()), 0)
                    last = body.find('. ', match.start())
                    if SAYS_OTHERWISE.search(body[first:last if last > 0 else len(body)]):
                        continue
                    if before and body.startswith('//') and not before.startswith(('struct', 'case')):
                        continue
                    if body.startswith('/*') and re.match(r'(enum|static constexpr|constexpr \w+ k|using)\b', following):
                        continue
                    cite(int(match.group(1), 16), 'partly' if SAYS_PARTLY.search(body) else 'yes')

    return cited


def read_names(path):
    """{"0x140001000": "Name"} or {"0x140001000": ["Name", ...]}"""
    if not path:
        return {}
    with open(path, encoding='utf-8') as f:
        return {int(address, 16): name if isinstance(name, str) else name[0] for address, name in json.load(f).items()}


def print_check(census):
    for kind in ('functions', 'classes', 'stretches'):
        outcome = census.check(kind)
        rates = collections.defaultdict(lambda: [0, 0, 0])
        for _, truth, said, grade in outcome:
            for key in ((grade or 'nothing',), (said,)) if grade in ('neighbours', 'callers') else ((grade or 'nothing',),):
                rates[key][0] += 1
                rates[key][1] += truth == said
                rates[key][2] += truth[0] == said[0] or grade == 'app' and {truth[0], said[0]} <= {'game', 'snow'}

        right = sum(truth == said for _, truth, said, _ in outcome)
        layer = sum(truth[0] == said[0] for _, truth, said, _ in outcome)
        print('%s hidden: %d tested, part right %.1f%%, layer right %.1f%%' % (kind, len(outcome), 100 * right / len(outcome),
                                                                               100 * layer / len(outcome)))
        for key in sorted(rates, key=str):
            count, part_right, layer_right = rates[key]
            name = key[0] if isinstance(key[0], str) else ' / '.join(key[0])
            print('    %-58s %6d  part %5.1f%%  layer %5.1f%%' % (name, count, 100 * part_right / count, 100 * layer_right / count))


def main(argv):
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument('program')
    parser.add_argument('out', nargs='?')
    parser.add_argument('--names')
    parser.add_argument('--src')
    parser.add_argument('--leaning')
    parser.add_argument('--check', action='store_true')
    options = parser.parse_args(argv[1:])

    program = Program(options.program)
    names = {address - program.image_base: name for address, name in read_names(options.names).items()}
    census = Census(program, names)

    if options.check:
        print_check(census)
        return 0
    if not options.out:
        parser.error('where to? give the .csv')

    labels = census.label_everything()
    built = read_built(program, options.src) if options.src else {}
    totals = collections.defaultdict(lambda: [0, 0, 0, 0])

    with open(options.out, 'w', newline='', encoding='utf-8') as f:
        writer = csv.writer(f, lineterminator='\n')
        writer.writerow(('address', 'size', 'name', 'layer', 'part', 'basis', 'sure', 'built'))
        for start, end, _ in program.functions:
            (layer, part), basis, sure, _ = labels[start]
            writer.writerow(('%#x' % (program.image_base + start), end - start, names.get(start, ''), layer, part, basis, sure,
                             built.get(start, '')))
            row = totals[layer, part]
            row[0] += 1
            row[1] += end - start
            row[2] += sure != 'inferred'
            row[3] += start in built

    if options.leaning:
        with open(options.leaning, 'w', encoding='utf-8') as f:
            json.dump({'%#x' % (program.image_base + start): list(entry[3]) for start, entry in labels.items()}, f)

    print('%d functions, %d bytes' % (len(program.functions), sum(end - start for start, end, _ in program.functions)))
    print('%-10s %-46s %9s %10s %9s %6s' % ('layer', 'part', 'functions', 'bytes', 'not inf.', 'built'))
    for (layer, part), (count, size, sure, done) in sorted(totals.items()):
        print('%-10s %-46s %9d %10d %8d%% %6d' % (layer, part, count, size, 100 * sure // count, done))
    return 0


if __name__ == '__main__':
    sys.exit(main(sys.argv))
