#!/usr/bin/env python3
# ecm2bin.py - descomprime .bin.ecm (formato ECM de Neill Corlett) para .bin de 2352 bytes por setor.
# Os campos EDC/ECC sao deixados em zero: servem para outros emuladores, mas nao para extrair arquivos.
# Uso: python3 tools/ecm2bin.py jogo.bin.ecm [jogo.bin]
# Se o formato nao bater, o programa para com erro (nao gera arquivo errado em silencio). Alternativa: o programa unecm.
import mmap, sys

SYNC = b"\x00" + b"\xff" * 10 + b"\x00"


def decode(src, dst):
    with open(src, "rb") as f:
        d = mmap.mmap(f.fileno(), 0, access=mmap.ACCESS_READ)
        if d[:4] != b"ECM\x00":
            raise SystemExit("%s nao parece um arquivo ECM" % src)
        pos, total = 4, 0
        with open(dst, "wb") as out:
            while True:
                c = d[pos]; pos += 1
                typ, num, bits = c & 3, (c >> 2) & 0x1F, 5
                while c & 0x80:
                    c = d[pos]; pos += 1
                    num |= (c & 0x7F) << bits
                    bits += 7
                if num == 0xFFFFFFFF:
                    break
                num += 1
                if typ == 0:
                    chunk = d[pos:pos + num]; pos += num
                    out.write(chunk); total += len(chunk)
                    continue
                for _ in range(num):
                    if typ == 1:      # modo 1: 3 bytes de endereco + 2048 de dados
                        addr, data = d[pos:pos + 3], d[pos + 3:pos + 2051]; pos += 2051
                        sec = SYNC + addr + b"\x01" + data + bytes(4 + 8 + 276)
                    elif typ == 2:    # modo 2 forma 1: subcabecalho(4) + 2048 (sem sync/cabecalho: vieram antes como bytes crus)
                        sub, data = d[pos:pos + 4], d[pos + 4:pos + 2052]; pos += 2052
                        sec = sub + sub + data + bytes(4 + 276)
                    else:             # modo 2 forma 2: subcabecalho(4) + 2324
                        sub, data = d[pos:pos + 4], d[pos + 4:pos + 2328]; pos += 2328
                        sec = sub + sub + data + bytes(4)
                    out.write(sec); total += len(sec)
        if pos + 4 != len(d):
            raise SystemExit("ECM: o fluxo nao terminou no ponto esperado (pos=%d, tamanho=%d); use o unecm" % (pos, len(d)))
    if total % 2352 != 0:
        raise SystemExit("ECM: tamanho final (%d) nao e multiplo de 2352; use o unecm" % total)
    return total


if __name__ == "__main__":
    if len(sys.argv) < 2:
        raise SystemExit(__doc__)
    s = sys.argv[1]
    t = sys.argv[2] if len(sys.argv) > 2 else (s[:-4] if s.lower().endswith(".ecm") else s + ".bin")
    n = decode(s, t)
    print("%s -> %s (%d setores)" % (s, t, n // 2352))
