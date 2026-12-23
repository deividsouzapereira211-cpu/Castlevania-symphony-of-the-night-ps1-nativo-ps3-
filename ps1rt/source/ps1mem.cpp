#include <string.h>
#include <stdio.h>
#include "ps1mem.h"
#include "gp0.h"
#include "ps1log.h"

#define RAM_SIZE 0x200000

static uint8_t ram[RAM_SIZE];
static uint8_t scratch[1024];
static uint32_t dma_madr[7], dma_bcr[7], dma_chcr[7];
static uint32_t dpcr = 0x07654321, dicr = 0;

// ---- estado de I/O adicional (v3) ----
int gpu_disp_x = 0, gpu_disp_y = 0, gpu_disp_w = 320, gpu_disp_h = 240, gpu_disp_on = 1;
static uint32_t i_stat = 0, i_mask = 0;
static uint32_t tmr_mode[3], tmr_target[3], tmr_reads;
static uint16_t spu_regs[0x200 / 2];
static uint32_t gpustat_flip = 0;
static uint32_t g_last_io = 0;
uint32_t ps1_last_io_addr(void) { return g_last_io; }

static inline uint32_t phys(uint32_t a) { return a & 0x1FFFFFFF; }

static inline uint32_t ld32(const uint8_t *m) {
  return (uint32_t)m[0] | ((uint32_t)m[1] << 8) | ((uint32_t)m[2] << 16) | ((uint32_t)m[3] << 24);
}
static inline void st32(uint8_t *m, uint32_t v) {
  m[0] = (uint8_t)v; m[1] = (uint8_t)(v >> 8); m[2] = (uint8_t)(v >> 16); m[3] = (uint8_t)(v >> 24);
}
static inline uint32_t ram32(uint32_t a) { return ld32(ram + (a & 0x1FFFFC)); }

void ps1_mem_reset(void) {
  memset(ram, 0, sizeof(ram));
  memset(scratch, 0, sizeof(scratch));
  memset(dma_madr, 0, sizeof(dma_madr));
  memset(dma_bcr, 0, sizeof(dma_bcr));
  memset(dma_chcr, 0, sizeof(dma_chcr));
  i_stat = i_mask = 0; memset(tmr_mode, 0, sizeof(tmr_mode)); memset(tmr_target, 0, sizeof(tmr_target));
  memset(spu_regs, 0, sizeof(spu_regs)); tmr_reads = 0; g_last_io = 0;
  gpu_disp_x = gpu_disp_y = 0; gpu_disp_w = 320; gpu_disp_h = 240; gpu_disp_on = 1;
}

static void dma_gpu(int ch) {
  uint32_t chcr = dma_chcr[ch], madr = dma_madr[ch], bcr = dma_bcr[ch];
  int sync = (chcr >> 9) & 3;
  if (sync == 2) {
    uint32_t a = madr & 0x1FFFFC;
    for (int guard = 0; guard < 0x100000; guard++) {
      uint32_t hdr = ram32(a);
      int n = (int)(hdr >> 24);
      for (int i = 0; i < n; i++) gp0_write(ram32(a + 4 + 4 * (uint32_t)i));
      if (hdr & 0x800000) break;
      a = hdr & 0x1FFFFC;
    }
  } else {
    uint32_t n = (sync == 1) ? (bcr & 0xFFFF) * (bcr >> 16) : (bcr & 0xFFFF);
    if (sync == 0 && n == 0) n = 0x10000;
    uint32_t a = madr & 0x1FFFFC;
    for (uint32_t i = 0; i < n; i++, a = (a + 4) & 0x1FFFFC) gp0_write(ram32(a));
  }
}

static void dma_otc(int ch) {
  uint32_t a = dma_madr[ch] & 0x1FFFFC;
  uint32_t n = dma_bcr[ch] & 0xFFFF;
  if (!n) n = 0x10000;
  for (uint32_t i = 0; i < n; i++) {
    uint32_t v = (i == n - 1) ? 0x00FFFFFF : ((a - 4) & 0x1FFFFC);
    st32(ram + a, v);
    a = (a - 4) & 0x1FFFFC;
  }
}

static void dma_write(uint32_t p, uint32_t v) {
  int ch = (int)((p - 0x1F801080) >> 4), reg = (int)((p >> 2) & 3);
  if (ch < 0 || ch > 6) return;
  if (reg == 0) dma_madr[ch] = v & 0xFFFFFF;
  else if (reg == 1) dma_bcr[ch] = v;
  else if (reg == 2) {
    dma_chcr[ch] = v;
    if (v & 0x01000000) {
      if (ch == 2) dma_gpu(ch);
      else if (ch == 6) dma_otc(ch);
      dma_chcr[ch] = v & ~0x11000000u;
    }
  }
}

static void io_note(const char *rw, uint32_t p, uint32_t v) {
  char key[32];
  snprintf(key, sizeof(key), "IO %s %08X", rw, p);
  ps1_log_once(key, "[IO] %s %08X = %08X", rw, p, v);
}

static void gp1(uint32_t v) {
  switch (v >> 24) {
    case 0x00: gpu_disp_x = gpu_disp_y = 0; gpu_disp_w = 320; gpu_disp_h = 240; break;
    case 0x03: gpu_disp_on = !(v & 1); break;
    case 0x05: gpu_disp_x = (int)(v & 0x3FF); gpu_disp_y = (int)((v >> 10) & 0x1FF); break;
    case 0x08: {
      static const int hr[4] = {256, 320, 512, 640};
      gpu_disp_w = (v & 0x40) ? 368 : hr[v & 3];
      gpu_disp_h = (v & 4) ? 480 : 240;
      break;
    }
    default: break;   // 01 reset fila, 02 ack irq, 04 dma dir, 06/07 faixas: nao mudam a imagem
  }
}

static uint32_t io_read(uint32_t p) {
  g_last_io = p;
  if (p == 0x1F801814) { gpustat_flip ^= 0x80000000u; return 0x1C000000 | gpustat_flip; }
  if (p == 0x1F801810) return 0;
  if (p >= 0x1F801080 && p < 0x1F8010F0) {
    int ch = (int)((p - 0x1F801080) >> 4), reg = (int)((p >> 2) & 3);
    if (ch <= 6) return reg == 0 ? dma_madr[ch] : reg == 1 ? dma_bcr[ch] : reg == 2 ? dma_chcr[ch] : 0;
  }
  if (p == 0x1F8010F0) return dpcr;
  if (p == 0x1F8010F4) return dicr;
  if (p == 0x1F801070) return i_stat;
  if (p == 0x1F801074) return i_mask;
  if (p >= 0x1F801100 && p < 0x1F801130) {            // timers: contador sobe a cada leitura
    int t = (int)((p - 0x1F801100) >> 4), r = (int)((p >> 2) & 3);
    if (r == 0) return (++tmr_reads * 64u) & 0xFFFF;
    if (r == 1) return tmr_mode[t] | 0x1800;
    return tmr_target[t];
  }
  if (p >= 0x1F801C00 && p < 0x1F801E00) {
    uint32_t o = p - 0x1F801C00;
    if (o == 0x1AE) return spu_regs[0x1AA / 2] & 0x3F; // SPUSTAT espelha SPUCNT
    return spu_regs[o / 2];
  }
  if (p == 0x1F801044) return 0x5;                     // JOY_STAT: tx pronto
  io_note("R", p, 0);
  return 0;
}

static void io_write(uint32_t p, uint32_t v) {
  g_last_io = p;
  if (p == 0x1F801810) { gp0_write(v); return; }
  if (p == 0x1F801814) { gp1(v); return; }
  if (p >= 0x1F801080 && p < 0x1F8010F0) { dma_write(p, v); return; }
  if (p == 0x1F8010F0) { dpcr = v; return; }
  if (p == 0x1F8010F4) { dicr = v; return; }
  if (p == 0x1F801070) { i_stat &= v; return; }        // escrita acusa (apaga) os bits em 0
  if (p == 0x1F801074) { i_mask = v & 0x7FF; return; }
  if (p >= 0x1F801100 && p < 0x1F801130) {
    int t = (int)((p - 0x1F801100) >> 4), r = (int)((p >> 2) & 3);
    if (r == 1) tmr_mode[t] = v; else if (r == 2) tmr_target[t] = v;
    return;
  }
  if (p >= 0x1F801C00 && p < 0x1F801E00) {
    uint32_t o = p - 0x1F801C00;
    spu_regs[o / 2] = (uint16_t)v; if (o + 2 < 0x200) spu_regs[o / 2 + 1] = (uint16_t)(v >> 16);
    return;
  }
  io_note("W", p, v);
}

void ps1_io_vblank(void) { i_stat |= 1; }

uint32_t ps1_r32(uint32_t a) {
  uint32_t p = phys(a);
  if (p < 0x00800000) return ld32(ram + (p & 0x1FFFFC));
  if (p >= 0x1F800000 && p < 0x1F800400) return ld32(scratch + (p & 0x3FC));
  if (p >= 0x1F801000 && p < 0x1F803000) return io_read(p);
  return 0;
}
uint16_t ps1_r16(uint32_t a) {
  uint32_t p = phys(a);
  if (p < 0x00800000) { const uint8_t *m = ram + (p & 0x1FFFFE); return (uint16_t)(m[0] | (m[1] << 8)); }
  if (p >= 0x1F800000 && p < 0x1F800400) { const uint8_t *m = scratch + (p & 0x3FE); return (uint16_t)(m[0] | (m[1] << 8)); }
  if (p >= 0x1F801C00 && p < 0x1F801E00) return (uint16_t)io_read(p);
  if (p >= 0x1F801000 && p < 0x1F803000) return (uint16_t)(io_read(p & ~3u) >> ((p & 2) * 8));
  return 0;
}
uint8_t ps1_r8(uint32_t a) {
  uint32_t p = phys(a);
  if (p < 0x00800000) return ram[p & 0x1FFFFF];
  if (p >= 0x1F800000 && p < 0x1F800400) return scratch[p & 0x3FF];
  if (p >= 0x1F801000 && p < 0x1F803000) { io_note("R8", p, 0); return 0; }
  return 0;
}
void ps1_w32(uint32_t a, uint32_t v) {
  uint32_t p = phys(a);
  if (p < 0x00800000) st32(ram + (p & 0x1FFFFC), v);
  else if (p >= 0x1F800000 && p < 0x1F800400) st32(scratch + (p & 0x3FC), v);
  else if (p >= 0x1F801000 && p < 0x1F803000) io_write(p, v);
}
void ps1_w16(uint32_t a, uint16_t v) {
  uint32_t p = phys(a);
  if (p < 0x00800000) { uint8_t *m = ram + (p & 0x1FFFFE); m[0] = (uint8_t)v; m[1] = (uint8_t)(v >> 8); }
  else if (p >= 0x1F800000 && p < 0x1F800400) { uint8_t *m = scratch + (p & 0x3FE); m[0] = (uint8_t)v; m[1] = (uint8_t)(v >> 8); }
  else if (p >= 0x1F801C00 && p < 0x1F801E00) spu_regs[(p - 0x1F801C00) / 2] = v;
  else if (p >= 0x1F801000 && p < 0x1F803000) { if (!(p & 2)) io_write(p, v); else io_note("W16hi", p, v); }
}
void ps1_w8(uint32_t a, uint8_t v) {
  uint32_t p = phys(a);
  if (p < 0x00800000) ram[p & 0x1FFFFF] = v;
  else if (p >= 0x1F800000 && p < 0x1F800400) scratch[p & 0x3FF] = v;
  else if (p >= 0x1F801000 && p < 0x1F803000) io_note("W8", p, v);
}

static uint32_t capbuf[65536];
static int capn;
static void cap_hook(uint32_t w) { if (capn < 65536) capbuf[capn++] = w; }

void ps1_capture_begin(void) { capn = 0; gp0_set_hook(cap_hook); }

void ps1_capture_end(void) {
  gp0_set_hook(0);
  if (capn == 0) return;
  uint32_t a = 0x00100000;
  int i = 0;
  while (i < capn) {
    int n = capn - i;
    if (n > 255) n = 255;
    uint32_t next = (i + n >= capn) ? 0x00FFFFFF : (a + 4 + 4 * (uint32_t)n);
    ps1_w32(a, ((uint32_t)n << 24) | next);
    for (int k = 0; k < n; k++) ps1_w32(a + 4 + 4 * (uint32_t)k, capbuf[i + k]);
    a += 4 + 4 * (uint32_t)n;
    i += n;
  }
  ps1_w32(0x1F8010A0, 0x00100000);
  ps1_w32(0x1F8010A4, 0);
  ps1_w32(0x1F8010A8, 0x01000401);
}

void ps1_ram_load(uint32_t addr, const uint8_t *data, uint32_t n) {
  uint32_t o = phys(addr) & 0x1FFFFF;
  if (o + n > RAM_SIZE) n = RAM_SIZE - o;
  memcpy(ram + o, data, n);                 // a RAM guarda bytes em ordem little-endian, igual ao disco
}
const uint8_t *ps1_ram_bytes(void) { return ram; }
