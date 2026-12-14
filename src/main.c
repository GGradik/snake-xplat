/*
 * main.c — «Змейка» (порт Snake, R.A. Lauritzsen, 1984).
 * Весь код программы на C в одном файле, для всех платформ сразу:
 * Windows, Linux и браузер (WebAssembly).
 *
 * Игровая логика (правила, меню, отрисовка) написана на Lua и лежит
 * в game/snake.lua. При сборке она встраивается в программу
 * (build/game_lua.h), а этот файл запускает её во встроенной
 * виртуальной машине Lua.
 *
 * Окно, графика, клавиатура и время — через библиотеку SDL3. Код вывода
 * и ввода один и тот же для всех платформ: различия между Windows, Linux
 * и браузером SDL прячет внутри себя.
 *
 * Разделы файла:
 *   1. Общие объявления: экран 80x25, цвета, клавиши, функции ядра.
 *   2. Экранный буфер и русская кодировка (UTF-8 -> CP866).
 *   3. Ядро: связь виртуальной машины Lua с экраном и клавишами.
 *   4. Вывод и ввод через SDL3: окно, шрифт 8x16, клавиши, касания.
 *   5. Главный цикл: функции SDL_AppInit / SDL_AppEvent / SDL_AppIterate.
 *
 * Тесты (tests/) используют разделы 1–3: они собираются с -DSNAKE_TESTS,
 * и тогда разделы 4–5 (SDL и главный цикл) не компилируются.
 */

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
 * Lua-скрипт пишет тексты в UTF-8, а ядро переводит их в CP866.
 * Обратно переводить не нужно: при выводе (раздел 4) картинка буквы
 * берётся из шрифта прямо по её коду CP866, как в видеоадаптере DOS.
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
 * 4. ВЫВОД И ВВОД ЧЕРЕЗ SDL3 — один код для Windows, Linux и браузера
 *
 * SDL (Simple DirectMedia Layer) — библиотека, которая на любой системе
 * одинаково открывает окно, рисует в нём и сообщает о нажатиях клавиш.
 * Внутри у SDL для каждой системы свой код (WinAPI в Windows, X11 или
 * Wayland в Linux, <canvas> в браузере), а наш код один.
 *
 * Экранный буфер 80x25 рисуется так, как это делал видеоадаптер в
 * текстовом режиме: каждая клетка — картинка символа 8x16 точек из
 * шрифта (src/font_cp866.h), точки символа — цветом символа, остальные —
 * цветом фона. Получается картинка 640x400 точек, SDL растягивает её
 * на всё окно.
 * ==================================================================== */
#define SDL_MAIN_USE_CALLBACKS 1 /* main() даёт SDL, а мы — 4 функции SDL_App* */
#include <SDL3/SDL.h>
#include <SDL3/SDL_main.h>
#include <time.h>

#include "font_cp866.h" /* картинки 256 символов CP866, 8x16 (tools/make_font.py) */

#define CELL_W 8
#define CELL_H 16
#define PIX_W (SCREEN_W * CELL_W) /* 640 точек */
#define PIX_H (SCREEN_H * CELL_H) /* 400 точек */

/* 16 цветов CGA в формате 0xAARRGGBB (A — непрозрачность). */
static const Uint32 palette[16] = {
    0xFF000000, 0xFF0000AA, 0xFF00AA00, 0xFF00AAAA, 0xFFAA0000, 0xFFAA00AA, 0xFFAA5500, 0xFFAAAAAA,
    0xFF555555, 0xFF5555FF, 0xFF55FF55, 0xFF55FFFF, 0xFFFF5555, 0xFFFF55FF, 0xFFFFFF55, 0xFFFFFFFF};

static SDL_Window *window;
static SDL_Renderer *renderer;
static SDL_Texture *texture;          /* картинка 640x400 в видеопамяти */
static Uint32 pixels[PIX_H][PIX_W];   /* та же картинка в обычной памяти */

/* Открыть окно. Если экран большой — окно в 2 раза больше картинки. */
static int video_init(void) {
    const SDL_DisplayMode *mode;
    int scale = 2;
    if (!SDL_Init(SDL_INIT_VIDEO)) return 0;
    mode = SDL_GetDesktopDisplayMode(SDL_GetPrimaryDisplay());
    if (mode && (mode->w < PIX_W * 2 || mode->h < PIX_H * 2 + 100)) scale = 1;
    if (!SDL_CreateWindowAndRenderer("Змейка", PIX_W * scale, PIX_H * scale,
                                     SDL_WINDOW_RESIZABLE, &window, &renderer))
        return 0;
    /* Рисуем всегда в 640x400, SDL сам масштабирует под размер окна
     * с сохранением пропорций (по краям — чёрные полосы). */
    SDL_SetRenderLogicalPresentation(renderer, PIX_W, PIX_H, SDL_LOGICAL_PRESENTATION_LETTERBOX);
    texture = SDL_CreateTexture(renderer, SDL_PIXELFORMAT_ARGB8888,
                                SDL_TEXTUREACCESS_STREAMING, PIX_W, PIX_H);
    if (!texture) return 0;
    SDL_SetTextureScaleMode(texture, SDL_SCALEMODE_NEAREST); /* чёткие точки, без размытия */
    return 1;
}

/* Нарисовать экранный буфер в окне. */
static void video_present(const Screen *s) {
    int x, y, row, bit;
    for (y = 0; y < SCREEN_H; y++)
        for (x = 0; x < SCREEN_W; x++) {
            const unsigned char *glyph = font_cp866[s->ch[y][x]];
            Uint32 fg = palette[s->attr[y][x] & 15];
            Uint32 bg = palette[s->attr[y][x] >> 4];
            for (row = 0; row < CELL_H; row++) {
                Uint32 *p = &pixels[y * CELL_H + row][x * CELL_W];
                /* байт glyph[row] — одна строка символа, бит 7 — левая точка */
                for (bit = 0; bit < CELL_W; bit++)
                    p[bit] = (glyph[row] & (0x80 >> bit)) ? fg : bg;
            }
        }
    SDL_UpdateTexture(texture, NULL, pixels, sizeof pixels[0]);
    SDL_SetRenderDrawColor(renderer, 0, 0, 0, 255);
    SDL_RenderClear(renderer);
    SDL_RenderTexture(renderer, texture, NULL, NULL);
    SDL_RenderPresent(renderer);
}

/* Клавиша -> логическая клавиша. Берём scancode — физическое место
 * клавиши, поэтому J, N, WASD работают и при русской раскладке. */
static int map_key(SDL_Scancode sc) {
    switch (sc) {
    case SDL_SCANCODE_UP: case SDL_SCANCODE_W: return KEY_UP;
    case SDL_SCANCODE_DOWN: case SDL_SCANCODE_S: return KEY_DOWN;
    case SDL_SCANCODE_LEFT: case SDL_SCANCODE_A: return KEY_LEFT;
    case SDL_SCANCODE_RIGHT: case SDL_SCANCODE_D: return KEY_RIGHT;
    case SDL_SCANCODE_RETURN: case SDL_SCANCODE_KP_ENTER: case SDL_SCANCODE_SPACE: return KEY_ENTER;
    case SDL_SCANCODE_EQUALS: case SDL_SCANCODE_KP_PLUS: return KEY_PLUS;
    case SDL_SCANCODE_MINUS: case SDL_SCANCODE_KP_MINUS: return KEY_MINUS;
    case SDL_SCANCODE_J: return KEY_YES;
    case SDL_SCANCODE_N: return KEY_NO;
    case SDL_SCANCODE_ESCAPE: case SDL_SCANCODE_Q: return KEY_QUIT;
    default: return KEY_NONE;
    }
}

/* Касание экрана (телефон, сенсорный экран): свайп — поворот,
 * короткое касание — Enter. Координаты SDL даёт от 0 до 1. */
static float touch_x, touch_y;

static int swipe_key(float x, float y) {
    float dx = x - touch_x, dy = y - touch_y;
    if (SDL_fabsf(dx) < 0.03f && SDL_fabsf(dy) < 0.03f) return KEY_ENTER;
    if (SDL_fabsf(dx) > SDL_fabsf(dy)) return dx > 0 ? KEY_RIGHT : KEY_LEFT;
    return dy > 0 ? KEY_DOWN : KEY_UP;
}

/* ======================================================================
 * 5. ГЛАВНЫЙ ЦИКЛ — через «функции обратного вызова» SDL
 *
 * Функцию main() и сам цикл пишет SDL, а нам он вызывает:
 *   SDL_AppInit    — один раз при запуске;
 *   SDL_AppEvent   — на каждое событие (клавиша, касание, закрытие окна);
 *   SDL_AppIterate — 60 раз в секунду: раз в TICK_MS мс такт игры, кадр;
 *   SDL_AppQuit    — при выходе.
 * Так цикл одинаково работает и в Windows/Linux, и в браузере, где
 * бесконечный while нельзя (страница бы «зависла»).
 * ==================================================================== */

#include "game_lua.h" /* скрипт snake.lua, встроенный в программу при сборке */

static Engine *game;
static Uint64 next_tick;    /* когда делать следующий такт (мс) */
static Uint64 quit_at;      /* когда закрыть программу после quit() */

static SDL_AppResult fail(const char *msg) {
    SDL_Log("Ошибка: %s", msg);
    SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, "Змейка: ошибка", msg, window);
    return SDL_APP_FAILURE;
}

SDL_AppResult SDL_AppInit(void **appstate, int argc, char *argv[]) {
    char err[512];
    (void)appstate; (void)argc; (void)argv;
    SDL_SetHint(SDL_HINT_MAIN_CALLBACK_RATE, "60"); /* 60 кадров в секунду */
    if (!video_init()) return fail(SDL_GetError());
    /* seed — текущее время, чтобы каждая игра была разной */
    game = engine_new(game_lua, sizeof game_lua - 1, "snake.lua",
                      (unsigned long)time(NULL), err, sizeof err);
    if (!game) return fail(err);
    next_tick = SDL_GetTicks();
    return SDL_APP_CONTINUE;
}

SDL_AppResult SDL_AppEvent(void *appstate, SDL_Event *event) {
    int key = KEY_NONE;
    (void)appstate;
    switch (event->type) {
    case SDL_EVENT_QUIT: /* закрыли окно */
        return SDL_APP_SUCCESS;
    case SDL_EVENT_KEY_DOWN:
        key = map_key(event->key.scancode);
        break;
    case SDL_EVENT_FINGER_DOWN:
        touch_x = event->tfinger.x;
        touch_y = event->tfinger.y;
        break;
    case SDL_EVENT_FINGER_UP:
        key = swipe_key(event->tfinger.x, event->tfinger.y);
        break;
    default:
        break;
    }
    if (key == KEY_QUIT) return SDL_APP_SUCCESS;
    engine_push_key(game, key);
    return SDL_APP_CONTINUE;
}

SDL_AppResult SDL_AppIterate(void *appstate) {
    Uint64 now = SDL_GetTicks();
    (void)appstate;
    /* Если программа «уснула» (свернули окно, вкладка в фоне) —
     * не пытаемся догнать пропущенные такты, а продолжаем с текущего. */
    if (now > next_tick + 1000) next_tick = now;
    if (now >= next_tick && !quit_at) {
        next_tick += TICK_MS;
        if (!engine_tick(game)) return fail(engine_error(game));
        /* игрок ответил N на «Новая игра?»: показываем «До свидания!»
         * полторы секунды и закрываемся */
        if (engine_quit_requested(game)) quit_at = now + 1500;
    }
    video_present(engine_screen(game));
    if (quit_at && now >= quit_at) return SDL_APP_SUCCESS;
    return SDL_APP_CONTINUE;
}

void SDL_AppQuit(void *appstate, SDL_AppResult result) {
    (void)appstate; (void)result;
    engine_free(game); /* окно и всё остальное SDL закрывает сам */
}

#endif /* SNAKE_TESTS */
#endif /* SNAKE_DECLARATIONS_ONLY */
