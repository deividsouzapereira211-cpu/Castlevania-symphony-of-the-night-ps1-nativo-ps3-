#ifndef PS1CPU_H
#define PS1CPU_H
#include <stdint.h>
#include <stddef.h>

// ---- estado da CPU (usado pelo codigo gerado por tools/psxrecomp.py) ----
extern uint32_t R[32], C0[32], GD[32], GC[32], HI, LO;   // GD/GC = registradores de dados/controle do GTE
extern int32_t g_ticks;                                    // orcamento: cai a cada desvio para tras

typedef uint32_t (*chunk_fn)(uint32_t pc);                 // cada pedaco devolve o proximo pc

struct Ps1Image {                                          // uma imagem recompilada (EXE ou overlay)
  const char *name;
  uint32_t base, nwords, crc;
  const uint16_t *map;                                     // por palavra: indice+1 do pedaco, 0 = sem codigo
  const chunk_fn *fns;
};
extern const Ps1Image ps1_images[];
extern const int ps1_nimages;

// ---- chamados pelo codigo gerado ----
uint32_t ps1_syscall(uint32_t pc);                         // devolve o proximo pc
uint32_t ps1_break(uint32_t pc);
void ps1_unimpl(uint32_t pc, uint32_t word);
void gte_cmd(uint32_t word);

// ---- API do runtime (declarada em ps1run.h) ----
#include "ps1run.h"
#define PS1_RET_SENTINEL 0xFFFF0000u
void ps1_set_pc(uint32_t pc);
#endif
