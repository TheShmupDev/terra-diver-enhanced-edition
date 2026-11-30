"""Game-specific control-flow information for the pinned Saturn static recompiler."""
from saturnrecomp import build
from saturnrecomp.recomp import discover
from saturnrecomp.recomp.__main__ import generate


class TerraProgram(discover.Program):
    def _switch(self, address):
        # The Rev A graphics decoder branches into unrolled byte-copy loops.
        # Its register contains 6 * (127 - length). Each copy spans three SH-2
        # instructions. A zero-length copy lands on the instruction after the loop.
        if self.img.base == 0x06004000 and address in (0x06004726, 0x06004A3C, 0x06004DBC, 0x06005108):
            first = address + 4
            return list(range(first, first + 6 * 128, 6)), 0, 0
        return super()._switch(address)


def generate_native(game, destination):
    # Module discovery is selected at construction in this toolkit revision.
    original = discover.Program
    discover.Program = TerraProgram
    try:
        generate(build.specs(game), str(destination), title=game.name,
                 callable_entries={module.name for module in game.modules if module.callable_entry})
    finally:
        discover.Program = original
