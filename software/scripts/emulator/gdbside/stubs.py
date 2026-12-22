"""GDB-side stubs: return early from functions that touch peripherals QEMU
does not model. Nothing in the firmware image changes; the stub lives in GDB.

Usage inside gdb:  python STUBS = load_stubs([("func", retval_or_None), ...])
"""
import gdb
import re


def _block_range(pc):
    block = gdb.block_for_pc(pc)
    while block is not None and block.function is None:
        block = block.superblock
    return (block.start, block.end) if block is not None else None


def _func_range(spec):
    """(start, end) of a function. Code without debug info (the precompiled
    SDK libraries) has no block: its range is (start, start + 4096) and the
    caller stops at the first return."""
    start = None
    sym = gdb.lookup_global_symbol(spec) or gdb.lookup_static_symbol(spec)
    if sym is not None:
        start = int(sym.value().address)
    else:
        for command, pattern in ((f"info line {spec}", r"starts at address (0x[0-9a-f]+)"),
                                 (f"info address {spec}", r"at (?:address )?(0x[0-9a-f]+)")):
            try:
                m = re.search(pattern, gdb.execute(command, to_string=True))
            except gdb.error:
                m = None
            if m:
                start = int(m.group(1), 16)
                break
    if start is None:
        raise gdb.GdbError(f"cannot resolve {spec}")
    return _block_range(start) or (start, start + 4096)


def find_returns(spec):
    """Addresses of every retw/retw.n in the function."""
    start, end = _func_range(spec)
    arch = gdb.selected_inferior().architecture()
    rets = []
    for insn in arch.disassemble(start, end - 1):
        if insn["asm"].split()[0] in ("retw", "retw.n"):
            rets.append(insn["addr"])
            if end - start == 4096:
                break
    if not rets:
        raise gdb.GdbError(f"no retw in {spec}")
    return start, rets


def find_calls(spec, target):
    """Addresses of the call8 instructions in a function that call `target`."""
    start, end = _func_range(spec)
    arch = gdb.selected_inferior().architecture()
    calls = []
    for insn in arch.disassemble(start, end - 1):
        parts = insn["asm"].split()
        if parts and parts[0] == "call8" and len(parts) > 1:
            try:
                dest = int(parts[1], 16)
            except ValueError:
                continue
            if dest == target:
                calls.append(insn["addr"])
    return calls


class EarlyReturn(gdb.Breakpoint):
    """Breaks after the function's `entry` and jumps to its last retw."""

    def __init__(self, spec, retval=None, log=None):
        self.spec = spec
        self.retval = retval
        self.log = log
        start, rets = find_returns(spec)
        self.ret_addr = rets[-1]
        self.entry_addr = start
        self.hits = 0
        # `entry` is the first instruction (3 bytes); break right after it.
        super().__init__(f"*{start + 3:#x}", internal=True)

    def stop(self):
        self.hits += 1
        if self.retval is not None:
            gdb.execute(f"set $a2 = {int(self.retval)}")
        gdb.execute(f"set $pc = {self.ret_addr:#x}")
        if self.log is not None and self.hits <= 3:
            self.log(f"stub {self.spec} -> {self.retval}")
        return False
