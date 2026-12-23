// Padrao quando ainda nao foi rodado tools/psxrecomp.py: nenhuma imagem recompilada.
// (as definicoes geradas em exe_gen_tables.cpp tem prioridade sobre estas, que sao "weak")
#include "ps1cpu.h"
extern const Ps1Image ps1_images[1] __attribute__((weak));
extern const int ps1_nimages __attribute__((weak));
const Ps1Image ps1_images[1] = {{0, 0, 0, 0, 0, 0}};
const int ps1_nimages = 0;
