#ifndef PS1LOG_H
#define PS1LOG_H
// Log do runtime: vai para o arquivo ps1rt.log (se a pasta permitir) e para o stdout.
// ps1_log_once agrupa mensagens repetidas pela chave (so a primeira aparece, depois so a contagem no fim).
void ps1_log_open(const char *path);
void ps1_log(const char *fmt, ...) __attribute__((format(printf, 1, 2)));
void ps1_log_once(const char *key, const char *fmt, ...) __attribute__((format(printf, 2, 3)));
void ps1_log_summary(void);   // escreve as contagens das mensagens "once" e fecha o arquivo
void ps1_log_flush(void);
#endif
