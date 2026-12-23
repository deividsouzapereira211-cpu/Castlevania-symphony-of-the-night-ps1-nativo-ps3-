// ps1cpu.cpp - runtime da CPU: despacho dos pedacos recompilados, BIOS (HLE), pad, GTE (esqueleto)
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include "ps1cpu.h"
#include "ps1mem.h"
#include "ps1log.h"

uint32_t R[32], C0[32], GD[32], GC[32], HI, LO;
int32_t g_ticks;

static uint32_t g_pc;
static bool g_finished;
static uint32_t g_hang_pc, g_hang_n;
static uint64_t g_slices, g_dispatches, g_bios_calls;

// ------------------------------------------------------------------ utilidades
static uint32_t crc32_buf(const uint8_t *p, uint32_t n) {
  uint32_t c = 0xFFFFFFFFu;
  for (uint32_t i = 0; i < n; i++) {
    c ^= p[i];
    for (int k = 0; k < 8; k++) c = (c >> 1) ^ (0xEDB88320u & (0u - (c & 1)));
  }
  return ~c;
}

static void guest_str(uint32_t a, char *out, int max) {
  int i = 0;
  for (; i < max - 1; i++) { char ch = (char)ps1_r8(a + (uint32_t)i); out[i] = ch; if (!ch) break; }
  out[i] = 0;
}

// ------------------------------------------------------------------ carga do PS-X EXE
bool ps1_boot_exe(const uint8_t *d, size_t size) {
  if (size < 0x800 || memcmp(d, "PS-X EXE", 8) != 0) { ps1_log("[BOOT] arquivo nao e um PS-X EXE"); return false; }
  // o PowerPC e big-endian: os campos do cabecalho precisam ser lidos como little-endian
  auto le = [](const uint8_t *q) { return (uint32_t)q[0] | ((uint32_t)q[1] << 8) | ((uint32_t)q[2] << 16) | ((uint32_t)q[3] << 24); };
  uint32_t pc0 = le(d + 0x10), gp0 = le(d + 0x14), taddr = le(d + 0x18), tsize = le(d + 0x1C);
  uint32_t spb = le(d + 0x30), spo = le(d + 0x34);
  if (tsize > size - 0x800) tsize = (uint32_t)(size - 0x800);
  ps1_log("[BOOT] EXE: pc=%08X gp=%08X carga=%08X tamanho=%u sp=%08X+%X", pc0, gp0, taddr, tsize, spb, spo);
  ps1_ram_load(taddr, d + 0x800, tsize);
  memset(R, 0, sizeof(R)); HI = LO = 0;
  R[28] = gp0;
  R[29] = spb ? spb + spo : 0x801FFFF0u;
  R[30] = R[29];
  R[31] = PS1_RET_SENTINEL;
  C0[12] = 0x00400000;                 // SR: BEV desligado, interrupcoes desligadas
  g_pc = pc0; g_finished = false;
  // confere se o codigo recompilado e o mesmo que foi carregado
  for (int i = 0; i < ps1_nimages; i++) {
    const Ps1Image &im = ps1_images[i];
    if (im.base >= taddr && im.base < taddr + tsize) {
      uint32_t off = (im.base & 0x1FFFFF), n = im.nwords * 4;
      uint32_t crc = crc32_buf(ps1_ram_bytes() + off, n);
      ps1_log("[BOOT] imagem recompilada '%s' @%08X: crc ram=%08X esperado=%08X %s", im.name, im.base, crc, im.crc,
              crc == im.crc ? "OK" : "<<< DIFERENTE: recompile com o EXE desta mesma ISO");
    }
  }
  if (ps1_nimages == 0) ps1_log("[BOOT] nenhuma imagem recompilada: rode tools/psxrecomp.py e compile de novo");
  return true;
}

uint32_t ps1_pc(void) { return g_pc; }
void ps1_set_pc(uint32_t pc) { g_pc = pc; }
bool ps1_finished(void) { return g_finished; }

// ------------------------------------------------------------------ pad (BIOS B0:12..16 e 5B)
static uint32_t pad_buf1, pad_len1, pad_buf2, pad_len2;
static bool pad_started;
static uint16_t pad_mask = 0xFFFF;
void ps1_set_pad(uint16_t m) { pad_mask = m; }

static void pad_fill(void) {
  if (!pad_started) return;
  if (pad_buf1) { ps1_w8(pad_buf1 + 0, 0x00); ps1_w8(pad_buf1 + 1, 0x41);
                  ps1_w8(pad_buf1 + 2, (uint8_t)(pad_mask & 0xFF)); ps1_w8(pad_buf1 + 3, (uint8_t)(pad_mask >> 8)); }
  if (pad_buf2) { ps1_w8(pad_buf2 + 0, 0xFF); ps1_w8(pad_buf2 + 1, 0xFF); ps1_w8(pad_buf2 + 2, 0xFF); ps1_w8(pad_buf2 + 3, 0xFF); }
}

void ps1_vblank(void) {
  ps1_io_vblank();
  pad_fill();
}

// ------------------------------------------------------------------ BIOS (A0 / B0 / C0) - HLE
static void bios_call(uint32_t table, uint32_t fn) {
  g_bios_calls++;
  uint32_t a0 = R[4], a1 = R[5], a2 = R[6], a3 = R[7];
  char key[48];
  snprintf(key, sizeof(key), "BIOS %02X:%02X", table, fn);
  R[2] = 0;
  switch ((table << 8) | fn) {
    case 0xA013: {                                           // setjmp(buf)
      ps1_w32(a0 + 0, R[31]); ps1_w32(a0 + 4, R[29]); ps1_w32(a0 + 8, R[30]);
      for (int i = 0; i < 8; i++) ps1_w32(a0 + 12 + 4 * (uint32_t)i, R[16 + i]);
      ps1_w32(a0 + 44, R[28]);
      R[2] = 0; return;
    }
    case 0xA014: {                                           // longjmp(buf, val)
      R[31] = ps1_r32(a0 + 0); R[29] = ps1_r32(a0 + 4); R[30] = ps1_r32(a0 + 8);
      for (int i = 0; i < 8; i++) R[16 + i] = ps1_r32(a0 + 12 + 4 * (uint32_t)i);
      R[28] = ps1_r32(a0 + 44);
      R[2] = a1 ? a1 : 1; return;
    }
    case 0xA017: { int r = 0; for (uint32_t i = 0;; i++) { uint8_t x = ps1_r8(a0 + i), y = ps1_r8(a1 + i);
                   if (x != y) { r = (int)x - (int)y; break; } if (!x) break; } R[2] = (uint32_t)r; return; }  // strcmp
    case 0xA019: { uint32_t i = 0; for (;; i++) { uint8_t x = ps1_r8(a1 + i); ps1_w8(a0 + i, x); if (!x) break; } R[2] = a0; return; } // strcpy
    case 0xA01B: { uint32_t n = 0; while (ps1_r8(a0 + n)) n++; R[2] = n; return; }                                                      // strlen
    case 0xA027: for (uint32_t i = 0; i < a2; i++) ps1_w8(a1 + i, ps1_r8(a0 + i)); R[2] = a1; return;                                    // bcopy(src,dst,n)
    case 0xA028: for (uint32_t i = 0; i < a1; i++) ps1_w8(a0 + i, 0); R[2] = a0; return;                                                 // bzero
    case 0xA02A: for (uint32_t i = 0; i < a2; i++) ps1_w8(a0 + i, ps1_r8(a1 + i)); R[2] = a0; return;                                    // memcpy
    case 0xA02B: for (uint32_t i = 0; i < a2; i++) ps1_w8(a0 + i, (uint8_t)a1); R[2] = a0; return;                                       // memset
    case 0xA02C: {                                                                                                                       // memmove
      if (a0 < a1) for (uint32_t i = 0; i < a2; i++) ps1_w8(a0 + i, ps1_r8(a1 + i));
      else for (uint32_t i = a2; i > 0; i--) ps1_w8(a0 + i - 1, ps1_r8(a1 + i - 1));
      R[2] = a0; return; }
    case 0xA02D: { int r = 0; for (uint32_t i = 0; i < a2; i++) { uint8_t x = ps1_r8(a0 + i), y = ps1_r8(a1 + i);
                   if (x != y) { r = (int)x - (int)y; break; } } R[2] = (uint32_t)r; return; }                                           // memcmp
    case 0xA03F: { char f[160]; guest_str(a0, f, sizeof(f)); ps1_log("[printf] %s (a1=%08X a2=%08X a3=%08X)", f, a1, a2, a3); return; }
    case 0xA044: return;                                                                                                                  // FlushCache: nada a fazer
    case 0xB012: pad_buf1 = a0; pad_len1 = a1; pad_buf2 = a2; pad_len2 = a3; R[2] = 1;                                                    // InitPAD
                 ps1_log_once(key, "[BIOS] InitPAD buf1=%08X(%u) buf2=%08X(%u)", pad_buf1, pad_len1, pad_buf2, pad_len2); return;
    case 0xB013: pad_started = true; R[2] = 1; ps1_log_once(key, "[BIOS] StartPAD"); return;                                              // StartPAD
    case 0xB014: pad_started = false; return;                                                                                             // StopPAD
    case 0xB05B: R[2] = 0; return;                                                                                                        // ChangeClearPAD
    default: break;
  }
  const char *tn = table == 0xA0 ? "A0" : table == 0xB0 ? "B0" : "C0";
  ps1_log_once(key, "[BIOS] %s:%02X NAO IMPLEMENTADO (a0=%08X a1=%08X a2=%08X a3=%08X ra=%08X)", tn, fn, a0, a1, a2, a3, R[31]);
}

// ------------------------------------------------------------------ syscall / break / instrucoes nao suportadas
uint32_t ps1_syscall(uint32_t pc) {
  uint32_t code = R[4];
  if (code == 1) {                         // EnterCriticalSection: v0 = 1 se as interrupcoes estavam ligadas
    R[2] = (C0[12] & 1) ? 1 : 0; C0[12] &= ~1u; return pc + 4;
  }
  if (code == 2) { C0[12] |= 1; return pc + 4; }   // ExitCriticalSection
  ps1_log_once("SYSCALL", "[SYSCALL] codigo %u em %08X nao implementado", code, pc);
  return pc + 4;
}
uint32_t ps1_break(uint32_t pc) { ps1_log_once("BREAK", "[BREAK] em %08X", pc); return pc + 4; }
void ps1_unimpl(uint32_t pc, uint32_t w) {
  char key[40]; snprintf(key, sizeof(key), "UNIMPL %08X", pc);
  ps1_log_once(key, "[UNIMPL] instrucao %08X em %08X", w, pc);
}

// ------------------------------------------------------------------ GTE (esqueleto: so registra os comandos)
void gte_cmd(uint32_t w) {
  char key[40]; snprintf(key, sizeof(key), "GTE cmd %02X", w & 0x3F);
  ps1_log_once(key, "[GTE] comando %07X (func %02X) ainda nao implementado", w & 0x1FFFFFF, w & 0x3F);
}

// ------------------------------------------------------------------ laco principal
static chunk_fn find_chunk(uint32_t pc) {
  for (int i = 0; i < ps1_nimages; i++) {
    const Ps1Image &im = ps1_images[i];
    if (pc >= im.base && pc < im.base + im.nwords * 4) {
      uint16_t id = im.map[(pc - im.base) >> 2];
      if (id) return im.fns[id - 1];
    }
  }
  return 0;
}

void ps1_run_slice(int32_t ticks) {
  g_slices++;
  g_ticks = ticks;
  while (g_ticks >= 0 && !g_finished) {
    uint32_t pc = g_pc;
    uint32_t phys = pc & 0x1FFFFFFFu;
    if (pc == PS1_RET_SENTINEL) { g_finished = true; ps1_log("[BOOT] o programa voltou (jr ra no sentinela)"); break; }
    if (phys == 0xA0 || phys == 0xB0 || phys == 0xC0) { bios_call(phys, R[9] & 0xFF); g_pc = R[31]; g_ticks -= 8; continue; }
    chunk_fn fn = find_chunk(pc);
    if (!fn) {
      char key[48]; snprintf(key, sizeof(key), "MISSING_PC %08X", pc);
      ps1_log_once(key, "[SEM CODIGO] pc=%08X ra=%08X (ultimo I/O %08X) - nao ha codigo recompilado aqui", pc, R[31], ps1_last_io_addr());
      g_finished = true; break;
    }
    g_dispatches++;
    g_pc = fn(pc);
    g_ticks -= 4;
  }
  // detector de espera infinita: mesmo pc ao fim de muitas fatias seguidas
  if (!g_finished) {
    if (g_pc == g_hang_pc) {
      if (++g_hang_n == 120) ps1_log("[PRESO] ha %u fatias no pc=%08X (ultimo I/O lido/escrito: %08X, ra=%08X) - provavel espera por hardware", g_hang_n, g_pc, ps1_last_io_addr(), R[31]);
    } else { g_hang_pc = g_pc; g_hang_n = 0; }
  }
}

void ps1_runtime_stats(void) {
  ps1_log("[STATS] fatias=%llu despachos=%llu chamadas_bios=%llu pc=%08X", (unsigned long long)g_slices,
          (unsigned long long)g_dispatches, (unsigned long long)g_bios_calls, g_pc);
}
