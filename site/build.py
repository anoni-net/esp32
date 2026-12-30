#!/usr/bin/env python3
# /// script
# requires-python = ">=3.11"
# dependencies = ["jinja2>=3.1", "markdown>=3.5", "websockets>=13", "segno>=1.6"]
# ///
"""產生專案網頁 anoni.net/esp32/ 的 clearnet、onion 與 ipfs 三份靜態產物。

    uv run site/build.py                 # 產生到 site/public/ 底下的 clearnet、onion 與 ipfs
    uv run site/build.py --out DIR       # 產生到 DIR/ 底下的 clearnet、onion 與 ipfs，主機部署時用
    uv run site/build.py --check         # 產生到暫存目錄並檢查，CI 執行同一個指令
    uv run site/build.py --offline       # 不讀 assets.anoni.net 的版本資訊（CI 用）
    uv run site/build.py --check --pseudo  # 還沒翻譯的語系用正體中文的內容建置，檢查各語系的路徑與版面

--check 也用 headless Chrome 以 320、390、1280 三種寬度開每一頁，不能出現橫向捲軸（同 anoni-net/news 的
layout_check.py），截圖存在 site/.cache/screenshots/。找不到 Chrome 時略過，可以用 CHROME 環境變數指定。

語系照 anoni-net/www：正體中文在根目錄，簡體中文在 zh-cn/，英文在 en/，每一頁在每個語系都有。
介面文字在 site/strings.toml，頁面在 site/pages/<語系>/，工具介紹頁是 site.md 與 site.<語系>.md，
site.toml 的名稱、說明、硬體與 OLED 說明寫成 { zh-TW = …, en = … }。strings.toml 有那個語系的表才建置
那個語系，缺了任何一頁的翻譯建置會失敗。譯文的 front matter 寫 source（翻譯時原文的雜湊），原文改了之後
建置會列出要跟著改的譯文。

工具的清單來自各工具資料夾的 site.toml，介紹頁的內文是同一個資料夾的 site.md。內文裡可以寫：

    <!-- shot 情境 -->   放一張模擬面板的截圖（site/shots.py 產生，存在 <工具>/site/shots/）
    <!-- demo -->        「在網頁上試試看」的按鈕，連到模擬面板
    <!-- install -->     「前往安裝」的按鈕，連到 install/<工具>/
    <!-- version -->     正式通道目前的版本（建置時讀 latest.json）
    <!-- oled -->        site.toml 的 [[oled]] 列出的 OLED 畫面
    {root}               這個語系首頁的相對路徑，連到站內其他頁面時用
    {static:檔名}        static/ 底下的檔案（例如圖片），網址帶內容的雜湊

site/pages/<語系>/ 的頁面另外可以寫 <!-- versions -->（各工具正式通道的版本）與 <!-- devtools -->（開發用的工具）。

讀者分兩種：不會寫程式、接上 USB 就要能裝好並連上裝置的人，以及會寫程式的工程師。每一頁都先寫給前者，
腳位、建置、版本雜湊這些技術內容放在頁尾的「給開發者」段落或 developers/ 頁。site.toml 寫
audience = "dev" 的工具（例如示範韌體）不列在導覽列，首頁的工具列表排在最後並標成開發用，也列在 developers/ 頁。

頁面裡的站內連結一律是相對路徑，clearnet（anoni.net/esp32/）與 onion（esp32.<onion>/）掛在
不同的路徑也能用同一份。onion 那份把連到 anoni.net 的網址改成 onion 位址。頁面不載入任何
JavaScript、外部字型與第三方資源。模擬面板是例外，放在 demo/<工具>/frame/，由主機另外設定 CSP，
在 sandbox 的 iframe 裡執行，不能對外連線。

ipfs 那份給 anoni.net 的 IPFS 鏡像用（anoni-net/ipfs-mirror），組裝時放在鏡像的 /esp32/。鏡像是備援，
canonical、og 與 hreflang 指回 anoni.net，內文連到社群其他網站的連結改成鏡像裡的路徑。安裝頁與 ESP Web Tools
不放進鏡像：志工 pin 過的內容收不回來，讀者可能裝到有問題的舊韌體，所以連到安裝頁的連結指回 anoni.net。
閘道不送 CSP 標頭，這一份把 CSP 寫在頁面的 meta 裡。
"""
import argparse
import html
import importlib.util
import json
import re
import secrets
import shutil
import sys
import tempfile
import tomllib
import urllib.request
from pathlib import Path
from urllib.parse import urlparse

import markdown
from jinja2 import Environment, FileSystemLoader, StrictUndefined
from markupsafe import Markup, escape

import esp_web_tools_patch  # 同一個資料夾，uv run site/build.py 時在 sys.path 上

SITE = Path(__file__).resolve().parent
ROOT = SITE.parent
REPO_URL = "https://github.com/anoni-net/esp32"
ONION = "anoninetru5tflukgfaehun7q6khowgmymcff3gtk5oyesqazhmfxtyd.onion"
TARGETS = {
    "clearnet": {"base": "https://anoni.net/esp32/", "onion_location": f"http://esp32.{ONION}/", "rewrite": []},
    # 由長到短，子網域與路徑排在網域本身之前（同 anoni-net/www 的 site.toml）
    "onion": {"base": f"http://esp32.{ONION}/", "onion_location": "", "rewrite": [
        ("https://assets.anoni.net", f"http://{ONION}/assets"),
        ("https://anoni.net/esp32/", f"http://esp32.{ONION}/"),
        ("https://anoni.net/docs", f"http://docs.{ONION}"),
        ("https://anoni.net/gears", f"http://gears.{ONION}"),
        ("https://form.anoni.net", f"http://form.{ONION}"),
        ("https://anoni.net", f"http://{ONION}"),
    ]},
    "ipfs": {"base": "https://anoni.net/esp32/", "onion_location": f"http://esp32.{ONION}/", "rewrite": [], "mirror": True},
}
# IPFS 鏡像沒有收的網站，連結維持 clearnet（同 anoni-net/www 的 site.toml 的 [targets.ipfs]）
MIRROR_KEEP = re.compile(r"https://anoni\.net/(?:(?:gears|api)(?:[/?#]|$)|esp32/(?:zh-cn/|en/)?install/)")
# 鏡像的 CSP，對應 tools/nginx-esp32.conf 的兩組標頭。frame-ancestors 與 sandbox 寫在 meta 裡沒有作用，所以不列。
# 頁面留著 script-src 'self'：Cloudflare 會把頁尾的 email 換成同站的 script 解碼，擋下的話 email 顯示不出來
PAGE_CSP = ("default-src 'none'; script-src 'self'; style-src 'self'; img-src 'self'; connect-src 'none'; "
            "frame-src 'self'; base-uri 'none'; form-action 'none'")
FRAME_CSP = ("default-src 'none'; script-src 'unsafe-inline'; style-src 'unsafe-inline'; img-src data:; "
             "connect-src 'none'; base-uri 'none'; form-action 'none'")
UA = "anoni-esp32-site"
# 語系（同 anoni-net/www 的 site.toml）：正體中文是預設語系，掛在根目錄。順序同時是語言切換的順序
LANGS = [
    {"code": "zh-TW", "name": "正體中文", "html": "zh-Hant-TW", "og": "zh_TW", "prefix": "", "label": "正體"},
    {"code": "zh-CN", "name": "简体中文", "html": "zh-Hans", "og": "zh_CN", "prefix": "zh-cn/", "label": "简体"},
    {"code": "en", "name": "English", "html": "en", "og": "en_US", "prefix": "en/", "label": "EN"},
]
CJK = re.compile(r"[\u3000-\u303f\u3400-\u9fff\uff00-\uffef]")


def load_strings():
    return tomllib.loads((SITE / "strings.toml").read_text(encoding="utf-8"))


def source_hash(data: bytes) -> str:
    """譯文記下的原文雜湊（front matter 的 source、strings.toml 的 _source）"""
    import hashlib
    return hashlib.sha256(data).hexdigest()[:10]


def lang_span(fw):
    """韌體語系的名稱（正體中文、简体中文、English）用那個語系寫，標上 lang"""
    return Markup('<span lang="{}">{}</span>').format(fw["lang"], fw["label"])


def lang_list(firmware, sep):
    return Markup(sep).join(lang_span(f) for f in firmware)


def load_tools():
    tools = []
    for f in sorted(ROOT.glob("*/site.toml")):
        t = tomllib.loads(f.read_text(encoding="utf-8"))
        t["slug"] = f.parent.name
        t["dir"] = f.parent
        t["body"] = (f.parent / "site.md").read_text(encoding="utf-8")
        t["scenarios"] = load_scenarios(t)
        t.setdefault("audience", "all")
        # 網頁安裝的韌體，每個語系一份（[[firmware]]：lang、label、channel）。還沒寫的工具沿用 channel，只有正體中文
        fw = t.get("firmware") or ([{"lang": "zh-TW", "label": "正體中文", "channel": t["channel"]}] if t.get("channel") else [])
        t["firmware"] = fw
        t.setdefault("channel", fw[0]["channel"] if fw else None)
        tools.append(t)
    return sorted(tools, key=lambda t: t["order"])


def load_scenarios(tool):
    """面板測試與網站共用的虛構情境（例如 pocket-detector/tests/panel/scenarios.py）。"""
    demo = tool.get("demo")
    if not demo:
        return None
    path = tool["dir"] / demo["scenarios"]
    spec = importlib.util.spec_from_file_location(f"scenarios_{tool['slug'].replace('-', '_')}", path)
    mod = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(mod)
    return mod


def fetch_version(channel, offline):
    if offline or not channel:
        return None
    url = f"https://assets.anoni.net/{channel}/latest.json"
    try:
        # 加上隨機的查詢字串，避開 Cloudflare 快取的舊版本（同韌體的做法）
        req = urllib.request.Request(f"{url}?r={secrets.token_hex(4)}", headers={"User-Agent": UA})
        with urllib.request.urlopen(req, timeout=15) as r:
            j = json.load(r)
        return {"build": j["build"], "commit": j["commit"], "sha256": j["sha256"], "file": j["file"], "url": url}
    except Exception as e:  # 讀不到時頁面寫「暫時讀不到」，不讓整個建置失敗
        print(f"警告：讀不到 {url}（{e}）", file=sys.stderr)
        return None


def icon(name):
    """site/icons/ 的 SVG 內嵌進 HTML（同 anoni-net/www 的 icon()），不另外發請求，onion 版一樣可用。"""
    svg = (SITE / "icons" / f"{name}.svg").read_text(encoding="utf-8").strip()
    return Markup(svg.replace("<svg ", '<svg class="i" aria-hidden="true" focusable="false" ', 1))


def qr(url):
    """網址的 QR code，內嵌的 SVG。手機掃描後在手機上繼續看接下來的步驟（同 Tails 安裝指引的做法）。"""
    import segno
    return Markup(segno.make(url, error="m").svg_inline(scale=4, dark="#13232a", light="#ffffff", border=2,
                                                        svgclass="qr", omitsize=True))


def commit_in_repo(commit):
    """搬到這個 repo 之前建置的版本，commit 在這裡查不到，就不連到原始碼。"""
    import subprocess
    r = subprocess.run(["git", "-C", str(ROOT), "cat-file", "-e", f"{commit}^{{commit}}"], capture_output=True)
    return r.returncode == 0


class Site:
    def __init__(self, offline, pseudo=False):
        self.pseudo = pseudo
        self.tools = load_tools()
        self.env = Environment(loader=FileSystemLoader(SITE / "templates"), autoescape=True,
                               undefined=StrictUndefined, trim_blocks=True, lstrip_blocks=True)
        self.env.globals.update(icon=icon, qr=qr, lang_span=lang_span, lang_list=lang_list)
        self.strings = load_strings()
        # 正體中文一定建置。其他語系在 strings.toml 有那個表才建置，頁面與工具介紹頁也要都有翻譯（缺了建置失敗）。
        # --pseudo 時沒有翻譯的語系用正體中文的內容代替，只給開發時檢查路徑與版面用，不能部署
        self.langs = [L for L in LANGS if L["code"] == "zh-TW" or L["code"] in self.strings or pseudo]
        for L in self.langs:
            self.strings.setdefault(L["code"], self.strings["zh-TW"])
        self.stale = []  # 正體中文改過、譯文還沒跟上的檔案，--check 時列出來提醒
        self.check_strings()
        self._localized = {}
        # 每個發布通道讀一次 latest.json。工具的版本是它主要通道（第一個語系）的版本
        self.channel_versions = {}
        for t in self.tools:
            for ch in {t["channel"], *(f["channel"] for f in t["firmware"])} - {None}:
                if ch not in self.channel_versions:
                    v = fetch_version(ch, offline)
                    if v:
                        v["linked"] = commit_in_repo(v["commit"])
                    self.channel_versions[ch] = v

    # ---- 語系 ----

    def check_strings(self):
        keys = set(self.strings["zh-TW"])
        src = source_hash(json.dumps(self.strings["zh-TW"], ensure_ascii=False, sort_keys=True).encode())
        for L in self.langs[1:]:
            table = self.strings[L["code"]]
            if table is self.strings["zh-TW"]:
                continue
            have = set(table) - {"_source"}
            if have != keys:
                raise SystemExit(f"site/strings.toml：[{L['code']}] 的鍵跟 [zh-TW] 不同，"
                                 f"少了 {sorted(keys - have)}，多了 {sorted(have - keys)}")
            if table.get("_source") != src:
                self.stale.append(f"site/strings.toml 的 [{L['code']}]（正體中文目前是 _source = \"{src}\"）")

    def s_for(self, lang, root):
        """模板與頁面用的 s('鍵', 名稱=值)：這個語系的介面文字，{root}、{home}、{repo} 自動帶入。
        值裡有 < 的是 HTML，照原樣輸出；沒有的是純文字，跳脫之後才輸出（可以放進 alt、content 這類屬性）"""
        table = self.strings[lang["code"]]
        home = root + lang["prefix"]

        def s(key, **kw):
            if key not in table:
                raise SystemExit(f"site/strings.toml 沒有 {key}")
            kw.setdefault("root", root)
            kw.setdefault("home", home)
            kw.setdefault("repo", REPO_URL)
            v = table[key]
            return (Markup(v) if "<" in v else escape(v)).format(**kw)
        return s

    def loc(self, value, lang, where):
        """site.toml 的欄位：字串（只有正體中文）或 { zh-TW = …, en = … } 每個語系一份。"""
        code = lang["code"]
        if isinstance(value, dict):
            if code in value:
                return value[code]
            if self.pseudo or code == "zh-TW":
                return value["zh-TW"]
        elif code == "zh-TW" or self.pseudo:
            return value
        raise SystemExit(f"{where} 沒有 {code} 的翻譯，寫成 {{ zh-TW = …, {code} = … }}")

    def translated(self, src, lang, where):
        """譯文檔（site/pages/<語系>/x.md、<工具>/site.<語系>.md）：讀它的內容，順便比對 source 跟原文的雜湊。
        src 是正體中文的原文檔，回傳（front matter, 內文）。"""
        if lang["code"] == "zh-TW":
            return split_front(src.read_text(encoding="utf-8"), required=src.parent.name == "zh-TW")
        f = (SITE / "pages" / lang["code"] / src.name) if src.parent.name == "zh-TW" \
            else src.with_name(f"site.{lang['code']}.md")
        if not f.exists():
            if self.pseudo:
                return self.translated(src, LANGS[0], where)
            raise SystemExit(f"{where}：沒有 {f.relative_to(ROOT)}")
        meta, body = split_front(f.read_text(encoding="utf-8"), required=True)
        want = source_hash(src.read_bytes())
        msg = f"{f.relative_to(ROOT)}（原文 {src.relative_to(ROOT)} 目前是 source = \"{want}\"）"
        if meta.get("source") != want and msg not in self.stale:  # clearnet 與 onion 各讀一次
            self.stale.append(msg)
        return meta, body

    def tools_in(self, lang):
        """這個語系的工具清單：名稱、說明、硬體、OLED 說明與介紹頁內文換成翻譯，網頁安裝的韌體把同語系的排第一。"""
        code = lang["code"]
        if code not in self._localized:
            out = []
            for t in self.tools:
                where = f"{t['slug']}/site.toml"
                lt = dict(t)
                for k in ("name", "summary", "hardware"):
                    lt[k] = self.loc(t[k], lang, f"{where} 的 {k}")
                lt["oled"] = [dict(o, caption=self.loc(o["caption"], lang, f"{where} 的 [[oled]] caption"))
                              for o in t.get("oled", [])]
                lt["body"] = self.translated(t["dir"] / "site.md", lang, f"{t['slug']} 的介紹頁")[1]
                lt["firmware"] = sorted(t["firmware"], key=lambda f: f["lang"] != code)
                out.append(lt)
            self._localized[code] = out
        return self._localized[code]

    def user_tools(self, lang):
        """給一般使用者的工具，列在首頁與導覽列。"""
        return [t for t in self.tools_in(lang) if t["audience"] != "dev"]

    # ---- 頁面 ----

    def pages(self):
        """(語系, 語系底下的路徑, 模板, 內容)。每個語系的頁面都一樣，輸出在語系的 prefix 底下。"""
        for L in self.langs:
            yield from self.lang_pages(L)

    def lang_pages(self, L):
        S = self.s_for(L, "")
        tools = self.tools_in(L)
        # 首頁列出全部的工具，開發用的排在後面、用不同的樣式標出來。導覽列只放給一般使用者的工具
        yield L, "", "home.html.j2", {"title": S("site_name"), "description": S("site_desc"),
                                      "tools": self.user_tools(L) + [t for t in tools if t["audience"] == "dev"]}
        for t in tools:
            yield L, f"{t['slug']}/", "tool.html.j2", {"title": t["name"], "tool": t, "description": t["summary"],
                                                      "tool_md": t["body"]}
            if t["scenarios"]:
                yield L, f"demo/{t['slug']}/", "demo.html.j2", {
                    "title": S("demo_title", name=t["name"]), "tool": t, "description": S("demo_desc", name=t["name"]),
                    "scenarios": self.demo_scenarios(t, L)}
        # 安裝頁：install/ 選工具，install/<工具>/ 選語系並安裝。工具與語系變多時每一頁都還是短的
        yield L, "install/", "install.html.j2", {"title": S("nav_install"), "tools": tools, "description": S("install_desc")}
        for t in tools:
            if t.get("install") != "web":
                continue
            yield L, f"install/{t['slug']}/", "install_tool.html.j2", {
                "title": S("install_tool_title", name=t["name"]), "tool": t,
                "firmware": [self.firmware_info(t, f, L) for f in t["firmware"]],
                "esp_web_tools": esp_web_tools_patch.out_name(L["code"]),
                "description": S("it_desc", name=t["name"])}
        for p in sorted((SITE / "pages" / "zh-TW").glob("*.md")):
            meta, body = self.translated(p, L, f"site/pages/{p.name}")
            yield L, f"{p.stem}/", "page.html.j2", {"title": meta["title"], "lead": meta.get("lead", ""),
                                                    "description": meta.get("lead") or S("site_desc"),
                                                    "body_md": body, "tools": tools}

    def demo_scenarios(self, tool, lang):
        """模擬面板的情境（標題、說明與假資料），情境模組的 demo_for() 換成這個語系的版本"""
        mod = tool["scenarios"]
        if lang["code"] == "zh-TW" or not hasattr(mod, "demo_for"):
            return mod.DEMO
        return mod.demo_for(lang["code"])

    def panel_page(self, tool, lang):
        """模擬面板用的面板網頁：正體中文是原檔，其他語系用工具自己的翻譯（site.toml 的 [demo] translate，
        例如 pocket-detector/tools/i18n_lib.py 的 translate_panel()），跟那個語系的韌體裡的面板相同"""
        panel = (tool["dir"] / tool["demo"]["page"]).read_text(encoding="utf-8")
        if lang["code"] == "zh-TW" or not tool["demo"].get("translate"):
            return panel
        path = tool["dir"] / tool["demo"]["translate"]
        spec = importlib.util.spec_from_file_location(f"i18n_{tool['slug'].replace('-', '_')}", path)
        mod = importlib.util.module_from_spec(spec)
        spec.loader.exec_module(mod)
        page, missing = mod.translate_panel(panel, lang["code"], mod.load(mod.PANEL_CATALOG))
        if missing and not self.pseudo:
            raise SystemExit(f"{tool['slug']}：面板有 {len(missing)} 個片段沒有 {lang['code']} 的翻譯")
        return page

    def firmware_info(self, tool, fw, lang):
        """安裝按鈕要的資料。manifest.json 在 assets.anoni.net 快取 12 小時，網址帶那個通道韌體的 SHA-256，
        換版之後網址就不同。部署腳本在 latest.json 變動時重建網頁，網址跟著換。韌體檔名本身帶雜湊，內容不會變"""
        v = self.channel_versions.get(fw["channel"]) or {}
        return dict(fw, manifest=f"https://assets.anoni.net/{fw['channel']}/manifest.json?v={v.get('sha256', '')[:12] or '0'}",
                    build=v.get("build", ""), version_html=self.version_block(tool, lang, fw["channel"]))

    # ---- 內文 ----
    # 內文裡的 {root} 是這個語系首頁的相對路徑（站內頁面的連結），{static:檔名} 與截圖才用網站根目錄

    def page_md(self, text, lang, root):
        home = root + lang["prefix"]
        out = self.md(text, lang, root, None)
        out = re.sub(r"(<p>)?<!-- versions -->(</p>)?",
                     lambda m: "".join(f'<h3>{html.escape(t["name"])}</h3>{self.version_block(t, lang)}'
                                       for t in self.tools_in(lang) if t.get("channel")), out)
        out = re.sub(r"(<p>)?<!-- devtools -->(</p>)?", lambda m: self.devtools(lang, home), out)
        return out

    def devtools(self, lang, home):
        S = self.s_for(lang, "")
        items = "".join(f'<li class="card cat-dev"><p class="tag">{S("tag_dev")}</p><h3><a href="{home}{t["slug"]}/">{html.escape(t["name"])}</a></h3>'
                        f'<p>{html.escape(t["summary"])}</p><p class="meta">{S("needs_pio", hardware=t["hardware"])}</p>'
                        f'<p class="more"><a href="#build">{S("link_build")}</a></p></li>'
                        for t in self.tools_in(lang) if t["audience"] == "dev")
        return f'<ul class="cards">{items}</ul>'

    def md(self, text, lang, root, tool):
        home = root + lang["prefix"]
        out = markdown.markdown(text, extensions=["tables", "fenced_code", "attr_list"], output_format="html")
        if tool:
            out = re.sub(r"(<p>)?<!-- shot ([\w-]+) -->(</p>)?", lambda m: self.shot(tool, m.group(2), lang, root), out)
            out = re.sub(r"(<p>)?<!-- demo -->(</p>)?", lambda m: self.demo_button(tool, lang, home), out)
            out = re.sub(r"(<p>)?<!-- install -->(</p>)?", lambda m: self.install_button(tool, lang, home), out)
            out = re.sub(r"(<p>)?<!-- version -->(</p>)?", lambda m: self.version_block(tool, lang), out)
            out = re.sub(r"(<p>)?<!-- oled -->(</p>)?", lambda m: self.oled(tool, lang, root), out)
        # {static:檔名}：static/ 底下的檔案，網址帶內容的雜湊（同模板的 asset()）
        out = re.sub(r"\{static:([\w./-]+)\}", lambda m: f"{root}static/{m.group(1)}?v={self.static_v(m.group(1))}", out)
        # 表格包一層，窄螢幕時可以左右捲動
        out = out.replace("<table>", '<div class="table"><table>').replace("</table>", "</table></div>")
        return out.replace("{root}", home)

    def scenario(self, tool, key, lang):
        for s in self.demo_scenarios(tool, lang):
            if s["key"] == key:
                return s
        raise SystemExit(f"{tool['slug']}/site.md：沒有 {key} 這個情境")

    @staticmethod
    def file_v(path):
        """圖片網址的版本參數：檔案內容的雜湊，重新產生之後網址就不同，不會用到快取的舊圖。"""
        import hashlib
        return hashlib.sha256(path.read_bytes()).hexdigest()[:10] if path.exists() else "0"

    def shot_url(self, tool, key, lang, root):
        """模擬面板的截圖（site/shots.py 產生）：正體中文在 <工具>/site/shots/，其他語系在 shots/<語系>/"""
        sub = "" if lang["code"] == "zh-TW" else lang["code"] + "/"
        f = tool["dir"] / "site" / "shots" / f"{sub}{key}.png"
        if not f.exists():
            if not self.pseudo:
                raise SystemExit(f"沒有 {f.relative_to(ROOT)}，執行 uv run site/shots.py")
            sub, f = "", tool["dir"] / "site" / "shots" / f"{key}.png"
        return f"{root}shots/{tool['slug']}/{sub}{key}.png?v={self.file_v(f)}"

    def shot(self, tool, key, lang, root):
        S = self.s_for(lang, root)
        s = self.scenario(tool, key, lang)
        return (f'<figure class="phone"><a href="{root}{lang["prefix"]}demo/{tool["slug"]}/#{key}">'
                f'<img src="{self.shot_url(tool, key, lang, root)}" width="390" height="844" alt="{S("shot_alt", title=s["title"], desc=s["desc"])}" loading="lazy"></a>'
                f'<figcaption>{S("shot_caption", title=s["title"])}</figcaption></figure>')

    def oled(self, tool, lang, root):
        S = self.s_for(lang, root)
        items = "".join(f'<figure><img src="{root}oled/{tool["slug"]}/{html.escape(o["file"])}'
                        f'?v={self.file_v(tool["dir"] / "site" / "oled" / o["file"])}" width="512" height="256" '
                        f'alt="{S("oled_alt", caption=o["caption"])}" loading="lazy"><figcaption>{html.escape(o["caption"])}</figcaption></figure>'
                        for o in tool.get("oled", []))
        return f'<div class="oled">{items}</div>'

    def demo_button(self, tool, lang, home):
        return f'<p class="actions"><a class="btn" href="{home}demo/{tool["slug"]}/">{self.s_for(lang, "")("demo_button")}</a></p>'

    def install_button(self, tool, lang, home):
        return f'<p class="actions"><a class="btn solid" href="{home}install/{tool["slug"]}/">{self.s_for(lang, "")("install_go")}</a></p>'

    def version_block(self, tool, lang, channel=None):
        S = self.s_for(lang, "")
        channel = channel or tool["channel"]
        v = self.channel_versions.get(channel)
        if not v:
            return f'<p class="note">{S("ver_unavailable")}</p>'
        commit = html.escape(v["commit"])
        src = (f'<a href="{REPO_URL}/tree/{commit}">{commit}</a>' if v["linked"] else S("ver_old_commit", commit=v["commit"]))
        return ('<dl class="version">'
                f'<dt>{S("ver_build")}</dt><dd>{html.escape(v["build"])}</dd>'
                f'<dt>commit</dt><dd>{src}</dd>'
                f'<dt>SHA-256</dt><dd><code>{html.escape(v["sha256"])}</code></dd>'
                f'<dt>{S("ver_file")}</dt><dd><a href="https://assets.anoni.net/{channel}/{html.escape(v["file"])}">{html.escape(v["file"])}</a></dd>'
                '</dl>')

    @staticmethod
    def static_v(name):
        """static/ 底下檔案的版本參數（同 anoni-net/www 的 asset()）：每個檔案各自的內容雜湊，改了哪個檔案
        就只換那個網址。ESP Web Tools 的入口檔會再載入同一個資料夾的其他檔案，用整個資料夾的雜湊。
        各語系的 esp-web-tools-<語系>/ 是建置時從 esp-web-tools/ 產生的，用同一份原始檔與修改程式的雜湊。"""
        import hashlib
        if name.startswith("esp-web-tools"):
            src = SITE / "static" / "esp-web-tools"
            files = sorted(x for x in src.iterdir() if x.is_file()) + [SITE / "esp_web_tools_patch.py"]
        else:
            files = [SITE / "static" / name]
        return hashlib.sha256(b"".join(x.read_bytes() for x in files)).hexdigest()[:10]

    def og_image(self, cfg, lang):
        """分享卡（site/shots.py 產生）：正體中文 og.png，其他語系 og-<語系>.png"""
        name = "og.png" if lang["code"] == "zh-TW" else f"og-{lang['code'].lower()}.png"
        if not (SITE / "static" / name).exists():
            if not self.pseudo:
                raise SystemExit(f"沒有 site/static/{name}，執行 uv run site/shots.py")
            name = "og.png"
        return f"{cfg['base']}static/{name}?v={self.static_v(name)}"

    def render(self, tpl, lang, rel, root, cfg, target, **ctx):
        path = rel if rel == "404.html" else lang["prefix"] + rel
        S = self.s_for(lang, root)
        # 內文在這裡才轉成 HTML：連結要用這一頁的 root
        if "body_md" in ctx:
            ctx["html_body"] = self.page_md(ctx.pop("body_md"), lang, root)
        if "tool_md" in ctx:
            ctx["html_body"] = self.md(ctx.pop("tool_md"), lang, root, ctx["tool"])
        page = self.env.get_template(tpl).render(
            root=root, home=root + lang["prefix"], rel=rel, path=path, L=lang, s=S,
            alternates=[(other, root + other["prefix"] + ("" if rel == "404.html" else rel)) for other in self.langs],
            base=cfg["base"], onion_location=cfg["onion_location"] and cfg["onion_location"] + path,
            repo=REPO_URL, target=target, nav_tools=self.user_tools(lang),
            shot_url=lambda t, key: self.shot_url(t, key, lang, root),
            asset=lambda name: f"{root}static/{name}?v={self.static_v(name)}",
            og_image=self.og_image(cfg, lang), csp=PAGE_CSP if cfg.get("mirror") else "", **ctx)
        for old, new in cfg["rewrite"]:
            page = page.replace(old, new)
        if cfg.get("mirror"):
            page = self.mirror_links(page, root, cfg["base"])
        return path, page

    def mirror_links(self, page, root, base):
        """IPFS 鏡像：<body> 裡連到 anoni.net 的連結改成鏡像根目錄的路徑，連到安裝頁的站內連結指回 anoni.net。
        <head> 給搜尋引擎與社群平台讀的完整網址不動。"""
        head, mark, body = page.partition("<body")
        body = re.sub(r'\b(href|src)="(https://anoni\.net/[^"]*)"',
                      lambda m: m[0] if MIRROR_KEEP.match(m[2]) else f'{m[1]}="{m[2].removeprefix("https://anoni.net")}"', body)
        for L in self.langs:
            body = body.replace(f'href="{root}{L["prefix"]}install/', f'href="{base}{L["prefix"]}install/')
        return head + mark + body

    def build(self, out, target):
        cfg = TARGETS[target]
        prefix = urlparse(cfg["base"]).path
        if out.exists():
            shutil.rmtree(out)
        out.mkdir(parents=True)
        mirror = cfg.get("mirror", False)
        shutil.copytree(SITE / "static", out / "static",
                        ignore=shutil.ignore_patterns("esp-web-tools") if mirror else None)
        # ESP Web Tools：一般安裝不清除 flash、對話框翻成各語系（site/esp_web_tools_patch.py），每個語系一份
        for L in [] if mirror else self.langs:
            d = out / "static" / esp_web_tools_patch.out_name(L["code"])
            if not d.exists():
                shutil.copytree(SITE / "static" / "esp-web-tools", d)
            patch_problems = esp_web_tools_patch.apply(d, L["code"], fallback="zh-TW" if self.pseudo else None)
            if patch_problems:
                raise SystemExit("\n".join(patch_problems))
        sitemap = []
        for L, rel, tpl, ctx in self.pages():
            if mirror and rel.startswith("install/"):
                continue
            path, page = self.render(tpl, L, rel, "../" * (L["prefix"] + rel).count("/"), cfg, target, **ctx)
            dest = out / path / "index.html"
            dest.parent.mkdir(parents=True, exist_ok=True)
            dest.write_text(page, encoding="utf-8")
            sitemap.append(cfg["base"] + path)
        # 404 放在根目錄，由 nginx 的 error_page 送出，任何深度的網址都可能用到，連結用絕對路徑。
        # 每個語系寫在同一頁（同 anoni-net/www）
        zh = self.langs[0]
        messages = [{"L": L, "s": self.s_for(L, prefix), "home": prefix + L["prefix"], "tools": self.tools_in(L)}
                    for L in self.langs]
        _, page = self.render("404.html.j2", zh, "404.html", prefix, cfg, target,
                              title=self.s_for(zh, prefix)("nf_title"), description=self.s_for(zh, prefix)("site_desc"),
                              messages=messages)
        (out / "404.html").write_text(page, encoding="utf-8")
        # 鏡像的 canonical 指回 anoni.net，不另外給 sitemap
        if not mirror:
            (out / "sitemap.xml").write_text(
                '<?xml version="1.0" encoding="UTF-8"?>\n<urlset xmlns="http://www.sitemaps.org/schemas/sitemap/0.9">\n'
                + "".join(f"<url><loc>{html.escape(u)}</loc></url>\n" for u in sitemap) + "</urlset>\n", encoding="utf-8")
        # clearnet 的 robots.txt 在 anoni.net 的根目錄，由 anoni-net/www 產生，列出這裡的 sitemap。
        # onion 這側網站在子網域的根目錄，自己產生（同 anoni-net/news）
        if target == "onion":
            (out / "robots.txt").write_text(f"User-agent: *\nAllow: /\nSitemap: {cfg['base']}sitemap.xml\n", encoding="utf-8")
        for t in self.tools:
            for kind in ("shots", "oled"):
                src = t["dir"] / "site" / kind
                if src.exists():
                    shutil.copytree(src, out / kind / t["slug"])
            if t["scenarios"]:
                for L in self.langs:
                    self.build_frames(t, L, out / L["prefix"] / "demo" / t["slug"] / "frame", cfg["rewrite"],
                                      FRAME_CSP if mirror else "")

    def build_frames(self, tool, lang, out, rewrite=(), csp=""):
        """模擬面板：這個語系的面板網頁，fetch 換成回傳情境的假資料。面板裡的網址（例如手機下載韌體的
        assets.anoni.net）跟一般頁面一樣換成 onion 那側的網址，模擬面板本身不對外連線。
        主機用標頭送 CSP，IPFS 鏡像的閘道不送，csp 有值時寫在頁面的 meta 裡。"""
        out.mkdir(parents=True, exist_ok=True)
        panel = self.panel_page(tool, lang)
        marker = "<script>\nconst $"
        if marker not in panel:
            raise SystemExit(f"{tool['demo']['page']} 裡找不到插入點 {marker!r}")
        for s in self.demo_scenarios(tool, lang):
            script = tool["scenarios"].demo_script(s) if lang["code"] == "zh-TW" else tool["scenarios"].demo_script(s, lang=lang["code"])
            page = panel.replace(marker, script + marker, 1)
            meta = f'\n<meta http-equiv="Content-Security-Policy" content="{csp}">' if csp else ""
            page = page.replace("<head>", f'<head>{meta}\n<meta name="robots" content="noindex">', 1)
            for old, new in rewrite:
                page = page.replace(old, new)
            (out / f"{s['key']}.html").write_text(page, encoding="utf-8")


def split_front(text, required=True):
    """頁面開頭的 +++ 區塊是 TOML。頁面要有 title，譯文要有 source（翻譯時原文的雜湊）"""
    m = re.match(r"\+\+\+\n(.*?)\n\+\+\+\n", text, re.S)
    if not m:
        if not required:
            return {}, text
        raise SystemExit("頁面開頭要有 +++ 包住的 front matter")
    return tomllib.loads(m.group(1)), text[m.end():]


def check(out, target, langs, pseudo=False):
    """站內連結都要找得到檔案，onion 那份不能有 clearnet 的 anoni.net 網址，頁面不載入外部資源。
    譯文的頁面：英文不能有中文字，簡體中文不能有正體字（site/trad_chars.txt），標了 lang 的元素（語言切換、
    韌體語系的名稱）不算。--pseudo 的語系內容是正體中文，不檢查用字。ipfs 那份另外檢查安裝頁沒有放進去、
    連結都改寫過、每一頁都有 CSP、canonical 指回 anoni.net。"""
    problems = []
    mirror = TARGETS[target].get("mirror", False)
    if mirror:
        problems += [f"{target}/{p.relative_to(out)}：安裝頁與 ESP Web Tools 不放進鏡像"
                     for pattern in ("install", "*/install", "static/esp-web-tools*") for p in out.glob(pattern)]
    prefix = urlparse(TARGETS[target]["base"]).path
    by_prefix = {L["prefix"].rstrip("/"): L for L in langs if L["prefix"]}
    trad = set((SITE / "trad_chars.txt").read_text(encoding="utf-8").strip()) if (SITE / "trad_chars.txt").exists() else set()
    if not trad and not pseudo and any(L["code"] == "zh-CN" for L in langs):
        problems.append("沒有 site/trad_chars.txt，簡體中文頁面的正體字檢查不能執行")
    for f in out.rglob("*.html"):
        rel = f.relative_to(out)
        text = f.read_text(encoding="utf-8")
        frame = "frame" in rel.parts
        lang = by_prefix.get(rel.parts[0]) if len(rel.parts) > 1 else None
        parts = rel.parts[1:] if lang else rel.parts
        if lang and not frame and not pseudo:
            body = re.sub(r'<(\w+)\b[^>]*\blang="(?!' + re.escape(lang["html"]) + r')[^"]*"[^>]*>.*?</\1>', "", text, flags=re.S)
            # script、註解與連結的網址不算（連到只有中文的 README 錨點，網址裡會有中文字）
            body = re.sub(r'<script\b.*?</script>|<!--.*?-->|\shref="[^"]*"', "", body, flags=re.S)
            if lang["code"] == "en" and CJK.search(body):
                problems.append(f"{target}/{rel}：英文頁面有中文字：{CJK.search(body).group(0)}")
            if lang["code"] == "zh-CN" and (bad := sorted({c for c in body if c in trad})):
                problems.append(f"{target}/{rel}：簡體中文頁面有正體字：{''.join(bad)}")
        if mirror:
            head, _, body = text.partition("<body")
            if f'http-equiv="Content-Security-Policy" content="{FRAME_CSP if frame else PAGE_CSP}"' not in head:
                problems.append(f"{target}/{rel}：沒有 CSP")
            if not frame:
                if rel.name != "404.html" and f'rel="canonical" href="{TARGETS[target]["base"]}' not in head:
                    problems.append(f"{target}/{rel}：canonical 沒有指向 {TARGETS[target]['base']}")
                problems += [f"{target}/{rel}：連結沒有改寫 {url}"
                             for url in re.findall(r'\b(?:href|src)="(https://anoni\.net[^"]*)"', body) if not MIRROR_KEEP.match(url)]
        if not frame:
            # 只允許安裝頁載入站內的 ESP Web Tools（CSP 是 script-src 'self'），不能有 inline 的 script、事件與 style
            scripts = re.findall(r"<script\b[^>]*>", text)
            if any(not re.search(r'type="module" src="[./]*static/esp-web-tools(-[a-z-]+)?/install-button\.js(\?v=\w+)?"', s) for s in scripts) \
                    or re.search(r"<script\b[^>]*>[^<]", text) or re.search(r'\son[a-z]+=|style="', text):
                problems.append(f"{target}/{rel}：頁面有 inline 的 script、事件或 style，CSP 會擋下")
            if scripts and not (parts[0] == "install" and len(parts) == 3):
                problems.append(f"{target}/{rel}：只有各工具的安裝頁（install/<工具>/）可以載入 script")
            for m in re.finditer(r'(?:href|src)="([^"]+)"', text):
                url = html.unescape(m.group(1))
                if re.match(r"(https?:|mailto:)", url):
                    # canonical、hreflang 與一般連結不算，樣式、圖示、圖片、script、iframe 才算載入
                    if re.search(r'<(img|script|iframe|link(?![^>]*rel="(?:canonical|alternate)"))\b[^>]*(?:href|src)="'
                                 + re.escape(m.group(1)) + '"', text):
                        problems.append(f"{target}/{rel}：載入外部資源 {url}")
                    continue
                if url.startswith("#"):
                    continue
                if url.startswith("/"):
                    # 404 頁用絕對路徑，要在這個網站的路徑底下
                    if mirror and not url.startswith(prefix):
                        continue  # 鏡像裡的其他網站，組裝時才放在一起
                    if not url.startswith(prefix):
                        problems.append(f"{target}/{rel}：連到網站以外的路徑 {url}")
                        continue
                    url = str(out / url[len(prefix):])
                path = (f.parent / url.split("#")[0].split("?")[0]).resolve()
                if path.is_dir():
                    path = path / "index.html"
                if not path.exists():
                    problems.append(f"{target}/{rel}：找不到 {url}")
        if target == "onion" and re.search(r"https://([a-z0-9-]+\.)?anoni\.net", text):
            problems.append(f"{target}/{rel}：onion 版本還有 anoni.net 的 clearnet 網址")
    return problems


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--out", type=Path)
    ap.add_argument("--check", action="store_true")
    ap.add_argument("--offline", action="store_true")
    ap.add_argument("--pseudo", action="store_true", help="還沒有翻譯的語系用正體中文的內容建置，只給開發時檢查路徑與版面")
    a = ap.parse_args()
    site = Site(a.offline, a.pseudo)
    tmp = tempfile.TemporaryDirectory() if a.check and not a.out else None
    base = Path(tmp.name) if tmp else (a.out or SITE / "public")
    problems = []
    for target in TARGETS:
        site.build(base / target, target)
        problems += check(base / target, target, site.langs, a.pseudo)
    notice = None
    if a.check:
        import layout_check
        pages = [L["prefix"] + rel for L, rel, _, _ in site.pages()] + ["404.html"]
        layout_problems, notice = layout_check.run(base / "clearnet", pages, SITE / ".cache" / "screenshots", prefix="esp32")
        problems += layout_problems
    # 只提醒，不讓建置失敗：改一個字就卡住部署不划算
    if site.stale and not a.pseudo:
        print(f"提醒：{len(site.stale)} 份譯文的原文改過了，翻譯跟上之後把 source 改成目前的值：")
        for s in site.stale:
            print(f"  {s}")
    for p in problems:
        print(p, file=sys.stderr)
    if problems:
        sys.exit(f"有 {len(problems)} 個問題")
    if notice:
        print(notice)
    print("已產生 " + "、".join(f"{base}/{target}" for target in TARGETS))


if __name__ == "__main__":
    main()
