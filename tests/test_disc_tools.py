#!/usr/bin/env python3
# Teste dos extratores com uma imagem sintetica (ISO9660 em setores crus de 2352 bytes, modo 2 forma 1) e seu ECM.
# Atencao: o codificador ECM abaixo segue a MESMA suposicao de formato do decodificador; ele valida a logica,
# nao prova compatibilidade com um .ecm real.
import os, struct, subprocess, sys, tempfile, hashlib

HERE = os.path.dirname(os.path.abspath(__file__))
TOOLS = os.path.join(HERE, "..", "tools")
sys.path.insert(0, TOOLS)
import ecm2bin

SYNC = b"\x00" + b"\xff" * 10 + b"\x00"


def rec(name, lba, size, isdir):
    nm = name.encode()
    ln = 33 + len(nm); ln += ln % 2
    r = bytearray(ln)
    r[0] = ln
    struct.pack_into("<I", r, 2, lba); struct.pack_into(">I", r, 6, lba)
    struct.pack_into("<I", r, 10, size); struct.pack_into(">I", r, 14, size)
    r[25] = 2 if isdir else 0
    r[32] = len(nm); r[33:33 + len(nm)] = nm
    return bytes(r)


def build_sectors():
    exe = os.urandom(5000)
    dra = bytes((i * 7) & 255 for i in range(70000))
    secs = {}
    root_lba, bin_lba, next_lba = 18, 19, 20
    placement = {}
    for nm, data in (("SLUS_000.67;1", exe), ("DRA.BIN;1", dra)):
        placement[nm] = (next_lba, len(data))
        for i in range(0, len(data), 2048):
            secs[next_lba + i // 2048] = data[i:i + 2048].ljust(2048, b"\0")
        next_lba += (len(data) + 2047) // 2048
    root = rec("\x00", root_lba, 2048, True) + rec("\x01", root_lba, 2048, True) + rec("SLUS_000.67;1", *placement["SLUS_000.67;1"], False) + rec("BIN", bin_lba, 2048, True)
    binr = rec("\x00", bin_lba, 2048, True) + rec("\x01", root_lba, 2048, True) + rec("DRA.BIN;1", *placement["DRA.BIN;1"], False)
    secs[root_lba] = root.ljust(2048, b"\0")
    secs[bin_lba] = binr.ljust(2048, b"\0")
    pvd = bytearray(2048)
    pvd[0] = 1; pvd[1:6] = b"CD001"; pvd[6] = 1
    pvd[156:156 + 34] = rec("\x00", root_lba, 2048, True)[:34]
    secs[16] = bytes(pvd)
    return secs, next_lba, {"SLUS_000.67": exe, "BIN/DRA.BIN": dra}


def msf(lba):
    lba += 150
    bcd = lambda v: ((v // 10) << 4) | (v % 10)
    return bytes([bcd(lba // 4500), bcd(lba // 75 % 60), bcd(lba % 75)])


def raw_image(secs, total):
    out = bytearray()
    for lba in range(total):
        data = secs.get(lba, bytes(2048))
        out += SYNC + msf(lba) + b"\x02" + b"\x00\x00\x08\x00" * 2 + data + bytes(280)
    return bytes(out)


def vint(typ, count):                      # cabecalho de registro ECM (count = n - 1)
    n = count - 1
    c = (n & 0x1F) << 2 | typ
    n >>= 5
    out = bytearray()
    while n:
        out.append(c | 0x80); c = n & 0x7F; n >>= 7
    out.append(c)
    return bytes(out)


def ecm_encode(raw):
    out = bytearray(b"ECM\x00")
    for i in range(0, len(raw), 2352):
        s = raw[i:i + 2352]
        out += vint(0, 16) + s[:16]                          # sync + cabecalho como bytes crus
        out += vint(2, 1) + s[16:20] + s[24:24 + 2048]       # modo 2 forma 1: 4 de subcabecalho + dados
    out += bytes([0xFC, 0xFF, 0xFF, 0xFF, 0x3F]) + bytes(4)  # fim (0xFFFFFFFF) + EDC
    return bytes(out)


def main():
    secs, total, expect = build_sectors()
    raw = raw_image(secs, total)
    with tempfile.TemporaryDirectory() as t:
        binp, ecmp = os.path.join(t, "a.bin"), os.path.join(t, "a.bin.ecm")
        open(binp, "wb").write(raw)
        open(ecmp, "wb").write(ecm_encode(raw))
        dec = os.path.join(t, "dec.bin")
        ecm2bin.decode(ecmp, dec)
        d = open(dec, "rb").read()
        assert len(d) == len(raw), "tamanho do .bin difere"
        for lba in range(total):
            assert d[lba * 2352 + 24: lba * 2352 + 24 + 2048] == raw[lba * 2352 + 24: lba * 2352 + 24 + 2048], "setor %d" % lba
        print("ecm2bin: ok (%d setores)" % total)
        for src in (binp, ecmp):
            outd = os.path.join(t, "o_" + os.path.basename(src))
            subprocess.run([sys.executable, os.path.join(TOOLS, "extract_disc.py"), src, outd], check=True, capture_output=True)
            for name, data in expect.items():
                got = open(os.path.join(outd, name), "rb").read()
                assert hashlib.md5(got).digest() == hashlib.md5(data).digest(), name
            print("extract_disc (%s): ok" % os.path.basename(src))
        iso = os.path.join(t, "a.iso")
        open(iso, "wb").write(b"".join(secs.get(l, bytes(2048)) for l in range(total)))
        outd = os.path.join(t, "o_iso")
        subprocess.run([sys.executable, os.path.join(TOOLS, "extract_disc.py"), iso, outd], check=True, capture_output=True)
        for name, data in expect.items():
            assert open(os.path.join(outd, name), "rb").read() == data, name
        print("extract_disc (.iso 2048): ok")
        bad = os.path.join(t, "bad.ecm")
        open(bad, "wb").write(ecm_encode(raw)[:-9])
        try:
            ecm2bin.decode(bad, os.path.join(t, "bad.bin"))
            raise AssertionError("ECM truncado deveria falhar")
        except (SystemExit, IndexError):
            print("ECM truncado: falha detectada, ok")
    print("TODOS OS TESTES DAS FERRAMENTAS DE DISCO OK")


main()
