"""Import the Japanese ST-V cartridge and BIOS and build their native executable."""
import binascii
import hashlib
import os
from pathlib import Path
import struct
import subprocess
import tempfile
from zipfile import BadZipFile, ZipFile
import zlib

from saturnrecomp.recomp.__main__ import generate
from saturnrecomp.recomp import emit
from saturnrecomp.sh2 import Image

from .combat_codegen import add_state_continuations, charge_combat_blocks
from .ship_codegen import ShipBody
from .sh2_issue import decode_table, time_body
from .stv_overlays import stage_images

ROOT = Path(__file__).resolve().parents[1]
ASSETS = ROOT / "private" / "variants" / "stv"
GENERATED = ROOT / "build" / "stv-generated"
BUILD = ROOT / "build" / "stv"
CHIPS = (
    ("fpr19188.13", 0x100000, "96e1bab8bdadf7071afac2a0a6dd8fd8989f12a6"),
    ("mpr19189.2", 0x400000, "6691b5af2cacd6092ec03886b78c2565953fa297"),
    ("mpr19190.3", 0x400000, "dd332ac79f0a6d82b6bde35b795b2845003dd1a5"),
    ("mpr19191.4", 0x400000, "01fe4832ece8638ea6f4060099d9105fe8092c88"),
    ("mpr19192.5", 0x200000, "eb3ba9758487d0e8c4bbfc41453fe35b35cce3bf"),
)
BIOS = ("epr-20091.ic8", 0x80000, "eff0f54c70bce05ff3a289bf30b1027e1c8cd117")


def read_chips(path, required):
    try:
        with ZipFile(path) as archive:
            result = []
            for name, size, digest in required:
                entries = [item for item in archive.infolist()
                           if item.filename.rsplit("/", 1)[-1].lower() == name]
                if len(entries) != 1 or entries[0].file_size != size:
                    raise ValueError(f"{path} must contain one {name} ({size} bytes).")
                data = archive.read(entries[0])
                if hashlib.sha1(data).hexdigest() != digest:
                    raise ValueError(f"Unsupported revision of {name} in {path}.")
                result.append(data)
            return result
    except BadZipFile as error:
        raise ValueError(f"Invalid arcade ROM archive at {path}.") from error


def swap_words(data):
    image = bytearray(len(data))
    image[::2], image[1::2] = data[1::2], data[::2]
    return image


def write(path, data):
    if path.exists() and path.read_bytes() == data:
        return
    path.parent.mkdir(parents=True, exist_ok=True)
    with tempfile.NamedTemporaryFile(dir=path.parent, delete=False) as stream:
        stream.write(data)
    try:
        os.replace(stream.name, path)
    finally:
        Path(stream.name).unlink(missing_ok=True)


def import_roms(game_zip, bios_zip):
    program, *graphics = read_chips(game_zip, CHIPS)
    bios = swap_words(read_chips(bios_zip, [BIOS])[0])
    cart = bytearray(b"\xff" * 0x400000)
    cart[1:0x200000:2] = program
    cart[0x200000:0x300000] = cart[0x300000:0x400000] = program
    for chip in graphics:
        cart.extend(swap_words(chip))
    write(ASSETS / "cartridge.bin", cart)
    write(ASSETS / "firmware.bin", bios)
    cabinet = bytearray(b"\xff" * 128)
    cabinet[:4] = b"SEGA"
    cabinet[0x0c:0x1c] = bytes.fromhex("000000010100010100000000000808fd")
    cabinet[0x1c:0x26] = program[0xf40:0xf42] + program[0xf48:0xf50]
    struct.pack_into(">H", cabinet, 8, binascii.crc_hqx(cabinet[0x0c:0x42], 0x5a81) ^ 0xffff)
    cabinet[0x44:] = cabinet[8:0x44]
    write(ASSETS / "cabinet.bin", cabinet)
    return program, bios


def words(data):
    return [value for value, in struct.iter_unpack(">I", data)]


def script_calls(data):
    # Entity spawns (0x800A, 0x800C) contain two halfwords before their
    # function pointer. The call opcode (0x8012) contains one argument.
    calls = set()
    for i in range(0, len(data) - 9, 2):
        op = data[i:i + 2]
        if op == b"\x80\x12":
            calls.add(struct.unpack_from(">I", data, i + 4)[0])
        elif op in (b"\x80\x0a", b"\x80\x0c"):
            calls.add(struct.unpack_from(">I", data, i + 6)[0])
    return calls


def configuration(program, bios):
    specs = []
    def module(name, data, base, entries):
        path = ASSETS / "modules" / (name + ".bin")
        write(path, data)
        specs.append((name, str(path), base, sorted(set(entries))))

    source, base, count, entry = struct.unpack_from(">4I", program, 0xf10)
    if (source, base, count, entry) != (0x22002000, 0x06004000, 0x38000, 0x06004000):
        raise ValueError("Unexpected ST-V cartridge bootstrap.")
    # The BIOS copies 0xE0000 bytes. The later part contains stage images
    # linked for a different address and must never be translated as resident code.
    resident = program[(source - 0x22000000) // 2:0x6bd34]
    # Resident callbacks referenced from the independently linked stage overlays.
    resident_entries = {
        base, base + 10, base + 20,
        0x060111b0,  # the seventh overlay calls this resident graphics loader at 060E0130 and 060E0182
        0x0600c000, 0x0600da22, 0x0600edea, 0x0600ef32, 0x0600f03e, 0x0600fb80,
        0x060115ba, 0x06011c08, 0x06011db6, 0x06013700, 0x06013a30, 0x06013a56, 0x06013a7c, 0x06013ad6,
        0x06013b36, 0x06013c42, 0x06014082, 0x0601426c, 0x0601432e, 0x0601444a,
        0x0602149a, 0x06024226, 0x0602425a, 0x060245d0, 0x060272ba, 0x06027410,
        0x0602741c, 0x06027864, 0x06027b74, 0x06027b8a, 0x06027bac, 0x0602824c,
        0x0602df1a, 0x06032ac4, 0x06032b88, 0x060412a0, 0x06042248, 0x06044d6e,
        0x06044da0, 0x0604b04c,
    }
    # The IRQ dispatch table has 256 six-byte "mov #vector; bra; shll2" stubs.
    resident_entries.update(range(0x06055860, 0x06055e60, 6))
    callbacks = script_calls(resident)
    module("CARTRIDGE_BOOT", program[0x100:0x1000], base + 0x100, (base + 0xe00, base + 0xf00))
    signatures = []
    stage_entries = (0x308, 0x198, 0x954, 0x1a2, 0x224, 0x1792, 0)
    for index, ((stage, data), offset) in enumerate(zip(stage_images(program), stage_entries, strict=True)):
        calls = script_calls(data)
        callbacks.update(calls)
        local = {target for target in calls if stage <= target < stage + len(data) and target % 2 == 0}
        local.add(stage + offset)
        module(f"ARCADE_{index + 1}", data, stage, local)
        signatures.append(f"    {{0x{zlib.crc32(data[:64]):08X}u, 0x{zlib.crc32(data):08X}u}},\n")
    resident_entries.update(target for target in callbacks if base <= target < 0x0605f934 and target % 2 == 0)
    module("STV", resident, base, resident_entries)
    write(GENERATED / "stage-signatures.inc", "".join(signatures).encode())
    vectors = words(bios[:0xe00])
    firmware_entries = {p for p in vectors if 0x200 <= p < 0x6700 and p % 2 == 0}
    firmware_entries.update((0x220, 0x240, 0x43b8, 0x44e8))
    firmware_entries.update(0x4164 + offset for offset in struct.unpack_from(">6h", bios, 0x4164))
    module("FIRMWARE", bios[0x200:0x10000], 0x200, firmware_entries)
    # The relocated operator menu calls these RAM-test routines in place in ROM.
    module("DIAGNOSTICS", bios[0x2f000:0x30000], 0x2f000,
           (0x2f000, 0x2f440, 0x2f55a, 0x2f65e, 0x2f76c))
    ram_entries = {p for p in words(bios[:0x32400]) if 0x06000c00 <= p < 0x06002800 and p % 2 == 0}
    # This block is copied from ROM to RAM. Its callable start must retain a
    # stable identity when the firmware rewrites the data immediately following it.
    module("SERVICES", bios[0x30000:0x32400], 0x06000c00, ram_entries)
    menu = bios[0x8000:0x30000]
    menu_entries = {p for p in vectors if 0x06010000 <= p < 0x06030000 and p % 2 == 0}
    # The firmware branches between ROM and relocated BIOS code using BSRF.
    image = Image(bios, 0)
    for pc in range(0x200, 0x6700, 2):
        call = image.insn(pc)
        if call.op != "bsrf":
            continue
        literal = image.insn(pc - 2)
        if literal.n == call.n and literal.op in ("mov.l", "mov.w") and literal.target is not None:
            offset = image.literal(literal)
            target = (pc + 4 + offset) & 0xffffffff if offset is not None else 0
            if 0x06010000 <= target < 0x06030000:
                menu_entries.add(target)
    menu_entries.update((0x0601258c, 0x0601270c, 0x060153de))
    module("CABINET", menu, 0x06010000, menu_entries)
    # IC12 tests high work RAM after copying it to low RAM. The BIOS runs
    # this restore routine from the copy, including its PC-relative DMA table.
    module("WORK_RAM_RESTORE", menu[0xcd1c:0xcd6c], 0x0021cd1c, (0x0021cd1c,))
    return specs



class FirmwareBody(ShipBody):
    ship_platform = "stv"

    # The cartridge uploads its attract art in blocking batches. The playable
    # scenes stream the same formats alongside the rest of the frame.
    attract_transfer_costs = {0x0600474c: 140, 0x06004760: 600, 0x0600476a: 520,
                             0x06004800: 900, 0x06004856: 1410}

    # JUET reads a cartridge token, then emits one or more tile bytes.
    # Charge the token once regardless of the length of the run.
    stage_ring_costs = {0x06004800: 724, 0x06004856: 892}
    stage_token_costs = {0x0600487e: 1187, 0x060047ca: 1397}

    # Extra ns per operation, above the translator's normal loop/call polls.
    # Estimated from the SH-2 PCs and transfer pointers on successive VBlanks.
    # Generic copies are charged only when accessing the measured memory banks.
    transfer_costs = {
        0x00000d16: ("mov.l", 490),   # relocate BIOS from ROM to work RAM
        0x00001768: ("mov.b", 370),   # unpack the BIOS sound program, literal
        0x000017b2: ("mov.b", 2150),  # read back from sound RAM and copy
        0x00002cba: ("mov.b", 263),   # clear sound memory
        0x00003f4c: ("mov.l", 1030),  # upload BIOS sound tables
        0x00003f60: ("mov.l", 1030),
        0x00003f74: ("mov.l", 1030),
        0x0000401c: ("mov.w", 265),   # fill sound RAM with 16-bit words
        0x00004538: ("mov.w", 2890),  # firmware copies two odd-lane ROM bytes
        0x000046f4: ("mov.w", 1190),  # one odd-lane cartridge byte
        0x060040a2: ("mov.b", 1350),  # bootstrap copies odd-lane ROM bytes
        0x060040c4: ("mov.b", 1350),
        0x06004112: ("mov.w", 445),   # stage overlay copy
        0x0600474c: ("mov.b", 165),   # direct graphics decoder, repeated byte
        0x06004760: ("mov.b", 780),   # literal byte
        0x0600476a: ("mov.b", 630),   # next token
        0x06004800: ("mov.b", 1050),  # ring-buffer decoder, back reference
        0x06004856: ("mov.b", 1640),  # literal byte
        # Each transformed tile is written to both tilemaps. The JUET trace places
        # the opening HUD write on scanline 4 with this transfer time.
        0x06024472: ("mov.w", 3264),
        0x06053790: ("mov.b", 456),   # copy cartridge samples into sound RAM
        0x060537b0: ("mov.b", 456),
    }

    def emit(self):
        lines = super().emit()
        if self.img.base in (0x200, 0x06000c00):
            time_body(self, lines)
            return lines
        if self.img.base not in (0x06004000, 0x060E0000):
            return lines
        if self.img.base == 0x06004000 and self.f.entry in (0x0600472c, 0x06004790):
            lines[1:1] = ["    const auto scene = ld8(0x0608DA80u);",
                          "    const bool attract = scene == 7 || scene == 12 || scene == 14;"]
            self.locations = [(a, i + 2, kind) for a, i, kind in self.locations]
        # The direct decoder charges cartridge time per literal and per token.
        # Its back-references read the output buffer in work RAM.
        direct_decoder = self.img.base == 0x06004000 and self.f.entry == 0x0600472c
        charge_combat_blocks(self, lines, (0x0600475c, 0x0600476a) if direct_decoder else (),
                             display_waits=(0x0605D9DE, 0x0605D9E6))
        if self.img.base == 0x06004000 and self.f.entry == 0x06012206:
            # JUET uses the same dispatcher for the introduction and live play.
            # The stage counter becomes nonzero when the first update finishes.
            index = next(i for a, i, kind in self.locations if a == 0x06012270 and kind == "insn")
            lines[index] = ("    combat.select_gameplay(c, c.r[0] == 2 && ld8(0x0608DA80) == 6"
                            " && ld32(0x060BD9A8) != 0); " + lines[index].lstrip())
            lines.insert(1, "    terra_timing::CombatLoop combat;")
            self.locations = [(a, i + 1, kind) for a, i, kind in self.locations]
        time_body(self, lines)
        if self.img.base == 0x06004000 and self.f.entry in (0x06004790, 0x0600D9BC):
            # The ring decoder and SGL texture catalog execute before the stage counter starts.
            lines[1:1] = ["    terra_timing::CombatLoop loading;",
                          "    if (!terra_timing::combat_active && stv_timing::stage_loading()) loading.select(c, true);"]
            self.locations = [(a, i + 2, kind) for a, i, kind in self.locations]
        add_state_continuations(self, lines, True)
        return lines

    def _stmt(self, ins):
        original = super()._stmt(ins)
        if self.img.base == 0x06004000:
            # JUET: full-stock pickup, two bomb firing paths and respawn.
            if ins.pc == 0x06015b76:
                assert ins.text == "extu.b r5,r5"
                return original + " c.r[5] = enhanced::bonus_index(c.r[5]);"
            if ins.pc == 0x06015b86:
                assert ins.text == "mov #6,r4"
                return "c.r[4] = enhanced::cap_bonus ? 5 : 6;"
            if ins.pc == 0x06015b98:
                assert ins.text == "add #1,r2"
                return "if (!enhanced::single_step) { " + original + " }"
            if ins.pc == 0x06015ba6:
                assert ins.text == "mov.b r3,@r2"
                return "c.r[3] = enhanced::bonus_index(c.r[3]); " + original
            if ins.pc == 0x06015b6a:
                return ("if (enhanced::extend_stock) enhanced_collect_bomb(c); " + original)
            if ins.pc in (0x0601880c, 0x0601896c):
                assert ins.text == "add #-1,r1"
                return ("if (!enhanced::extend_stock || !enhanced_spend_reserve(c.r[10])) { " + original + " }")
            if ins.pc in (0x060197e4, 0x060197fa):
                return ("if (enhanced::extend_stock) enhanced::reserve[c.r[2] - enhanced::stock_address] = 0; " + original)
        if self.img.base == 0x06010000:
            if ins.pc == 0x06012e26:
                # The cabinet BIOS reads the 4 KiB odd-lane cartridge header.
                # Successive reads are 61 SH-2 clocks apart, including the loop.
                assert ins.text == "mov.w @r2,r1"
                return ("if ((c.r[2] & 0x1e000000u) == 0x02000000u) "
                        "stv_timing::advance(c, 1730); " + original)
            # Video RAM fills write two longwords per iteration. The packed
            # cabinet graphics emit one byte per literal or back-reference.
            costs = {0x06024a04: ("mov.l", 45), 0x06025716: ("mov.b", 1230),
                     0x06025762: ("mov.b", 1230)}
            if ins.pc in costs:
                opcode, ns = costs[ins.pc]
                assert ins.op == opcode
                return f"stv_timing::advance(c, {ns}); " + original
        if self.img.base == 0x2f000 and ins.pc in (0x2f500, 0x2f612):
            # The BIOS computes the next pattern once per tested byte or word.
            # The two 512 KiB low RAM chips each take about 1,380 video fields.
            assert ins.text == "mov r12,r10"
            return "stv_timing::advance(c, 1410); " + original
        if self.img.base == 0x06004000 and ins.pc in self.stage_token_costs:
            return f"if (scene == 6) stv_timing::advance(c, {self.stage_token_costs[ins.pc]}); " + original
        if self.img.base not in (0x200, 0x06004000) or ins.pc not in self.transfer_costs:
            return original
        opcode, ns = self.transfer_costs[ins.pc]
        assert ins.op == opcode
        if ins.pc in self.attract_transfer_costs:
            if ins.pc in self.stage_ring_costs:
                ns = f"(scene == 6 ? {self.stage_ring_costs[ins.pc]} : {ns})"
            ns = f"attract ? {self.attract_transfer_costs[ins.pc]} : {ns}"
        if ins.pc == 0x06024472:
            # Each transformed tile already incurs 60 issue units (1,600 ns)
            # in the timed combat loop. JUET writes successive map words about
            # 3.84 us apart. Charging the full transfer again gives 5.52 us.
            ns = f"terra_timing::combat_active && !c.cpu ? 1600 : {ns}"
        charge = f"stv_timing::advance(c, {ns});"
        if ins.pc in (0x06053790, 0x060537b0):
            charge = f"if (stv_timing::cartridge_to_sound_ram(c)) {charge}"
        elif ins.pc == 0x00002cba:
            charge = f"if (stv_timing::sound_ram(c.r[4])) {charge}"
        elif ins.pc in (0x00001768, 0x000017b2):
            charge = f"if (stv_timing::sound_ram(c.r[5])) {charge}"
        return f"{charge} {original}"

    def _insn(self, pc):
        code, label = super()._insn(pc)
        if self.img.base == 0x200 and pc in (0x4f1e, 0x4f32):
            # These short DT/BF loops set the high and low EEPROM clock widths.
            assert self.img.insn(pc).op == "bf" and "SH2_POLL(c);" in code
            code = code.replace("SH2_POLL(c);", "stv_timing::advance(c, 125);")
        if self.img.base == 0x200 and pc == 0xd08:
            # One poll per longword would give both work RAM banks the same speed.
            assert self.img.insn(pc).op == "bf/s" and "SH2_POLL(c);" in code
            code = code.replace("SH2_POLL(c);", "stv_timing::ram_fill(c, c.r[3]);")
        # During the high RAM test, the original firmware moves both SP and
        # the return PC to low RAM, then moves them back after restoring RAM.
        if self.img.base == 0x06010000:
            if pc == 0x0601c8b0:
                code = code.replace("SH2_RET(c, 0x0601C8B4u)", "SH2_RET(c, 0x0021C8B4u)")
            elif pc == 0x0601c8b8:
                code = code.replace("0x0601C8BCu", "0x0021C8BCu")
            elif pc == 0x0601c8be:
                code = code.replace("c.pr = 0x0601C8C2u", "c.pr = 0x0021C8C2u")
        # The reset vector enters through the cache-through alias. The two
        # register-relative jumps in its prologue switch to cached addresses.
        if self.img.base == 0x200 and pc in (0x21c, 0x23c):
            value = pc + 4
            code = code.replace(f"0x{value:X}u +", f"0x{0x20000000 + value:X}u +")
        return code, label


def prepare(game_zip, bios_zip, jobs, output=BUILD, options=()):
    if jobs < 1:
        raise ValueError("--jobs must be positive.")
    program, bios = import_roms(game_zip, bios_zip)
    specs = configuration(program, bios)
    original_body = emit.Body
    try:
        emit.Body = FirmwareBody
        generate(specs, str(GENERATED), title="Terra Diver (ST-V)",
                 hooks={"STV": (0x06005870, 0x06005b48, 0x06012362, 0x06033b54)},
                 callable_entries={s[0] for s in specs if s[0] != "STV"},
                 replaces={"FIRMWARE": {0x43b8: "stv_firmware_clock"}})
        for module in ("firmware", "stv", "diagnostics", "cabinet"):
            header = GENERATED / f"p_{module}_funcs.h"
            write(header, b'#include "stv/transfer_timing.h"\n' + header.read_bytes())
        write(GENERATED / "sh2-issue-table.inc", decode_table())
        combat_headers = [GENERATED / f"p_{name}_funcs.h" for name in ("services", "firmware", "stv")]
        combat_headers.extend(GENERATED.glob("p_arcade_*_funcs.h"))
        for header in combat_headers:
            write(header, b'#include "sh2_issue.h"\n' + header.read_bytes())
        header = GENERATED / "p_stv_funcs.h"
        header.write_text('#include "oubu_homing.h"\n#include "player_state.h"\n' + header.read_text())
    finally:
        emit.Body = original_body
    subprocess.run(["cmake", "-S", GENERATED, "-B", output, "-G", "Ninja",
                    "-DCMAKE_BUILD_TYPE=Release", f"-DSATURN_RUNTIME={ROOT / 'vendor/saturn-recomp/runtime'}",
                    f"-DSATURN_EXTRA={ROOT / 'cmake/stv.cmake'}", "-DSATURN_NO_NET=ON",
                    "-DSATURN_REQUIRE_SDL=ON", "-DSATURN_VDP1_GPL=ON", *options], check=True)
    subprocess.run(["cmake", "--build", output, "--target", "saturn", "--parallel", str(jobs)], check=True)
    write(output / "stv-location.txt", (str(ASSETS / "cartridge.bin") + "\n").encode())
    print(f"Built TerraDiverSTV in {output}. Launch with port.py play stv.")
