#include <stdio.h>
#include <stdarg.h>
#include <string.h>
#include "ps1log.h"

static FILE *g_f = 0;
static unsigned g_lines = 0;
#define MAX_LINES 20000

struct Once { char key[64]; unsigned n; };
static Once g_once[1024];
static int g_nonce = 0;

void ps1_log_open(const char *path) {
  if (g_f) fclose(g_f);
  g_f = fopen(path, "w");
  if (!g_f) printf("[ps1rt] nao consegui abrir o log em %s\n", path);
}

static void vlog(const char *fmt, va_list ap) {
  if (g_lines >= MAX_LINES) return;
  char buf[512];
  vsnprintf(buf, sizeof(buf), fmt, ap);
  g_lines++;
  printf("%s\n", buf);
  if (g_f) { fprintf(g_f, "%s\n", buf); if ((g_lines & 15) == 0) fflush(g_f); }
}

void ps1_log(const char *fmt, ...) {
  va_list ap; va_start(ap, fmt); vlog(fmt, ap); va_end(ap);
}

void ps1_log_once(const char *key, const char *fmt, ...) {
  for (int i = 0; i < g_nonce; i++)
    if (!strncmp(g_once[i].key, key, sizeof(g_once[i].key) - 1)) { g_once[i].n++; return; }
  if (g_nonce < 1024) {
    strncpy(g_once[g_nonce].key, key, sizeof(g_once[0].key) - 1);
    g_once[g_nonce].key[sizeof(g_once[0].key) - 1] = 0;
    g_once[g_nonce].n = 1;
    g_nonce++;
  }
  va_list ap; va_start(ap, fmt); vlog(fmt, ap); va_end(ap);
}

void ps1_log_flush(void) { if (g_f) fflush(g_f); }

void ps1_log_summary(void) {
  unsigned saved = g_lines; g_lines = 0;       // o resumo sempre passa
  ps1_log("---- resumo (vezes que cada evento apareceu) ----");
  for (int i = 0; i < g_nonce; i++)
    if (g_once[i].n > 1) ps1_log("  %s: %u vezes", g_once[i].key, g_once[i].n);
  g_lines = saved;
  if (g_f) { fflush(g_f); }
}
