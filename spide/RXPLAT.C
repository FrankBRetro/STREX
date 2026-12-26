/* What the interpreter needs of the system: that of the folder above, but for the mouse. There it is gcc's assembler and Line-A; here the AES tells where the
 * pointer is, and MOUSE.S moves it. Copyright (c) 2026 Francis C Bullen. SPDX-License-Identifier: MIT (see ../LICENSE) */
#define __MINT__ 1
#include <port.h>
#define plat_mouse old_plat_mouse
#define plat_mouse_set old_plat_mouse_set
#include "../src/rxplat.c"
#undef plat_mouse
#undef plat_mouse_set

unsigned char mouse_packet[4];
void *mouse_vector;
long mouse_give(void);                          /* MOUSE.S */

int plat_mouse(int *x, int *y, int *b)
{
    short mx, my, mb, ks;
    graf_mkstate(&mx, &my, &mb, &ks);
    *x = mx;
    *y = my;
    *b = mb & 3;
    return 1;
}

static void give(int b, int dx, int dy)
{
    mouse_packet[0] = (unsigned char)(0xf8 | (b & 1 ? 2 : 0) | (b & 2 ? 1 : 0));
    mouse_packet[1] = (unsigned char)dx;
    mouse_packet[2] = (unsigned char)dy;
    Supexec(mouse_give);
}

/* to x, y with the buttons as they are, then the buttons b */
int plat_mouse_set(int x, int y, int b)
{
    int i, mx, my, held, ox = -1, oy = -1;
    if (!mouse_vector)
    {
        _KBDVECS *k = Kbdvbase();
        if ((long)k <= 0 || !k->mousevec)
        {
            return 0;
        }
        mouse_vector = (void *)k->mousevec;
    }
    plat_mouse_used = 1;
    plat_mouse(&mx, &my, &held);
    for (i = 0; i < 64 && (mx != x || my != y) && (mx != ox || my != oy); i++)
    {
        int dx = x - mx, dy = y - my;
        ox = mx;
        oy = my;
        give(held, dx > 100 ? 100 : dx < -100 ? -100 : dx, dy > 100 ? 100 : dy < -100 ? -100 : dy);
        plat_mouse(&mx, &my, &held);
    }
    if (b != held)
    {
        give(b, 0, 0);
    }
    return 1;
}
