/*
 * main.c — «Змейка» (порт Snake, R.A. Lauritzsen, 1984).
 * Весь код программы на C в одном файле, для всех платформ сразу.
 *
 * Игровая логика (правила, меню, отрисовка) написана на Lua и лежит
 * в game/snake.lua. При сборке она встраивается в программу
 * (build/game_lua.h), а этот файл запускает её во встроенной
 * виртуальной машине Lua.
 *
 * Разделы файла:
 *   1. Общие объявления: экран 80x25, цвета, клавиши, функции ядра.
 *   2. Экранный буфер и русская кодировка (UTF-8 <-> CP866).
 *   3. Ядро: связь виртуальной машины Lua с экраном и клавишами.
 *   4. Платформы — компилятор берёт ровно один из вариантов:
 *        4.1 Windows   (_WIN32)        консоль WinAPI
 *        4.2 MS-DOS    (__DJGPP__)     текстовый режим, видеопамять
 *        4.3 Браузер   (__EMSCRIPTEN__) WebAssembly + canvas
 *        4.4 Linux/Unix (иначе)        терминал, termios + ANSI
 *      Каждый вариант даёт одни и те же функции plat_*().
 *   5. Главный цикл и функция main() — одни для всех платформ.
 *
 * Тесты (tests/) используют разделы 1–3: они собираются с -DSNAKE_TESTS,
 * и тогда разделы 4–5 (платформа и main) не компилируются.
 */

/* Linux: нужны функции POSIX (clock_gettime, nanosleep). Определяется
 * до подключения любых системных заголовков. */
#if !defined(_WIN32) && !defined(__DJGPP__) && !defined(__EMSCRIPTEN__)
#define _POSIX_C_SOURCE 200809L
#endif

#include <stddef.h>

/* ======================================================================
 * 1. ОБЩИЕ ОБЪЯВЛЕНИЯ
 * ==================================================================== */

#define SCREEN_W 80
#define SCREEN_H 25

/* Цвета в стиле CGA/EGA: 16 цветов, атрибут = фон * 16 + цвет символа. */
enum {
    C_BLACK, C_BLUE, C_GREEN, C_CYAN, C_RED, C_MAGENTA, C_BROWN, C_LGRAY,
    C_DGRAY, C_LBLUE, C_LGREEN, C_LCYAN, C_LRED, C_LMAGENTA, C_YELLOW, C_WHITE
};

/* Логические клавиши — одинаковые для всех платформ.
 * PLUS/MINUS — скорость, YES/NO — ответы J/N, как в оригинале. */
enum {
    KEY_NONE, KEY_UP, KEY_DOWN, KEY_LEFT, KEY_RIGHT, KEY_ENTER,
    KEY_PLUS, KEY_MINUS, KEY_YES, KEY_NO, KEY_QUIT
};

/* Экран: символ (в кодировке CP866) и цветовой атрибут для каждой клетки.
 * Так же устроена видеопамять текстового режима DOS. */
typedef struct {
    unsigned char ch[SCREEN_H][SCREEN_W];
    unsigned char attr[SCREEN_H][SCREEN_W];
} Screen;

#define KEY_QUEUE_SIZE 8
#define TICK_MS 50 /* игра обновляется 20 раз в секунду */

typedef struct Engine Engine;

/* Создать ядро и выполнить скрипт игры (код, длина, имя для сообщений).
 * seed — начальное значение генератора случайных чисел.
 * При ошибке возвращает NULL, а текст ошибки кладёт в err (если не NULL). */
Engine *engine_new(const char *code, size_t len, const char *name,
                   unsigned long seed, char *err, size_t errsize);
void engine_free(Engine *e);

/* Добавить клавишу в очередь (лишние клавиши отбрасываются). */
void engine_push_key(Engine *e, int key);

/* Один такт игры: взять клавишу из очереди, вызвать update() и draw().
 * Возвращает 1 при успехе, 0 при ошибке в скрипте. */
int engine_tick(Engine *e);

/* Скрипт вызвал quit() — игрок решил выйти из игры. */
int engine_quit_requested(const Engine *e);

/* Экранный буфер, который нарисовала логика. */
const Screen *engine_screen(const Engine *e);

/* Текст последней ошибки Lua (пустая строка, если ошибок нет). */
const char *engine_error(const Engine *e);

/* Для тестов: выполнить дополнительный Lua-код в том же состоянии. */
int engine_run(Engine *e, const char *code, size_t len, const char *name);

/* Для тестов: вычислить Lua-выражение и вернуть его как целое/логическое
 * (true = 1, false/nil = 0). При ошибке возвращает EVAL_ERROR. */
#define EVAL_ERROR (-2147483647L)
long engine_eval_int(Engine *e, const char *expr);

/* Контрольная сумма экрана (FNV-1a) — для сравнения между платформами. */
unsigned long screen_hash(const Screen *s);

/* Операции с буфером (используются и из Lua, и в тестах). */
void screen_clear(Screen *s, int attr);
void screen_text(Screen *s, int x, int y, const char *str, int attr);
void screen_fill(Screen *s, int x, int y, int w, int h, int ch, int attr);

/* Перевести строку UTF-8 в кодировку экрана CP866: русские буквы —
 * в один байт, неизвестные символы — в '?'. В out помещается не больше
 * max-1 символов и завершающий ноль. */
void utf8_to_cp866(const char *in, char *out, int max);

/* Обратно: код символа CP866 -> номер символа в Юникоде (для вывода). */
unsigned cp866_to_unicode(unsigned char c);

/* Тесты подключают этот файл ради одних объявлений (tests/test.h). */
#ifndef SNAKE_DECLARATIONS_ONLY

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "lua.h"
#include "lauxlib.h"
#include "lualib.h"

/* ======================================================================
 * 2. ЭКРАННЫЙ БУФЕР И РУССКАЯ КОДИРОВКА
 *
 * Экран хранит по одному байту на символ, как видеопамять DOS. Русские
 * буквы хранятся в кодировке CP866 («альтернативная», DOS):
 *   0x80–0x9F  А–Я        0xA0–0xAF  а–п
 *   0xE0–0xEF  р–я        0xF0 Ё, 0xF1 ё
 * Lua-скрипт пишет тексты в UTF-8, ядро переводит их в CP866, а
 * платформы при выводе переводят обратно в Юникод. В DOS перевод не
 * нужен — там CP866 «родная», нужен только русский шрифт (раздел 4.2).
 * ==================================================================== */

void screen_clear(Screen *s, int attr) {
    memset(s->ch, ' ', sizeof s->ch);
    memset(s->attr, attr & 0xFF, sizeof s->attr);
}

void screen_text(Screen *s, int x, int y, const char *str, int attr) {
    if (y < 0 || y >= SCREEN_H) return;
    for (; *str; str++, x++) {
        if (x < 0) continue;
        if (x >= SCREEN_W) break;
        s->ch[y][x] = (unsigned char)*str;
        s->attr[y][x] = (unsigned char)attr;
    }
}

void screen_fill(Screen *s, int x, int y, int w, int h, int ch, int attr) {
    int i, j;
    for (j = y; j < y + h; j++) {
        if (j < 0 || j >= SCREEN_H) continue;
        for (i = x; i < x + w; i++) {
            if (i < 0 || i >= SCREEN_W) continue;
            s->ch[j][i] = (unsigned char)ch;
            s->attr[j][i] = (unsigned char)attr;
        }
    }
}

/* UTF-8 -> CP866. В UTF-8 русская буква занимает 2 байта:
 * 110xxxxx 10xxxxxx; из них собирается номер символа в Юникоде. */
void utf8_to_cp866(const char *in, char *out, int max) {
    const unsigned char *p = (const unsigned char *)in;
    int n = 0;
    while (*p && n < max - 1) {
        unsigned code, c;
        if (*p < 0x80) {                        /* ASCII — 1 байт */
            code = *p++;
        } else if ((*p & 0xE0) == 0xC0 && (p[1] & 0xC0) == 0x80) { /* 2 байта */
            code = ((unsigned)(p[0] & 0x1F) << 6) | (p[1] & 0x3F);
            p += 2;
        } else {                                /* 3–4 байта или ошибка: пропустить */
            p++;
            while ((*p & 0xC0) == 0x80) p++;
            code = '?';
        }
        if (code < 0x80) c = code;
        else if (code >= 0x0410 && code <= 0x043F) c = 0x80 + (code - 0x0410); /* А–п */
        else if (code >= 0x0440 && code <= 0x044F) c = 0xE0 + (code - 0x0440); /* р–я */
        else if (code == 0x0401) c = 0xF0;      /* Ё */
        else if (code == 0x0451) c = 0xF1;      /* ё */
        else c = '?';
        out[n++] = (char)c;
    }
    out[n] = '\0';
}

unsigned cp866_to_unicode(unsigned char c) {
    if (c < 0x80) return c;                              /* ASCII как есть */
    if (c <= 0xAF) return 0x0410 + (unsigned)(c - 0x80); /* А–Я, а–п */
    if (c >= 0xE0 && c <= 0xEF) return 0x0440 + (unsigned)(c - 0xE0); /* р–я */
    if (c == 0xF0) return 0x0401;                        /* Ё */
    if (c == 0xF1) return 0x0451;                        /* ё */
    return '?';                                          /* псевдографика не нужна */
}

/* FNV-1a: одинаковый результат на любой платформе, т.к. считаем в 32 битах. */
unsigned long screen_hash(const Screen *s) {
    unsigned long h = 2166136261UL;
    int x, y;
    for (y = 0; y < SCREEN_H; y++)
        for (x = 0; x < SCREEN_W; x++) {
            h = ((h ^ s->ch[y][x]) * 16777619UL) & 0xFFFFFFFFUL;
            h = ((h ^ s->attr[y][x]) * 16777619UL) & 0xFFFFFFFFUL;
        }
    return h;
}

/* ======================================================================
 * 3. ЯДРО: СВЯЗЬ LUA С ЭКРАНОМ И КЛАВИШАМИ
 *
 * Lua-скрипт игры должен определить три функции:
 *   init()        — вызывается один раз при старте;
 *   update(key)   — каждый такт (key: "up", "down", "left", "right",
 *                   "enter", "plus", "minus", "yes", "no" или nil,
 *                   если ничего не нажато);
 *   draw()        — каждый такт после update(), рисует кадр.
 *
 * Скрипту доступны функции рисования:
 *   cls([bg])                        — очистить экран;
 *   text(x, y, str [, fg [, bg]])    — вывести строку;
 *   fill(x, y, w, h [, fg [, bg [, ch]]]) — закрасить прямоугольник.
 * и функция quit() — попросить ядро завершить программу.
 * В этом разделе нет ни одной строчки, зависящей от ОС.
 * ==================================================================== */

struct Engine {
    lua_State *L;
    Screen screen;
    int queue[KEY_QUEUE_SIZE]; /* кольцевая очередь клавиш */
    int qhead, qlen;
    int quit;                  /* скрипт вызвал quit() */
    char error[512];
};

/* ---------- Функции, доступные из Lua ---------- */

static Engine *self(lua_State *L) {
    return (Engine *)lua_touserdata(L, lua_upvalueindex(1));
}

static int make_attr(lua_State *L, int fg_idx, int bg_idx) {
    int fg = (int)luaL_optinteger(L, fg_idx, C_LGRAY) & 15;
    int bg = (int)luaL_optinteger(L, bg_idx, C_BLACK) & 15;
    return bg * 16 + fg;
}

static int l_cls(lua_State *L) {
    int bg = (int)luaL_optinteger(L, 1, C_BLACK) & 15;
    screen_clear(&self(L)->screen, bg * 16 + C_LGRAY);
    return 0;
}

static int l_text(lua_State *L) {
    int x = (int)luaL_checkinteger(L, 1);
    int y = (int)luaL_checkinteger(L, 2);
    const char *str = luaL_checkstring(L, 3);
    char buf[SCREEN_W * 2 + 1];          /* длиннее строки экрана не бывает */
    utf8_to_cp866(str, buf, sizeof buf); /* скрипт пишет в UTF-8 */
    screen_text(&self(L)->screen, x, y, buf, make_attr(L, 4, 5));
    return 0;
}

static int l_fill(lua_State *L) {
    int x = (int)luaL_checkinteger(L, 1);
    int y = (int)luaL_checkinteger(L, 2);
    int w = (int)luaL_checkinteger(L, 3);
    int h = (int)luaL_checkinteger(L, 4);
    int attr = make_attr(L, 5, 6);
    const char *ch = luaL_optstring(L, 7, " ");
    screen_fill(&self(L)->screen, x, y, w, h, ch[0] ? ch[0] : ' ', attr);
    return 0;
}

static int l_quit(lua_State *L) {
    self(L)->quit = 1;
    return 0;
}

/* ---------- Вызов функций Lua ---------- */

/* Добавляет к ошибке стек вызовов Lua — так проще найти ошибку в скрипте. */
static int traceback(lua_State *L) {
    luaL_traceback(L, L, lua_tostring(L, 1), 1);
    return 1;
}

/* Вызвать функцию на вершине стека с nargs аргументами, перехватив ошибку. */
static int call(Engine *e, int nargs) {
    lua_State *L = e->L;
    int base = lua_gettop(L) - nargs;
    int rc;
    lua_pushcfunction(L, traceback);
    lua_insert(L, base);
    rc = lua_pcall(L, nargs, 0, base);
    lua_remove(L, base);
    if (rc != LUA_OK) {
        snprintf(e->error, sizeof e->error, "%s", lua_tostring(L, -1));
        lua_pop(L, 1);
        return 0;
    }
    return 1;
}

/* Вызвать глобальную функцию name без аргументов или с одним строковым. */
static int call_global(Engine *e, const char *name, const char *arg) {
    if (lua_getglobal(e->L, name) != LUA_TFUNCTION) {
        lua_pop(e->L, 1);
        snprintf(e->error, sizeof e->error, "в скрипте нет функции %s()", name);
        return 0;
    }
    if (arg) lua_pushstring(e->L, arg); else lua_pushnil(e->L);
    return call(e, 1);
}

static void open_libs(lua_State *L) {
    /* Только безопасные библиотеки: без io, os, package, debug. */
    static const luaL_Reg libs[] = {
        {LUA_GNAME, luaopen_base},       {LUA_COLIBNAME, luaopen_coroutine},
        {LUA_MATHLIBNAME, luaopen_math}, {LUA_STRLIBNAME, luaopen_string},
        {LUA_TABLIBNAME, luaopen_table}, {LUA_UTF8LIBNAME, luaopen_utf8},
        {NULL, NULL}};
    const luaL_Reg *lib;
    for (lib = libs; lib->func; lib++) {
        luaL_requiref(L, lib->name, lib->func, 1);
        lua_pop(L, 1);
    }
}

static void register_api(Engine *e) {
    static const luaL_Reg api[] = {
        {"cls", l_cls}, {"text", l_text}, {"fill", l_fill}, {"quit", l_quit},
        {NULL, NULL}};
    lua_pushglobaltable(e->L);
    lua_pushlightuserdata(e->L, e);
    luaL_setfuncs(e->L, api, 1); /* каждая функция получает Engine* как upvalue */
    lua_pop(e->L, 1);
}

/* ---------- Функции ядра ---------- */

Engine *engine_new(const char *code, size_t len, const char *name,
                   unsigned long seed, char *err, size_t errsize) {
    Engine *e = (Engine *)calloc(1, sizeof *e);
    if (!e) return NULL;
    e->L = luaL_newstate();
    if (!e->L) { free(e); return NULL; }
    open_libs(e->L);
    register_api(e);
    screen_clear(&e->screen, C_LGRAY);

    /* math.randomseed(seed) — одинаковый seed даёт одинаковую игру везде. */
    lua_getglobal(e->L, "math");
    lua_getfield(e->L, -1, "randomseed");
    lua_pushinteger(e->L, (lua_Integer)seed);
    lua_call(e->L, 1, 0);
    lua_pop(e->L, 1);

    if (!engine_run(e, code, len, name) || !call_global(e, "init", NULL)) {
        if (err) snprintf(err, errsize, "%s", e->error);
        engine_free(e);
        return NULL;
    }
    return e;
}

void engine_free(Engine *e) {
    if (!e) return;
    lua_close(e->L);
    free(e);
}

void engine_push_key(Engine *e, int key) {
    if (key == KEY_NONE || e->qlen == KEY_QUEUE_SIZE) return;
    e->queue[(e->qhead + e->qlen) % KEY_QUEUE_SIZE] = key;
    e->qlen++;
}

static int pop_key(Engine *e) {
    int key;
    if (e->qlen == 0) return KEY_NONE;
    key = e->queue[e->qhead];
    e->qhead = (e->qhead + 1) % KEY_QUEUE_SIZE;
    e->qlen--;
    return key;
}

int engine_tick(Engine *e) {
    static const char *names[] = {NULL, "up", "down", "left", "right", "enter",
                                  "plus", "minus", "yes", "no", NULL};
    int key = pop_key(e);
    return call_global(e, "update", names[key]) && call_global(e, "draw", NULL);
}

const Screen *engine_screen(const Engine *e) { return &e->screen; }

int engine_quit_requested(const Engine *e) { return e->quit; }

const char *engine_error(const Engine *e) { return e->error; }

int engine_run(Engine *e, const char *code, size_t len, const char *name) {
    if (luaL_loadbufferx(e->L, code, len, name, "t") != LUA_OK) {
        snprintf(e->error, sizeof e->error, "%s", lua_tostring(e->L, -1));
        lua_pop(e->L, 1);
        return 0;
    }
    return call(e, 0);
}

long engine_eval_int(Engine *e, const char *expr) {
    lua_State *L = e->L;
    long result = EVAL_ERROR;
    lua_pushstring(L, "return ");
    lua_pushstring(L, expr);
    lua_concat(L, 2);
    if (luaL_loadstring(L, lua_tostring(L, -1)) == LUA_OK &&
        lua_pcall(L, 0, 1, 0) == LUA_OK) {
        if (lua_isboolean(L, -1) || lua_isnil(L, -1))
            result = lua_toboolean(L, -1);
        else if (lua_isinteger(L, -1))
            result = (long)lua_tointeger(L, -1);
    } else {
        snprintf(e->error, sizeof e->error, "%s", lua_tostring(L, -1));
    }
    lua_pop(L, 2);
    return result;
}

/* Разделы 4 и 5 — только для настоящей игры, тестам они не нужны. */
#ifndef SNAKE_TESTS

/* ======================================================================
 * 4. ПЛАТФОРМЫ
 *
 * Каждая платформа реализует одни и те же функции:
 *   plat_init()     — подготовить экран и клавиатуру (0 — успех);
 *   plat_quit()     — вернуть экран в исходное состояние;
 *   plat_key()      — нажатая клавиша или KEY_NONE (без ожидания);
 *   plat_ticks()    — время в миллисекундах;
 *   plat_sleep(ms)  — пауза (кроме браузера: там цикл крутит сам браузер);
 *   plat_present(s) — вывести экранный буфер 80x25 на настоящий экран.
 * Компилятор сам определяет платформу (_WIN32, __DJGPP__, __EMSCRIPTEN__)
 * и берёт только нужный вариант.
 * ==================================================================== */

#if defined(_WIN32)
/* ---------------------------------------------------------------------
 * 4.1 WINDOWS — консоль WinAPI
 *
 * Вывод: WriteConsoleOutputW записывает весь кадр 80x25 разом.
 * Цветовые атрибуты консоли Windows устроены так же, как в CGA/DOS
 * (биты: синий=1, зелёный=2, красный=4, яркость=8, фон — старшие 4 бита),
 * поэтому атрибуты из экранного буфера передаются без преобразования.
 * Ввод: ReadConsoleInput, клавиши по виртуальным кодам (VK_UP и т.д.).
 * ------------------------------------------------------------------- */
#include <windows.h>

static HANDLE con_out, con_in;
static DWORD saved_mode;
static CONSOLE_CURSOR_INFO saved_cursor;

static int plat_init(void) {
    CONSOLE_CURSOR_INFO cursor;
    COORD size = {SCREEN_W, SCREEN_H};
    con_out = GetStdHandle(STD_OUTPUT_HANDLE);
    con_in = GetStdHandle(STD_INPUT_HANDLE);
    if (con_out == INVALID_HANDLE_VALUE || con_in == INVALID_HANDLE_VALUE) return -1;
    GetConsoleMode(con_in, &saved_mode);
    SetConsoleMode(con_in, ENABLE_EXTENDED_FLAGS); /* без эха и строкового ввода */
    GetConsoleCursorInfo(con_out, &saved_cursor);
    cursor = saved_cursor;
    cursor.bVisible = FALSE;
    SetConsoleCursorInfo(con_out, &cursor);
    SetConsoleScreenBufferSize(con_out, size); /* может не получиться — не страшно */
    SetConsoleTitleA("Snake");
    return 0;
}

static void plat_quit(void) {
    COORD home = {0, 0};
    DWORD n;
    FillConsoleOutputAttribute(con_out, 7, SCREEN_W * SCREEN_H, home, &n);
    FillConsoleOutputCharacterA(con_out, ' ', SCREEN_W * SCREEN_H, home, &n);
    SetConsoleCursorPosition(con_out, home);
    SetConsoleCursorInfo(con_out, &saved_cursor);
    SetConsoleMode(con_in, saved_mode);
}

static int plat_key(void) {
    INPUT_RECORD rec;
    DWORD count = 0;
    while (GetNumberOfConsoleInputEvents(con_in, &count) && count > 0) {
        ReadConsoleInputA(con_in, &rec, 1, &count);
        if (rec.EventType != KEY_EVENT || !rec.Event.KeyEvent.bKeyDown) continue;
        switch (rec.Event.KeyEvent.wVirtualKeyCode) {
        case VK_UP: case 'W': return KEY_UP;
        case VK_DOWN: case 'S': return KEY_DOWN;
        case VK_LEFT: case 'A': return KEY_LEFT;
        case VK_RIGHT: case 'D': return KEY_RIGHT;
        case VK_RETURN: case VK_SPACE: return KEY_ENTER;
        case VK_OEM_PLUS: case VK_ADD: return KEY_PLUS;
        case VK_OEM_MINUS: case VK_SUBTRACT: return KEY_MINUS;
        case 'J': return KEY_YES;
        case 'N': return KEY_NO;
        case VK_ESCAPE: case 'Q': return KEY_QUIT;
        }
    }
    return KEY_NONE;
}

static unsigned long plat_ticks(void) { return (unsigned long)GetTickCount(); }

static void plat_sleep(int ms) { Sleep((DWORD)ms); }

static void plat_present(const Screen *s) {
    static CHAR_INFO buf[SCREEN_H * SCREEN_W];
    COORD size = {SCREEN_W, SCREEN_H}, origin = {0, 0};
    SMALL_RECT rect = {0, 0, SCREEN_W - 1, SCREEN_H - 1};
    int x, y;
    for (y = 0; y < SCREEN_H; y++)
        for (x = 0; x < SCREEN_W; x++) {
            buf[y * SCREEN_W + x].Char.UnicodeChar = (WCHAR)cp866_to_unicode(s->ch[y][x]);
            buf[y * SCREEN_W + x].Attributes = s->attr[y][x];
        }
    WriteConsoleOutputW(con_out, buf, size, origin, &rect); /* W — Юникод, русские буквы */
}

#elif defined(__DJGPP__)
/* ---------------------------------------------------------------------
 * 4.2 MS-DOS — DJGPP, 32-битный защищённый режим, процессор i386
 *
 * Вывод: текстовый режим 80x25. Видеопамять устроена ровно как наш
 * экранный буфер: на каждую клетку 2 байта — символ и атрибут цвета.
 * ScreenUpdate() копирует готовый кадр в видеопамять (адрес B800:0000).
 * Ввод: kbhit()/getkey() через BIOS; стрелки приходят как расширенные коды.
 * Время: uclock() — таймер с точностью около микросекунды.
 * ------------------------------------------------------------------- */
#include <conio.h>
#include <dos.h>
#include <dpmi.h>
#include <go32.h>
#include <keys.h>
#include <pc.h>
#include <sys/movedata.h>
#include <time.h>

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

static int plat_init(void) {
    textmode(C80);              /* цветной текстовый режим 80x25 */
    /* Русский шрифт: в DOS по умолчанию шрифт только английский
     * (кодовая страница 437), а наш текст в кодировке CP866. */
    load_glyphs(0x80, 48, font_80);   /* А–Я, а–п */
    load_glyphs(0xE0, 18, font_e0);   /* р–я, Ё, ё */
    intensevideo();             /* яркие цвета фона вместо мигания */
    _setcursortype(_NOCURSOR);
    return 0;
}

static void plat_quit(void) {
    textmode(C80);              /* вернуть стандартный шрифт */
    blinkvideo();
    textattr(LIGHTGRAY);
    clrscr();
    _setcursortype(_NORMALCURSOR);
}

static int plat_key(void) {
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

static unsigned long plat_ticks(void) {
    return (unsigned long)(uclock() / (UCLOCKS_PER_SEC / 1000));
}

static void plat_sleep(int ms) { delay((unsigned)ms); }

static void plat_present(const Screen *s) {
    static unsigned short cells[SCREEN_H * SCREEN_W];
    int x, y;
    for (y = 0; y < SCREEN_H; y++)
        for (x = 0; x < SCREEN_W; x++)
            cells[y * SCREEN_W + x] = (unsigned short)(s->ch[y][x] | (s->attr[y][x] << 8));
    ScreenUpdate(cells);
}

#elif defined(__EMSCRIPTEN__)
/* ---------------------------------------------------------------------
 * 4.3 БРАУЗЕР — Emscripten, WebAssembly (wasm32)
 *
 * C-код компилируется в WebAssembly. Небольшие вставки на JavaScript
 * (EM_JS) рисуют кадр на <canvas> и собирают нажатия: клавиатура,
 * экранные кнопки и свайпы на сенсорном экране.
 * Главный цикл крутит сам браузер (раздел 5, emscripten_set_main_loop).
 * ------------------------------------------------------------------- */
#include <emscripten.h>

/* Подготовка canvas и обработчиков ввода. Клавиши складываются в очередь. */
EM_JS(void, js_init, (int w, int h), {
    var canvas = document.getElementById('screen');
    var ctx = canvas.getContext('2d');
    var CW = 12, CH = 24;
    canvas.width = w * CW;
    canvas.height = h * CH;
    ctx.font = '20px "Courier New", monospace';
    ctx.textBaseline = 'middle';
    ctx.textAlign = 'center';
    Module.snake = { ctx: ctx, cw: CW, ch: CH, keys: [] };

    // Коды KEY_* из раздела 1: 1 вверх, 2 вниз, 3 влево, 4 вправо, 5 Enter,
    // 6 «+», 7 «-», 8 J (да), 9 N (нет)
    var push = function(k) { Module.snake.keys.push(k); };
    window.snakeKey = push; // для экранных кнопок в index.html
    var map = { ArrowUp: 1, KeyW: 1, ArrowDown: 2, KeyS: 2, ArrowLeft: 3, KeyA: 3,
                ArrowRight: 4, KeyD: 4, Enter: 5, Space: 5,
                Equal: 6, NumpadAdd: 6, Minus: 7, NumpadSubtract: 7, KeyJ: 8, KeyN: 9 };
    window.addEventListener('keydown', function(e) {
        if (map[e.code]) { push(map[e.code]); e.preventDefault(); }
    });

    // Свайп по экрану — поворот, касание без движения — Enter
    var sx = 0, sy = 0;
    canvas.addEventListener('touchstart', function(e) {
        sx = e.touches[0].clientX; sy = e.touches[0].clientY; e.preventDefault();
    }, { passive: false });
    canvas.addEventListener('touchend', function(e) {
        var dx = e.changedTouches[0].clientX - sx, dy = e.changedTouches[0].clientY - sy;
        if (Math.abs(dx) < 20 && Math.abs(dy) < 20) push(5);
        else if (Math.abs(dx) > Math.abs(dy)) push(dx > 0 ? 4 : 3);
        else push(dy > 0 ? 2 : 1);
        e.preventDefault();
    }, { passive: false });
});

EM_JS(int, js_key, (void), {
    var k = Module.snake.keys;
    return k.length ? k.shift() : 0;
});

/* Нарисовать кадр: chars и attrs — массивы w*h байт в памяти WebAssembly. */
EM_JS(void, js_present, (const unsigned char *chars, const unsigned char *attrs, int w, int h), {
    var pal = ['#000000', '#0000aa', '#00aa00', '#00aaaa', '#aa0000', '#aa00aa', '#aa5500', '#aaaaaa',
               '#555555', '#5555ff', '#55ff55', '#55ffff', '#ff5555', '#ff55ff', '#ffff55', '#ffffff'];
    var s = Module.snake, ctx = s.ctx;
    for (var y = 0; y < h; y++) {
        for (var x = 0; x < w; x++) {
            var i = y * w + x, a = HEAPU8[attrs + i], c = HEAPU8[chars + i];
            ctx.fillStyle = pal[a >> 4];
            ctx.fillRect(x * s.cw, y * s.ch, s.cw, s.ch);
            if (c !== 32) {
                ctx.fillStyle = pal[a & 15];
                // CP866 -> Юникод: А–п 0x80–0xAF, р–я 0xE0–0xEF, Ё 0xF0, ё 0xF1
                var u = c < 0x80 ? c : c <= 0xAF ? 0x410 + c - 0x80 :
                        (c >= 0xE0 && c <= 0xEF) ? 0x440 + c - 0xE0 :
                        c === 0xF0 ? 0x401 : c === 0xF1 ? 0x451 : 63;
                ctx.fillText(String.fromCharCode(u), x * s.cw + s.cw / 2, y * s.ch + s.ch / 2 + 1);
            }
        }
    }
});

static int plat_init(void) {
    js_init(SCREEN_W, SCREEN_H);
    return 0;
}

static void plat_quit(void) {}

static int plat_key(void) { return js_key(); }

static unsigned long plat_ticks(void) { return (unsigned long)emscripten_get_now(); }

/* plat_sleep() в браузере не нужен: кадры вызывает сам браузер. */

static void plat_present(const Screen *s) {
    js_present(&s->ch[0][0], &s->attr[0][0], SCREEN_W, SCREEN_H);
}

#else
/* ---------------------------------------------------------------------
 * 4.4 LINUX / UNIX — терминал
 *
 * Ввод: терминал переводится в «сырой» режим (termios), клавиши
 * читаются без ожидания Enter. Стрелки приходят как ESC [ A..D.
 * Вывод: управляющие последовательности ANSI (цвет, позиция курсора),
 * текст в UTF-8.
 * ------------------------------------------------------------------- */
#include <termios.h>
#include <time.h>
#include <unistd.h>

static struct termios saved; /* настройки терминала до запуска игры */

/* Номера цветов CGA -> ANSI (в CGA синий=1, красный=4, в ANSI наоборот). */
static const int ansi[8] = {0, 4, 2, 6, 1, 5, 3, 7};

static int plat_init(void) {
    struct termios raw;
    if (tcgetattr(STDIN_FILENO, &saved) != 0) return -1;
    raw = saved;
    raw.c_lflag &= ~(ICANON | ECHO); /* без буферизации строк и эха */
    raw.c_cc[VMIN] = 0;              /* read() не ждёт нажатия */
    raw.c_cc[VTIME] = 0;
    tcsetattr(STDIN_FILENO, TCSANOW, &raw);
    /* альтернативный экран, скрыть курсор, очистить */
    fputs("\033[?1049h\033[?25l\033[2J", stdout);
    fflush(stdout);
    return 0;
}

static void plat_quit(void) {
    fputs("\033[0m\033[?25h\033[?1049l", stdout);
    fflush(stdout);
    tcsetattr(STDIN_FILENO, TCSANOW, &saved);
}

static int plat_key(void) {
    unsigned char buf[8];
    ssize_t n = read(STDIN_FILENO, buf, sizeof buf);
    if (n <= 0) return KEY_NONE;
    if (buf[0] == 27) {          /* ESC: либо стрелка, либо выход */
        if (n >= 3 && buf[1] == '[') {
            switch (buf[2]) {
            case 'A': return KEY_UP;
            case 'B': return KEY_DOWN;
            case 'C': return KEY_RIGHT;
            case 'D': return KEY_LEFT;
            }
            return KEY_NONE;
        }
        return KEY_QUIT;
    }
    switch (buf[0]) {
    case 'w': case 'W': return KEY_UP;
    case 's': case 'S': return KEY_DOWN;
    case 'a': case 'A': return KEY_LEFT;
    case 'd': case 'D': return KEY_RIGHT;
    case '\n': case '\r': case ' ': return KEY_ENTER;
    case '+': case '=': return KEY_PLUS;
    case '-': case '_': return KEY_MINUS;
    case 'j': case 'J': return KEY_YES;
    case 'n': case 'N': return KEY_NO;
    case 'q': case 'Q': return KEY_QUIT;
    }
    return KEY_NONE;
}

static unsigned long plat_ticks(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (unsigned long)ts.tv_sec * 1000UL + (unsigned long)(ts.tv_nsec / 1000000L);
}

static void plat_sleep(int ms) {
    struct timespec ts;
    ts.tv_sec = ms / 1000;
    ts.tv_nsec = (long)(ms % 1000) * 1000000L;
    nanosleep(&ts, NULL);
}

/* Записать символ Юникода в UTF-8 (терминалы Linux работают в UTF-8):
 * ASCII — 1 байт, русские буквы — 2 байта. */
static char *put_utf8(char *p, unsigned code) {
    if (code < 0x80) {
        *p++ = (char)code;
    } else {
        *p++ = (char)(0xC0 | (code >> 6));
        *p++ = (char)(0x80 | (code & 0x3F));
    }
    return p;
}

static void plat_present(const Screen *s) {
    /* Собираем весь кадр в одну строку и выводим одним fwrite — без мерцания. */
    static char out[SCREEN_W * SCREEN_H * 24];
    char *p = out;
    int x, y, last = -1;
    p += sprintf(p, "\033[H");
    for (y = 0; y < SCREEN_H; y++) {
        for (x = 0; x < SCREEN_W; x++) {
            int a = s->attr[y][x];
            if (a != last) {
                int fg = a & 15, bg = (a >> 4) & 15;
                p += sprintf(p, "\033[0;%d;%dm",
                             (fg & 8 ? 90 : 30) + ansi[fg & 7],
                             (bg & 8 ? 100 : 40) + ansi[bg & 7]);
                last = a;
            }
            p = put_utf8(p, cp866_to_unicode(s->ch[y][x]));
        }
        if (y < SCREEN_H - 1) p += sprintf(p, "\033[0m\r\n"), last = -1;
    }
    fwrite(out, 1, (size_t)(p - out), stdout);
    fflush(stdout);
}

#endif /* конец раздела 4 */

/* ======================================================================
 * 5. ГЛАВНЫЙ ЦИКЛ — один и тот же для всех платформ
 *
 * Каждую итерацию: читаем клавиши -> раз в TICK_MS мс делаем такт
 * игровой логики -> выводим экран. В браузере цикл крутит сам браузер
 * (emscripten_set_main_loop), на остальных платформах — обычный while.
 * ==================================================================== */

#include "game_lua.h" /* скрипт snake.lua, встроенный в программу при сборке */

static Engine *game;
static unsigned long next_tick;
static int running = 1;

static void fail(const char *msg) {
    plat_quit();
    fprintf(stderr, "Ошибка: %s\n", msg);
    exit(1);
}

/* Одна итерация цикла. */
static void frame(void) {
    int key;
    if (!running) return;
    while ((key = plat_key()) != KEY_NONE) {
        if (key == KEY_QUIT) running = 0;
        else engine_push_key(game, key);
    }
    /* Если программа «уснула» (свернули окно, вкладка в фоне) —
     * не пытаемся догнать пропущенные такты, а продолжаем с текущего. */
    if (plat_ticks() > next_tick + 1000) next_tick = plat_ticks();
    if (plat_ticks() >= next_tick) {
        next_tick += TICK_MS;
        if (!engine_tick(game)) fail(engine_error(game));
        plat_present(engine_screen(game));
        if (engine_quit_requested(game)) { /* игрок ответил N на «Новая игра?» */
            running = 0;
#ifdef __EMSCRIPTEN__
            emscripten_cancel_main_loop(); /* в браузере оставляем последний кадр */
#endif
        }
    }
}

int main(void) {
    char err[512];
    if (plat_init() != 0) {
        fprintf(stderr, "Не удалось инициализировать платформу\n");
        return 1;
    }
    game = engine_new(game_lua, sizeof game_lua - 1, "snake.lua", plat_ticks(),
                      err, sizeof err);
    if (!game) fail(err);
    next_tick = plat_ticks();

#ifdef __EMSCRIPTEN__
    emscripten_set_main_loop(frame, 0, 1);
#else
    while (running) {
        frame();
        plat_sleep(5);
    }
    plat_quit();
    engine_free(game);
#endif
    return 0;
}

#endif /* SNAKE_TESTS */
#endif /* SNAKE_DECLARATIONS_ONLY */
