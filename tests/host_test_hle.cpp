// Teste no PC do runtime: vblank, BIOS HLE (memcpy), syscall, GTE (movimentos), pad.
#include <stdio.h>
#include <vector>
#include "ps1cpu.h"
#include "ps1mem.h"
#include "gp0.h"
#include "ps1log.h"

static int bad = 0;
static void expect(const char *what, uint32_t got, uint32_t want) {
  if (got != want) { printf("FALHOU %s: %08X (esperado %08X)\n", what, got, want); bad++; }
  else printf("ok  %s = %08X\n", what, got);
}

int main(int argc, char **argv) {
  FILE *f = fopen(argv[1], "rb"); if (!f) return 2;
  std::vector<uint8_t> d; uint8_t b[4096]; size_t n;
  while ((n = fread(b, 1, sizeof(b), f)) > 0) d.insert(d.end(), b, b + n);
  fclose(f);
  ps1_log_open("/tmp/ps1rt_host_test_hle.log");
  gp0_reset(); ps1_mem_reset();
  if (!ps1_boot_exe(d.data(), d.size())) return 3;
  ps1_set_pad(0xFFFE);                       // SELECT apertado (bit 0 em zero)
  int slices = 0;
  for (; slices < 50 && !ps1_finished(); slices++) { ps1_run_slice(20000); ps1_vblank(); }
  printf("fatias usadas: %d\n", slices);
  uint32_t res = 0x80100400;
  expect("memcpy BIOS A0:2A", ps1_r32(res + 0), 0x55667788);
  expect("EnterCriticalSection v0 (int. ligadas -> 1)", ps1_r32(res + 4), 1);
  expect("ctc2/cfc2", ps1_r32(res + 8), 0x12345678);
  expect("mtc2/mfc2", ps1_r32(res + 12), 0x12345678);
  expect("pad: bytes 00 41 FE FF", ps1_r32(res + 16), 0xFFFE4100);
  expect("marcador final", ps1_r32(res + 20), 0xC0FFEE);
  ps1_runtime_stats(); ps1_log_summary();
  printf(bad ? "RESULTADO: %d falha(s)\n" : "RESULTADO: runtime OK\n", bad);
  return bad ? 1 : 0;
}
