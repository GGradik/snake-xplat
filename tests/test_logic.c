/*
 * test_logic.c — модульные тесты игровой логики snake.lua
 * (правила Snake 1984 г.). Ситуации готовятся прямо из теста Lua-кодом,
 * затем вызывается step() (один шаг змеи) или update() через такты ядра.
 */
#include "test.h"

/* Новая игра в состоянии play (инструкция пропущена клавишей N),
 * змея (15,10)(14,10)(13,10) смотрит вправо, скорость 5 (шаг раз в 5 тактов). */
static Engine *playing(void) {
    Engine *e = make_game(1);
    ticks(e, KEY_NO, 1);
    lua(e, "G.food = {x = 0, y = 0, kind = 1}"); /* еду убираем в угол */
    return e;
}

/* Положить еду вида kind прямо перед головой (змея смотрит вправо). */
static void food_ahead(Engine *e, int kind) {
    char code[128];
    snprintf(code, sizeof code,
             "local h = G.snake[1]; G.food = {x = h.x + 1, y = h.y, kind = %d}", kind);
    lua(e, code);
}

static void test_intro_question(void) {
    Engine *e = make_game(1);
    CHECK(val(e, "G.state == 'intro'"));
    CHECK(engine_screen(e) != NULL);
    ticks(e, KEY_NONE, 50); /* без ответа игра не начинается */
    CHECK(val(e, "G.state == 'intro'"));
    ticks(e, KEY_NO, 1);    /* N — без инструкции, сразу игра */
    CHECK(val(e, "G.state == 'play'"));
    CHECK(val(e, "#G.snake") == 3 && val(e, "G.score") == 0);
    engine_free(e);
}

static void test_instructions(void) {
    Engine *e = make_game(1);
    ticks(e, KEY_YES, 1);   /* J — показать инструкцию */
    CHECK(val(e, "G.state == 'help'"));
    ticks(e, KEY_PLUS, 1);  /* + меняет скорость, но игру не начинает */
    CHECK(val(e, "G.state == 'help'") && val(e, "G.speed") == 6);
    ticks(e, KEY_LEFT, 1);  /* любая другая клавиша — начать */
    CHECK(val(e, "G.state == 'play'"));
    engine_free(e);
}

static void test_enter_means_yes(void) {
    Engine *e = make_game(1);
    ticks(e, KEY_ENTER, 1);
    CHECK(val(e, "G.state == 'help'"));
    engine_free(e);
}

static void test_moves_one_cell_per_step(void) {
    Engine *e = playing();
    lua(e, "step()");
    CHECK(val(e, "G.snake[1].x") == 16 && val(e, "G.snake[1].y") == 10);
    CHECK(val(e, "#G.snake") == 3);      /* длина не изменилась */
    CHECK(val(e, "G.snake[3].x") == 14); /* хвост подтянулся */
    engine_free(e);
}

static void test_step_timing(void) {
    Engine *e = playing();
    ticks(e, KEY_NONE, 4); /* скорость 5: шаг раз в 5 тактов */
    CHECK(val(e, "G.snake[1].x") == 15);
    ticks(e, KEY_NONE, 1);
    CHECK(val(e, "G.snake[1].x") == 16);
    engine_free(e);
}

static void test_speed_keys(void) {
    Engine *e = playing();
    int i;
    ticks(e, KEY_PLUS, 1);
    ticks(e, KEY_PLUS, 1);
    CHECK(val(e, "G.speed") == 7 && val(e, "G.delay") == 3);
    for (i = 0; i < 20; i++) ticks(e, KEY_PLUS, 1);
    CHECK(val(e, "G.speed") == 9 && val(e, "G.delay") == 1);  /* больше 9 не бывает */
    for (i = 0; i < 20; i++) ticks(e, KEY_MINUS, 1);
    CHECK(val(e, "G.speed") == 1 && val(e, "G.delay") == 9);  /* меньше 1 не бывает */
    engine_free(e);
}

static void test_speed_constant(void) {
    Engine *e = playing();
    int i;
    for (i = 0; i < 10; i++) {
        food_ahead(e, 1);
        lua(e, "step()");
    }
    CHECK(val(e, "G.score") == 10);
    CHECK(val(e, "G.speed") == 5 && val(e, "G.delay") == 5); /* сама не растёт */
    engine_free(e);
}

static void test_turn(void) {
    Engine *e = playing();
    ticks(e, KEY_UP, 5);
    CHECK(val(e, "G.dir == 'up'"));
    CHECK(val(e, "G.snake[1].x") == 15 && val(e, "G.snake[1].y") == 9);
    engine_free(e);
}

static void test_no_reverse(void) {
    Engine *e = playing();
    ticks(e, KEY_LEFT, 5); /* разворот на 180° запрещён */
    CHECK(val(e, "G.dir == 'right'"));
    CHECK(val(e, "G.state == 'play'"));
    engine_free(e);
}

static void test_nine_kinds_of_food(void) {
    Engine *e = playing();
    int i;
    char expr[64];
    CHECK(val(e, "#FOODS") == 9);
    for (i = 1; i <= 9; i++) {
        snprintf(expr, sizeof expr, "FOODS[%d].grow", i);
        CHECK(val(e, expr) == i);
    }
    CHECK(val(e, "FOODS[1].name == 'тюльпан' and FOODS[9].name == 'лягушка'"));
    engine_free(e);
}

static void test_tulip_grows_by_1(void) {
    Engine *e = playing();
    food_ahead(e, 1);
    lua(e, "step()");
    CHECK(val(e, "G.score") == 1);
    CHECK(val(e, "#G.snake") == 4 && val(e, "G.grow") == 0);
    CHECK(val(e, "G.food.x ~= 16 or G.food.y ~= 10")); /* появилась новая еда */
    engine_free(e);
}

static void test_frog_grows_by_9(void) {
    Engine *e = playing();
    food_ahead(e, 9);
    lua(e, "step()");
    CHECK(val(e, "G.score") == 9);
    /* змея растёт постепенно: по клетке за шаг */
    CHECK(val(e, "#G.snake") == 4 && val(e, "G.grow") == 8);
    lua(e, "G.food = {x = 0, y = 0, kind = 1}");
    lua(e, "for i = 1, 8 do step() end");
    CHECK(val(e, "#G.snake") == 12 && val(e, "G.grow") == 0);
    engine_free(e);
}

static void test_wall_kills(void) {
    Engine *e = playing();
    lua(e, "for i = 1, 14 do step() end"); /* голова у правой стены x=29 */
    CHECK(val(e, "G.state == 'play'"));
    lua(e, "step()");
    CHECK(val(e, "G.state == 'over'")); /* жизнь одна — сразу конец */
    engine_free(e);
}

static void test_self_kills(void) {
    Engine *e = playing();
    /* змея закручена крючком: поворот влево ведёт голову в своё тело */
    lua(e, "G.snake = {{x=5,y=5},{x=5,y=6},{x=4,y=6},{x=4,y=5},{x=4,y=4}}"
           "G.score = 2; G.dir = 'up'; G.next_dir = 'left'");
    lua(e, "step()"); /* (4,5) — четвёртый сегмент тела */
    CHECK(val(e, "G.state == 'over'"));
    engine_free(e);
}

static void test_can_follow_tail(void) {
    Engine *e = playing();
    /* квадрат 2x2: голова идёт в клетку, которую в этот же шаг покидает хвост */
    lua(e, "G.snake = {{x=5,y=5},{x=5,y=6},{x=6,y=6},{x=6,y=5}}; G.score = 1;"
           "G.dir = 'up'; G.next_dir = 'right'; step()");
    CHECK(val(e, "G.state == 'play'"));
    engine_free(e);
}

static void test_growing_tail_blocks(void) {
    Engine *e = playing();
    /* то же самое, но змея ещё растёт — хвост стоит на месте, это столкновение */
    lua(e, "G.snake = {{x=5,y=5},{x=5,y=6},{x=6,y=6},{x=6,y=5}}; G.score = 2; G.grow = 1;"
           "G.dir = 'up'; G.next_dir = 'right'; step()");
    CHECK(val(e, "G.state == 'over'"));
    engine_free(e);
}

static void test_new_game_yes(void) {
    Engine *e = playing();
    lua(e, "G.score = 7; game_over()");
    CHECK(val(e, "G.best") == 7);
    ticks(e, KEY_YES, 1); /* «Новая игра?» — J */
    CHECK(val(e, "G.state == 'play'"));
    CHECK(val(e, "G.score") == 0 && val(e, "#G.snake") == 3);
    CHECK(val(e, "G.best") == 7); /* рекорд сохраняется между играми */
    CHECK(!engine_quit_requested(e));
    engine_free(e);
}

static void test_new_game_no_quits(void) {
    Engine *e = playing();
    lua(e, "game_over()");
    ticks(e, KEY_LEFT, 1); /* другие клавиши не отвечают на вопрос */
    CHECK(val(e, "G.state == 'over'") && !engine_quit_requested(e));
    ticks(e, KEY_NO, 1);   /* «Новая игра?» — N: программа завершается */
    CHECK(val(e, "G.state == 'bye'"));
    CHECK(engine_quit_requested(e));
    engine_free(e);
}

static void test_win_when_field_full(void) {
    Engine *e = playing();
    /* заполняем всё поле змеёй (зигзагом), кроме одной клетки — еды */
    lua(e, "G.snake = {}\n"
           "for y = H - 1, 0, -1 do\n"
           "  for i = 0, W - 1 do\n"
           "    local x = (y % 2 == 0) and (W - 1 - i) or i\n"
           "    if not (x == 0 and y == 0) then table.insert(G.snake, 1, {x=x,y=y}) end\n"
           "  end\n"
           "end\n"
           "G.score = #G.snake - 3; G.grow = 0\n"
           "G.food = {x = 0, y = 0, kind = 1}; G.dir = 'left'; G.next_dir = 'left'\n"
           "step()");
    CHECK(val(e, "G.state == 'win'"));
    CHECK(val(e, "G.food == nil"));
    engine_free(e);
}

static void test_food_never_on_snake(void) {
    Engine *e = playing();
    int i;
    for (i = 0; i < 300; i++) {
        lua(e, "place_food()");
        CHECK(val(e, "(function() for _, s in ipairs(G.snake) do "
                     "if s.x == G.food.x and s.y == G.food.y then return false end end "
                     "return G.food.kind >= 1 and G.food.kind <= 9 end)()"));
    }
    engine_free(e);
}

static void test_draw_shows_score(void) {
    Engine *e = playing();
    const Screen *s;
    lua(e, "G.score = 42");
    ticks(e, KEY_NONE, 1);
    s = engine_screen(e);
    /* «Очки:   42» в строке 5 боковой панели; «О» в CP866 — 0x8E */
    CHECK(s->ch[5][66] == 0x8E && s->ch[5][74] == '4' && s->ch[5][75] == '2');
    engine_free(e);
}

void suite_logic(void) {
    RUN(test_intro_question);
    RUN(test_instructions);
    RUN(test_enter_means_yes);
    RUN(test_moves_one_cell_per_step);
    RUN(test_step_timing);
    RUN(test_speed_keys);
    RUN(test_speed_constant);
    RUN(test_turn);
    RUN(test_no_reverse);
    RUN(test_nine_kinds_of_food);
    RUN(test_tulip_grows_by_1);
    RUN(test_frog_grows_by_9);
    RUN(test_wall_kills);
    RUN(test_self_kills);
    RUN(test_can_follow_tail);
    RUN(test_growing_tail_blocks);
    RUN(test_new_game_yes);
    RUN(test_new_game_no_quits);
    RUN(test_win_when_field_full);
    RUN(test_food_never_on_snake);
    RUN(test_draw_shows_score);
}
