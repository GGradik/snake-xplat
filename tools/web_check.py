"""web_check.py — проверка браузерной версии в CI (не нужна для сборки).

Открывает build/web/index.html прямо как файл (file://, без веб-сервера),
нажимает N, жмёт экранные кнопки и сохраняет снимки экрана.
Снимки печатаются в лог в base64, чтобы их можно было посмотреть.
"""
import base64
import pathlib
import sys

from playwright.sync_api import sync_playwright

page_url = pathlib.Path(sys.argv[1]).resolve().as_uri()
with sync_playwright() as p:
    browser = p.chromium.launch()
    page = browser.new_page(viewport={"width": 1400, "height": 1100})
    errors = []
    page.on("pageerror", lambda e: errors.append(str(e)))
    page.on("console", lambda m: print("console:", m.text))
    page.goto(page_url)
    page.wait_for_timeout(2500)
    page.screenshot(path="web-intro.png")
    page.keyboard.press("KeyN")          # клавиатура: без инструкции
    page.wait_for_timeout(1500)
    page.locator("button", has_text="+").click()   # экранная кнопка: скорость +1
    page.locator("button", has_text="▲").click()   # экранная кнопка: вверх
    page.wait_for_timeout(1000)
    page.screenshot(path="web-play.png")
    browser.close()
for name in ("web-intro.png", "web-play.png"):
    data = base64.b64encode(open(name, "rb").read()).decode()
    for i in range(0, len(data), 4000):   # длинные строки лог GitHub обрезает
        print(f"PNG {name} {i // 4000} {data[i:i + 4000]}")
if errors:
    print("Ошибки на странице:", errors)
    sys.exit(1)
print("web_check: ok")
