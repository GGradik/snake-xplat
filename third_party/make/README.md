# GNU Make 4.4.1 для Windows (`make.exe` в корне проекта)

`make.exe` лежит в корне проекта, чтобы собирать игру в Windows
без установки чего-либо: в терминале, открытом в папке проекта,

```
.\make.exe          собрать игру
.\make.exe run      собрать и запустить
.\make.exe test     автотесты
```

Откуда файл: GNU Make 4.4.1 из сборки
[w64devkit v2.12.1](https://github.com/skeeto/w64devkit/releases/tag/v2.12.1)
(файл `w64devkit/bin/make.exe`, не изменялся). Программа самостоятельная,
использует только системные библиотеки Windows (kernel32, user32,
advapi32, msvcrt).

Лицензия: GNU General Public License v3 (текст — в файле `COPYING`).
Исходный код:

- GNU Make 4.4.1: https://ftp.gnu.org/gnu/make/make-4.4.1.tar.gz
- патчи w64devkit: https://github.com/skeeto/w64devkit/tree/v2.12.1/src/make

Вместо этого файла можно использовать любой другой make, например
`mingw32-make.exe`, который лежит рядом с gcc в MinGW.
