#!/usr/bin/env python3
# Monta um PS-X EXE de teste a partir de um .asm (usa o mini assembler do mipsrecomp).
# Uso: python3 tests/make_selftest_exe.py saida.exe [arquivo.asm]     (padrao: tools/selftest.asm)
import os, struct, sys
HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, "..", "tools"))
import mipsrecomp as M

base = 0x80010000
asm = sys.argv[2] if len(sys.argv) > 2 else os.path.join(HERE, "..", "tools", "selftest.asm")
src = open(asm).read()
words, labels = M.assemble(src, base)
text = struct.pack("<%dI" % len(words), *words)
text += b"\0" * (-len(text) % 0x800)
hdr = bytearray(0x800)
hdr[0:8] = b"PS-X EXE"
struct.pack_into("<IIII", hdr, 0x10, labels["main"], 0, base, len(text))
struct.pack_into("<II", hdr, 0x30, 0x801FFF00, 0)
open(sys.argv[1], "wb").write(bytes(hdr) + text)
print("EXE de teste: %d palavras, entrada %08X" % (len(words), labels["main"]))
