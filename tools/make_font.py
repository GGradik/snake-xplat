#!/usr/bin/env python3
"""
make_font.py — сделать из консольного шрифта Linux таблицу картинок
всех 256 символов кодировки CP866 (8x16 точек) для src/font_cp866.h.

Экранный буфер игры хранит символы в кодировке CP866 (русская кодировка
DOS), а раздел 4 src/main.c рисует каждый символ по картинке из этой
таблицы — как видеоадаптер в текстовом режиме. Картинки берутся из
шрифта CyrSlav-Fixed16 (пакет console-setup-linux, шрифты — общественное
достояние).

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
    blank = bytes(16)
    out = ["/* Сгенерировано tools/make_font.py из CyrSlav-Fixed16 (public domain).",
           " * Картинки всех 256 символов CP866, 8x16 точек: 16 байт на символ,",
           " * байт — строка из 8 точек, старший бит — левая точка. */",
           "#ifndef FONT_CP866_H", "#define FONT_CP866_H", "",
           "static const unsigned char font_cp866[256][16] = {"]
    for code in range(256):
        ch = bytes([code]).decode("cp866")
        if code < 0x20 or code == 0x7F:      # управляющие символы — пустые
            g, name = blank, f"0x{code:02X}"
        else:
            g = font.get(ch) or font["?"]
            name = "пробел" if ch == " " else ch
            if ch in "*/\\":
                name = f"0x{code:02X}"
        out.append("    {" + ",".join(f"0x{b:02x}" for b in g) + f"}},  /* {name} */")
    out.append("};")
    out.append("")
    out.append("#endif")
    open(dst, "w", encoding="utf-8").write("\n".join(out) + "\n")


if __name__ == "__main__":
    main()
