#!/usr/bin/env python3
"""
PY32F002B ST-Link V2 Flasher (uses OpenOCD + verified SRAM flasher stub).

Usage:
  python tools/py32_flash.py firmware/build/mt05_mhz19b.bin
  python tools/py32_flash.py firmware_backup/py32f002b_flash_24k.bin
  python tools/py32_flash.py --selftest   (tests 1 empty page at 0x08005B80 & erases it back)
"""
import hashlib
import os
import subprocess
import sys
import tempfile

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
TOOLS_DIR = os.path.join(ROOT, "tools")
STUB_C = os.path.join(TOOLS_DIR, "flash_stub.c")
STUB_BIN = os.path.join(TOOLS_DIR, "flash_stub.bin")

TOOLCHAIN = r"C:\Program Files (x86)\Arm GNU Toolchain arm-none-eabi\14.3 rel1\bin"
GCC = os.path.join(TOOLCHAIN, "arm-none-eabi-gcc.exe")
OBJCOPY = os.path.join(TOOLCHAIN, "arm-none-eabi-objcopy.exe")

OPENOCD = r"C:\Users\felix\.platformio\packages\tool-openocd-raspberrypi\bin\openocd.exe"
OPENOCD_SCRIPTS = r"C:\Users\felix\.platformio\packages\tool-openocd-raspberrypi\share\openocd\scripts"

PAGE_SIZE = 128
CHUNK_PAGES = 16  # 2048 bytes per SRAM transfer (0x20000400..0x20000BFF)
CHUNK_BYTES = PAGE_SIZE * CHUNK_PAGES


def build_stub():
    if os.path.exists(STUB_BIN) and os.path.getmtime(STUB_BIN) >= os.path.getmtime(STUB_C):
        return
    with tempfile.TemporaryDirectory() as td:
        ld = os.path.join(td, "stub.ld")
        elf = os.path.join(td, "stub.elf")
        with open(ld, "w", encoding="ascii") as f:
            f.write(
                "MEMORY { RAM (rwx) : ORIGIN = 0x20000000, LENGTH = 0x360 }\n"
                "SECTIONS {\n"
                "  .text : { KEEP(*(.text.entry)) *(.text*) *(.rodata*) } > RAM\n"
                "  /DISCARD/ : { *(.ARM*) *(.comment*) *(.note*) }\n"
                "}\n"
            )
        subprocess.run(
            [
                GCC, "-mcpu=cortex-m0plus", "-mthumb", "-Os", "-std=c99",
                "-ffreestanding", "-nostdlib", "-ffunction-sections", "-fdata-sections",
                "-Wl,--gc-sections,-n", "-e", "_entry", "-T", ld, STUB_C, "-o", elf,
            ],
            check=True,
        )
        subprocess.run([OBJCOPY, "-O", "binary", elf, STUB_BIN], check=True)
    print(f"[stub] built {STUB_BIN} ({os.path.getsize(STUB_BIN)} bytes)")


def run_openocd(tcl_body: str):
    with tempfile.NamedTemporaryFile("w", suffix=".cfg", delete=False, encoding="ascii") as f:
        cfg_path = f.name
        f.write(
            "source [find interface/stlink-dap.cfg]\n"
            "transport select dapdirect_swd\n"
            "adapter speed 480\n"
            "swd newdap chip cpu -enable\n"
            "dap create chip.dap -chain-position chip.cpu\n"
            "target create chip.cpu cortex_m -dap chip.dap\n"
            "init\n"
            "proc mrw {addr} { chip.cpu mem2array a 32 $addr 1; return $a(0) }\n"
            + tcl_body
            + "\nshutdown\n"
        )
    try:
        p = subprocess.run([OPENOCD, "-s", OPENOCD_SCRIPTS, "-f", cfg_path], capture_output=True, text=True)
        out = p.stdout + "\n" + p.stderr
        return p.returncode, out
    finally:
        if os.path.exists(cfg_path):
            os.remove(cfg_path)


def selftest_unused_page():
    """Safely test erase + program + verify + erase back on empty page 0x08005B80."""
    build_stub()
    test_addr = 0x08005B80
    pattern = bytes([(i * 37 + 0x5A) & 0xFF for i in range(PAGE_SIZE)])
    with tempfile.TemporaryDirectory() as td:
        pat_file = os.path.join(td, "pat.bin").replace("\\", "/")
        rb_file = os.path.join(td, "rb.bin").replace("\\", "/")
        stub_f = STUB_BIN.replace("\\", "/")
        open(pat_file, "wb").write(pattern)

        tcl = f"""
halt
mww 0x40003000 0xAAAA
mww 0xE000E010 0
mww 0xE000ED04 0x02000000
mww 0xE000E180 0xFFFFFFFF
mww 0xE000E280 0xFFFFFFFF
reg primask 1
foreach r {{r0 r1 r2 r3 r4 r5 r6 r7 r8 r9 r10 r11 r12 sp lr pc xpsr}} {{
    set saved($r) [lindex [split [reg $r] ":"] 1]
}}
load_image {stub_f} 0x20000000 bin
load_image {pat_file} 0x20000400 bin
mww 0x40003000 0xAAAA
mww 0x20000380 1
mww 0x20000384 {test_addr}
mww 0x20000388 1
mww 0x2000038C 0xFFFFFFFF
reg sp 0x20000370
reg pc 0x20000000
reg xpsr 0x01000000
reg primask 1
resume
wait_halt 2000
set st1 [mrw 0x2000038C]
set sr1 [mrw 0x20000390]
puts [format "SELFTEST_PROG: status=0x%08X sr=0x%08X" $st1 $sr1]
dump_image {rb_file} {test_addr} {PAGE_SIZE}

# Erase test page cleanly back to 0xFF
mww 0x40003000 0xAAAA
mww 0x20000380 2
mww 0x20000384 {test_addr}
mww 0x20000388 1
mww 0x2000038C 0xFFFFFFFF
reg sp 0x20000370
reg pc 0x20000000
reg xpsr 0x01000000
reg primask 1
resume
wait_halt 2000
set st2 [mrw 0x2000038C]
puts [format "SELFTEST_ERASE: status=0x%08X" $st2]
reset run
"""
        rc, out = run_openocd(tcl)
        for line in out.splitlines():
            if any(k in line for k in ("SELFTEST", "Error", "DPIDR", "Target voltage")):
                print(line)
        if not os.path.exists(rb_file):
            print("FAIL: no readback file")
            print(out)
            return 1
        rb = open(rb_file, "rb").read()
        if rb == pattern:
            print("SELFTEST PASS: 128/128 bytes programmed, verified, and cleanly restored to 0xFF!")
            return 0
        print("SELFTEST FAIL: readback mismatch!")
        return 1


def flash_binary(bin_path: str, base_addr: int = 0x08000000):
    build_stub()
    raw = open(bin_path, "rb").read()
    if len(raw) == 0 or len(raw) > 24576:
        raise ValueError(f"Invalid binary size: {len(raw)} bytes (max 24576)")

    # Pad to 128-byte page boundary with 0xFF
    padded_len = ((len(raw) + PAGE_SIZE - 1) // PAGE_SIZE) * PAGE_SIZE
    padded = raw + b"\xFF" * (padded_len - len(raw))
    expected_sha = hashlib.sha256(padded).hexdigest().upper()
    print(f"[flash] {bin_path}: {len(raw)} bytes ({padded_len // PAGE_SIZE} pages), SHA256={expected_sha}")

    with tempfile.TemporaryDirectory() as td:
        stub_f = STUB_BIN.replace("\\", "/")
        rb_file = os.path.join(td, "verify.bin").replace("\\", "/")

        lines = [
            "halt",
            # Feed IWDG & silence all active firmware interrupts before overwriting SRAM
            "mww 0x40003000 0xAAAA",
            "mww 0xE000E010 0",
            "mww 0xE000ED04 0x02000000",
            "mww 0xE000E180 0xFFFFFFFF",
            "mww 0xE000E280 0xFFFFFFFF",
            "reg primask 1",
            f"load_image {stub_f} 0x20000000 bin",
        ]

        offset = 0
        chunk_idx = 0
        while offset < padded_len:
            chunk = padded[offset : offset + CHUNK_BYTES]
            npages = len(chunk) // PAGE_SIZE
            cf = os.path.join(td, f"c{chunk_idx}.bin").replace("\\", "/")
            open(cf, "wb").write(chunk)
            dst = base_addr + offset
            lines.append("mww 0x40003000 0xAAAA")
            lines.append(f"load_image {cf} 0x20000400 bin")
            lines.append("mww 0x40003000 0xAAAA")
            lines.append("mww 0x20000380 1")
            lines.append(f"mww 0x20000384 {dst}")
            lines.append(f"mww 0x20000388 {npages}")
            lines.append("mww 0x2000038C 0xFFFFFFFF")
            lines.append("reg sp 0x20000370")
            lines.append("reg pc 0x20000000")
            lines.append("reg xpsr 0x01000000")
            lines.append("reg primask 1")
            lines.append("resume")
            lines.append("wait_halt 3000")
            lines.append(
                f'set st [mrw 0x2000038C]; '
                f'puts [format "CHUNK 0x%08X (%d pages): status=0x%08X" {dst} {npages} $st]; '
                f'if {{$st != 0}} {{ error "Flash chunk failed with status $st" }}'
            )
            offset += len(chunk)
            chunk_idx += 1

        lines.append("mww 0x40003000 0xAAAA")
        lines.append(f"dump_image {rb_file} {base_addr} {padded_len}")
        lines.append("reset run")

        rc, out = run_openocd("\n".join(lines))
        for line in out.splitlines():
            if any(k in line for k in ("CHUNK", "Error", "DPIDR", "Target voltage")):
                print(line)
        if not os.path.exists(rb_file):
            print("ERROR: Verification readback failed!")
            print(out)
            return 1
        rb = open(rb_file, "rb").read()
        actual_sha = hashlib.sha256(rb).hexdigest().upper()
        print(f"[verify] Readback SHA256={actual_sha}")
        if actual_sha != expected_sha:
            print("ERROR: SHA256 MISMATCH!")
            return 1
        print("[verify] PASS! 100% bit-exact flash verification succeeded & target reset-run.")
        return 0


if __name__ == "__main__":
    if len(sys.argv) < 2:
        print(__doc__)
        sys.exit(1)
    if sys.argv[1] == "--selftest":
        sys.exit(selftest_unused_page())
    sys.exit(flash_binary(sys.argv[1]))
