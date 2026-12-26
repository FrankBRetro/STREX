/* Between the interpreter and the window. Copyright (c) 2026 Francis C Bullen. SPDX-License-Identifier: MIT (see ../LICENSE) */
#ifndef ENGINE_H
#define ENGINE_H

int  engine_run(const char *path, const char *args, const char *host, long kbytes);        /* RC of the script */
void engine_stop(void);
long engine_ms(void);
void engine_end(void);

/* in MAIN.C */
void out_text(const char *s, long n);
int  out_question(char *answer, int size);
void out_at(long line, long lines);
void out_progress(long done, long total, const char *what);
int  out_window(int mode);                      /* 0 all, 1 small, 2 none; -1: only tell. Gives the one before */
int  out_alive(void);                           /* events; 0: the program is to end */
#endif
