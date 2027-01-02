#!/usr/bin/env python3
"""Write the UDB configuration (<name>.yaml) and the Sail configuration (sail.json) of each
RISCV_TLM configuration in ci/act4, from one description of what the simulator implements.

Usage: ci/act4/make-configs.py <riscv-arch-test (ACT4) checkout>

Each sail.json starts from an upstream QEMU configuration and replaces what describes the hart;
the embedded profile also replaces the memory map. Run it again after moving to a newer ACT4
commit, and commit the result. The other files of each configuration (test_config.yaml, link.ld,
rvmodel_macros.h, sim-args, xfail.txt) are written by hand.
"""
import json
import re
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
SAIL_VERSION = "0.17.1"

# name: (upstream Sail configuration to start from, XLEN, linux profile)
CONFIGS = {
    "riscv-tlm-linux-rv64": ("config/qemu/qemu-rv64-mu/sail.json", 64, True),
    "riscv-tlm-linux-rv32": ("config/qemu/qemu-rv32-mu/sail.json", 32, True),
    "riscv-tlm-embedded-rv64": ("config/qemu/qemu-rv64-m/sail.json", 64, False),
    "riscv-tlm-embedded-rv32": ("config/qemu/qemu-rv32-m/sail.json", 32, False),
}

# Extensions with a "supported" flag in sail.json that the simulator implements (besides M, A, S, U).
# F and D (-F fd) and Zba, Zbb, Zbs and Zicond (-X b,zicond) are optional in the simulator (see
# sim-args); the tests run with them
SAIL_SUPPORTED = {"Zicntr", "Zicsr", "Zifencei", "Zihpm", "Zmmul", "Zaamo", "Zalrsc", "Zca", "F", "D", "Zcd",
                  "Zba", "Zbb", "Zbs", "Zicond"}

# embedded profile memory map (inc/BusCtrl.h): RAM at 0, Trace at 0x40000000, timer at 0x40004000
EMBEDDED_RAM = (0x0, 0x1000000)
EMBEDDED_IO = (0x40000000, 0x10000)
EMBEDDED_DTB = 0x1000000   # a page after the RAM, only for Sail
SAIL_DEVICES = (0x2000000, 0x10000000)


def load_jsonc(path):
    """JSON with // comments and trailing commas, as the ACT4 configurations are written."""
    lines = []
    for line in Path(path).read_text().splitlines():
        out, in_string = "", False
        for i, c in enumerate(line):
            if c == '"' and (i == 0 or line[i - 1] != "\\"):
                in_string = not in_string
            if not in_string and line.startswith("//", i):
                break
            out += c
        lines.append(out)
    return json.loads(re.sub(r",(\s*[}\]])", r"\1", "\n".join(lines)))


def bits(value, length="xlen"):
    return {"len": length, "value": value}


# Zicclsm: misaligned loads and stores work in main memory; AMOs and LR/SC still trap
MISALIGNED = {"load_store": {"None": None}, "vector": {"None": None},
              "amo": {"Some": "AlignmentException"}, "lrsc": {"Some": "AlignmentException"}}


def region(base, size, io):
    return {
        "base": bits(hex(base), 64), "size": bits(hex(size), 64),
        "attributes": {
            "mem_type": "IOMemory" if io else "MainMemory", "cacheable": not io, "coherent": not io,
            "executable": not io, "readable": True, "writable": True,
            "read_idempotent": not io, "write_idempotent": not io,
            # Misaligned loads and stores to a device still trap (src/MemoryInterface.cpp)
            "misaligned_exceptions": {"load_store": {"Some": "AlignmentException"} if io else {"None": None},
                                      "vector": {"None": None},
                                      "amo": "AlignmentException", "lrsc": "AlignmentException"},
            "atomic_support": "AMONone" if io else "AMOArithmetic",
            "misaligned_atomicity_granule_size_exp": 0,
            "vector_misaligned_atomicity_granule_size_exp": 0,
            "reservability": "RsrvNone" if io else "RsrvEventual",
            "supports_cbo_zero": False, "supports_pte_read": not io, "supports_pte_write": not io,
        },
        "include_in_device_tree": not io,
    }


def sail(cfg, xlen, linux):
    """sail.json: what the simulator implements (src/, inc/Registers.h, inc/MMU.h)."""
    base = cfg["base"]
    base["xlen"] = xlen
    base["misa"]["has_non_standard_extensions"] = False
    base["privileged_isa_version"] = "Privileged_ISA_1_11"   # no menvcfg, mconfigptr, mseccfg
    base["hpmcounter_increments_in_self_hpmevent_write"] = False
    base["mcountinhibit"]["supported"] = False
    base["writable_fiom"] = linux          # Sail requires it with Sv32/Sv39 (no menvcfg in 1.11)
    base["writable_hpm_counters"] = bits("0x0", 32)          # mhpmcounter3..31 read zero
    base["mcounteren_writable_bits"] = bits("0xFFFF_FFFF" if linux else "0x0", 32)
    base["scounteren_writable_bits"] = bits("0xFFFF_FFFF" if linux else "0x0", 32)
    base["hcounteren_writable_bits"] = bits("0x0", 32)
    base["mtvec"] = {"direct": {"supported": True, "base_alignment": 2},
                     "vectored": {"supported": True, "base_alignment": 2}}
    base["stvec"] = {"direct": {"supported": linux},
                     "vectored": {"supported": linux, "base_alignment": 2}}
    base["vstvec"] = {"direct": {"supported": False}, "vectored": {"supported": False, "base_alignment": 2}}
    base["medeleg"]["delegatable_bits"] = bits("0x0000_0000_0000_B3FF" if linux else "0x0", 64)
    base["mideleg"]["delegatable_bits"] = bits("0x222" if linux else "0x0")
    base["mideleg"]["read_only_one_bits"] = bits("0x0")
    tval = base["xtval_nonzero"]
    for key in tval:
        tval[key] = key not in ("virtual_instruction", "load_guest_page_fault", "samo_guest_page_fault",
                                "fetch_guest_page_fault", "software_breakpoint", "hardware_breakpoint",
                                "software_check", "hardware_error", "reserved_exceptions")
    base["reserved_behavior"]["illegal_privilege"] = "IllegalPriv_Ignore"
    base["reserved_behavior"]["xtvec_mode"] = "Xtvec_Ignore"
    base["mstatus"]["fs_legal_states"] = "ExtContext_FourState"   # Off, Initial, Clean, Dirty
    base["mstatus"]["vs_legal_states"] = "ExtContext_Off"

    mem = cfg["memory"]
    mem["physaddr_bits"] = 56 if xlen == 64 else (34 if linux else 32)
    mem["asidlen"] = 0
    mem["pmp"].update({"count": 0, "usable_count": 0, "grain": 0})
    mem["misaligned"]["exceptions"] = MISALIGNED
    # One access within a page; an access that crosses pages translates both before either
    # part is done, so a fault on either leaves no effect
    mem["misaligned"]["default_allowed_within_exp"] = 12
    mem["misaligned"]["order_decreasing"] = False
    mem["misaligned"]["byte_by_byte"] = False
    if linux:
        for r in mem["regions"]:
            io = r["attributes"]["mem_type"] == "IOMemory"
            r["attributes"]["misaligned_exceptions"] = region(0, 0, io)["attributes"]["misaligned_exceptions"]
    else:
        # Sail's own CLINT and interrupt generator (ACT needs them) stay at the QEMU addresses,
        # in an IO region where the embedded profile has nothing
        mem["regions"] = [region(*EMBEDDED_RAM, io=False), region(EMBEDDED_DTB, 0x1000, io=False),
                          region(*SAIL_DEVICES, io=True), region(*EMBEDDED_IO, io=True)]
        mem["dtb_address"] = bits(hex(EMBEDDED_DTB), 64)

    plat = cfg["platform"]
    plat.update({"vendorid": 0, "archid": 0, "impid": 0, "hartid": 0, "wfi_available_to_user_mode": False})
    plat["reservation"]["require_exact_reservation_addr"] = True
    plat["reservation"]["invalidate_on_same_hart_store"] = False
    if not linux:
        # No CLINT or PLIC: the legacy timer (mtime in ns at 0x40004000) cannot be modelled in Sail.
        for kind in ("software", "external", "timer"):
            plat["interrupts"]["machine"][kind]["supported"] = False

    ext = cfg["extensions"]
    for name, value in ext.items():
        if isinstance(value, dict) and "supported" in value:
            value["supported"] = name in SAIL_SUPPORTED
        if isinstance(value, dict) and "mutable_misa" in value:
            value["mutable_misa"] = False
    # A floating-point instruction that sets an exception flag makes FS Dirty, even when the flag
    # was already set (inc/Registers.h accrueFpFlags)
    ext["F"]["fflags_dirty_policy"] = "Fflags_Dirty_Flag"
    ext["Zcf"]["supported"] = xlen == 32       # C.FLW, C.FSW, C.FLWSP, C.FSWSP: RV32 only
    ext["M"]["supported"] = True
    ext["A"]["supported"] = True
    ext["V"]["support_level"] = "Disabled"
    ext["S"]["supported"] = linux
    for kind in ("software", "external", "timer"):
        ext["S"]["interrupts"][kind]["supported"] = linux
    ext["U"]["supported"] = linux
    ext["Sv32"]["supported"] = linux and xlen == 32
    ext["Sv39"]["supported"] = linux and xlen == 64
    ext["Svbare"]["supported"] = linux
    ext["Svbare"]["sfence_vma_illegal_if_svbare_only"] = True
    # Svade: a page fault when A = 0, or D = 0 on a store; the page table walker writes no PTE
    ext["Svade"]["supported"] = linux
    ext["Svadu"]["supported"] = False
    cfg["$schema"] = re.sub(r"/download/[^/]+/", f"/download/{SAIL_VERSION}/", cfg["$schema"])
    return cfg


def array(values):
    return "[" + ", ".join("true" if v else "false" for v in values) + "]"


def udb(name, xlen, linux):
    """<name>.yaml: the same hart for the ACT4 framework, which selects and generates the tests."""
    profile = "linux profile (-P linux)" if linux else "embedded profile (default)"
    ext = ["I, version: \"= 2.1\"", "M, version: \"= 2.0\"", "Zmmul, version: \"= 1.0.0\"",
           "A, version: \"= 2.1.0\"", "Zaamo, version: \"= 1.0.0\"", "Zalrsc, version: \"= 1.0.0\"",
           "F, version: \"= 2.2.0\"", "D, version: \"= 2.2.0\"",
           "C, version: \"= 2.0\"", "Zca, version: \"= 1.0.0\"", "Zcd, version: \"= 1.0.0\"",
           "Zicsr, version: \"= 2.0\"",
           "Zifencei, version: \"= 2.0.0\"", "Zicntr, version: \"= 2.0\"", "Zihpm, version: \"= 2.0.0\"",
           "Zicond, version: \"= 1.0\"",
           "Zba, version: \"= 1.0.0\"", "Zbb, version: \"= 1.0.0\"", "Zbs, version: \"= 1.0.0\"",
           "Zicclsm, version: \"= 1.0.0\"", "Zihintpause, version: \"= 2.0.0\""]
    if xlen == 32:
        ext += ["Zcf, version: \"= 1.0.0\""]
    if linux:
        ext += ["U, version: \"= 1.0.0\"", "S, version: \"= 1.11.0\""]
    ext += ["Sm, version: \"= 1.11.0\""]
    if linux:
        ext += [f"Sv{39 if xlen == 64 else 32}, version: \"= 1.0.0\"", "Svbare, version: \"= 1.0.0\""]

    p = {
        "NON_STANDARD_EXTENSION_IMPLEMENTED": "false",
        "MISALIGNED_AMO": "false",
        "LRSC_RESERVATION_STRATEGY": '"reserve exactly enough to cover the access"',
        "LRSC_FAIL_ON_VA_SYNONYM": "false",
        "LRSC_MISALIGNED_BEHAVIOR": '"always raise misaligned exception"',
        "LRSC_FAIL_ON_NON_EXACT_LRSC": "true",
        "MUTABLE_MISA_A": "false",
        "MUTABLE_MISA_M": "false",
        "MUTABLE_MISA_C": "false",
        "MUTABLE_MISA_F": "false",
        "MUTABLE_MISA_D": "false",
        "HW_MSTATUS_FS_DIRTY_UPDATE": "precise",
        "MSTATUS_FS_LEGAL_VALUES": "[0, 1, 2, 3]",
        "TIME_CSR_IMPLEMENTED": "true",
        "MEI_INTR_IMPL": str(linux).lower(),
        "MSI_INTR_IMPL": str(linux).lower(),
        "MTI_INTR_IMPL": str(linux).lower(),
        "WFI_FINITE": "false",
        "MXLEN": str(xlen),
        "PRECISE_SYNCHRONOUS_EXCEPTIONS": "true",
        "TRAP_ON_ECALL_FROM_M": "true",
        "TRAP_ON_EBREAK": "true",
        "MARCHID_IMPLEMENTED": "false",
        "MIMPID_IMPLEMENTED": "false",
        "VENDOR_ID_BANK": "0",
        "VENDOR_ID_OFFSET": "0",
        "MISALIGNED_LDST": "true",
        "MISALIGNED_LDST_EXCEPTION_PRIORITY": "low",
        "MISALIGNED_MAX_ATOMICITY_GRANULE_SIZE": "4096",
        "MISALIGNED_SPLIT_STRATEGY": "custom",
        "TRAP_ON_ILLEGAL_WLRL": "false",
        "TRAP_ON_UNIMPLEMENTED_INSTRUCTION": "true",
        "TRAP_ON_RESERVED_INSTRUCTION": "true",
        "TRAP_ON_UNIMPLEMENTED_CSR": "true",
        "REPORT_VA_IN_MTVAL_ON_BREAKPOINT": "false",
        "REPORT_VA_IN_MTVAL_ON_LOAD_MISALIGNED": "true",
        "REPORT_VA_IN_MTVAL_ON_STORE_AMO_MISALIGNED": "true",
        "REPORT_VA_IN_MTVAL_ON_INSTRUCTION_MISALIGNED": "true",
        "REPORT_VA_IN_MTVAL_ON_LOAD_ACCESS_FAULT": "true",
        "REPORT_VA_IN_MTVAL_ON_STORE_AMO_ACCESS_FAULT": "true",
        "REPORT_VA_IN_MTVAL_ON_INSTRUCTION_ACCESS_FAULT": "true",
        "REPORT_ENCODING_IN_MTVAL_ON_ILLEGAL_INSTRUCTION": "true",
        "MTVAL_WIDTH": str(xlen),
        "PHYS_ADDR_WIDTH": "56" if xlen == 64 else ("34" if linux else "32"),
        "PMA_GRANULARITY": "12",
        "M_MODE_ENDIANNESS": "little",
        "MISA_CSR_IMPLEMENTED": "true",
        "MTVEC_ACCESS": "rw",
        "MTVEC_MODES": "[0, 1]",
        "MTVEC_BASE_ALIGNMENT_DIRECT": "4",
        "MTVEC_BASE_ALIGNMENT_VECTORED": "4",
        "MTVEC_ILLEGAL_WRITE_BEHAVIOR": "retain",
        "NUM_PMP_ENTRIES": "0",
        "HPM_COUNTER_EN": array([False] * 32),
        "MCOUNTINHIBIT_IMPLEMENTED": "false",
        "WFI_U_MODE": "false",
        # mcounteren exists only with U-mode
        "MCOUNTENABLE_EN": array([linux] * 32),
    }
    if linux:
        p.update({
            "MUTABLE_MISA_U": "false",
            "MUTABLE_MISA_S": "false",
            "U_MODE_ENDIANNESS": "little",
            "UXLEN": f"[{xlen}]",
            "TRAP_ON_ECALL_FROM_U": "true",
            "SEI_INTR_IMPL": "true",
            "SSI_INTR_IMPL": "true",
            "STI_INTR_IMPL": "true",
            "ASID_WIDTH": "0",
            "S_MODE_ENDIANNESS": "little",
            "SXLEN": f"[{xlen}]",
            "REPORT_VA_IN_MTVAL_ON_LOAD_PAGE_FAULT": "true",
            "REPORT_VA_IN_MTVAL_ON_STORE_AMO_PAGE_FAULT": "true",
            "REPORT_VA_IN_MTVAL_ON_INSTRUCTION_PAGE_FAULT": "true",
            "REPORT_VA_IN_STVAL_ON_BREAKPOINT": "false",
            "REPORT_VA_IN_STVAL_ON_LOAD_MISALIGNED": "true",
            "REPORT_VA_IN_STVAL_ON_STORE_AMO_MISALIGNED": "true",
            "REPORT_VA_IN_STVAL_ON_INSTRUCTION_MISALIGNED": "true",
            "REPORT_VA_IN_STVAL_ON_LOAD_ACCESS_FAULT": "true",
            "REPORT_VA_IN_STVAL_ON_STORE_AMO_ACCESS_FAULT": "true",
            "REPORT_VA_IN_STVAL_ON_INSTRUCTION_ACCESS_FAULT": "true",
            "REPORT_VA_IN_STVAL_ON_LOAD_PAGE_FAULT": "true",
            "REPORT_VA_IN_STVAL_ON_STORE_AMO_PAGE_FAULT": "true",
            "REPORT_VA_IN_STVAL_ON_INSTRUCTION_PAGE_FAULT": "true",
            "REPORT_ENCODING_IN_STVAL_ON_ILLEGAL_INSTRUCTION": "true",
            "STVAL_WIDTH": str(xlen),
            "SCOUNTENABLE_EN": array([True] * 32),
            "STVEC_MODES": "[0, 1]",
            "STVEC_BASE_ALIGNMENT_VECTORED": "4",
            "SATP_MODE_BARE": "true",
            "TRAP_ON_ECALL_FROM_S": "true",
            "MSTATUS_VS_LEGAL_VALUES": "[0]",
            "MEDELEG_DELEGATABLE": array([bool(0xB3FF >> i & 1) for i in range(64)]),
            "MIDELEG_DELEGATABLE": array([bool(0x222 >> i & 1) for i in range(64)]),
        })
    lines = [
        "# yaml-language-server: $schema=https://raw.githubusercontent.com/riscv/riscv-unified-db/main/spec/schemas/config_schema.json",
        "---",
        f"# UDB architecture configuration of RISCV_TLM, {profile}, RV{xlen} (-R {xlen}).",
        "# Written by ../make-configs.py, with sail.json for the Sail reference model: edit that script.",
        "#",
        "# Privileged specification 1.11: no menvcfg, senvcfg, mconfigptr, mseccfg or mcountinhibit.",
        "# F and D are optional in the simulator: the tests run with them (-F fd in sim-args).",
        "# Zicclsm: misaligned loads and stores work in main memory; AMOs, LR/SC and device accesses",
        "# still trap. Not declared: PMP registers exist but do not check accesses (NUM_PMP_ENTRIES 0);",
        "# hpmcounter3..31 read zero; Sstvala, which UDB ties to xtval on hardware breakpoints (there is",
        "# no trigger module), although xtval is written as Sstvala requires on every other cause.",
    ]
    if linux:
        lines += ["# Svade: the page table walker raises a page fault when A, or D on a store, is clear. UDB",
                  "# defines Svade only from Sm 1.12, so it is declared only in sail.json."]
    else:
        lines += ["# No interrupt tests: the legacy timer (mtime in ns at 0x40004000) is not a CLINT, and Sail",
                  "# cannot model it."]
    lines += ["$schema: config_schema.json#", "kind: architecture configuration", "type: fully configured",
              f"name: {name}", f"description: RISCV_TLM SystemC/TLM-2 simulator, {profile}, RV{xlen}", "",
              "implemented_extensions:"]
    lines += [f"  - {{ name: {e} }}" for e in ext]
    lines += ["", "params:"] + [f"  {k}: {v}" for k, v in p.items()]
    return "\n".join(lines) + "\n"


def main():
    act4 = Path(sys.argv[1])
    for name, (base, xlen, linux) in CONFIGS.items():
        out = HERE / name
        out.mkdir(exist_ok=True)
        (out / f"{name}.yaml").write_text(udb(name, xlen, linux))
        (out / "sail.json").write_text(json.dumps(sail(load_jsonc(act4 / base), xlen, linux), indent=2) + "\n")
        print(f"{name}: {name}.yaml, sail.json")


if __name__ == "__main__":
    main()
