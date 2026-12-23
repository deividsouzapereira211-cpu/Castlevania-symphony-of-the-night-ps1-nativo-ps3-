#ifndef PS1RUN_H
#define PS1RUN_H
// API do runtime PS1 para o main.cpp (sem expor o estado da CPU).
#include <stdint.h>
#include <stddef.h>
bool ps1_boot_exe(const uint8_t *data, size_t size);   // carrega o PS-X EXE na RAM e prepara pc/sp/gp
void ps1_run_slice(int32_t ticks);                     // roda ate acabar o orcamento de ticks
void ps1_vblank(void);                                 // fim de quadro: I_STAT, buffer do pad
void ps1_set_pad(uint16_t active_low_mask);            // mascara no formato PS1 (0 = apertado)
bool ps1_finished(void);                               // o programa terminou ou parou sem codigo
uint32_t ps1_pc(void);
void ps1_runtime_stats(void);
#endif
