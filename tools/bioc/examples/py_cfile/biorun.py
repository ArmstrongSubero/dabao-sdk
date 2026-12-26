# biorun.py: run C functions on the BIO cores from CircuitPython
#
# Copyright (c) 2026 Armstrong Subero
# SPDX-License-Identifier: Apache-2.0
#
# bioc.py builds every function named in a run or run_every call into
# biocores.py, from Python functions in code.py or C functions in
# cores.c. This file starts them on the cores and passes words to and
# from them. Copy it to the CIRCUITPY drive beside biocores.py.

import board
import baobio

FCLK_HZ = 700_000_000
MAX_ARGS = 7

_slots = {}
_cores = {}
_shared = []
_extra = 0


class Shared:
    """Words of memory the main CPU and the core functions both reach."""

    def __init__(self, words):
        if not hasattr(baobio, "Memory"):
            raise RuntimeError("This firmware has no baobio.Memory")

        self._memory = baobio.Memory(words * 4)
        self.address = self._memory.address
        _shared.append(self)

    def __len__(self):
        return len(self._memory) // 4

    def __getitem__(self, index):
        return self._memory[index]

    def __setitem__(self, index, value):
        self._memory[index] = value & 0xFFFFFFFF

    @property
    def memory(self):
        return self._memory

    def flush(self):
        self._memory.flush()


def us(n):
    return n * 700


def ms(n):
    return n * 700_000


def _out_fifo(core):
    return (core + 2) & 3


def _pin(number):
    if number < 16:
        name = "PB%d" % number
    else:
        name = "PC%d" % (number - 16)

    if not hasattr(board, name):
        raise ValueError(name + " is not on the header")

    return getattr(board, name)


def _release():
    for core in _cores.values():
        core.deinit()

    _cores.clear()


def _restart():
    _release()

    taken = 0
    extra = _extra

    for number in sorted(_slots):
        words, pins, arg_pins, hz, args = _slots[number]
        mask = pins | extra
        extra = 0

        for i, value in enumerate(args):
            if arg_pins & (1 << i):
                mask |= 1 << (value & 31)

        mask &= ~taken
        taken |= mask

        objects = tuple(_pin(n) for n in range(32) if mask & (1 << n))

        _cores[number] = baobio.Core(number, words, frequency=hz,
                                     pins=objects)

    if not _cores:
        return

    first = _cores[min(_cores)]

    for fifo in range(4):
        first.clear(fifo)

    baobio.start(*_cores.values())

    for number in sorted(_slots):
        for value in _slots[number][4]:
            _cores[number].write(number, value & 0xFFFFFFFF)


def _built(function, core):
    if not isinstance(function, tuple):
        import biocores

        name = function.__name__

        if not hasattr(biocores, name):
            raise ValueError(name + " is not in biocores, run bioc again")

        function = getattr(biocores, name)

    name, built = function

    if core not in built:
        raise ValueError("%s was not built for core %d, run bioc again"
                         % (name, core))

    return built[core]


def run_every(function, core, hz, *args):
    words, pins, arg_pins, uses = _built(function, core)

    if len(args) > MAX_ARGS:
        raise ValueError("At most %d arguments" % MAX_ARGS)

    hidden = []

    for index in uses:
        if index >= len(_shared):
            raise RuntimeError("Make the Shared memory before run")

        hidden.append(_shared[index].address)

    before = _slots.get(core)
    _slots[core] = (words, pins, arg_pins << len(hidden), hz,
                    tuple(hidden) + args)

    try:
        _restart()
    except Exception:
        if before is None:
            del _slots[core]
        else:
            _slots[core] = before

        _restart()
        raise


def run(function, core, *args):
    run_every(function, core, 0, *args)


def stop(core):
    if core not in _slots:
        return

    del _slots[core]
    _cores[core].stop()

    if not _slots:
        _release()


def stop_all():
    _slots.clear()
    _release()


def snap(core):
    baobio.snap_output(core)


def pins(mask):
    global _extra

    if _cores:
        raise RuntimeError("Call pins before run")

    _extra |= mask


def _running(core):
    if core not in _slots:
        raise RuntimeError("Core %d is not running" % core)

    return _cores[core]


def put(core, value):
    _running(core).write(core, value & 0xFFFFFFFF)


def get(core):
    return _running(core).read(_out_fifo(core))


def has(core):
    return _running(core).in_waiting(_out_fifo(core)) > 0
