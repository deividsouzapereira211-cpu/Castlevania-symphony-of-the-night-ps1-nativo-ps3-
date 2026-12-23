#ifndef PS1MEM_H
#define PS1MEM_H
#include <stdint.h>

void ps1_mem_reset(void);
uint8_t  ps1_r8(uint32_t a);
uint16_t ps1_r16(uint32_t a);
uint32_t ps1_r32(uint32_t a);
void ps1_w8(uint32_t a, uint8_t v);
void ps1_w16(uint32_t a, uint16_t v);
void ps1_w32(uint32_t a, uint32_t v);

// area de video ativa (alterada por GP1) e utilitarios do runtime v3
extern int gpu_disp_x, gpu_disp_y, gpu_disp_w, gpu_disp_h, gpu_disp_on;
void ps1_ram_load(uint32_t addr, const uint8_t *data, uint32_t n);
const uint8_t *ps1_ram_bytes(void);
void ps1_io_vblank(void);
uint32_t ps1_last_io_addr(void);

void ps1_capture_begin(void);
void ps1_capture_end(void);

#endif
