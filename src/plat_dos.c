/*
 * plat_dos.c — платформа «MS-DOS» (DJGPP, 32-битный защищённый режим, i386).
 *
 * Вывод: текстовый режим 80x25. Видеопамять устроена ровно как наш
 * экранный буфер: на каждую клетку 2 байта — символ и атрибут цвета.
 * ScreenUpdate() копирует готовый кадр в видеопамять (адрес B800:0000).
 * Ввод: kbhit()/getkey() через BIOS; стрелки приходят как расширенные коды.
 * Время: uclock() — таймер с точностью около микросекунды.
 */
#include <conio.h>
#include <dos.h>
#include <dpmi.h>
#include <go32.h>
#include <keys.h>
#include <pc.h>
#include <string.h>
#include <sys/movedata.h>
#include <time.h>

#include "platform.h"
#include "font_cp866.h" /* картинки русских букв 8x16 (tools/make_font.py) */

/* Загрузить в видеоадаптер картинки символов first..first+count-1.
 * Функция BIOS int 10h, AX=1100h: ES:BP — адрес таблицы картинок,
 * CX — сколько символов, DX — код первого, BH — байт на символ.
 * Таблицу нужно сначала скопировать в обычную память DOS (__tb —
 * буфер DJGPP в первом мегабайте), потому что BIOS 16-битный и не
 * видит 32-битную память нашей программы. */
static void load_glyphs(int first, int count, const unsigned char *glyphs) {
    __dpmi_regs r;
    dosmemput(glyphs, (size_t)count * 16, __tb);
    memset(&r, 0, sizeof r);
    r.x.ax = 0x1100;
    r.h.bh = 16;              /* высота символа 16 точек */
    r.h.bl = 0;               /* первый (основной) шрифт */
    r.x.cx = (unsigned short)count;
    r.x.dx = (unsigned short)first;
    r.x.es = (unsigned short)(__tb >> 4);
    r.x.bp = (unsigned short)(__tb & 0x0F);
    __dpmi_int(0x10, &r);
}

int plat_init(void) {
    textmode(C80);              /* цветной текстовый режим 80x25 */
    /* Русский шрифт: в DOS по умолчанию шрифт только английский
     * (кодовая страница 437), а наш текст в кодировке CP866. */
    load_glyphs(0x80, 48, font_80);   /* А–Я, а–п */
    load_glyphs(0xE0, 18, font_e0);   /* р–я, Ё, ё */
    intensevideo();             /* яркие цвета фона вместо мигания */
    _setcursortype(_NOCURSOR);
    return 0;
}

void plat_quit(void) {
    textmode(C80);              /* вернуть стандартный шрифт */
    blinkvideo();
    textattr(LIGHTGRAY);
    clrscr();
    _setcursortype(_NORMALCURSOR);
}

int plat_key(void) {
    if (!kbhit()) return KEY_NONE;
    switch (getkey()) {
    case K_Up: case 'w': case 'W': return KEY_UP;
    case K_Down: case 's': case 'S': return KEY_DOWN;
    case K_Left: case 'a': case 'A': return KEY_LEFT;
    case K_Right: case 'd': case 'D': return KEY_RIGHT;
    case K_Return: case ' ': return KEY_ENTER;
    case '+': case '=': return KEY_PLUS;
    case '-': case '_': return KEY_MINUS;
    case 'j': case 'J': return KEY_YES;
    case 'n': case 'N': return KEY_NO;
    case K_Escape: case 'q': case 'Q': return KEY_QUIT;
    }
    return KEY_NONE;
}

unsigned long plat_ticks(void) {
    return (unsigned long)(uclock() / (UCLOCKS_PER_SEC / 1000));
}

void plat_sleep(int ms) { delay((unsigned)ms); }

void plat_present(const Screen *s) {
    static unsigned short cells[SCREEN_H * SCREEN_W];
    int x, y;
    for (y = 0; y < SCREEN_H; y++)
        for (x = 0; x < SCREEN_W; x++)
            cells[y * SCREEN_W + x] = (unsigned short)(s->ch[y][x] | (s->attr[y][x] << 8));
    ScreenUpdate(cells);
}
