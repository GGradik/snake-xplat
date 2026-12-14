# Makefile — сборка «Змейки».
# Работает и в Windows (mingw32-make / make.exe из обычного терминала),
# и в Linux/WSL (make). Сам определяет, в какой ОС запущен.
#
#   make             игра для этой ОС: build/windows/snake.exe или build/linux/snake
#   make run         собрать и запустить игру
#   make test        собрать и запустить автотесты
#   make windows     версия для Windows      build/windows/snake.exe
#   make linux       версия для Linux        build/linux/snake
#   make dos         версия для MS-DOS       build/dos/SNAKE.EXE
#   make web         версия для браузера     build/web/index.html
#   make platforms   все 4 версии
#   make clean       удалить build/   (make distclean — и скачанные компиляторы)
#
# Для своей ОС нужен только gcc. Остальные компиляторы, если их нет,
# при первой сборке скачиваются в папку toolchains/ (в систему ничего
# не устанавливается, права администратора не нужны):
#   DOS                           — DJGPP (gcc для DOS), github.com/andrewwutw/build-djgpp
#   Web                           — Emscripten,  github.com/emscripten-core/emsdk
#   Linux-версия в Windows и
#   Windows-версия в Linux        — Zig (clang с библиотеками), ziglang.org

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
FLAGS = -O2 -std=c99 -Wall -Wextra -Isrc -Ithird_party/lua -Ibuild

# Тесты: src/main.c без платформы и без main() (-DSNAKE_TESTS)
TEST_SRC   = $(wildcard tests/*.c) $(SRC)
TEST_FLAGS = $(FLAGS) -Itests -DSNAKE_TESTS
TEST_DEPS  = tests/test.h build/game_lua.h build/invariants_lua.h build/bot_lua.h

# Скачиваемые компиляторы (версии зафиксированы)
TC        = toolchains
DJGPP_VER = v3.4
EMSDK_VER = 7.0.5
ZIG_VER   = 0.17.1

.PHONY: all native run test windows linux dos web platforms clean distclean \
        test-mips test-windows check

all: native

platforms: windows linux dos web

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

# --- bin2c: встраивание Lua-скриптов в программу ---
build/bin2c.exe: tools/bin2c.c
	@$(call mkdir,build)
	gcc -O2 -o $@ $<

build/game_lua.h: game/snake.lua build/bin2c.exe
	build\bin2c.exe game_lua $< $@

build/invariants_lua.h: tests/invariants.lua build/bin2c.exe
	build\bin2c.exe invariants_lua $< $@

build/bot_lua.h: tests/bot.lua build/bin2c.exe
	build\bin2c.exe bot_lua $< $@

# --- Windows: обычный gcc ---
windows: build/windows/snake.exe

build/windows/snake.exe: $(SRC) build/game_lua.h
	@$(call mkdir,build/windows)
	gcc $(FLAGS) -static -o $@ $(SRC)

run: windows
	start "Snake" build\windows\snake.exe

# --- Автотесты ---
build/test/run_tests.exe: $(TEST_SRC) $(TEST_DEPS)
	@$(call mkdir,build/test)
	gcc $(TEST_FLAGS) -static -o $@ $(TEST_SRC)

test: build/test/run_tests.exe
	build\test\run_tests.exe

# --- Linux: Zig собирает программу для Linux прямо в Windows ---
ZIG = $(TC)/zig/zig.exe

$(ZIG):
	@echo Скачиваю Zig $(ZIG_VER) (компилятор для Linux-версии)...
	@$(call mkdir,$(TC))
	$(call download,https://ziglang.org/download/$(ZIG_VER)/zig-x86_64-windows-$(ZIG_VER).zip,$(TC)/zig.zip)
	$(call unpack,$(TC)/zig.zip,$(TC))
	move "$(call win,$(TC)/zig-x86_64-windows-$(ZIG_VER))" "$(call win,$(TC)/zig)" >nul
	del "$(call win,$(TC)/zig.zip)"

linux: build/linux/snake

build/linux/snake: $(SRC) build/game_lua.h | $(ZIG)
	@$(call mkdir,build/linux)
	$(call win,$(ZIG)) cc -target x86_64-linux-musl $(FLAGS) -DLUA_USE_POSIX -o $@ $(SRC) -lm

# --- DOS: DJGPP ---
DJGPP_DIR = $(TC)/djgpp
DJGPP_CC  = $(DJGPP_DIR)/bin/i586-pc-msdosdjgpp-gcc.exe
EXE2COFF  = $(DJGPP_DIR)/i586-pc-msdosdjgpp/bin/exe2coff.exe

$(DJGPP_CC):
	@echo Скачиваю DJGPP (компилятор для DOS)...
	@$(call mkdir,$(TC))
	$(call download,https://github.com/andrewwutw/build-djgpp/releases/download/$(DJGPP_VER)/djgpp-mingw-gcc1220-standalone.zip,$(TC)/djgpp.zip)
	$(call unpack,$(TC)/djgpp.zip,$(TC))
	del "$(call win,$(TC)/djgpp.zip)"

dos: build/dos/SNAKE.EXE

# 1) компилируем; 2) exe2coff отрезает стандартный загрузчик;
# 3) приклеиваем загрузчик со встроенным DPMI-сервером CWSDPMI.
build/dos/SNAKE.EXE: $(SRC) src/font_cp866.h build/game_lua.h | $(DJGPP_CC)
	@$(call mkdir,build/dos/tmp)
	$(call win,$(DJGPP_CC)) $(FLAGS) -std=gnu99 -o build/dos/tmp/game.exe $(SRC) -lm
	$(call win,$(EXE2COFF)) build/dos/tmp/game.exe
	copy /b third_party\cwsdpmi\CWSDSTUB.EXE + build\dos\tmp\game build\dos\SNAKE.EXE >nul

# --- Web: Emscripten ---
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

build/web/index.html: $(SRC) web/shell.html build/game_lua.h | $(EMSDK)/.ready
	@$(call mkdir,build/web)
	call $(call win,$(EMSDK))\emsdk_env.bat >nul 2>nul && emcc $(FLAGS) --shell-file web/shell.html -sALLOW_MEMORY_GROWTH=1 -sMINIFY_HTML=0 -o $@ $(SRC)

clean:
	if exist build rmdir /s /q build

distclean: clean
	if exist $(TC) rmdir /s /q $(TC)

else
# =====================================================================
# LINUX / WSL / macOS: команды выполняет sh
# =====================================================================
CC ?= cc
download = curl -fL --retry 3 -o $2 $1

native: linux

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

# --- Linux: обычный gcc/clang ---
linux: build/linux/snake

build/linux/snake: $(SRC) build/game_lua.h
	@mkdir -p $(dir $@)
	$(CC) $(FLAGS) -DLUA_USE_POSIX -o $@ $(SRC) -lm

run: linux
	./build/linux/snake

# --- Автотесты ---
build/test/run_tests: $(TEST_SRC) $(TEST_DEPS)
	@mkdir -p $(dir $@)
	$(CC) $(TEST_FLAGS) -o $@ $(TEST_SRC) -lm

test: build/test/run_tests
	build/test/run_tests

# --- Zig (нужен, только если нет MinGW для Windows-версии) ---
ZIG = $(TC)/zig/zig

$(ZIG):
	@echo "Скачиваю Zig $(ZIG_VER) (компилятор для Windows-версии)..."
	@mkdir -p $(TC)
	$(call download,https://ziglang.org/download/$(ZIG_VER)/zig-x86_64-linux-$(ZIG_VER).tar.xz,$(TC)/zig.tar.xz)
	tar -xJf $(TC)/zig.tar.xz -C $(TC)
	rm -rf $(TC)/zig && mv $(TC)/zig-x86_64-linux-$(ZIG_VER) $(TC)/zig
	rm $(TC)/zig.tar.xz

# --- Windows: MinGW-w64, если установлен, иначе Zig ---
ifneq ($(shell command -v x86_64-w64-mingw32-gcc 2>/dev/null),)
WIN_CC   = x86_64-w64-mingw32-gcc -static
WIN_NEED =
else
WIN_CC   = $(ZIG) cc -target x86_64-windows-gnu
WIN_NEED = $(ZIG)
endif

windows: build/windows/snake.exe

build/windows/snake.exe: $(SRC) build/game_lua.h | $(WIN_NEED)
	@mkdir -p $(dir $@)
	$(WIN_CC) $(FLAGS) -o $@ $(SRC)

# --- DOS: DJGPP из /opt/djgpp, если установлен, иначе скачиваем ---
ifneq ($(wildcard /opt/djgpp/bin/i586-pc-msdosdjgpp-gcc),)
DJGPP_DIR = /opt/djgpp
else
DJGPP_DIR = $(TC)/djgpp
endif
DJGPP_CC = $(DJGPP_DIR)/bin/i586-pc-msdosdjgpp-gcc
EXE2COFF = $(DJGPP_DIR)/i586-pc-msdosdjgpp/bin/exe2coff

$(TC)/djgpp/bin/i586-pc-msdosdjgpp-gcc:
	@echo "Скачиваю DJGPP (компилятор для DOS)..."
	@mkdir -p $(TC)
	$(call download,https://github.com/andrewwutw/build-djgpp/releases/download/$(DJGPP_VER)/djgpp-linux64-gcc1220.tar.bz2,$(TC)/djgpp.tar.bz2)
	tar -xjf $(TC)/djgpp.tar.bz2 -C $(TC)
	rm $(TC)/djgpp.tar.bz2

dos: build/dos/SNAKE.EXE

# 1) компилируем; 2) exe2coff отрезает стандартный загрузчик;
# 3) приклеиваем загрузчик со встроенным DPMI-сервером CWSDPMI.
build/dos/SNAKE.EXE: $(SRC) src/font_cp866.h build/game_lua.h | $(DJGPP_CC)
	@mkdir -p build/dos/tmp
	$(DJGPP_CC) $(FLAGS) -std=gnu99 -o build/dos/tmp/game.exe $(SRC) -lm
	$(EXE2COFF) build/dos/tmp/game.exe
	cat third_party/cwsdpmi/CWSDSTUB.EXE build/dos/tmp/game > $@

# --- Web: emcc из системы, если есть, иначе скачиваем Emscripten ---
ifneq ($(shell command -v emcc 2>/dev/null),)
EMCC      = emcc
EMCC_NEED =
else
EMSDK     = $(TC)/emsdk
# emsdk_env.sh рассчитан на bash (в sh/dash он не находит свою папку)
EMCC      = bash -c '. $(EMSDK)/emsdk_env.sh >/dev/null 2>&1 && emcc "$$@"' emcc
EMCC_NEED = $(EMSDK)/.ready
endif

$(TC)/emsdk/.ready:
	@echo "Скачиваю Emscripten $(EMSDK_VER) (компилятор для браузера, несколько минут)..."
	@mkdir -p $(TC)
	$(call download,https://github.com/emscripten-core/emsdk/archive/refs/tags/$(EMSDK_VER).tar.gz,$(TC)/emsdk.tar.gz)
	tar -xzf $(TC)/emsdk.tar.gz -C $(TC)
	rm -rf $(TC)/emsdk && mv $(TC)/emsdk-$(EMSDK_VER) $(TC)/emsdk
	rm $(TC)/emsdk.tar.gz
	$(TC)/emsdk/emsdk install $(EMSDK_VER)
	$(TC)/emsdk/emsdk activate $(EMSDK_VER)
	touch $@

web: build/web/index.html

build/web/index.html: $(SRC) web/shell.html build/game_lua.h | $(EMCC_NEED)
	@mkdir -p $(dir $@)
	$(EMCC) $(FLAGS) --shell-file web/shell.html \
	  -sALLOW_MEMORY_GROWTH=1 -sMINIFY_HTML=0 -o $@ $(SRC)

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
