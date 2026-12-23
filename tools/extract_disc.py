#!/usr/bin/env python3
# extract_disc.py - extrai os arquivos de uma imagem de PS1 (.bin/.iso/.bin.ecm) para uma pasta.
# Uso: python3 tools/extract_disc.py jogo.bin.ecm disc            (extrai tudo para ./disc)
#      python3 tools/extract_disc.py jogo.bin disc --list         (so lista)
#      python3 tools/extract_disc.py jogo.bin disc --only SLUS_000.67 --only BIN/DRA.BIN
# Arquivos de audio/video em setores "forma 2" (XA/STR) saem incompletos: o runtime ainda nao os usa.
import os, struct, sys, tempfile

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))


class Disc:
    def __init__(self, path):
        self.f = open(path, "rb")
        self.size = os.fstat(self.f.fileno()).st_size
        for stride, off in ((2352, 24), (2352, 16), (2048, 0), (2336, 8)):
            if self.size % stride:
                continue
            self.stride, self.off = stride, off
            try:
                pvd = self.sector(16)
            except Exception:
                continue
            if pvd[0] == 1 and pvd[1:6] == b"CD001":
                self.pvd = pvd
                return
        raise SystemExit("nao achei o volume ISO9660 (CD001) na imagem; formato de setor desconhecido?")

    def sector(self, lba):
        self.f.seek(lba * self.stride + self.off)
        d = self.f.read(2048)
        if len(d) != 2048:
            raise EOFError
        return d

    def read(self, lba, size):
        out, n = bytearray(), (size + 2047) // 2048
        for i in range(n):
            out += self.sector(lba + i)
        return bytes(out[:size])


def parse_dir(disc, lba, size):
    data = disc.read(lba, size)
    pos, ents = 0, []
    while pos < len(data):
        ln = data[pos]
        if ln == 0:                                   # registros nao cruzam setores
            pos = (pos // 2048 + 1) * 2048
            continue
        rec = data[pos:pos + ln]
        elba, esize = struct.unpack_from("<I", rec, 2)[0], struct.unpack_from("<I", rec, 10)[0]
        flags, nlen = rec[25], rec[32]
        name = rec[33:33 + nlen]
        pos += ln
        if name in (b"\x00", b"\x01"):
            continue
        name = name.decode("ascii", "replace").split(";")[0]
        ents.append((name, elba, esize, bool(flags & 2)))
    return ents


def walk(disc, lba, size, prefix=""):
    for name, elba, esize, isdir in parse_dir(disc, lba, size):
        path = prefix + name
        if isdir:
            yield from walk(disc, elba, esize, path + "/")
        else:
            yield path, elba, esize


def main():
    args = sys.argv[1:]
    only = []
    while "--only" in args:
        i = args.index("--only"); only.append(args[i + 1]); del args[i:i + 2]
    listing = "--list" in args
    args = [a for a in args if a != "--list"]
    if len(args) < 2:
        raise SystemExit(__doc__)
    img, out = args[0], args[1]
    tmp = None
    if img.lower().endswith(".ecm"):
        import ecm2bin
        cached = img[:-4]
        if os.path.exists(cached):
            print("usando %s (ja descomprimido)" % cached)
        else:
            print("descomprimindo ECM (pode demorar)...")
            ecm2bin.decode(img, cached)
        img = cached
    try:
        disc = Disc(img)
        root = struct.unpack_from("<I", disc.pvd, 156 + 2)[0], struct.unpack_from("<I", disc.pvd, 156 + 10)[0]
        n = 0
        for path, lba, size in walk(disc, root[0], root[1]):
            if only and path not in only:
                continue
            print("%-28s lba=%-7d %9d bytes" % (path, lba, size))
            if listing:
                continue
            dst = os.path.join(out, path)
            os.makedirs(os.path.dirname(dst) or ".", exist_ok=True)
            try:
                data = disc.read(lba, size)
            except EOFError:
                print("   ^ fora da imagem de dados (faixa de audio CD-DA?): pulado")
                continue
            with open(dst, "wb") as f:
                f.write(data)
            n += 1
        if not listing:
            print("%d arquivo(s) extraidos para %s/" % (n, out))
    finally:
        if tmp:
            os.unlink(tmp.name)


if __name__ == "__main__":
    main()
