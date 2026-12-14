#!/usr/bin/env python3
"""
make_font.py — достать из консольного шрифта Linux русские буквы для DOS.

В DOS-версии русский текст выводится в кодировке CP866, но видеоадаптер
по умолчанию знает только английский шрифт (кодовая страница 437).
Поэтому DOS-версия (src/main.c, раздел 4.2) при запуске загружает в видеоадаптер картинки
русских букв 8x16. Этот скрипт берёт их из шрифта CyrSlav-Fixed16
(пакет console-setup-linux, шрифты — общественное достояние)
и записывает в src/font_cp866.h.

Запуск (нужен только если захочется взять другой шрифт):
    python3 tools/make_font.py /usr/share/consolefonts/CyrSlav-Fixed16.psf.gz src/font_cp866.h
"""
import gzip
import struct
import sys


def read_psf(path):
    """Прочитать шрифт PSF1 или PSF2: вернуть словарь {символ Юникода: 16 байт картинки}."""
    data = gzip.open(path).read() if path.endswith(".gz") else open(path, "rb").read()
    if data[:2] == b"\x36\x04":  # PSF1: 4 байта заголовка, ширина всегда 8
        mode, height = data[2], data[3]
        count = 512 if mode & 1 else 256
        if height != 16:
            sys.exit("нужен шрифт 8x16")
        glyphs = [data[4 + i * 16: 4 + (i + 1) * 16] for i in range(count)]
        table = {}
        if mode & 2:  # таблица Юникода: 16-битные коды, 0xFFFF — конец символа
            pos = 4 + count * 16
            for i in range(count):
                while True:
                    (u,) = struct.unpack("<H", data[pos:pos + 2])
                    pos += 2
                    if u == 0xFFFF:
                        break
                    if u != 0xFFFE:
                        table.setdefault(chr(u), glyphs[i])
        return table
    magic, _ver, hsize, flags, count, csize, height, width = struct.unpack("<8I", data[:32])
    if magic != 0x864AB572 or height != 16 or width != 8:
        sys.exit("нужен шрифт PSF2 размером 8x16")
    glyphs = [data[hsize + i * csize: hsize + (i + 1) * csize] for i in range(count)]
    table = {}
    if flags & 1:  # есть таблица Юникода: для каждого символа UTF-8 строки до 0xFF
        pos = hsize + count * csize
        for i in range(count):
            end = data.index(b"\xff", pos)
            for seq in data[pos:end].split(b"\xfe")[0:1]:  # одиночные символы
                for ch in seq.decode("utf-8", "ignore"):
                    table.setdefault(ch, glyphs[i])
            pos = end + 1
    return table


def main():
    src, dst = sys.argv[1], sys.argv[2]
    font = read_psf(src)
    # Диапазоны CP866, которые нужны игре: А–п (0x80–0xAF), р–я, Ё, ё (0xE0–0xF1)
    ranges = [(0x80, bytes(range(0x80, 0xB0)).decode("cp866")),
              (0xE0, bytes(range(0xE0, 0xF2)).decode("cp866"))]
    out = ["/* Сгенерировано tools/make_font.py из CyrSlav-Fixed16 (public domain).",
           " * Картинки русских букв 8x16 для текстового режима DOS (CP866). */",
           "#ifndef FONT_CP866_H", "#define FONT_CP866_H", ""]
    for first, chars in ranges:
        out.append(f"/* символы CP866 0x{first:02X}–0x{first + len(chars) - 1:02X}: {chars} */")
        out.append(f"static const unsigned char font_{first:02x}[{len(chars)} * 16] = {{")
        for ch in chars:
            g = font[ch]
            out.append("    " + ",".join(f"0x{b:02x}" for b in g) + f",  /* {ch} */")
        out.append("};")
        out.append("")
    out.append("#endif")
    open(dst, "w", encoding="utf-8").write("\n".join(out) + "\n")


if __name__ == "__main__":
    main()
