#!/usr/bin/env python3
# /// script
# requires-python = ">=3.11"
# dependencies = ["opencc-python-reimplemented>=0.1.7"]
# ///
"""產生 site/trad_chars.txt：網站正體中文原文裡、轉成簡體會變的字。build.py --check 用它檢查簡體中文的頁面
沒有留下正體字（同 pocket-detector/i18n/trad_chars.txt 的做法）。

    uv run site/trad_chars.py

原文包含介面文字（strings.toml 的 [zh-TW]）、頁面（site/pages/zh-TW/）、工具介紹頁（site.md）與 site.toml。
原文加了新的字之後重新執行，連同 trad_chars.txt 一起 commit。
"""
import re
from pathlib import Path

from opencc import OpenCC

SITE = Path(__file__).resolve().parent
ROOT = SITE.parent
CJK = re.compile(r"[㐀-鿿]")


def sources():
    text = (SITE / "strings.toml").read_text(encoding="utf-8")
    yield text[text.index("[zh-TW]"):].split("\n[", 1)[0]
    for f in sorted((SITE / "pages" / "zh-TW").glob("*.md")):
        yield f.read_text(encoding="utf-8")
    for f in sorted(ROOT.glob("*/site.md")) + sorted(ROOT.glob("*/site.toml")):
        yield f.read_text(encoding="utf-8")


def main():
    cc = OpenCC("t2s")
    chars = {c for text in sources() for c in text if CJK.match(c) and cc.convert(c) != c}
    out = SITE / "trad_chars.txt"
    out.write_text("".join(sorted(chars)) + "\n", encoding="utf-8")
    print(f"{out.relative_to(ROOT)}：{len(chars)} 個字")


if __name__ == "__main__":
    main()
