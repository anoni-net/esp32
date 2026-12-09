#!/usr/bin/env python3
"""實機測試：板子接在電腦上，經由序列埠送指令、檢查輸出。

    python3 -I tests/hil/run_hil.py --port /dev/cu.usbmodemXXXX            # 基本項目（含巡查），約 4 分鐘
    python3 -I tests/hil/run_hil.py --port /dev/cu.usbmodemXXXX --update   # 先改接收測試版、從網址更新
    python3 -I tests/hil/run_hil.py --port /dev/cu.usbmodemXXXX --long     # 加上房間檢查、假警示與自動發聲、OTA 自我測試，約 12 分鐘

要用 PlatformIO 的 Python（有 pyserial），例如 ~/.local/share/uv/tools/platformio/bin/python。

注意：
- 一定要指定 --port，不會自己挑。打開序列埠會讓板子重新開機，另一個程式佔著的板子（例如正在記錄的
  那塊）不要拿來測
- 不做破壞性的操作：不恢復原廠設定、不刪記錄。會改的設定（門檻、自動發聲、Wi-Fi 移動判斷、巡查）測完改回原樣。--update 會讓板子改成
  接收測試版，這是開發用的板子該有的設定，不會改回去
- 打記號與假追蹤器會留在板子的警示歷史與 flash 記錄裡，標籤是 HIL- 開頭、位址是 fa:ke:00:00:00:01。
  巡查的測試在巡查紀錄留下一筆，不刪除
- 巡查的測試打開巡查時自動讓它響，--long 的假警示暫時打開自動發聲，附近響得起來的真的追蹤器
  也可能響，每響一個偵測停 5 到 20 秒
- 序列埠的完整輸出寫在 tests/hil/results/（不進版控，裡面有附近裝置的位址）
- 沒有 Wi-Fi 時，網路相關的項目記成略過，不算通過

全部沒有失敗時，把板子開機印出的建置時間寫進 tests/hil/results/passed.tsv。tools/promote_firmware.sh
只推這個檔案裡有的建置時間，所以要用 --update 讓板子從測試通道裝上要推的那個版本再測。
"""
import argparse
import json
import re
import sys
import threading
import time
import urllib.request
from datetime import datetime
from pathlib import Path

RESULTS = Path(__file__).resolve().parent / "results"
# 各語系的韌體從自己的通道更新（publish*.env、pocket_detector.ino 的 NETUPDATE_URL_*）。
# 板子是哪個語系看狀態 JSON 的 lang
CHANNELS = {"zh-TW": "esp32-tracker", "zh-CN": "esp32-tracker-zh-cn", "en": "esp32-tracker-en"}
sys.path.insert(0, str(Path(__file__).resolve().parents[2] / "tools"))
import i18n_lib  # noqa: E402


def no_wifi_markers():
    """沒有 Wi-Fi 時的訊息開頭（各語系）。這兩種失敗記成略過，不算韌體的問題"""
    out = ["附近沒有", "連不上 Wi-Fi"]
    for e in i18n_lib.load(i18n_lib.FW_CATALOG):
        if e["tw"].startswith(("附近沒有 Wi-Fi", "連不上 Wi-Fi")):
            out += [e[k].split("%")[0].strip() for k in ("cn", "en") if e.get(k)]
    return [m for m in out if m]
FAKE_ADDR = "fa:ke:00:00:00:01"
BUILD_RE = re.compile(r"^BUILD,(.+?),([\w?]+),(\S+)$")
READY_RE = re.compile(r"長按 BOOT 2 秒開啟手機連線")


class Board:
    """讀取執行緒把每一行收進 lines，wait() 從指定的位置往後找"""

    def __init__(self, port, log, reset_cmd=None):
        import serial  # PlatformIO 的 Python 有 pyserial
        self.s = serial.Serial()
        self.s.port, self.s.baudrate, self.s.timeout = port, 115200, 0.2
        self.s.dtr = False  # DTR 低、RTS 低：GPIO0 不拉低，不會進燒錄模式
        self.s.rts = False
        self.s.open()
        self.log, self.reset_cmd = log, reset_cmd
        self.lines, self.lock, self.alive = [], threading.Lock(), True
        threading.Thread(target=self._read, daemon=True).start()

    def _read(self):
        buf = b""
        while self.alive:
            try:
                d = self.s.read(4096)
            except Exception:
                break
            if not d:
                continue
            buf += d
            while b"\n" in buf:
                raw, buf = buf.split(b"\n", 1)
                line = raw.decode("utf-8", "replace").rstrip("\r")
                with self.lock:
                    self.lines.append(line)
                self.log.write(f"{time.strftime('%H:%M:%S')} {line}\n")
                self.log.flush()

    def mark(self):
        with self.lock:
            return len(self.lines)

    def send(self, cmd):
        self.log.write(f"{time.strftime('%H:%M:%S')} >>> {cmd}\n")
        self.s.write((cmd + "\n").encode())

    def reset(self):
        """拉一下 EN（RTS）重新開機"""
        if self.reset_cmd:
            self.send(self.reset_cmd)
            return
        self.s.rts = True
        time.sleep(0.15)
        self.s.rts = False

    def wait(self, pattern, timeout, since):
        rx = re.compile(pattern) if isinstance(pattern, str) else pattern
        end = time.time() + timeout
        i = since
        while time.time() < end:
            with self.lock:
                new = self.lines[i:]
            for k, line in enumerate(new):
                m = rx.search(line)
                if m:
                    return m, i + k + 1
            i += len(new)
            time.sleep(0.1)
        return None, i

    def ask(self, cmd, pattern, timeout=8):
        at = self.mark()
        self.send(cmd)
        m, _ = self.wait(pattern, timeout, at)
        return m

    def ask_json(self, cmd, prefix, timeout=8):
        m = self.ask(cmd, r"^" + re.escape(prefix), timeout)
        if not m:
            return None
        try:
            return json.loads(m.string)
        except ValueError:
            return None

    def close(self):
        self.alive = False
        time.sleep(0.3)
        self.s.close()


class Run:
    def __init__(self, board):
        self.b, self.results, self.build, self.part, self.rev = board, [], None, None, None
        self.update_ok = False  # 從測試通道更新、新版本身也讀得到測試通道
        self.label = "HIL-" + datetime.now().strftime("%m%d%H%M%S")

    def rec(self, name, status, detail=""):
        self.results.append((name, status, detail))
        print(f"{ {'pass': '通過', 'fail': '失敗', 'skip': '略過'}[status] } {name}" + (f"：{detail}" if detail else ""),
              flush=True)
        return status == "pass"

    def boot(self, name="開機"):
        at = self.b.mark()
        self.b.reset()
        m, i = self.b.wait(BUILD_RE, 30, at)
        if not m:
            return self.rec(name, "fail", "30 秒內沒有 BUILD 行")
        self.build, self.part, self.rev = m.group(1), m.group(2), m.group(3)
        if not self.b.wait(READY_RE, 30, i)[0]:
            return self.rec(name, "fail", "開機沒有完成")
        time.sleep(1.5)
        return self.rec(name, "pass", f"{self.rev}，建置於 {self.build}，{self.part}")

    def status(self):
        return self.b.ask_json("json", '{"scan"', 10)

    # ---- 項目 ----

    def t_status(self):
        j = self.status()
        if not j:
            return self.rec("狀態 JSON", "fail", "json 指令沒有回傳可以解析的 JSON")
        need = ["scan", "trk", "build", "rev", "lang", "netState", "autoupd", "testchan", "roomState", "interval", "duration"]
        miss = [k for k in need if k not in j]
        if miss:
            return self.rec("狀態 JSON", "fail", "少了欄位 " + "、".join(miss))
        if j["build"] != self.build:
            return self.rec("狀態 JSON", "fail", f"建置時間跟 BUILD 行不同：{j['build']}")
        return self.rec("狀態 JSON", "pass")

    def netupdate(self, timeout=120):
        """送 netupdate，傳回 (結果, 說明, 讀的網址, 結果之後的行號)。結果是 done、latest、fail、nowifi 或 None"""
        at = self.b.mark()
        self.b.send("netupdate")
        m, i = self.b.wait(r"^OTA,\d+,net_(done|latest|fail),?(.*)$|^先用 netwifi", timeout, at)
        start = self.b.wait(r"^OTA,\d+,net_start,(\S+)", 0.5, at)[0]
        url = start.group(1) if start else ""
        if not m:
            return None, "", url, i
        if m.group(0).startswith("先用 netwifi"):
            return "nowifi", "", url, i
        return m.group(1), m.group(2), url, i

    def t_update(self):
        name = "從測試通道更新"
        if not self.b.ask("channel test", r"^OTA,\d+,channel_test"):
            return self.rec("改接收測試版", "fail", "沒有 channel_test")
        self.rec("改接收測試版", "pass")
        lang = (self.status() or {}).get("lang", "zh-TW")
        test_dir = CHANNELS.get(lang, CHANNELS["zh-TW"]) + "-test/"
        try:
            req = urllib.request.Request(f"https://assets.anoni.net/{test_dir}latest.json?r={time.time_ns()}", headers={"User-Agent": "anoni-tracker-hil"})
            remote = json.loads(urllib.request.urlopen(req, timeout=15).read())
        except Exception as e:
            return self.rec(name, "skip", f"電腦讀不到測試通道：{e}")
        kind, msg, url, i = self.netupdate()
        if kind is None:
            return self.rec(name, "fail", "120 秒內沒有結果")
        if kind == "nowifi":
            return self.rec(name, "skip", "板子沒有設定更新用的 Wi-Fi")
        if not url.endswith("/" + test_dir):
            return self.rec(name, "fail", f"讀的不是 {lang} 的測試通道：{url or '沒有 net_start'}")
        if kind == "fail":
            if any(m in msg for m in no_wifi_markers()):
                return self.rec(name, "skip", msg)
            return self.rec(name, "fail", msg)
        if kind == "done":
            m2, i2 = self.b.wait(BUILD_RE, 60, i)
            if not m2:
                return self.rec(name, "fail", "下載完成後 60 秒內沒有重新開機")
            self.build, self.part, self.rev = m2.group(1), m2.group(2), m2.group(3)
            self.b.wait(READY_RE, 30, i2)
            time.sleep(1.5)
        if self.build != remote["build"]:
            return self.rec(name, "fail" if kind == "done" else "skip",
                            f"板子是 {self.build}，測試通道是 {remote['build']}（用 USB 燒的較新版本不能推正式版）")
        self.rec(name, "pass", f"{'下載並換上' if kind == 'done' else '已經是'} {remote['commit']}")
        # 換上的新版本自己的更新程式也要能讀測試通道，回報已經是最新版
        kind2, msg2, url2, _ = self.netupdate()
        if kind2 != "latest" or not url2.endswith("/" + test_dir):
            return self.rec("新版的網址更新", "fail", f"{kind2}：{msg2 or url2}")
        self.update_ok = True
        return self.rec("新版的網址更新", "pass", "已經是最新版")

    def t_auto(self):
        """自動更新照條件檢查一次。延後的條件（有警示、手機連著熱點）成立時不會有結果，記成略過"""
        name = "自動更新"
        was = (self.status() or {}).get("autoupd", False)
        self.b.send("autoupdate on")  # 連續沒有網路時只記一次，先重新打開讓結果一定會印出來
        time.sleep(0.5)
        at = self.b.mark()
        self.b.send("autoupdate now")
        try:
            return self.auto_result(name, at, 120)
        finally:
            if not was:
                self.b.send("autoupdate off")

    def auto_result(self, name, at, timeout):
        """等自動更新檢查的結果。自動安裝時等重新開機，記下新的建置"""
        m, i = self.b.wait(r"^OTA,\d+,auto_(latest|done|fail|nonet),?(.*)$", timeout, at)
        if not m:
            return self.rec(name, "skip", f"{timeout} 秒內沒有檢查（可能有警示或手機連著熱點而延後）")
        kind, msg = m.group(1), m.group(2)
        if kind == "done":
            m2, i2 = self.b.wait(BUILD_RE, 60, i)
            ok = self.b.wait(r"^OTA,0,auto_ok", 10, i2)[0] if m2 else None
            if not ok:
                return self.rec(name, "fail", "自動安裝後沒有 auto_ok")
            self.build, self.part, self.rev = m2.group(1), m2.group(2), m2.group(3)
            self.b.wait(READY_RE, 30, i2)
            time.sleep(1.5)
            return self.rec(name, "pass", "自動安裝並重新開機")
        if kind == "nonet":
            return self.rec(name, "skip", msg)
        return self.rec(name, "pass" if kind == "latest" else "fail", msg)

    def t_fake(self):
        j = self.status() or {}
        wait = 2 * (j.get("interval", 15) + j.get("duration", 5)) + 10
        self.b.send("fake on")
        end, found = time.time() + wait, False
        while time.time() < end and not found:
            time.sleep(5)
            s = self.status() or {}
            found = any(t.get("addr") == FAKE_ADDR for t in s.get("trk", []))
        self.b.send("fake off")
        return self.rec("假追蹤器出現在清單", "pass" if found else "fail", "" if found else f"{wait} 秒內沒出現")

    PATROLSTAT_RE = re.compile(r"^PATROLSTAT,([01]),([01]),(\d+),(\d+),(\d+),(-?\d+|none),(\d+),([01]),(-?\d+),(-?\d+)$")

    def patrol_stat(self):
        """序列埠 patrol status 的摘要（不含位址）"""
        m = self.b.ask("patrol status", self.PATROLSTAT_RE, 8)
        if not m:
            return None
        g = m.groups()
        return {"on": g[0] == "1", "sound": g[1] == "1", "seen": int(g[2]), "rang": int(g[3]), "rows": int(g[4]),
                "fake": None if g[5] == "none" else int(g[5]), "records": int(g[6]), "running": g[7] == "1",
                "up": int(g[8]), "rec_rang": int(g[9])}

    def t_patrol(self):
        """巡查模式：掃描間隔改成 15 秒、巡查清單與巡查紀錄、巡查中延後自動更新，
        巡查時自動讓它響會讓假追蹤器（fake on dult）響。巡查紀錄留在開發板上，不刪除。
        附近真的追蹤器響得起來時也會響，每響一個偵測停 5 到 20 秒"""
        s0 = self.status() or {}
        if s0.get("patrol"):
            return self.rec("巡查模式", "skip", "開發板正在巡查，不打斷")
        every0, dur = s0.get("every"), s0.get("duration", 5)
        scan = 15 + dur  # 巡查中一次掃描的時間
        up = None
        rang_ok = armed = False
        try:
            at = self.b.mark()
            self.b.send("patrol on")
            on = self.b.wait(r"^PATROL,\d+,on,", 8, at)[0]
            time.sleep(0.5)
            s, st = self.status() or {}, self.patrol_stat()
            if not on or not st:
                return self.rec("開始巡查", "fail", "沒有 PATROL on" if not on else "patrol status 沒有回應")
            up = st["up"]
            ok = s.get("patrol") is True and s.get("every") == 15 and st["on"] and st["running"]
            self.rec("開始巡查", "pass" if ok else "fail",
                     "掃描間隔 15 秒，有一筆巡查中的紀錄" if ok
                     else f"巡查中 {s.get('patrol')}、間隔 {s.get('every')} 秒、紀錄巡查中 {st['running']}")
            armed = self.patrol_defers_update(s0)

            at = self.b.mark()
            self.b.send("patrol sound on")
            self.b.send("fake on dult")
            m, i = self.b.wait(r"^AUTOSOUND,\d+," + re.escape(FAKE_ADDR) + r",try \d+,patrol$", 5 * scan + 30, at)
            snd = self.b.wait(r"^SOUND,\d+," + re.escape(FAKE_ADDR) + r",fake$", 30, i)[0] if m else None
            if not snd:
                self.rec("巡查時自動讓它響", "fail", f"{5 * scan + 30} 秒內沒有 AUTOSOUND patrol" if not m else "沒有 SOUND")
            else:
                # 巡查清單在下一次掃描結束後更新
                end = time.time() + scan + 20
                while time.time() < end:
                    st = self.patrol_stat() or {}
                    rang_ok = st.get("fake") == 0 and st.get("rang", 0) >= 1
                    if rang_ok:
                        break
                    time.sleep(3)
                self.rec("巡查時自動讓它響", "pass" if rang_ok else "fail",
                         f"假追蹤器在巡查清單上、響成功，這次巡查響了 {st.get('rang')} 個" if rang_ok
                         else "假追蹤器不在巡查清單上" if st.get("fake") is None
                         else f"巡查清單上假追蹤器的結果 {st.get('fake')}、響了 {st.get('rang')} 個")
        finally:
            self.b.send("patrol sound off")
            self.b.send("fake off")
            at = self.b.mark()
            self.b.send("patrol off")
            off = self.b.wait(r"^PATROL,\d+,off,", 8, at)[0]
            time.sleep(0.5)
        s, st = self.status() or {}, self.patrol_stat() or {}
        problems = []
        if not off:
            problems.append("沒有 PATROL off")
        if s.get("patrol") is not False or st.get("sound"):
            problems.append("巡查或自動讓它響沒有關掉")
        if s.get("every") != every0:
            problems.append(f"掃描間隔 {s.get('every')} 秒，原本 {every0} 秒")
        if up is not None and (st.get("running") is not False or st.get("up") != up):
            problems.append("巡查紀錄沒有結束")
        if rang_ok and st.get("rec_rang", 0) < 1:
            problems.append("巡查紀錄沒有記下響了幾個")
        ok = self.rec("結束巡查", "fail" if problems else "pass",
                      "、".join(problems) or "掃描間隔改回原樣，巡查紀錄已結束")
        if armed:
            # 巡查中要求的那次檢查在結束巡查後照常進行，等它做完，不讓它落在後面的測試中間
            self.auto_result("結束巡查後照常自動更新", at, 90)
        return ok

    # 改寫前 pollAutoUpdate 的延後條件，韌體依這個順序詢問（defer.h）。新功能登記的條件可以插在任何位置
    DEFER_CHECKS = ["probes", "netupdate", "upload", "ota_wait", "room", "find", "sound", "alert", "patrol",
                    "phone", "near_alert"]

    def patrol_defers_update(self, s0):
        """巡查中延後自動更新：要求立刻檢查，下一次檢查被往後延，也沒有開始檢查。
        延後的原因寫進記錄（OTA,…,auto_defer,patrol）與狀態的 autoWait，序列埠列出全部的延後條件"""
        name = "巡查中延後自動更新"
        if not s0.get("netSsid"):
            self.rec(name, "skip", "沒有設定更新用的 Wi-Fi")
            return False
        was = s0.get("autoupd", False)
        try:
            if not was:
                self.b.send("autoupdate on")
                time.sleep(0.5)
            at = self.b.mark()
            self.b.send("autoupdate now")
            # 主程式在掃描的空檔才檢查，等到下一次檢查的時間被往後延
            end, nxt = time.time() + 30, None
            while time.time() < end:
                time.sleep(2)
                m = self.b.ask("autoupdate", r"下次檢查約 (-?\d+) 秒後", 5)
                nxt = int(m.group(1)) if m else None
                if nxt is not None and nxt >= 20:
                    break
            started = self.b.wait(r"^OTA,\d+,(auto_(latest|done|fail|nonet)|net_start)", 0.5, at)[0]
            logged = self.b.wait(r"^OTA,\d+,auto_defer,(\w+)$", 0.5, at)[0]
            wait = (self.status() or {}).get("autoWait")
            w = self.b.ask("autoupdate", r"^延後的原因：(\w+)，延後的條件：(.*)$", 5)
            checks = w.group(2).split("、") if w else []
            problems = []
            if started:
                problems.append("巡查中開始了更新檢查")
            elif nxt is None or not 20 <= nxt <= 30:
                problems.append(f"下次檢查約 {nxt} 秒後")
            if not logged or logged.group(1) != "patrol":
                problems.append(f"記錄的原因是 {logged.group(1) if logged else '（沒有 auto_defer）'}")
            if wait != "patrol":
                problems.append(f"狀態的 autoWait 是 {wait!r}")
            if not w or w.group(1) != "patrol":
                problems.append(f"序列埠的原因是 {w.group(1) if w else '（沒有回應）'}")
            # 新功能登記的條件可以插在中間，這裡只確認原本的條件都在、彼此的先後不變
            it = iter(checks)
            if not all(c in it for c in self.DEFER_CHECKS):
                problems.append("延後的條件不齊或順序不對：" + "、".join(checks))
            self.rec(name, "fail" if problems else "pass",
                     "、".join(problems) or f"下次檢查延到約 {nxt} 秒後，原因 patrol 寫進記錄與狀態，"
                                            f"登記了 {len(checks)} 個延後條件")
            return was and not started  # 原本就開著自動更新：結束巡查後會照常檢查一次
        finally:
            if not was:
                self.b.send("autoupdate off")

    def t_mark(self):
        self.b.send("mark " + self.label)
        time.sleep(1)
        h = self.b.ask_json("history", "{", 10)
        ok = bool(h) and self.label in json.dumps(h, ensure_ascii=False)
        return self.rec("打記號寫進歷史", "pass" if ok else "fail", self.label if ok else "history 裡沒有這個記號")

    def t_oled(self):
        m = self.b.ask("oled dump", r"^OLEDBUF,([0-9a-f]+)$", 8)
        ok = bool(m) and len(m.group(1)) == 2048
        return self.rec("OLED 畫面輸出", "pass" if ok else "fail", "" if ok else "OLEDBUF 不是 1024 bytes")

    def t_status_cmds(self):
        a = self.b.ask("autoupdate", r"^自動更新：", 5)
        c = self.b.ask("channel", r"^更新通道：", 5)
        mem = self.b.ask("mem", r"^MEM,\d+,cmd,(\d+),(\d+),(\d+),(\d+),", 5)
        if not mem:
            self.rec("記憶體", "fail", "mem 沒有回應")
        else:
            big = int(mem.group(2))
            self.rec("記憶體", "pass", f"內部剩 {int(mem.group(1)) // 1024} KB，最大連續 {big // 1024} KB，"
                     f"開機以來最低 {int(mem.group(3)) // 1024} KB，PSRAM 剩 {int(mem.group(4)) // 1048576} MB"
                     + ("（內部最大連續不到 40 KB，網址更新要靠 PSRAM）" if big < 40000 else ""))
        pl = self.b.ask("places", r"^目前在地點 #\d+", 5)
        if not pl:
            self.rec("地點清單", "fail", "places 沒有回應")
        else:
            self.rec("地點清單", "pass", pl.string)
        ok = bool(a and c)
        return self.rec("自動更新與通道的狀態", "pass" if ok else "fail", f"{a.string if a else '沒有回應'}；{c.string if c else '沒有回應'}")

    def t_persist(self):
        # 拉 RTS 重新開機等於斷電。前一項（會議室檢查）結束時正在寫 flash，寫到一半斷電可能讓下次開機
        # 掛載失敗，韌體會把整個 FAT 分割區格式化（2026-12-09 一次實機測試就這樣清掉了記錄與地點），
        # 先等寫入做完
        time.sleep(5)
        at = self.b.mark()
        if not self.boot("重新開機"):
            return False
        arch = self.b.wait(r"^HIST,0,archived", 1, at)[0]
        p = self.b.ask("history prev", r"^\[", 10)
        ok = bool(p) and self.label in p.string
        if not arch:
            return self.rec("重新開機後保留歷史", "fail", "開機時沒有 HIST,0,archived")
        return self.rec("重新開機後保留歷史", "pass" if ok else "fail", "" if ok else "之前的歷史裡沒有剛才的記號")

    def t_room(self):
        at = self.b.mark()
        self.b.send("room")
        m, _ = self.b.wait(r"^ROOM,\d+,(done|cancelled),(\d+),(\d+),(\d+)|^現在不能開始房間檢查", 240, at)
        if not m or m.group(1) != "done":
            return self.rec("房間檢查", "fail", "240 秒內沒有完成" if not m else m.string)
        r = self.b.ask_json("room json", "{", 10)
        ok = bool(r) and r.get("state") == "done"
        detail = f"基地台 {m.group(2)}、連網裝置 {m.group(3)}、藍牙 {m.group(4)}"
        return self.rec("房間檢查", "pass" if ok else "fail", detail if ok else "room json 不是 done")

    def t_fake_alert(self):
        """假追蹤器跟著移動到觸發警示，自動發聲設成跟著我移動時（autosound 1），警示之後自動讓它響。
        自動發聲只在打開 Wi-Fi 移動判斷時排進去，測試時暫時打開，測完門檻、自動發聲與移動判斷改回原樣"""
        j = self.status() or {}
        preset, automode, wifiscan = j.get("preset", 1), j.get("automode", 0), bool(j.get("wifiscan"))
        # 移動判斷開著時，追蹤器要經過 3 個不同的地點才警示。開發板放在桌上不會換地點，每次掃描看到
        # 假追蹤器（FAKE 那一行）之後，它經過的地點不到 3 個就用 place next 模擬換一次地點。
        # 剛打開移動判斷、還沒掃描過 Wi-Fi 時的地點是 0，不計數，所以不固定只換兩次
        scan = (j.get("interval", 15) or 15) + (j.get("duration", 5) or 5)
        limit = max(240, 5 * scan + 30)
        alerted, sound, moves = False, None, 0
        at = self.b.mark()
        try:
            # 先打開自動發聲與移動判斷，再換成快速測試門檻，警示時一定排得進自動發聲
            self.b.send("autosound 1")
            if not wifiscan:
                self.b.send("wifiscan on")
            self.b.send("preset 3")  # 快速測試門檻，約 2 分鐘
            time.sleep(1)
            self.b.send("fake on dult")
            seen_rx = r"^FAKE,\d+," + re.escape(FAKE_ADDR) + r",-?\d+$"
            end, i = time.time() + limit, self.b.mark()
            while time.time() < end and not alerted:
                m, i = self.b.wait(seen_rx, min(10, max(0.5, end - time.time())), i)
                if m:
                    time.sleep(5)  # 同一次掃描的 Wi-Fi 掃描做完再換地點
                s = self.status() or {}
                t = next((t for t in s.get("trk", []) if t.get("addr") == FAKE_ADDR), None)
                alerted = bool(t and t.get("alerted"))
                if m and t and not alerted and t.get("places", 0) < 3 and moves < 5:
                    self.b.send("place next")
                    moves += 1
            if alerted:
                # 警示的那次掃描結束時排進去，之後的掃描讓它響
                m, i = self.b.wait(r"^AUTOSOUND,\d+," + re.escape(FAKE_ADDR) + r",try \d+,follow$", 3 * scan + 20, at)
                sound = m and self.b.wait(r"^SOUND,\d+," + re.escape(FAKE_ADDR) + r",fake$", 30, i)[0]
        finally:
            # 中途停下也要改回原本的設定
            self.b.send("fake off")
            self.b.send("ack")
            self.b.send(f"preset {preset}")
            self.b.send(f"autosound {automode}")
            if not wifiscan:
                self.b.send("wifiscan off")
            time.sleep(1)
        after = self.status() or {}
        changed = [k for k, v in (("preset", preset), ("automode", automode), ("wifiscan", wifiscan))
                   if after.get(k) != v]
        if changed:
            self.rec("設定改回原樣", "fail", "沒有改回：" + "、".join(changed))
        self.rec("假追蹤器觸發警示", "pass" if alerted else "fail",
                 f"換了 {moves} 次地點" if alerted else f"{limit} 秒內沒有警示，換了 {moves} 次地點")
        if not alerted:
            return self.rec("警示後自動發聲", "skip", "沒有警示")
        h = self.b.ask_json("history", "{", 10) or {}
        hist = next((t.get("sound") for t in h.get("trk", []) if t.get("addr") == FAKE_ADDR), None)
        ok = bool(sound) and hist == 0
        return self.rec("警示後自動發聲", "pass" if ok else "fail",
                        "AUTOSOUND follow，警示歷史記下響成功" if ok
                        else "沒有 AUTOSOUND follow" if not sound else f"警示歷史的結果是 {hist}")

    def t_probes(self):
        """監聽 20 秒周圍的探測請求，序列埠與記錄只有總數，不該出現名稱"""
        if not self.b.ask("probes start", r"^PROBE,\d+,start,(\d+)", 8):
            return self.rec("探測請求監聽", "fail", "沒有開始")
        time.sleep(20)
        st = self.b.ask("probes", r"^探測請求：監聽中，頻道 (\d+)，請求 (\d+) 個，來源 (\d+) 個", 5)
        at = self.b.mark()
        self.b.send("probes stop")
        done, _ = self.b.wait(r"^PROBE,\d+,done,(\d+),(\d+),(\d+),(\d+),(\d+),(\d+),(\d+),(\d+)$", 8, at)
        if not st or not done:
            return self.rec("探測請求監聽", "fail", "沒有統計" if not st else "停止時沒有 PROBE done")
        return self.rec("探測請求監聽", "pass", f"頻道 {st.group(1)}，20 秒收到 {st.group(2)} 個請求、{st.group(3)} 個來源，"
                        f"帶名稱 {done.group(6)} 個、不同的名稱 {done.group(7)} 個")

    def t_meeting(self):
        """會議室檢查開始、建立基準、結束，序列埠與記錄只有總數"""
        if not self.b.ask("meeting start -70", r"^MEETING,\d+,start,-70", 8):
            return self.rec("會議室檢查", "fail", "沒有開始")
        time.sleep(15)
        st = self.b.ask("meeting", r"^會議室檢查：建立基準中，門檻 -70 dBm，基準 (\d+) 個", 5)
        at = self.b.mark()
        self.b.send("meeting stop")
        done, _ = self.b.wait(r"^MEETING,\d+,done,\d+,-70,(\d+),(\d+)$", 8, at)
        if not st or not done:
            return self.rec("會議室檢查", "fail", "沒有狀態" if not st else "結束時沒有 MEETING done")
        return self.rec("會議室檢查", "pass", f"15 秒內基準收到 {st.group(1)} 個強訊號的藍牙裝置")

    def t_ota_selftest(self):
        before, build = self.part, self.build
        at = self.b.mark()
        self.b.send("ota selftest")
        m, i = self.b.wait(BUILD_RE, 90, at)
        if not m:
            return self.rec("OTA 自我測試", "fail", "90 秒內沒有重新開機")
        self.build, self.part, self.rev = m.group(1), m.group(2), m.group(3)
        self.b.wait(READY_RE, 30, i)
        time.sleep(1.5)
        ok = self.part != before and self.build == build
        return self.rec("OTA 自我測試", "pass" if ok else "fail", f"{before} → {self.part}")


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("--port", required=True, help="板子的序列埠，例如 /dev/cu.usbmodem1101")
    ap.add_argument("--update", action="store_true", help="先改接收測試版，從測試通道更新到最新")
    ap.add_argument("--long", action="store_true", help="加上房間檢查、假警示與 OTA 自我測試")
    ap.add_argument("--reset-cmd", help=argparse.SUPPRESS)  # 測試這支腳本用：用指令代替 RTS 重新開機
    a = ap.parse_args()

    RESULTS.mkdir(exist_ok=True)
    stamp = datetime.now().strftime("%Y%m%d-%H%M%S")
    log_path = RESULTS / f"run-{stamp}.log"
    with open(log_path, "w", encoding="utf-8") as log:
        b = Board(a.port, log, a.reset_cmd)
        r = Run(b)
        try:
            if r.boot():
                r.t_status()
                if a.update:
                    r.t_update()
                    r.t_auto()
                r.t_status_cmds()
                r.t_oled()
                r.t_mark()
                r.t_fake()
                r.t_patrol()
                if a.long:
                    r.t_fake_alert()
                    r.t_room()
                    r.t_probes()
                    r.t_meeting()
                r.t_persist()
                if a.long:
                    r.t_ota_selftest()
        finally:
            b.close()

    fails = [x for x in r.results if x[1] == "fail"]
    skips = [x for x in r.results if x[1] == "skip"]
    print(f"\n實機測試：{len(r.results) - len(fails) - len(skips)} 通過、{len(fails)} 失敗、{len(skips)} 略過，"
          f"序列埠記錄在 {log_path}")
    if fails or not r.build:
        return 1
    if a.reset_cmd:
        print("（模擬的板子，不記錄通過的版本）")
        return 0
    with open(RESULTS / "passed.tsv", "a", encoding="utf-8") as f:
        # 欄位：建置時間、版本、時間、範圍、從測試通道更新的結果、略過幾項。
        # promote_firmware.sh 要求第 5 欄是 update_pass
        f.write("\t".join([r.build, r.rev or "", stamp, "long" if a.long else "basic",
                           "update_pass" if r.update_ok else "update_none", f"skip={len(skips)}"]) + "\n")
    print(f"已記錄通過的版本：{r.rev}，建置於 {r.build}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
