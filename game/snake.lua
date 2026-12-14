-- snake.lua — порт игры Snake (Roar A. Lauritzsen, 1984, MS-DOS, Норвегия).
--
-- Правила оригинала (описание игры на old-games.ru, страница 4832):
--   * меню нет: при запуске игра спрашивает, показать ли инструкцию
--     (J — да, N — нет), после этого начинается игра;
--   * 9 видов еды, каждый даёт змее свой прирост длины:
--     тюльпан — 1, ..., лягушка — 9 (есть также орехи, яблоки, конфеты);
--   * скорость со временем не меняется, игрок выбирает её клавишами + и -;
--   * жизнь одна: змея погибает при первом столкновении;
--   * после гибели — вопрос «Nytt spill?» (новая игра?), ответ N
--     закрывает программу.
-- Тексты на экране переведены на русский (в оригинале — норвежский).
-- Скрипт пишет их в UTF-8, ядро переводит в кодировку экрана CP866,
-- а каждая платформа выводит русские буквы по-своему (см. src/main.c, раздел 2).
-- Клавиши ответа остались как в оригинале: J (Ja — да) и N (Nei — нет).
-- Чего нет в описании (размер поля, очки, прирост орехов, яблок и конфет,
-- остальные 4 вида еды) — восстановлено самостоятельно, см. README.
--
-- Ядро (C) вызывает: init(), update(key) 20 раз в секунду, draw().
-- key = "up"/"down"/"left"/"right"/"enter"/"plus"/"minus"/"yes"/"no"/nil.
-- Для рисования ядро даёт функции cls(), text(), fill(), для выхода — quit().

-- Цвета (как в CGA/EGA)
local BLACK, BLUE, GREEN, RED, MAGENTA, BROWN, LGRAY = 0, 1, 2, 4, 5, 6, 7
local DGRAY, LGREEN, LCYAN, LRED, LMAGENTA, YELLOW, WHITE = 8, 10, 11, 12, 13, 14, 15

W, H = 30, 20                 -- размер поля в клетках
local FIELD_X, FIELD_Y = 2, 2 -- где поле начинается на экране
MIN_SPEED, MAX_SPEED = 1, 9
local START_SPEED = 5

-- 9 видов еды: название, прирост длины, буква на экране, цвет.
-- Тюльпан (1) и лягушка (9) — из описания оригинала; орехи, яблоки и
-- конфеты в оригинале есть, их прирост выбран нами; остальные 4 вида
-- придуманы, чтобы получилось 9.
FOODS = {
  { name = "тюльпан", grow = 1, glyph = "Т", color = LMAGENTA },
  { name = "лист",    grow = 2, glyph = "Л", color = LGREEN },
  { name = "орех",    grow = 3, glyph = "О", color = BROWN },
  { name = "слива",   grow = 4, glyph = "С", color = MAGENTA },
  { name = "яблоко",  grow = 5, glyph = "Я", color = LRED },
  { name = "морковь", grow = 6, glyph = "М", color = YELLOW },
  { name = "конфета", grow = 7, glyph = "К", color = LCYAN },
  { name = "гриб",    grow = 8, glyph = "Г", color = LGRAY },
  { name = "лягушка", grow = 9, glyph = "Ж", color = GREEN }, -- «жаба»: Л уже занята
}

-- Направления движения
local DIRS = {
  up = { x = 0, y = -1 }, down = { x = 0, y = 1 },
  left = { x = -1, y = 0 }, right = { x = 1, y = 0 },
}
local OPPOSITE = { up = "down", down = "up", left = "right", right = "left" }

-- Всё состояние игры в одной глобальной таблице G — так его удобно
-- проверять в тестах. Состояния (G.state):
--   intro — вопрос «Показать инструкцию? (J/N)»
--   help  — экран с инструкцией
--   play  — игра
--   over  — змея погибла, вопрос «Новая игра? (J/N)»
--   win   — змея заняла всё поле, тот же вопрос
--   bye   — игрок ответил N, программа завершается
G = { best = 0, speed = START_SPEED }

-- Скорость 1..9 -> задержка между шагами в тактах (такт = 1/20 с):
-- скорость 1 — шаг раз в 9 тактов, скорость 9 — шаг каждый такт.
function delay_for(speed) return 10 - speed end

function set_speed(s)
  if s < MIN_SPEED then s = MIN_SPEED end
  if s > MAX_SPEED then s = MAX_SPEED end
  G.speed = s
  G.delay = delay_for(s)
end

-- Положить случайную еду в случайную свободную клетку.
function place_food()
  local busy = {}
  for _, s in ipairs(G.snake) do busy[s.y * W + s.x] = true end
  local free = {}
  for y = 0, H - 1 do
    for x = 0, W - 1 do
      if not busy[y * W + x] then free[#free + 1] = { x = x, y = y } end
    end
  end
  if #free == 0 then -- змея заняла всё поле — победа
    G.food = nil
    G.state = "win"
    if G.score > G.best then G.best = G.score end
    return
  end
  local cell = free[math.random(#free)]
  G.food = { x = cell.x, y = cell.y, kind = math.random(#FOODS) }
end

function new_game()
  -- Змея из 3 клеток в центре поля, голова — первый элемент.
  local cx, cy = W // 2, H // 2
  G.snake = { { x = cx, y = cy }, { x = cx - 1, y = cy }, { x = cx - 2, y = cy } }
  G.dir, G.next_dir = "right", "right"
  G.score = 0  -- очки = сумма прироста съеденной еды
  G.grow = 0   -- на сколько клеток змея ещё должна вырасти
  G.timer = 0
  G.state = "play"
  set_speed(G.speed)
  place_food()
end

function game_over()
  G.state = "over"
  if G.score > G.best then G.best = G.score end
end

-- Один шаг змеи на одну клетку.
function step()
  G.dir = G.next_dir
  local d = DIRS[G.dir]
  local head = G.snake[1]
  local nx, ny = head.x + d.x, head.y + d.y

  -- Удар о стену
  if nx < 0 or nx >= W or ny < 0 or ny >= H then return game_over() end

  local eating = G.food ~= nil and nx == G.food.x and ny == G.food.y

  -- Удар о себя. Если змея сейчас не растёт, хвост в этот шаг уйдёт,
  -- поэтому в последнюю клетку хвоста заходить можно.
  local tail_stays = eating or G.grow > 0
  local last = tail_stays and #G.snake or #G.snake - 1
  for i = 1, last do
    if G.snake[i].x == nx and G.snake[i].y == ny then return game_over() end
  end

  table.insert(G.snake, 1, { x = nx, y = ny }) -- новая голова
  if eating then
    local food = FOODS[G.food.kind]
    G.score = G.score + food.grow
    G.grow = G.grow + food.grow
  end
  if G.grow > 0 then
    G.grow = G.grow - 1   -- растём: хвост остаётся на месте
  else
    table.remove(G.snake) -- хвост уходит
  end
  if eating then place_food() end
end

-- ---------- Функции, которые вызывает ядро ----------

function init()
  new_game()
  G.state = "intro"
end

function update(key)
  -- Скорость можно менять в любой момент.
  if key == "plus" then set_speed(G.speed + 1) end
  if key == "minus" then set_speed(G.speed - 1) end

  local yes = key == "yes" or key == "enter"

  if G.state == "intro" then
    if yes then G.state = "help"
    elseif key == "no" then new_game() end
    return
  elseif G.state == "help" then
    if key and key ~= "plus" and key ~= "minus" then new_game() end
    return
  elseif G.state == "over" or G.state == "win" then
    if yes then new_game()
    elseif key == "no" then
      G.state = "bye"
      quit()
    end
    return
  elseif G.state == "bye" then
    return
  end

  -- Поворот запоминается и применяется на следующем шаге.
  -- Развернуться на 180 градусов нельзя.
  if DIRS[key] and key ~= OPPOSITE[G.dir] then G.next_dir = key end

  G.timer = G.timer + 1
  if G.timer >= G.delay then
    G.timer = 0
    step()
  end
end

-- Нарисовать клетку поля (2 символа в ширину).
local function cell(x, y, str, fg, bg)
  text(FIELD_X + x * 2, FIELD_Y + y, str, fg, bg)
end

-- Вывести строку по центру поля. Длина считается в символах
-- (utf8.len), а не в байтах: русская буква в UTF-8 занимает 2 байта.
local function center(y, str, fg, bg)
  local x = FIELD_X + W - utf8.len(str) // 2
  text(x, y, str, fg, bg)
end

local HELP = {
  "ИНСТРУКЦИЯ",
  "",
  "Управляйте змеёй стрелками.",
  "Ешьте еду, чтобы расти. Разная еда",
  "даёт разный рост: тюльпан - 1, лягушка - 9.",
  "Не врезайтесь в стену и в себя -",
  "жизнь всего одна!",
  "+ и - меняют скорость.",
  "",
  "Нажмите любую клавишу, чтобы начать.",
}
local HELP_W = 45 -- ширина синей плашки с инструкцией

function draw()
  cls(BLACK)

  -- Рамка вокруг поля
  fill(FIELD_X - 2, FIELD_Y - 1, W * 2 + 4, H + 2, DGRAY, DGRAY)
  fill(FIELD_X, FIELD_Y, W * 2, H, LGRAY, BLACK)

  -- Еда: буква и прирост, например «Ж9» — лягушка
  if G.food then
    local f = FOODS[G.food.kind]
    cell(G.food.x, G.food.y, f.glyph .. f.grow, f.color, BLACK)
  end

  -- Змея
  for i = #G.snake, 1, -1 do
    local s = G.snake[i]
    if i == 1 then
      cell(s.x, s.y, "  ", BLACK, LGREEN)  -- голова
    else
      cell(s.x, s.y, "  ", BLACK, GREEN)   -- тело
    end
  end

  -- Боковая панель
  local px = FIELD_X + W * 2 + 4
  text(px, 1, "З М Е Й К А", YELLOW)
  text(px, 2, "R.A.Lauritzsen", DGRAY)
  text(px, 3, "1984", DGRAY)
  text(px, 5, "Очки:   " .. G.score, WHITE)
  text(px, 6, "Рекорд: " .. G.best, WHITE)
  text(px, 7, "Длина:  " .. #G.snake, WHITE)
  text(px, 8, "Скорость: " .. G.speed, WHITE)
  text(px, 10, "Еда (рост):", LGRAY)
  for i, f in ipairs(FOODS) do
    text(px, 10 + i, f.glyph .. f.grow, f.color)
    text(px + 3, 10 + i, f.name, LGRAY)
  end
  text(px, 21, "+/-  скорость", LGRAY)
  text(px, 22, "Esc  выход", LGRAY)

  -- Сообщения поверх поля
  if G.state == "intro" then
    center(10, " Показать инструкцию? (J - да, N - нет) ", YELLOW, BLUE)
  elseif G.state == "help" then
    for i, line in ipairs(HELP) do
      -- дополнить пробелами до общей ширины, чтобы плашка была ровной
      local padded = " " .. line .. string.rep(" ", HELP_W - 1 - utf8.len(line))
      center(4 + i, padded, i == 1 and YELLOW or WHITE, BLUE)
    end
  elseif G.state == "over" then
    center(10, " Змея погибла! ", WHITE, RED)
    center(12, " Новая игра? (J - да, N - нет) ", YELLOW, BLACK)
  elseif G.state == "win" then
    center(10, " Поздравляем! ", BLACK, YELLOW)
    center(12, " Новая игра? (J - да, N - нет) ", YELLOW, BLACK)
  elseif G.state == "bye" then
    center(10, " До свидания! ", WHITE, BLACK)
  end
end
