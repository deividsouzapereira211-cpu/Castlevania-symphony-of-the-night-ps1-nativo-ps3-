// Teste no PC (sem PS3): roda o autoteste MIPS pelo caminho novo (EXE -> recompilador v3 -> runtime) e confere a VRAM.
#include <stdio.h>
#include <stdlib.h>
#include <vector>
#include "ps1cpu.h"
#include "ps1mem.h"
#include "gp0.h"
#include "ps1log.h"

int main(int argc, char **argv) {
  if (argc < 2) { printf("uso: host_test SELFTEST.EXE\n"); return 2; }
  FILE *f = fopen(argv[1], "rb");
  if (!f) { printf("sem arquivo\n"); return 2; }
  std::vector<uint8_t> d; uint8_t buf[4096]; size_t n;
  while ((n = fread(buf, 1, sizeof(buf), f)) > 0) d.insert(d.end(), buf, buf + n);
  fclose(f);
  ps1_log_open("/tmp/ps1rt_host_test.log");
  gp0_reset(); ps1_mem_reset();
  if (!ps1_boot_exe(d.data(), d.size())) return 3;
  int px = 100, py = 120; uint32_t col = 0x0000C8FF;
  R[4] = (uint32_t)px; R[5] = (uint32_t)py; R[6] = col;
  for (int i = 0; i < 1000 && !ps1_finished(); i++) { ps1_run_slice(100000); ps1_vblank(); }
  int bad = 0;
  if (!ps1_finished()) { printf("FALHA: o programa nao terminou\n"); bad++; }
  for (int t = 0; t < 20; t++) {
    int x = (t & 15) * 18 + 8 + 8, y = (t >> 4) * 24 + 8 + 8;
    uint16_t px15 = gpu_vram[y * VRAM_W + x];
    if (px15 != 0x03E0) { printf("teste %d: FALHOU (pixel %04X, esperado 03E0)\n", t, px15); bad++; }
  }
  uint16_t want = (uint16_t)((0xFF >> 3) | ((0xC8 >> 3) << 5));
  uint16_t got = gpu_vram[(py + 8) * VRAM_W + (px + 8)];
  if (got != want) { printf("quadrado do jogador: %04X, esperado %04X\n", got, want); bad++; }
  ps1_runtime_stats();
  ps1_log_summary();
  printf(bad ? "RESULTADO: %d falha(s)\n" : "RESULTADO: todos os 20 testes + quadrado do jogador OK\n", bad);
  return bad ? 1 : 0;
}
