/* The window of the script runner. Copyright (c) 2026 Francis C Bullen. SPDX-License-Identifier: MIT (see ../LICENSE)
 *
 * Tests are scripts that end with RC 0. If there is a file NAME.OUT beside NAME.REX the output is compared with it, where a line "rc=N" at its end is the
 * RC that is wanted: that is how STREX's own tests are made. Lines of the output that begin with FAIL, "not ok" or +++ are red. */
#include "FORMS.H"
#include "ENGINE.H"
#include <draw.h>
#include <drag.h>
#include <easy.h>
#include <folder.h>
#include <formlow.h>
#include <share.h>
#include <table.h>
#include <text.h>
#include <toolbar.h>
#include <tos.h>
#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum { SCRIPTS = 200, LINES = 2000, WIDE = 200 };
enum { NOT_RUN, RUNNING, PASSED, FAILED, STOPPED };

typedef struct
{
    char path[130], last[60];
    short state, rc;
    long ms;
} SCRIPT;

static SCRIPT *script;
static int scripts, running = -1, stopping, compare, go_on;
static char line_now[WIDE + 1];                 /* the line that is being written */
static int column;
static Text written;                            /* all that this script has written */
static long log_drawn;

/* ---- the list ---- */

static const char *state_name(const SCRIPT *s)
{
    static const char *const n[] = { "", "runs", "passed", "failed", "stopped" };
    return n[s->state];
}

static void row_text(int i, char *b)
{
    const SCRIPT *s = &script[i];
    char rc[12], t[20];
    *rc = *t = 0;
    if (s->state > RUNNING)
    {
        sprintf(rc, "%d", s->rc);
        sprintf(t, "%ld.%ld s", s->ms / 1000, s->ms % 1000 / 100);
    }
    sprintf(b, "%.40s\t%s\t%s\t%s\t%.59s", file_name(s->path), state_name(s), rc, t, s->last);
}

static int row_color(int i)
{
    int s = script[i].state;
    return s == PASSED ? DARK_GREEN : s == FAILED ? RED : s == RUNNING ? BLUE : BLACK;
}

static void tell(void)
{
    int i, n[5];
    char b[100];
    long ms = 0;
    memset(n, 0, sizeof n);
    for (i = 0; i < scripts; i++)
    {
        n[script[i].state]++;
        ms += script[i].ms;
    }
    if (!scripts)
    {
        strcpy(b, "File > Add scripts, or drop them here.");
    }
    else
    {
        sprintf(b, "%d scripts: %d passed, %d failed, %d to run.  %ld.%ld s", scripts, n[PASSED], n[FAILED], n[NOT_RUN] + n[STOPPED], ms / 1000, ms % 1000 / 100);
    }
    ctl_set_text(&main_line, b);
    toolbar_enable(&main_bar, 1, running < 0 && scripts);
    toolbar_enable(&main_bar, 3, running < 0 && scripts);
    toolbar_enable(&main_bar, 4, running < 0 && scripts);
    toolbar_enable(&main_bar, 5, running >= 0);
    menu_enable(&menu_m_run, running < 0);
    menu_enable(&menu_m_all, running < 0);
    menu_enable(&menu_m_failed, running < 0 && n[FAILED]);
    menu_enable(&menu_m_stop, running >= 0);
    menu_enable(&menu_m_remove, running < 0);
}

static void fill(void)
{
    char b[260];
    int i;
    table_clear(&main_list);
    for (i = 0; i < scripts; i++)
    {
        row_text(i, b);
        table_add(&main_list, b, row_color(i), i);
    }
    ctl_redraw(&main_list);
    tell();
}

static void row_again(int i)
{
    char b[260], *p = b, *q;
    int row, c;
    for (row = 0; row < table_rows(&main_list) && table_tag(&main_list, row) != i; row++)
    {
    }
    row_text(i, b);
    for (c = 0; c < 5; c++)
    {
        q = strchr(p, '\t');
        if (q)
        {
            *q = 0;
        }
        table_set_cell(&main_list, row, c, p);
        p = q ? q + 1 : p + strlen(p);
    }
    table_color(&main_list, row, row_color(i));
    ctl_redraw(&main_list);
}

static void add(const char *path)
{
    const char *n = file_name(path);
    int i, k = strlen(n);
    if (k < 5 || (stricmp(n + k - 4, ".REX") && stricmp(n + k - 3, ".RX")) || strlen(path) > 129 || scripts == SCRIPTS)
    {
        return;
    }
    for (i = 0; i < scripts; i++)
    {
        if (!stricmp(script[i].path, path))
        {
            return;
        }
    }
    memset(&script[scripts], 0, sizeof *script);
    strcpy(script[scripts++].path, path);
}

/* a file, or all scripts of a folder */
static void add_any(const char *path)
{
    if (file_is_folder(path))
    {
        FILEINFO *l;
        char p[260];
        int n, i, k = strlen(path);
        const char *between = k && path[k - 1] == '\\' ? "" : "\\";
        sprintf(p, "%s%s*.*", path, between);
        n = folder_read(p, &l);
        for (i = 0; i < n; i++)
        {
            if (!l[i].folder)
            {
                sprintf(p, "%s%s%s", path, between, l[i].name);
                add(p);
            }
        }
        if (n >= 0)
        {
            free(l);
        }
        return;
    }
    add(path);
}

static void each_line(const char *text, void (*does)(const char *))
{
    char b[200];
    while (*text)
    {
        int n = strcspn(text, "\r\n");
        if (n && n < 200)
        {
            memcpy(b, text, n);
            b[n] = 0;
            does(b);
        }
        text += n + strspn(text + n, "\r\n");
    }
}

/* ---- what a script writes ---- */

static int bad_line(const char *s)
{
    while (*s == ' ')
    {
        s++;
    }
    return !strnicmp(s, "FAIL", 4) || !strnicmp(s, "not ok", 6) || !strncmp(s, "+++", 3);
}

static void log_line(const char *s, int color)
{
    char b[WIDE + 1];
    int i, row;
    for (i = 0; s[i] && i < WIDE; i++)
    {
        b[i] = (unsigned char)s[i] < ' ' ? ' ' : s[i];
    }
    b[i] = 0;
    if (table_rows(&main_log) >= LINES)
    {
        for (i = 0; i < 100; i++)
        {
            table_delete(&main_log, 0);
        }
    }
    row = table_add(&main_log, b, color, 0);
    if (row >= 0)
    {
        table_pick(&main_log, -1, 0);
        table_pick(&main_log, row, 1);          /* that shows it */
    }
}

static void log_show(int now)
{
    long t = engine_ms();
    if (now || t - log_drawn > 200)
    {
        log_drawn = t;
        ctl_redraw(&main_log);
    }
}

static void line_ends(void)
{
    line_now[column] = 0;
    log_line(line_now, bad_line(line_now) ? RED : BLACK);
    if (*line_now && running >= 0)
    {
        strncpy(script[running].last, line_now, 59);
    }
    column = 0;
}

void out_text(const char *s, long n)
{
    char *t = malloc(n + 1);
    long i, k = 0;
    for (i = 0; i < n; i++)
    {
        if (s[i] == '\n')
        {
            line_ends();
        }
        else if (s[i] != '\r' && column < WIDE)
        {
            line_now[column++] = s[i];
        }
        if (t && s[i] != '\r')
        {
            t[k++] = s[i];
        }
    }
    if (t)
    {
        text_add_part(&written, t, (int)k);
        free(t);
    }
    log_show(0);
}

int out_question(char *answer, int size)
{
    char b[80];
    int row = table_rows(&main_log) - 1;
    strcpy(b, "?");
    if (column)
    {
        line_now[column] = 0;
        sprintf(b, "%.70s", line_now);
    }
    else if (row >= 0)
    {
        table_cell(&main_log, row, 0, b, 70);
    }
    ctl_set_text(&ask_what, b);
    ctl_set_text(&ask_answer, "");
    if (form_modal(&frm_ask) != 3)
    {
        stopping = frm_ask.result != 3;
    }
    strncpy(answer, ctl_text(&ask_answer), size - 1);
    answer[size - 1] = 0;
    return !stopping;
}

static int told_progress;

void out_at(long line, long lines)
{
    if (!told_progress && lines > 0)
    {
        long v = line * 100 / lines;
        if (v != ctl_value(&main_done))
        {
            ctl_set(&main_done, v);
        }
    }
}

void out_progress(long done, long total, const char *what)
{
    told_progress = 1;
    ctl_set(&main_done, total > 0 ? done * 100 / total : 0);
    ctl_set_text(&main_what, what);
}

/* the window is an icon while the script wants it out of the way */
int out_window(int mode)
{
    static int now;
    int was = now;
    if (mode >= 0)
    {
        now = mode;
    }
    return was;
}

int out_alive(void)
{
    if (!app_poll())
    {
        stopping = 1;
    }
    return !stopping;
}

/* ---- running ---- */

static char *beside(const char *path, const char *ending, char *b)
{
    char *q;
    strcpy(b, path);
    q = strrchr(b, '.');
    strcpy(q ? q : b + strlen(b), ending);
    return b;
}

/* what was wanted: 1 yes, 0 no (and why), -1: nobody has written that down */
static int as_expected(SCRIPT *s, char *why)
{
    char p[140], rc[20], *want, *q;
    const char *got = text_c(written);
    int line = 1, ok = 1;
    if (!compare || !(want = file_read(beside(s->path, ".OUT", p), NULL)))
    {
        return -1;
    }
    text_replace(&written, "\r", "");
    sprintf(rc, "rc=%d", s->rc);
    text_add(&written, strstr(want, "\nrc=") || !strncmp(want, "rc=", 3) ? rc : "");
    got = text_c(written);
    q = want;
    while (ok && (*q || *got))
    {
        int a = strcspn(q, "\r\n"), b = strcspn(got, "\n");
        if (a != b || strncmp(q, got, a))
        {
            sprintf(why, "Line %d is \"%.*s\", not \"%.*s\"", line, b > 60 ? 60 : b, got, a > 60 ? 60 : a, q);
            ok = 0;
        }
        q += a;
        q += *q == '\r';
        q += *q == '\n';
        got += b;
        got += *got == '\n';
        line++;
    }
    free(want);
    return ok;
}

static void enter_folder(const char *path)      /* scripts look for files beside them */
{
    char p[140], *q;
    strcpy(p, path);
    q = strrchr(p, '\\');
    if (p[1] == ':')
    {
        Dsetdrv((p[0] & 0xdf) - 'A');
    }
    if (q)
    {
        q[q == p + 2] = 0;
        Dsetpath(p[1] == ':' ? p + 2 : p);
    }
}

static int run_one_script(int i)                /* 0: that is enough */
{
    SCRIPT *s = &script[i];
    char home[140], why[200];
    int drive = (int)Dgetdrv(), same;
    long t;
    home[0] = 0;
    Dgetpath(home, 0);
    running = i;
    stopping = told_progress = 0;
    s->state = RUNNING;
    s->last[0] = 0;
    s->ms = 0;
    ctl_set(&main_done, 0);
    ctl_set_text(&main_what, file_name(s->path));
    row_again(i);
    tell();
    text_set(&written, "");
    sprintf(why, "---- %s", s->path);
    log_line(why, BLUE);
    enter_folder(s->path);
    t = engine_ms();
    s->rc = engine_run(s->path, ctl_text(&main_args), setting_text("host", ""), setting_number("memory", 4096));
    s->ms = engine_ms() - t;
    Dsetdrv(drive);
    Dsetpath(*home ? home : "\\");
    if (column)
    {
        line_ends();
    }
    same = stopping ? -1 : as_expected(s, why);
    s->state = stopping ? STOPPED : same < 0 ? (s->rc ? FAILED : PASSED) : same ? PASSED : FAILED;
    if (!same)
    {
        log_line(why, RED);
        strncpy(s->last, why, 59);
    }
    sprintf(why, "---- %s, RC %d", state_name(s), s->rc);
    log_line(why, row_color(i));
    log_show(1);
    running = -1;
    row_again(i);
    tell();
    return !stopping && (s->state == PASSED || go_on);
}

static void run(int which)                      /* 0 the picked ones, 1 all, 2 those that failed */
{
    static char todo[SCRIPTS];
    int i, row, n = 0;
    if (running >= 0 || !scripts)
    {
        return;
    }
    memset(todo, 0, sizeof todo);
    if (which == 0)
    {
        for (row = table_picked(&main_list, -1); row >= 0; row = table_picked(&main_list, row))
        {
            todo[table_tag(&main_list, row)] = 1;
        }
    }
    for (i = 0; i < scripts; i++)
    {
        todo[i] |= which == 1 || (which == 2 && script[i].state == FAILED);
        n += todo[i];
        if (todo[i])
        {
            script[i].state = NOT_RUN;
            row_again(i);
        }
    }
    if (!n)
    {
        app_say("Pick a script first.");
        return;
    }
    for (i = 0; i < scripts; i++)
    {
        if (todo[i] && !run_one_script(i))
        {
            break;
        }
    }
    ctl_set_text(&main_what, "");
    ctl_set(&main_done, 0);
}

void m_run(FORM *f, CONTROL *c)
{
    run(0);
}

void m_all(FORM *f, CONTROL *c)
{
    run(1);
}

void m_failed(FORM *f, CONTROL *c)
{
    run(2);
}

void m_stop(FORM *f, CONTROL *c)
{
    if (running >= 0)
    {
        stopping = 1;
        engine_stop();
    }
}

void on_list(FORM *f, CONTROL *c)
{
    run(0);
}

/* ---- files ---- */

static char folder[140];

static int ask(const char *title, const char *mask, const char *name, char *path)
{
    char *q;
    sprintf(path, "%s%s", folder, name);
    if (!file_pick(path, title, mask))
    {
        return 0;
    }
    strcpy(folder, path);
    q = strrchr(folder, '\\');
    if (q)
    {
        q[1] = 0;
    }
    else
    {
        *folder = 0;
    }
    return 1;
}

static void keep(void)                          /* the list, for the next time */
{
    Text t = NULL;
    char path[160];
    int i;
    for (i = 0; i < scripts; i++)
    {
        text_add_format(&t, "%s\r\n", script[i].path);
    }
    sprintf(path, "%s", setting_text("list", "RXRUN.LST"));
    file_write(path, text_c(t), text_length(t));
    text_free(&t);
}

void m_add(FORM *f, CONTROL *c)
{
    char path[160];
    if (running < 0 && ask("Add a script", "*.REX", "", path))
    {
        char full[300];
        strcpy(full, path);
        if (path[1] != ':')                     /* the runner goes from folder to folder */
        {
            full[0] = 'A' + (int)Dgetdrv();
            full[1] = ':';
            Dgetpath(full + 2, 0);
            strcat(full, "\\");
            strcat(full, path);
        }
        add(full);
        fill();
        keep();
    }
}

void m_remove(FORM *f, CONTROL *c)
{
    static char gone[SCRIPTS];
    int row, i, n = 0;
    if (running >= 0)
    {
        return;
    }
    memset(gone, 0, sizeof gone);
    for (row = table_picked(&main_list, -1); row >= 0; row = table_picked(&main_list, row))
    {
        gone[table_tag(&main_list, row)] = 1;
    }
    for (i = 0; i < scripts; i++)
    {
        if (!gone[i])
        {
            script[n++] = script[i];
        }
    }
    scripts = n;
    fill();
    keep();
}

static int read_list(const char *path)
{
    char *t = file_read(path, NULL);
    if (!t)
    {
        return 0;
    }
    each_line(t, add_any);
    free(t);
    fill();
    return 1;
}

void m_open_list(FORM *f, CONTROL *c)
{
    char path[160];
    if (running < 0 && ask("Open a list of scripts", "*.LST", "", path))
    {
        scripts = 0;
        if (!read_list(path))
        {
            app_say("It cannot be read.");
        }
        set_setting_text("list", path);
    }
}

void m_save_list(FORM *f, CONTROL *c)
{
    char path[160];
    if (ask("Save the list of scripts", "*.LST", "TESTS.LST", path))
    {
        set_setting_text("list", path);
        keep();
    }
}

void m_save(FORM *f, CONTROL *c)
{
    char path[160], b[WIDE + 1];
    Text t = NULL;
    int i;
    if (!ask("Save the output", "*.LOG", "RXRUN.LOG", path))
    {
        return;
    }
    for (i = 0; i < table_rows(&main_log); i++)
    {
        text_add_format(&t, "%s\r\n", table_cell(&main_log, i, 0, b, sizeof b));
    }
    text_add_format(&t, "%s\r\n", ctl_text(&main_line));
    if (!file_write(path, text_c(t), text_length(t)))
    {
        app_say("It could not be written.");
    }
    text_free(&t);
}

void m_clear(FORM *f, CONTROL *c)
{
    table_clear(&main_log);
    ctl_redraw(&main_log);
}

void on_drop(FORM *f, CONTROL *c)
{
    if (running < 0)
    {
        each_line(drop_text(), add_any);
        fill();
        keep();
    }
}

/* ---- the window, and settings ---- */

void on_bar(FORM *f, CONTROL *c)
{
    static const HANDLER does[] = { m_add, m_remove, NULL, m_run, m_all, m_stop, NULL, m_save };
    int i = (int)ctl_value(c);
    if (i >= 0 && i < 8 && does[i])
    {
        does[i](f, c);
    }
}

void on_open(FORM *f, CONTROL *c)
{
    fill();
}

void on_main_done(FORM *f, CONTROL *c)
{
    m_stop(f, c);
    app_quit();
}

void m_quit(FORM *f, CONTROL *c)
{
    on_main_done(f, c);
}

void on_setup_open(FORM *f, CONTROL *c)
{
    ctl_set(&setup_memory, setting_number("memory", 4096));
    ctl_set_text(&setup_host, setting_text("host", ""));
    ctl_set(&setup_expect, compare);
    ctl_set(&setup_go_on, go_on);
}

void on_setup_ok(FORM *f, CONTROL *c)
{
    char host[12];
    int i;
    strcpy(host, ctl_text(&setup_host));
    for (i = 0; host[i]; i++)
    {
        host[i] = toupper(host[i]);
    }
    set_setting_number("memory", ctl_value(&setup_memory));
    set_setting_text("host", host);
    set_setting_number("compare", compare = (int)ctl_value(&setup_expect));
    set_setting_number("goon", go_on = (int)ctl_value(&setup_go_on));
}

void m_setup(FORM *f, CONTROL *c)
{
    form_show(&frm_setup);
}

/* one that was dropped on the program's icon, stands on its command line or is sent by a desktop */
static void given(const char *path)
{
    if (running < 0)
    {
        add_any(path);
        fill();
        keep();
    }
}

void app_start(void)
{
    script = calloc(SCRIPTS, sizeof *script);
    if (!script)
    {
        app_say("There is not enough memory.");
        app_quit();
        return;
    }
    hook_end = engine_end;
    compare = (int)setting_number("compare", 1);
    go_on = (int)setting_number("goon", 1);
    ctl_set_text(&about_version, "Version " APP_VERSION);
    form_show(&frm_main);
    read_list(setting_text("list", "RXRUN.LST"));
    share_files(given);
}
