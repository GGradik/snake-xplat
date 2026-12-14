/*
 * bin2c — превращает файл в массив C, чтобы встроить Lua-скрипт в программу.
 * Использование: bin2c ИМЯ_МАССИВА входной_файл выходной.h
 * Запускается на машине сборки (не на целевой платформе).
 *
 * Массив записывается строкой с восьмеричными кодами байтов ("\320\227..."):
 * так компиляторы не ругаются на русские буквы (байты больше 127), какой
 * бы ни был знак у типа char. В конце строки, как всегда, нулевой байт,
 * поэтому длина скрипта — sizeof(массив) - 1.
 */
#include <stdio.h>
#include <stdlib.h>

int main(int argc, char **argv) {
    FILE *in, *out;
    unsigned char *data;
    long size, i;
    if (argc != 4) {
        fprintf(stderr, "usage: bin2c NAME input output\n");
        return 1;
    }
    in = fopen(argv[2], "rb");
    if (!in) {
        perror(argv[2]);
        return 1;
    }
    fseek(in, 0, SEEK_END);
    size = ftell(in);
    fseek(in, 0, SEEK_SET);
    data = (unsigned char *)malloc(size > 0 ? (size_t)size : 1);
    if (!data || fread(data, 1, (size_t)size, in) != (size_t)size) {
        fprintf(stderr, "bin2c: не удалось прочитать %s\n", argv[2]);
        return 1;
    }
    fclose(in);

    out = fopen(argv[3], "w");
    if (!out) {
        perror(argv[3]);
        return 1;
    }
    fprintf(out, "/* Сгенерировано bin2c из %s — не редактировать. */\n", argv[2]);
    fprintf(out, "static const char %s[] = /* %ld байт скрипта + завершающий ноль */\n\"", argv[1], size);
    for (i = 0; i < size; i++) {
        fprintf(out, "\\%03o", data[i]);
        if (i % 20 == 19 && i + 1 < size) fputs("\"\n\"", out);
    }
    fputs("\";\n", out);
    fclose(out);
    free(data);
    return 0;
}
