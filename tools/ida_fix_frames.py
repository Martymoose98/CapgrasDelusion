"""ida_fix_frames.py - mends functions whose stack frame IDA got wrong, so that the decompiler takes them again.

Run it inside IDA: File, Script file (Alt+F7). It first only looks and says what it found; then it asks before it changes anything.
Without a window, on a copy of a database:

    idat -A -S"ida_fix_frames.py --fix" -Lfix.log copy.i64          --fix changes and saves; without it nothing is changed

"function frame is wrong" is what the decompiler says when the frame that IDA has for a function is not the one that its code makes. It
happens in functions that begin with "mov rax, rsp" and then push: IDA counts 8 bytes too many for the locals, and there the return address
is missing from the frame. How large a frame really is stands in the program itself, in the unwind information that Windows needs of every
function (.pdata): the pushes and the space that is taken from the stack. The script compares the two and makes the frame anew in the right
size. To correct the size alone (Alt+P in IDA) is not enough, since the return address does not come back by that.

The function itself is not touched: its name, comments and type stay, and so do names that somebody gave to variables on the stack.
"""
import datetime
import os
import shutil

import ida_auto
import ida_bytes
import ida_frame
import ida_funcs
import ida_hexrays
import ida_kernwin
import ida_loader
import ida_nalt
import ida_pro
import ida_segment
import ida_typeinf
import idc

RECORD_SIZE = 12  # of .pdata: begin, end, unwind information, all from the image's base
CODE_SIZE = 2
HEAD_SIZE = 4
SLOT = 8  # what a push takes
FLAG_CHAINED = 4  # the information goes on elsewhere: a part of a function, not its beginning

# The operations of the unwind information, by Microsoft's description of x64 exception handling.
PUSH_REGISTER = 0
ALLOCATE_LARGE = 1
ALLOCATE_SMALL = 2
PUSH_MACHINE_FRAME = 10
CODES_USED = {0: 1, 2: 1, 3: 1, 4: 2, 5: 3, 6: 1, 7: 1, 8: 2, 9: 3, 10: 1}  # ALLOCATE_LARGE has two or three
MACHINE_FRAME_SIZE = 40

NAMES_BY_IDA = ("var_", "arg_", "anonymous_", "__")
BITS_PER_BYTE = 8
SHOWN_FUNCTIONS = 40
STEPS_PER_MESSAGE = 20


def read_frame_size(unwind):
    """How many bytes a function takes from the stack: its pushes and its locals; None when the information does not say."""
    head = ida_bytes.get_bytes(unwind, HEAD_SIZE)

    if head is None or (head[0] >> 3) & FLAG_CHAINED:
        return None

    size = 0
    index = 0

    while index < head[2]:
        code = unwind + HEAD_SIZE + index * CODE_SIZE
        operation = ida_bytes.get_byte(code + 1) & 0xF
        info = ida_bytes.get_byte(code + 1) >> 4

        if operation == PUSH_REGISTER:
            size += SLOT
        elif operation == ALLOCATE_SMALL:
            size += info * SLOT + SLOT
        elif operation == ALLOCATE_LARGE:
            size += ida_bytes.get_dword(code + CODE_SIZE) if info else ida_bytes.get_word(code + CODE_SIZE) * SLOT
            index += 3 if info else 2
            continue
        elif operation == PUSH_MACHINE_FRAME:
            size += MACHINE_FRAME_SIZE + info * SLOT
        elif operation not in CODES_USED:
            return None

        index += CODES_USED[operation]

    return size


def find_wrong_frames():
    """(address, locals as IDA has them, locals as they are) for every function whose frame is not as large as its code makes it."""
    segment = ida_segment.get_segm_by_name(".pdata")

    if segment is None:
        raise RuntimeError("the database has no .pdata")

    base = ida_nalt.get_imagebase()
    wrong = []
    count = 0

    for record in range(segment.start_ea, segment.end_ea - RECORD_SIZE + 1, RECORD_SIZE):
        begin = ida_bytes.get_dword(record)
        function = ida_funcs.get_func(base + begin) if begin else None

        if function is None or function.start_ea != base + begin:
            continue

        size = read_frame_size(base + ida_bytes.get_dword(record + 8))
        count += 1

        if size is not None and size != function.frsize + function.frregs and size >= function.frregs:
            wrong.append((function.start_ea, function.frsize, size - function.frregs))

    print(f"{count} functions looked at, {len(wrong)} with a frame of another size")

    return wrong


def get_problem(address):
    """Why the decompiler refuses a function; empty when it takes it."""
    failure = ida_hexrays.hexrays_failure_t()
    ida_hexrays.mark_cfunc_dirty(address)
    result = ida_hexrays.decompile(address, failure)

    return "" if result is not None else failure.desc()


def get_variables(function):
    """The variables on a function's stack: their places, seen from the end of the locals, and their names."""
    frame = ida_typeinf.tinfo_t()
    members = ida_typeinf.udt_type_data_t()

    if not ida_frame.get_func_frame(frame, function) or not frame.get_udt_details(members):
        return frame, {}

    return frame, {member.offset // BITS_PER_BYTE - function.frsize: (index, member.name) for index, member in enumerate(members)}


def make_frame(address, size):
    """Makes a function's frame anew with that many bytes of locals. The variables that somebody named are named so again."""
    function = ida_funcs.get_func(address)
    saved, purged = function.frregs, function.argsize
    names = get_variables(function)[1]

    ida_frame.del_frame(function)
    function = ida_funcs.get_func(address)

    if not ida_frame.add_frame(function, size, saved, purged):
        return

    ida_funcs.reanalyze_function(function)
    ida_auto.auto_wait()
    function = ida_funcs.get_func(address)

    for place, (_, name) in names.items():
        frame, variables = get_variables(function)
        index, new_name = variables.get(place, (None, name))

        if index is not None and new_name != name and not name.startswith(NAMES_BY_IDA):
            frame.rename_udm(index, name)


def keep_copy():
    """Copies the database as it was saved last, with the time in the name."""
    path = ida_loader.get_path(ida_loader.PATH_TYPE_IDB)
    copy = f"{os.path.splitext(path)[0]}.before_frames_{datetime.datetime.now():%m%d_%H%M}.i64"

    if os.path.splitext(path)[1] == ".i64" and os.path.exists(path):
        shutil.copy2(path, copy)
        print(f"a copy of the last saved state is in {copy}")


def fix(wrong):
    mended = 0

    for number, (address, before, after) in enumerate(wrong):
        if number % STEPS_PER_MESSAGE == 0:
            ida_kernwin.replace_wait_box(f"Mending frames: {number} of {len(wrong)}")

        if ida_kernwin.user_cancelled():
            print("stopped; what is mended stays so")
            break

        name = ida_funcs.get_func_name(address)
        problem = get_problem(address)

        if not problem:
            continue  # the decompiler takes it as it is

        make_frame(address, after)
        left = get_problem(address)

        if left:
            make_frame(address, before)
            print(f"  {address:#x} {name}: left as it was. Before: {problem}; with {after:#x}: {left}")
            continue

        mended += 1
        print(f"  {address:#x} {name}: locals {before:#x} -> {after:#x}, decompiles now")

    print(f"{mended} functions mended")

    return mended


def main():
    is_batch = bool(ida_kernwin.cvar.batch)
    ida_auto.auto_wait()

    if not ida_hexrays.init_hexrays_plugin():
        print("the decompiler is not there")
        return

    wrong = find_wrong_frames()

    for address, before, after in wrong[:SHOWN_FUNCTIONS]:
        problem = get_problem(address) or "decompiles all the same"
        print(f"  {address:#x} {ida_funcs.get_func_name(address)}: IDA has {before:#x}, the program {after:#x}; {problem}")

    if not wrong:
        return

    if is_batch:
        if "--fix" in idc.ARGV and fix(wrong):
            ida_loader.save_database(None, 0)

        return

    question = f"{len(wrong)} functions have a frame of the wrong size; the list is in the output window.\n\nMend them? The last saved " \
               "state of the database is copied first. The change itself is not saved until you do."

    if ida_kernwin.ask_yn(ida_kernwin.ASKBTN_YES, question) == ida_kernwin.ASKBTN_YES:
        ida_kernwin.show_wait_box("Mending frames")

        try:
            keep_copy()
            fix(wrong)
        finally:
            ida_kernwin.hide_wait_box()
            ida_kernwin.refresh_idaview_anyway()


main()

if ida_kernwin.cvar.batch:
    ida_pro.qexit(0)
