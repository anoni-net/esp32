#!/usr/bin/env python3
"""假的板子：開一個 pty，照韌體的序列埠格式回應指令，不接板子也能檢查 run_hil.py 的解析。

    python3 -I tests/hil/fake_board.py            # 印出 pty 的路徑後持續執行
    python3 -I tests/hil/run_hil.py --port <路徑> --reset-cmd __reset --long

只模擬 run_hil.py 用到的指令，內容都是虛構的。BROKEN=項目 讓某一項故意回錯，確認測試會失敗，
例如 BROKEN=history、BROKEN=json、BROKEN=room、BROKEN=patrol、BROKEN=patroldefer、BROKEN=patrollog、
BROKEN=wifiscan、BROKEN=deferreason、BROKEN=defercheck。FAKE_AUTOUPD=1 模擬原本就開著自動更新。
"""
import json
import os
import pty
import sys
import time
import tty

BUILD = os.environ.get("FAKE_BUILD", "Jan  1 2000 00:00:00")
NET = os.environ.get("FAKE_NET", "")  # latest：模擬設定好 Wi-Fi、已經是最新版
BROKEN = set(filter(None, os.environ.get("BROKEN", "").split(",")))
st = {"part": "app0", "fake": False, "fake_n": 0, "preset": 1, "marks": [], "prev": [], "testchan": False,
      "dult": False, "patrol": False, "psound": False, "automode": 0, "wifiscan": False, "rang": 0, "fake_sound": -1,
      "log": [], "autoupd": bool(os.environ.get("FAKE_AUTOUPD")), "fake_seen": False, "armed": False, "wait": ""}
FAKE = "fa:ke:00:00:00:01"


def out(fd, line):
    os.write(fd, (line + "\r\n").encode())


def boot(fd):
    for line in ["ESP-ROM:esp32s3-20210327", "HIST,0,archived,2,512", f"BUILD,{BUILD},{st['part']},abc1234",
                 "長按 BOOT 2 秒開啟手機連線"]:
        out(fd, line)
        time.sleep(0.05)


def status():
    trk = []
    if st["fake"]:
        st["fake_n"] += 1
        st["fake_seen"] = True
        alerted = st["preset"] == 3 and st["fake_n"] > 2 and not st["patrol"]
        trk.append({"addr": FAKE, "type": "Apple", "rssi": -60, "alerted": alerted})
        # 跟著我移動時自動發聲：開著移動判斷時，警示之後讓它響
        if alerted and st["dult"] and st["automode"] >= 1 and st["wifiscan"] and not st.get("followed"):
            st["followed"] = True
            out(st["fd"], f"AUTOSOUND,13,{FAKE},try 1,follow")
            ring(st["fd"])
    j = {"scan": 10 + st["fake_n"], "trk": trk, "build": BUILD, "rev": "abc1234", "lang": "zh-TW", "netState": 0,
         "autoupd": st["autoupd"], "testchan": st["testchan"], "roomState": 0, "interval": 1, "duration": 1,
         "preset": st["preset"], "patrol": st["patrol"], "patrolsound": st["psound"], "every": 15 if st["patrol"] else 2,
         "automode": st["automode"], "wifiscan": st["wifiscan"], "netSsid": "TestNet" if NET else "",
         "autoWait": st["wait"] if st["autoupd"] else ""}
    if "json" in BROKEN:
        del j["testchan"]
    return json.dumps(j, ensure_ascii=False)


def ring(fd):
    out(fd, f"SOUND,13,{FAKE},fake")
    st["fake_sound"] = 0
    if st["patrol"] and "patrol" not in BROKEN:
        st["rang"] = 1


def patrol_ring(fd):
    """巡查時自動讓它響：假追蹤器響得起來時響一次"""
    if st["patrol"] and st["psound"] and st["fake"] and st["dult"] and not st["rang"]:
        out(fd, f"AUTOSOUND,12,{FAKE},try 1,patrol")
        ring(fd)


def handle(fd, cmd):
    if cmd == "__reset":
        st["prev"] = st["marks"] + st["prev"]
        st["marks"] = []
        boot(fd)
    elif cmd == "json":
        out(fd, status())
    elif cmd == "channel test":
        st["testchan"] = True
        out(fd, "OTA,10,channel_test")
    elif cmd == "channel":
        out(fd, "更新通道：%s（https://assets.anoni.net/esp32-tracker%s/）" % (("測試", "-test") if st["testchan"] else ("正式", "")))
    elif cmd == "meeting start -70":
        out(fd, "MEETING,10,start,-70")
    elif cmd == "meeting":
        out(fd, "會議室檢查：建立基準中，門檻 -70 dBm，基準 2 個，多出 0 個，近距離探測請求每分鐘 0.0 個（基準 0.0）")
    elif cmd == "meeting stop":
        out(fd, "MEETING,10,done,0,-70,0,0")
    elif cmd == "probes start":
        st["probe"] = True
        out(fd, "PROBE,10,start,6")
    elif cmd == "probes":
        out(fd, "探測請求：%s，頻道 6，請求 40 個，來源 12 個（固定位址 2 個），帶名稱 5 個，不同的名稱 3 個" % ("監聽中" if st.get("probe") else "沒在監聽"))
    elif cmd == "probes stop":
        st["probe"] = False
        out(fd, "PROBE,10,done,20,6,40,12,2,5,3,0")
    elif cmd == "mem":
        out(fd, "MEM,10,cmd,88064,33792,70000,8126464,8126464,2,5,1")
    elif cmd == "places":
        out(fd, "目前在地點 #3，存了 1 個地點（最多 32 個）")
        out(fd, "  #3 （未命名），來過 2 次，指紋 24 個基地台")
    elif cmd == "autoupdate":
        if st["autoupd"]:
            out(fd, "自動更新：開，更新用的 Wi-Fi：TestNet，下次檢查約 %d 秒後" % (29 if st["patrol"] else 0))
        else:
            out(fd, "自動更新：關，更新用的 Wi-Fi：（未設定），下次檢查約 -1 秒後")
        checks = ["probes", "netupdate", "upload", "ota_wait", "room", "find", "sound", "alert", "patrol", "phone",
                  "near_alert"]
        if "defercheck" in BROKEN:
            checks.remove("patrol")
        out(fd, "延後的原因：%s，延後的條件：%s" % (st["wait"] or "none", "、".join(checks)))
    elif cmd == "netupdate":
        if not NET:
            out(fd, "先用 netwifi 設定可以上網的 Wi-Fi")
            return
        test = st["testchan"] and "channel" not in BROKEN
        out(fd, "OTA,10,net_start,https://assets.anoni.net/esp32-tracker%s/" % ("-test" if test else ""))
        time.sleep(0.3)
        out(fd, "OTA,11,net_latest,已經是最新版")
    elif cmd in ("autoupdate on", "autoupdate off"):
        st["autoupd"] = cmd == "autoupdate on"
        out(fd, "OTA,10,auto_%s" % cmd[11:])
    elif cmd == "autoupdate now":
        if st["patrol"] and "patroldefer" in BROKEN:
            out(fd, "OTA,12,auto_latest,已經是最新版")
        elif st["patrol"]:
            st["armed"] = True
            if st["autoupd"]:
                st["wait"] = "alert" if "deferreason" in BROKEN else "patrol"
                out(fd, "OTA,12,auto_defer,%s" % st["wait"])
        elif not st["patrol"] and "autodefer" not in BROKEN:
            time.sleep(0.3)
            out(fd, "OTA,12,auto_latest,已經是最新版" if NET else "OTA,12,auto_nonet,附近沒有 Wi-Fi「TestNet」")
    elif cmd == "oled dump":
        out(fd, "OLEDBUF," + "00" * (1000 if "oled" in BROKEN else 1024))
    elif cmd.startswith("mark "):
        st["marks"].append(cmd[5:])
        out(fd, f"MARK,1,10,1000,{cmd[5:]}")
    elif cmd == "history":
        marks = [] if "history" in BROKEN else st["marks"]
        trk = [{"addr": FAKE, "sound": st["fake_sound"]}] if st["fake_seen"] else []
        out(fd, json.dumps({"marks": [{"n": i + 1, "label": m} for i, m in enumerate(marks)], "trk": trk},
                           ensure_ascii=False))
    elif cmd == "history prev":
        out(fd, json.dumps([{"marks": [{"label": m} for m in st["prev"]]}], ensure_ascii=False))
    elif cmd in ("fake on", "fake on dult", "fake off"):
        st["fake"], st["dult"], st["fake_n"], st["followed"] = cmd != "fake off", cmd == "fake on dult", 0, False
        out(fd, f"FAKE,10,{'dult' if st['dult'] else cmd[5:]},{FAKE}")
        patrol_ring(fd)
    elif cmd in ("patrol on", "patrol off"):
        on = cmd == "patrol on"
        if on == st["patrol"]:
            return
        st["patrol"] = on
        if on:
            st["rang"] = 0
            st["log"].insert(0, {"running": True, "up": 100 + len(st["log"])})
        else:
            st["log"][0]["running"] = "patrollog" in BROKEN
        out(fd, f"PATROL,10,{'on' if on else 'off'},0")
        if not on and st["armed"] and st["autoupd"]:
            # 巡查中延後的那次檢查，結束巡查後照常進行
            st["armed"], st["wait"] = False, ""
            time.sleep(0.3)
            out(fd, "OTA,12,auto_latest,已經是最新版" if NET else "OTA,12,auto_nonet,附近沒有 Wi-Fi「TestNet」")
    elif cmd in ("patrol sound on", "patrol sound off"):
        st["psound"] = cmd == "patrol sound on"
        out(fd, f"PATROL,10,sound_{'on' if st['psound'] else 'off'}")
        patrol_ring(fd)
    elif cmd == "patrol status":
        listed = st["patrol"] and st["fake"]
        last = st["log"][0] if st["log"] else {"running": False, "up": -1}
        out(fd, "PATROLSTAT,%d,%d,%d,%d,%d,%s,%d,%d,%d,%d" % (
            st["patrol"], st["psound"], int(listed), st["rang"], int(listed),
            str(st["fake_sound"]) if listed else "none", len(st["log"]), last["running"], last["up"], st["rang"]))
    elif cmd in ("autosound 0", "autosound 1", "autosound 2"):
        st["automode"] = int(cmd[-1])
    elif cmd in ("wifiscan on", "wifiscan off"):
        st["wifiscan"] = cmd == "wifiscan on" and "wifiscan" not in BROKEN
    elif cmd.startswith("preset "):
        st["preset"] = int(cmd[7:])
    elif cmd == "ack":
        out(fd, "已確認警示")
    elif cmd == "room":
        out(fd, "ROOM,11,ble")
        time.sleep(0.5)
        out(fd, "ROOM,12,%s,4,3,7,0,1,122" % ("cancelled" if "room" in BROKEN else "done"))
    elif cmd == "room json":
        out(fd, '{"ver":1,"state":"done","items":[]}')
    elif cmd == "ota selftest":
        out(fd, "OTA 自我測試：從 %s 複製 1630624 bytes" % st["part"])
        st["part"] = "app1" if st["part"] == "app0" else "app0"
        time.sleep(0.3)
        boot(fd)


def main():
    master, slave = pty.openpty()
    st["fd"] = master
    tty.setraw(slave)
    print(os.ttyname(slave), flush=True)
    buf = b""
    while True:
        try:
            d = os.read(master, 1024)
        except OSError:
            time.sleep(0.05)
            continue
        buf += d
        while b"\n" in buf:
            raw, buf = buf.split(b"\n", 1)
            handle(master, raw.decode("utf-8", "replace").strip())


if __name__ == "__main__":
    sys.exit(main())
