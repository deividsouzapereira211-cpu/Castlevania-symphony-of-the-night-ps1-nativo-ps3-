#!/usr/bin/env python3
# psxrecomp.py - recompilador estatico MIPS R3000 (PS1) -> C++ a partir de um PS-X EXE (v3)
#
# Uso:
#   python3 tools/psxrecomp.py ps1rt --exe disc/SLUS_000.67
#   python3 tools/psxrecomp.py ps1rt --exe disc/SLUS_000.67 --image disc/BIN/DRA.BIN@0x800A0000
#   python3 tools/psxrecomp.py ps1rt --exe ... --entries extra_entradas.txt     (um endereco hex por linha)
#
# Gera ps1rt/source/exe_gen_NN.cpp (pedacos de codigo) e exe_gen_tables.cpp (mapa pc -> pedaco).
# Cada pedaco e uma funcao  uint32_t c_XXXXXXXX(uint32_t pc)  que roda ate sair do pedaco e devolve o proximo pc.
# O despacho entre pedacos, BIOS, I/O e o orcamento de "ticks" ficam em ps1rt/source/ps1cpu.cpp.
import sys, os, struct, zlib, glob, argparse

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import mipsrecomp as M

MAX_CHUNK_WORDS = 3000      # pedacos maiores que isso sao quebrados (compila mais rapido)
WORDS_PER_FILE = 9000       # quantas palavras vao em cada exe_gen_NN.cpp


class Image:
    def __init__(self, name, base, data, entry=None):
        self.name, self.base, self.entry = name, base, entry
        n = len(data) // 4
        self.words = list(struct.unpack("<%dI" % n, data[: n * 4]))
        self.crc = zlib.crc32(data[: n * 4]) & 0xFFFFFFFF

    @property
    def end(self):
        return self.base + 4 * len(self.words)

    def inr(self, a):
        return self.base <= a < self.end and a % 4 == 0

    def word(self, a):
        return self.words[(a - self.base) >> 2]


def load_exe(path):
    d = open(path, "rb").read()
    if d[:8] != b"PS-X EXE":
        raise SystemExit("%s nao e um PS-X EXE" % path)
    pc0, gp0, taddr, tsize = struct.unpack_from("<IIII", d, 0x10)
    text = d[0x800: 0x800 + tsize]
    return Image(os.path.basename(path), taddr, text, entry=pc0)


def load_raw(spec):
    path, _, addr = spec.partition("@")
    if not addr:
        raise SystemExit("--image precisa de ARQUIVO@0xENDERECO")
    d = open(path, "rb").read()
    return Image(os.path.basename(path), int(addr, 0), d)


# ------------------------------------------------------------------ analise: o que e codigo?
VALID_OPS = {0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16, 18, 32, 33, 34, 35, 36, 37, 38,
             40, 41, 42, 43, 46, 50, 58}
VALID_FN = {0, 2, 3, 4, 6, 7, 8, 9, 12, 13, 16, 17, 18, 19, 24, 25, 26, 27, 32, 33, 34, 35, 36, 37, 38, 39, 42, 43}


def valid(w):
    op = w >> 26
    if op not in VALID_OPS:
        return False
    if op == 0:
        return (w & 63) in VALID_FN
    if op == 1:
        return ((w >> 16) & 31) in (0, 1, 16, 17)
    return True


def plausible(img, a, limit=48):
    """Tem cara de codigo? Varre a partir de a ate um jr/j (ou o limite) exigindo so instrucoes validas."""
    n = 0
    while img.inr(a) and n < limit:
        w = img.word(a)
        if not valid(w):
            return False
        if M.is_branch(w) and ((w >> 26) == 2 or ((w >> 26) == 0 and (w & 63) == 8)):
            return True
        a += 4
        n += 1
    return n > 0


def analyze(img, extra):
    """Descida recursiva a partir das entradas. Devolve (codigo, entradas_de_funcao)."""
    inr, word = img.inr, img.word
    seeds = set(a for a in extra if inr(a))
    if img.entry and inr(img.entry):
        seeds.add(img.entry)
    cand = set()
    # 1) palavras de dados que parecem enderecos de codigo (tabelas de salto, ponteiros de funcao)
    for w in img.words:
        if inr(w) and plausible(img, w):
            cand.add(w)
    # 2) pares lui + addiu/ori que formam um endereco dentro da imagem (la funcao)
    n = len(img.words)
    for i, w in enumerate(img.words):
        if (w >> 26) != 15:
            continue
        rt, hi = (w >> 16) & 31, (w & 0xFFFF) << 16
        for j in range(i + 1, min(i + 8, n)):
            v = img.words[j]
            op, rs = v >> 26, (v >> 21) & 31
            if rs == rt and op in (9, 13):          # so addiu/ori (lw/sw apontam para dados)
                lo = v & 0xFFFF
                if op != 13 and lo & 0x8000:
                    lo -= 0x10000
                a = (hi + lo) & 0xFFFFFFFF
                if inr(a) and plausible(img, a):
                    cand.add(a)
            if ((v >> 16) & 31) == rt and op in (15, 9, 13, 35, 32, 36, 33, 37):
                break                      # rt foi sobrescrito
    funcs = set(seeds)
    code = set()
    stack = list(seeds | cand)
    while stack:
        a = stack.pop()
        while inr(a) and a not in code:
            w = word(a)
            if not valid(w):
                break
            code.add(a)
            if not M.is_branch(w):
                a += 4
                continue
            if inr(a + 4):
                code.add(a + 4)
            op, fn = w >> 26, w & 63
            if op in (1, 4, 5, 6, 7):
                stack.append(a + 4 + (M.sx16(w & 0xFFFF) << 2))
                a += 8
            elif op == 2:
                stack.append(((a + 4) & 0xF0000000) | ((w & 0x3FFFFFF) << 2))
                break
            elif op == 3:
                t = ((a + 4) & 0xF0000000) | ((w & 0x3FFFFFF) << 2)
                funcs.add(t)
                stack.append(t)
                a += 8
            elif op == 0 and fn == 9:      # jalr
                a += 8
            else:                          # jr
                break
    funcs |= {c for c in cand if c in code}
    return code, funcs


# ------------------------------------------------------------------ geracao de C++
def emit_chunk(img, name, lo, hi, code):
    labels = sorted(a for a in code if lo <= a < hi)
    lset = set(labels)

    def go(tgt, here):
        if tgt in lset:
            if tgt <= here:
                return "{ if (--g_ticks < 0) return 0x%08Xu; goto L_%08X; }" % (tgt, tgt)
            return "goto L_%08X;" % tgt
        return "return 0x%08Xu;" % tgt

    body = []
    for a in labels:
        w = img.word(a)
        body.append("L_%08X:" % a)
        if not M.is_branch(w):
            s = M.stmt(w, a, exe=True)
            if s:
                body.append("  " + s)
            if (a + 4) not in lset:
                body.append("  return 0x%08Xu;" % (a + 4))
            continue
        op, fn = w >> 26, w & 63
        rs, rt, rd = (w >> 21) & 31, (w >> 16) & 31, (w >> 11) & 31
        slot = M.stmt(img.word(a + 4), a + 4, exe=True) if img.inr(a + 4) else ""
        if op in (1, 4, 5, 6, 7):
            tgt = a + 4 + (M.sx16(w & 0xFFFF) << 2)
            A, B = "R[%d]" % rs, "R[%d]" % rt
            if op == 4:   cond = "%s == %s" % (A, B)
            elif op == 5: cond = "%s != %s" % (A, B)
            elif op == 6: cond = "(int32_t)%s <= 0" % A
            elif op == 7: cond = "(int32_t)%s > 0" % A
            else:         cond = "(int32_t)%s < 0" % A if rt in (0, 16) else "(int32_t)%s >= 0" % A
            body.append("  { c = (uint32_t)(%s);" % cond)
            if op == 1 and rt in (16, 17):
                body.append("    R[31] = 0x%08Xu;" % M.u32(a + 8))
            if slot:
                body.append("    " + slot)
            body.append("    if (c) " + go(tgt, a) + " }")
            body.append("  " + go(a + 8, a))
        elif op in (2, 3):
            tgt = ((a + 4) & 0xF0000000) | ((w & 0x3FFFFFF) << 2)
            body.append("  {")
            if op == 3:
                body.append("    R[31] = 0x%08Xu;" % M.u32(a + 8))
            if slot:
                body.append("    " + slot)
            body.append("    " + go(tgt, a) + " }")
        else:                                  # jr / jalr
            body.append("  { tgt = R[%d];" % rs)
            if fn == 9 and rd:
                body.append("    R[%d] = 0x%08Xu;" % (rd, M.u32(a + 8)))
            if slot:
                body.append("    " + slot)
            body.append("    return tgt; }")
    cases = "\n".join("  case 0x%08Xu: goto L_%08X;" % (a, a) for a in labels)
    return ("uint32_t %s(uint32_t pc) {\n  uint32_t c, tgt;\n  int64_t m64;\n  uint64_t u64;\n"
            "  (void)c; (void)tgt; (void)m64; (void)u64;\n  switch (pc) {\n%s\n  default: return pc;\n  }\n%s\n}\n"
            % (name, cases, "\n".join(body)))


def split_chunks(img, code, funcs):
    """Parte o codigo em pedacos: um por funcao conhecida, quebrando os grandes demais."""
    addrs = sorted(code)
    delay = {a + 4 for a in addrs if M.is_branch(img.word(a))}
    chunks, cur_lo, cur_n, prev = [], None, 0, None
    for a in addrs:
        new = False
        if cur_lo is None:
            new = True
        elif a != prev + 4:
            new = True
        elif a in funcs:
            new = True
        elif cur_n >= MAX_CHUNK_WORDS and a not in delay:
            new = True
        if new:
            if cur_lo is not None:
                chunks.append((cur_lo, prev + 4))
            cur_lo, cur_n = a, 0
        cur_n += 1
        prev = a
    if cur_lo is not None:
        chunks.append((cur_lo, prev + 4))
    return chunks


HDR = """// gerado por psxrecomp.py - NAO EDITE
#include <stdint.h>
#include "ps1mem.h"
#include "ps1cpu.h"
"""


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("outdir", nargs="?", default="ps1rt")
    ap.add_argument("--exe", required=True, help="PS-X EXE (ex.: disc/SLUS_000.67)")
    ap.add_argument("--image", action="append", default=[], help="ARQUIVO@0xENDERECO (DRA.BIN, overlays...)")
    ap.add_argument("--entries", help="arquivo com enderecos extras de entrada (hex, um por linha)")
    args = ap.parse_args()

    extra = set()
    if args.entries:
        for ln in open(args.entries):
            ln = ln.split("#")[0].strip()
            if ln:
                extra.add(int(ln, 0))

    imgs = [load_exe(args.exe)] + [load_raw(s) for s in args.image]
    srcdir = os.path.join(args.outdir, "source")
    for f in glob.glob(os.path.join(srcdir, "exe_gen_*.cpp")):
        os.remove(f)

    files, cur, cur_words, fileno = [], [], 0, 0
    tables = [HDR]
    img_decl = []

    def flush():
        nonlocal cur, cur_words, fileno
        if not cur:
            return
        path = os.path.join(srcdir, "exe_gen_%02d.cpp" % fileno)
        with open(path, "w") as f:
            f.write(HDR + "\n" + "\n".join(cur))
        files.append(path)
        fileno += 1
        cur, cur_words = [], 0

    total_chunks = 0
    for k, img in enumerate(imgs):
        code, funcs = analyze(img, extra)
        chunks = split_chunks(img, code, funcs)
        names = []
        cmap = [0] * len(img.words)
        for idx, (lo, hi) in enumerate(chunks):
            nm = "c%d_%08X" % (k, lo)
            names.append(nm)
            text = emit_chunk(img, nm, lo, hi, code)
            cur.append(text)
            cur_words += (hi - lo) // 4
            if cur_words >= WORDS_PER_FILE:
                flush()
            for a in range(lo, hi, 4):
                if a in code:
                    cmap[(a - img.base) >> 2] = idx + 1
        total_chunks += len(chunks)
        decl = "".join("uint32_t %s(uint32_t);\n" % n for n in names)
        tables.append(decl)
        tables.append("static const chunk_fn FN%d[] = {\n%s};\n" % (k, ",\n".join("  " + n for n in names)))
        tables.append("static const uint16_t MAP%d[] = {\n%s};\n" % (
            k, "\n".join("  " + ",".join(str(v) for v in cmap[i:i + 32]) + "," for i in range(0, len(cmap), 32))))
        img_decl.append('  {"%s", 0x%08Xu, %du, 0x%08Xu, MAP%d, FN%d}' % (img.name, img.base, len(img.words), img.crc, k, k))
        print("%-14s base=%08X palavras=%d codigo=%d (%.0f%%) funcoes=%d pedacos=%d"
              % (img.name, img.base, len(img.words), len(code), 100.0 * len(code) / max(1, len(img.words)), len(funcs), len(chunks)))
    flush()
    tables.append("const Ps1Image ps1_images[] = {\n%s\n};\nconst int ps1_nimages = %d;\n" % (",\n".join(img_decl), len(imgs)))
    tpath = os.path.join(srcdir, "exe_gen_tables.cpp")
    with open(tpath, "w") as f:
        f.write("".join(tables))
    print("%d pedacos em %d arquivos (+ exe_gen_tables.cpp)" % (total_chunks, len(files)))
    for k, v in sorted(M.WARN.items()):
        print("aviso: %s (x%d)" % (k, v))


if __name__ == "__main__":
    main()
