# Makefile — сборка «Змейки».
# Работает и в Windows (make.exe из корня проекта или mingw32-make),
# и в Linux/WSL (make). Сам определяет, в какой ОС запущен.
#
#   make             игра для этой ОС: build/windows/snake.exe или build/linux/snake
#   make run         собрать и запустить игру
#   make test        собрать и запустить автотесты
#   make windows     версия для Windows      build/windows/snake.exe (+ SDL3.dll)
#   make linux       версия для Linux        build/linux/snake       (только в Linux/WSL)
#   make web         версия для браузера     build/web/index.html    (один файл)
#   make platforms   все версии, которые можно собрать в этой ОС
#   make deps        заранее скачать всё нужное для сборки (потом интернет не нужен)
#   make clean       удалить build/   (make distclean — и всё скачанное)
#
# Окно, графика и клавиатура — через библиотеку SDL3 (одинаково везде).
# Всё, чего нет на компьютере, при первой сборке (или по make deps)
# скачивается в папку toolchains/ (в систему ничего не устанавливается,
# права администратора не нужны):
#   gcc для Windows    — если gcc нет: w64devkit, github.com/skeeto/w64devkit
#   SDL3 для Windows   — готовая сборка с github.com/libsdl-org/SDL/releases
#   SDL3 для Linux     — из системы (пакет libsdl3-dev), иначе собирается
#                        из исходников (нужен cmake)
#   SDL3 для браузера  — встроен в Emscripten (--use-port=sdl3)
#   Emscripten         — github.com/emscripten-core/emsdk

# ---------------------------------------------------------------------
# Общее для всех ОС
# ---------------------------------------------------------------------

# Исходники: весь наш код в src/main.c + интерпретатор Lua
LUA_SRC = $(addprefix third_party/lua/, \
  lapi.c lauxlib.c lbaselib.c lcode.c lcorolib.c lctype.c ldebug.c ldo.c \
  ldump.c lfunc.c lgc.c llex.c lmathlib.c lmem.c lobject.c lopcodes.c \
  lparser.c lstate.c lstring.c lstrlib.c ltable.c ltablib.c ltm.c \
  lundump.c lutf8lib.c lvm.c lzio.c)
SRC   = src/main.c $(LUA_SRC)
DEPS  = src/font_cp866.h build/game_lua.h
FLAGS = -O2 -std=c99 -Wall -Wextra -Isrc -Ithird_party/lua -Ibuild

# Тесты: src/main.c без SDL и без главного цикла (-DSNAKE_TESTS)
TEST_SRC   = $(wildcard tests/*.c) $(SRC)
TEST_FLAGS = $(FLAGS) -Itests -DSNAKE_TESTS
TEST_DEPS  = tests/test.h build/game_lua.h build/invariants_lua.h build/bot_lua.h

# Скачиваемые компоненты (версии зафиксированы)
TC        = toolchains
SDL_VER   = 3.4.22
EMSDK_VER = 7.0.5
W64_VER   = 2.12.1
ZIG_VER   = 0.17.1
SDL_URL   = https://github.com/libsdl-org/SDL/releases/download/release-$(SDL_VER)
SDL_MINGW = $(TC)/SDL3-$(SDL_VER)/x86_64-w64-mingw32

# Браузер: SDL3 из Emscripten, всё (код, WebAssembly) в одном index.html —
# открывается двойным щелчком, веб-сервер не нужен.
# EMCC_SKIP_SANITY_CHECK=1 (в командах ниже): если папку проекта перенесли
# на другое место или компьютер, Emscripten не стирает свой кэш (там уже
# собранный SDL3 для браузера), и сборка идёт без интернета.
WEB_FLAGS = --use-port=sdl3 --shell-file web/shell.html \
            -sALLOW_MEMORY_GROWTH=1 -sSINGLE_FILE=1

.PHONY: all native run test windows linux web platforms deps clean distclean \
        test-mips test-windows check

all: native

ifeq ($(OS),Windows_NT)
# =====================================================================
# WINDOWS: команды выполняет cmd.exe
# =====================================================================
SHELL := cmd.exe
.SHELLFLAGS := /c
_ := $(shell chcp 65001 >nul)

# В командах cmd путь пишется через «\», а gcc понимает оба варианта.
win      = $(subst /,\,$1)
mkdir    = if not exist "$(call win,$1)" mkdir "$(call win,$1)"
download = powershell -NoProfile -ExecutionPolicy Bypass -Command \
  "[Net.ServicePointManager]::SecurityProtocol='Tls12'; $$ProgressPreference='SilentlyContinue'; Invoke-WebRequest '$1' -OutFile '$(call win,$2)'"
unpack   = %SystemRoot%\System32\tar.exe -xf "$(call win,$1)" -C "$(call win,$2)"

native: windows
platforms: windows web

# --- gcc: свой (если есть в PATH), иначе w64devkit из toolchains ---
# w64devkit — переносной gcc для Windows: распаковывается в папку и
# работает оттуда, без установки.
W64_GCC = $(TC)/w64devkit/bin/gcc.exe
ifneq ($(shell where gcc 2>nul),)
GCC      = gcc
GCC_NEED =
else
GCC      = $(call win,$(W64_GCC))
GCC_NEED = $(W64_GCC)
endif

$(W64_GCC):
	@echo gcc не найден — скачиваю w64devkit $(W64_VER) (gcc для Windows)...
	@$(call mkdir,$(TC))
	$(call download,https://github.com/skeeto/w64devkit/releases/download/v$(W64_VER)/w64devkit-x64-$(W64_VER).7z.exe,$(TC)/w64devkit.7z.exe)
	$(call unpack,$(TC)/w64devkit.7z.exe,$(TC))
	del "$(call win,$(TC)/w64devkit.7z.exe)"

# --- bin2c: встраивание Lua-скриптов в программу ---
build/bin2c.exe: tools/bin2c.c | $(GCC_NEED)
	@$(call mkdir,build)
	$(GCC) -O2 -o $@ $<

build/game_lua.h: game/snake.lua build/bin2c.exe
	build\bin2c.exe game_lua $< $@

build/invariants_lua.h: tests/invariants.lua build/bin2c.exe
	build\bin2c.exe invariants_lua $< $@

build/bot_lua.h: tests/bot.lua build/bin2c.exe
	build\bin2c.exe bot_lua $< $@

# --- SDL3 для Windows: готовая сборка для MinGW ---
$(SDL_MINGW)/lib/libSDL3.dll.a:
	@echo Скачиваю SDL3 $(SDL_VER) для Windows...
	@$(call mkdir,$(TC))
	$(call download,$(SDL_URL)/SDL3-devel-$(SDL_VER)-mingw.zip,$(TC)/sdl3.zip)
	$(call unpack,$(TC)/sdl3.zip,$(TC))
	del "$(call win,$(TC)/sdl3.zip)"

# --- Windows: gcc + SDL3; рядом с игрой кладётся SDL3.dll ---
# -mwindows — обычное оконное приложение, без чёрного окна консоли;
# libSDL3.dll.a — «библиотека импорта»: связывает snake.exe с SDL3.dll.
windows: build/windows/snake.exe build/windows/SDL3.dll

build/windows/snake.exe: $(SRC) $(DEPS) | $(GCC_NEED) $(SDL_MINGW)/lib/libSDL3.dll.a
	@$(call mkdir,build/windows)
	$(GCC) $(FLAGS) -I$(SDL_MINGW)/include -static -mwindows -o $@ $(SRC) $(SDL_MINGW)/lib/libSDL3.dll.a

build/windows/SDL3.dll: | $(SDL_MINGW)/lib/libSDL3.dll.a
	@$(call mkdir,build/windows)
	copy /y "$(call win,$(SDL_MINGW)/bin/SDL3.dll)" "$(call win,$@)" >nul

run: windows
	start "Snake" build\windows\snake.exe

# --- Автотесты ---
build/test/run_tests.exe: $(TEST_SRC) $(TEST_DEPS) | $(GCC_NEED)
	@$(call mkdir,build/test)
	$(GCC) $(TEST_FLAGS) -static -o $@ $(TEST_SRC)

test: build/test/run_tests.exe
	build\test\run_tests.exe

# --- Linux-версия: только в Linux/WSL (ей нужна SDL3 для Linux) ---
linux:
	@echo Linux-версия собирается в Linux или WSL командой: make linux
	@exit 1

# --- Web: Emscripten (SDL3 для браузера уже в нём) ---
EMSDK = $(TC)/emsdk

$(EMSDK)/.ready:
	@echo Скачиваю Emscripten $(EMSDK_VER) (компилятор для браузера, несколько минут)...
	@$(call mkdir,$(TC))
	$(call download,https://github.com/emscripten-core/emsdk/archive/refs/tags/$(EMSDK_VER).zip,$(TC)/emsdk.zip)
	$(call unpack,$(TC)/emsdk.zip,$(TC))
	if exist "$(call win,$(EMSDK))" rmdir /s /q "$(call win,$(EMSDK))"
	move "$(call win,$(TC)/emsdk-$(EMSDK_VER))" "$(call win,$(EMSDK))" >nul
	del "$(call win,$(TC)/emsdk.zip)"
	$(call win,$(EMSDK))\emsdk.bat install $(EMSDK_VER)
	$(call win,$(EMSDK))\emsdk.bat activate $(EMSDK_VER)
	echo ok> "$(call win,$@)"

web: build/web/index.html

build/web/index.html: $(SRC) $(DEPS) web/shell.html | $(EMSDK)/.ready
	@$(call mkdir,build/web)
	call $(call win,$(EMSDK))\emsdk_env.bat >nul 2>nul && set "EMCC_SKIP_SANITY_CHECK=1" && emcc $(FLAGS) $(WEB_FLAGS) -o $@ $(SRC)

# --- Всё нужное для сборки — заранее (SDL3 для браузера Emscripten
#     собирает из исходников при первом использовании: делаем это сразу) ---
deps: $(GCC_NEED) $(SDL_MINGW)/lib/libSDL3.dll.a $(EMSDK)/.ready
	call $(call win,$(EMSDK))\emsdk_env.bat >nul 2>nul && embuilder build sdl3
	@echo Все зависимости скачаны в папку $(TC). Дальше сборка работает без интернета.

clean:
	if exist build rmdir /s /q build

distclean: clean
	if exist $(TC) rmdir /s /q $(TC)

else
# =====================================================================
# LINUX / WSL: команды выполняет sh
# =====================================================================
CC ?= cc
download = curl -fL --retry 3 -o $2 $1

native: linux
platforms: linux windows web

# --- bin2c: встраивание Lua-скриптов в программу ---
build/bin2c: tools/bin2c.c
	@mkdir -p build
	$(CC) -O2 -o $@ $<

build/game_lua.h: game/snake.lua build/bin2c
	build/bin2c game_lua $< $@

build/invariants_lua.h: tests/invariants.lua build/bin2c
	build/bin2c invariants_lua $< $@

build/bot_lua.h: tests/bot.lua build/bin2c
	build/bin2c bot_lua $< $@

# --- SDL3 для Linux: из системы, если есть (пакет libsdl3-dev),
#     иначе собираем из исходников в toolchains/sdl3-linux (нужен cmake
#     и пакеты разработки X11/Wayland, см. README) ---
ifneq ($(shell pkg-config --exists sdl3 2>/dev/null && echo yes),)
SDL_LINUX_NEED =
SDL_LINUX_PC   =
else
SDL_LINUX_NEED = $(TC)/sdl3-linux/lib/pkgconfig/sdl3.pc
SDL_LINUX_PC   = PKG_CONFIG_PATH=$(TC)/sdl3-linux/lib/pkgconfig
endif

$(TC)/sdl3-linux/lib/pkgconfig/sdl3.pc:
	@echo "SDL3 в системе нет — собираю SDL3 $(SDL_VER) из исходников (несколько минут)..."
	@mkdir -p $(TC)
	$(call download,$(SDL_URL)/SDL3-$(SDL_VER).tar.gz,$(TC)/sdl3-src.tar.gz)
	tar -xzf $(TC)/sdl3-src.tar.gz -C $(TC)
	cmake -S $(TC)/SDL3-$(SDL_VER) -B $(TC)/sdl3-build -DCMAKE_BUILD_TYPE=Release \
	  -DSDL_SHARED=OFF -DSDL_STATIC=ON -DSDL_TESTS=OFF -DSDL_EXAMPLES=OFF \
	  -DCMAKE_INSTALL_PREFIX=$(abspath $(TC))/sdl3-linux -DCMAKE_INSTALL_LIBDIR=lib
	cmake --build $(TC)/sdl3-build -j4
	cmake --install $(TC)/sdl3-build
	rm -rf $(TC)/sdl3-build $(TC)/SDL3-$(SDL_VER) $(TC)/sdl3-src.tar.gz

# --- Linux: обычный gcc/clang + SDL3 ---
linux: build/linux/snake

build/linux/snake: $(SRC) $(DEPS) | $(SDL_LINUX_NEED)
	@mkdir -p $(dir $@)
	$(CC) $(FLAGS) -DLUA_USE_POSIX $$($(SDL_LINUX_PC) pkg-config --cflags sdl3) -o $@ $(SRC) \
	  $$($(SDL_LINUX_PC) pkg-config --libs --static sdl3) -lm

run: linux
	./build/linux/snake

# --- Автотесты ---
build/test/run_tests: $(TEST_SRC) $(TEST_DEPS)
	@mkdir -p $(dir $@)
	$(CC) $(TEST_FLAGS) -o $@ $(TEST_SRC) -lm

test: build/test/run_tests
	build/test/run_tests

# --- Windows-версия из Linux: MinGW-w64, если установлен, иначе Zig ---
ZIG = $(TC)/zig/zig

$(ZIG):
	@echo "Скачиваю Zig $(ZIG_VER) (компилятор для Windows-версии)..."
	@mkdir -p $(TC)
	$(call download,https://ziglang.org/download/$(ZIG_VER)/zig-x86_64-linux-$(ZIG_VER).tar.xz,$(TC)/zig.tar.xz)
	tar -xJf $(TC)/zig.tar.xz -C $(TC)
	rm -rf $(TC)/zig && mv $(TC)/zig-x86_64-linux-$(ZIG_VER) $(TC)/zig
	rm $(TC)/zig.tar.xz

ifneq ($(shell command -v x86_64-w64-mingw32-gcc 2>/dev/null),)
WIN_CC   = x86_64-w64-mingw32-gcc -static
WIN_NEED =
else
WIN_CC   = $(ZIG) cc -target x86_64-windows-gnu
WIN_NEED = $(ZIG)
endif

$(SDL_MINGW)/lib/libSDL3.dll.a:
	@echo "Скачиваю SDL3 $(SDL_VER) для Windows..."
	@mkdir -p $(TC)
	$(call download,$(SDL_URL)/SDL3-devel-$(SDL_VER)-mingw.zip,$(TC)/sdl3.zip)
	python3 -m zipfile -e $(TC)/sdl3.zip $(TC)
	rm $(TC)/sdl3.zip

windows: build/windows/snake.exe build/windows/SDL3.dll

build/windows/snake.exe: $(SRC) $(DEPS) | $(WIN_NEED) $(SDL_MINGW)/lib/libSDL3.dll.a
	@mkdir -p $(dir $@)
	$(WIN_CC) $(FLAGS) -I$(SDL_MINGW)/include -mwindows -o $@ $(SRC) $(SDL_MINGW)/lib/libSDL3.dll.a

build/windows/SDL3.dll: | $(SDL_MINGW)/lib/libSDL3.dll.a
	@mkdir -p $(dir $@)
	cp $(SDL_MINGW)/bin/SDL3.dll $@

# --- Web: Emscripten (SDL3 для браузера уже в нём) ---
EMSDK = $(TC)/emsdk
# emsdk_env.sh рассчитан на bash (в sh/dash он не находит свою папку)
EMCC  = bash -c '. $(EMSDK)/emsdk_env.sh >/dev/null 2>&1 && EMCC_SKIP_SANITY_CHECK=1 emcc "$$@"' emcc

$(EMSDK)/.ready:
	@echo "Скачиваю Emscripten $(EMSDK_VER) (компилятор для браузера, несколько минут)..."
	@mkdir -p $(TC)
	$(call download,https://github.com/emscripten-core/emsdk/archive/refs/tags/$(EMSDK_VER).tar.gz,$(TC)/emsdk.tar.gz)
	tar -xzf $(TC)/emsdk.tar.gz -C $(TC)
	rm -rf $(EMSDK) && mv $(TC)/emsdk-$(EMSDK_VER) $(EMSDK)
	rm $(TC)/emsdk.tar.gz
	$(EMSDK)/emsdk install $(EMSDK_VER)
	$(EMSDK)/emsdk activate $(EMSDK_VER)
	touch $@

web: build/web/index.html

build/web/index.html: $(SRC) $(DEPS) web/shell.html | $(EMSDK)/.ready
	@mkdir -p $(dir $@)
	$(EMCC) $(FLAGS) $(WEB_FLAGS) -o $@ $(SRC)

# --- Всё нужное для сборки — заранее ---
EMBUILDER = bash -c '. $(EMSDK)/emsdk_env.sh >/dev/null 2>&1 && embuilder "$$@"' embuilder

deps: $(SDL_LINUX_NEED) $(WIN_NEED) $(SDL_MINGW)/lib/libSDL3.dll.a $(EMSDK)/.ready
	$(EMBUILDER) build sdl3
	@echo "Все зависимости скачаны в папку $(TC). Дальше сборка работает без интернета."

# --- Дополнительные проверки (только в Linux) ---
# Тесты на 32-битном big-endian процессоре MIPS через эмулятор qemu
# (нужны пакеты gcc-mips-linux-gnu и qemu-user).
build/test-mips/run_tests: $(TEST_SRC) $(TEST_DEPS)
	@mkdir -p $(dir $@)
	mips-linux-gnu-gcc $(TEST_FLAGS) -static -o $@ $(TEST_SRC) -lm

test-mips: build/test-mips/run_tests
	qemu-mips $< 50

# Тесты, собранные под Windows, запускаются через Wine.
build/test-windows/run_tests.exe: $(TEST_SRC) $(TEST_DEPS) | $(WIN_NEED)
	@mkdir -p $(dir $@)
	$(WIN_CC) $(TEST_FLAGS) -o $@ $(TEST_SRC)

test-windows: build/test-windows/run_tests.exe
	WINEDEBUG=-all wine $< 50

check: test test-mips test-windows

clean:
	rm -rf build

distclean: clean
	rm -rf $(TC)

endif
