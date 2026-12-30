"""面板的虛構狀態，面板測試（test_panel.py）、網站的截圖與模擬面板（site/build.py）共用。

欄位對應 pocket_detector/webpanel.h 的 statusJson() 與各個 /api 的 JSON。名稱與位址都是虛構的，
不要換成實際收到的資料。
"""

# 虛構的狀態。欄位對應 webpanel.h 的 statusJson()
BASE = {
    "scan": 412, "uptime": 7200, "trackers": 2, "alert": True, "marks": 1, "timeKnown": True, "epoch": 1795538292,
    "logMounted": True, "fsFailed": False, "logOn": True, "log": True, "logFull": False, "logKB": 812, "wifiNow": 0, "quiet": False,
    "captive": True, "stats": False, "statsOn": False, "statsAllowed": True, "statNow": 0, "statPersist": 0,
    "statTotal": 0, "bleOn": False, "bleConnected": False, "bleSecure": True, "bleBonds": 0, "blePin": 123456,
    "needSpan": 600, "needNear": 6, "needPresence": 70, "needRssi": -85, "needPlaces": 0, "placeId": 0, "placeName": "",
    "moving": False, "appleDevices": 3, "mode": "detect", "automode": 0, "autosound": 0, "wifiscan": False, "aplog": False,
    "preset": 1, "interval": 15, "duration": 5, "idle": 10, "led": True, "apName": "Test-Panel-0000",
    "defaultPass": False,
    "trk": [
        {"addr": "02:00:00:00:00:01", "type": "Apple", "rssi": -58, "span": 1520, "ago": 0, "win": 40, "near": 31,
         "pres": 92, "alerted": True, "acked": False, "places": 0, "rh": [-80, -78, -79, -70, -66, -60]},
        {"addr": "02:00:00:00:00:02", "type": "Tile", "rssi": -90, "span": 120, "ago": 30, "win": 5, "near": 0,
         "pres": 40, "alerted": False, "acked": False, "places": 0, "rh": [-62, -64, -63, -75, -80, -88, -90]},
    ],
    "recent": [{"n": 1, "uptime": 1750, "epoch": 1795532842, "label": "出門"}], "histVer": 1,
    "findOn": False, "findAddr": "", "findLabel": "", "findType": "", "findWifi": False, "findRssi": 0,
    "findSeen": False, "findAgo": 0, "findLeft": 0,
    "soundBusy": False, "soundAddr": "", "soundMsg": "", "soundAgo": 0,
    "roomState": 0, "roomVer": 0, "roomLeft": 0, "roomEst": 130, "roomlog": False,
    "build": "Nov 27 2026 10:00:00", "rev": "abc1234", "part": "app0", "otaState": 0, "otaLeft": 0,
    "netSsid": "TestNet", "netState": 0, "netMsg": "", "netBuild": "", "netRev": "", "netGot": 0, "netTotal": 0,
    "probeOn": False, "probeVer": 0, "meetPhase": 0, "meetVer": 0, "meetAlert": False, "every": 30,
    "scanAgo": 12000, "bleNow": 43, "mem": [88064, 33792, 70000, 8126464, 0, 0],
    "testchan": False, "autoupd": False, "netLastAuto": False, "netAgo": 0, "autoNext": 0, "autoFrom": "", "autoWait": "",
}
ROOM_IDLE = {"ver": 0, "state": "idle", "items": []}
PLACES = {"cur": 3, "curSaved": True, "max": 32, "list": [
    {"id": 3, "name": "家", "visits": 4, "aps": 24}, {"id": 7, "name": "", "visits": 1, "aps": 18}]}
HIST_PATH = {"name": "Test-Panel-0000", "epoch": 1795538292, "uptime": 7200, "trk": [
    {"addr": "02:00:00:00:00:01", "type": "Apple", "first": 600, "last": 7000, "alert": 3000, "acked": False,
     "maxRssi": -55, "scans": 120, "sound": -1, "autoOff": False, "iv": [[600, 7000]], "pl": [3, 5, 9]}],
    "places": {"3": "家", "9": "公司"}, "marks": []}
# 巡查清單（/api/patrol）。位址都是虛構的，最近出現的在前
PATROL_NONE = {"on": False, "sec": 0, "seen": 0, "apple": 0, "trk": []}
PATROL_DEMO = {"on": True, "sec": 1260, "seen": 10, "apple": 14, "trk": [
    {"addr": "02:00:00:00:01:%02x" % i, "type": ["Apple", "Tile", "DULT", "SmTag"][i % 4], "rssi": -50 - i * 3,
     "first": 600 + i * 60, "ago": 5 + i * 90, "win": 10 - i, "sound": {1: 0, 2: 2}.get(i, -1)} for i in range(10)]}
# 巡查紀錄（/api/patrol/log），新的在前。位址都是虛構的
PATROL_LOG_DEMO = [
    {"on": False, "epoch": 1795540000, "up": 7200, "dur": 2100, "seen": 2, "apple": 12, "rang": 1, "trk": [
        {"addr": "02:00:00:00:02:01", "type": "DULT", "rssi": -48, "first": 300, "last": 1500, "win": 40, "sound": 0},
        {"addr": "02:00:00:00:02:02", "type": "Tile", "rssi": -82, "first": 900, "last": 960, "win": 3, "sound": 2},
        {"addr": "02:00:00:00:02:03", "type": "SmTag", "rssi": -75, "first": -60, "last": 120, "win": 5, "sound": -1}]},
    {"on": False, "cut": True, "epoch": 0, "up": 600, "dur": 480, "seen": 0, "apple": 2, "rang": 0, "trk": []}]
# 這支手機給熱點看到的資訊（/api/leak）。名稱與網域都是虛構的
LEAK_NONE = {"found": False, "captive": True}
LEAK_DEMO = {"found": True, "since": 95, "left": 505, "dns": 9, "dot": 0, "more": 0, "rand": False, "dhcp": True,
             "ddr": True, "captive": True, "host": "Example-Phone", "vendor": "android-dhcp-14",
             "domains": [["_dns.resolver.arpa", 1], ["connectivitycheck.gstatic.com", 4], ["mtalk.google.com", 2]]}
# 發聲時從 DULT 讀到的產品資訊，廠商與型號都是虛構的
DULT_INFO = {"mfr": "Example Tags", "model": "Demo Tag 1", "cut": False, "cat": 1, "bl": 2, "bt": 1, "fw": "1.2",
             "hasName": True}
HIST_INFO = dict(HIST_PATH, trk=[dict(HIST_PATH["trk"][0], sound=0, info=DULT_INFO)])
MEET_BASE = {"ver": 2, "phase": 1, "rssi": -70, "sec": 20, "baseLeft": 40, "base": 3, "new": 0, "lvl": 0, "alert": False, "rate": 0,
             "baseRate": 0, "probes": 0, "maxNew": 0, "devs": []}
MEET_ALERT = {"ver": 9, "phase": 2, "rssi": -70, "sec": 900, "baseLeft": 0, "base": 3, "new": 1, "lvl": 2, "alert": True, "rate": 1.5,
              "baseRate": 0, "probes": 3, "maxNew": 1, "groups": 1,
              "devs": [{"i": 7, "r": -55, "best": -50, "ago": 2, "since": 120, "first": 780, "last": 898, "now": True, "fl": 20,
                        "use": 10, "air": -1, "rh": [-70, -66, -60, -58, -55, -55], "l": "iPhone 或 iPad（有行動網路）",
                        "nm": "Test <的> iPhone", "act": "螢幕亮著"},
                       {"i": 9, "r": -68, "best": -65, "ago": 300, "since": 600, "first": 300, "last": 600, "now": False, "fl": 0,
                        "use": -1, "air": -1, "rh": [-68], "l": "Windows 筆電", "nm": "", "act": ""}],
              "wg": [{"fp": "1a2b3c4d", "n": 4, "first": 800, "last": 890, "r": -52, "now": True, "apple": False,
                      "m": "samsung SM-S911B", "nm": "測試的 S23"}]}
PROBES = {"ver": 3, "on": True, "sec": 130, "left": 170, "ch": 6, "frames": 523, "src": 87, "fixed": 12, "directed": 41,
          "full": False, "ssids": [{"src": 5, "f": 12, "fx": False, "r": -55, "n": "Free-Public"},
                                   {"src": 1, "f": 9, "fx": True, "r": -48, "n": 'Home "5G" <b>'}]}
WIFI_ON = {"wifiscan": True, "needPlaces": 3, "placeId": 3, "placeName": "家", "wifiNow": 12}

# 把面板的 fetch 換成回傳假資料。%(fx)s 是 /api/status，其餘依網址開頭。POST 一律回 ok
FETCH_STUB = """const __FX=%(fx)s,__RX=%(rx)s,__HX=%(hx)s,__PX=%(px)s,__QX=%(qx)s,__MX=%(mx)s,__LX=%(lx)s,__TX=%(tx)s,__PLX=%(plx)s;
window.fetch=async(u,o)=>{u=String(u);return {ok:true,status:200,json:async()=>u.startsWith('/api/room')?__RX:u.startsWith('/api/history/prev')?[]:u.startsWith('/api/history')?__HX:u.startsWith('/api/places')?__PX:u.startsWith('/api/probes')?__QX:u.startsWith('/api/meeting')?__MX:u.startsWith('/api/leak')?__LX:u.startsWith('/api/patrol/log')?__PLX:u.startsWith('/api/patrol')?__TX:__FX,text:async()=>'ok'};};
"""


# 網站的截圖與模擬面板用的情境。tab 是一開始顯示的分頁，scroll 是截圖時捲到的元素 id
_NO_TRACKER = {"trackers": 0, "alert": False, "trk": [], "recent": [], "marks": 0, "apName": "BLE-Tracker-0000",
               "appleDevices": 4, "bleNow": 37, "rev": "demo", "build": "Nov 27 2026 12:00:00"}
_DEMO_BASE = dict(BASE, apName="BLE-Tracker-0000", rev="demo", build="Nov 27 2026 12:00:00", netSsid="",
                  logOn=False, log=False)
_ROOM_DONE = {"ver": 4, "state": "done", "at": 7100, "dur": 128, "chs": [1, 6, 11], "aps": 18, "stas": 9, "rand": 4,
              "ble": 21, "drop": 0, "karma": 0, "karmaRan": True, "twins": 0, "macRandom": True, "items": [
    {"i": 0, "k": "sta", "lv": 2, "name": "示範品牌 的裝置", "sub": "連在「Room-1203」", "mac": "02:00:00:00:00:11", "rssi": -48, "ch": 6, "up": 38912,
     "why": "MAC 位址屬於攝影機品牌 示範品牌\n持續上傳：3 輪監聽有 3 輪在送資料，平均 38 KB/s，送出是收到的 21 倍\n"},
    {"i": 1, "k": "ble", "lv": 1, "name": "藍牙裝置", "sub": "示範模組廠", "mac": "02:00:00:00:00:12", "rssi": -71, "ch": 0, "up": 0,
     "why": "藍牙廣播的公司代碼或服務屬於 示範模組廠，這家的晶片或模組常用在便宜的 Wi-Fi 攝影機，也用在插座、燈泡等智慧家電\n"},
    {"i": 2, "k": "ap", "lv": 0, "name": "「Room-1203」", "sub": "", "mac": "02:00:00:00:00:13", "rssi": -40, "ch": 6, "up": 0, "why": ""},
    {"i": 3, "k": "sta", "lv": 0, "name": "隨機位址的裝置", "sub": "連在「Room-1203」", "mac": "02:00:00:00:00:14", "rssi": -60, "ch": 6, "up": 0,
     "why": "位址是隨機產生的，多半是手機、平板或電腦\n"}]}
# 房間檢查找到假基地台：一個回應隨機名稱的，一個同名卻沒有加密的。名稱與位址都是虛構的
ROOM_KARMA = dict(_ROOM_DONE, karma=1, karmaRan=True, twins=1, items=[
    {"i": 0, "k": "ap", "lv": 2, "name": "回應任何名稱的基地台", "sub": "", "mac": "02:00:00:00:00:15", "rssi": -52, "ch": 11, "up": 0,
     "why": "偵測器詢問一個隨機產生、不可能存在的網路名稱，這個基地台回答自己就是那個網路。\n"},
    {"i": 1, "k": "ap", "lv": 1, "name": "「Hotel-Guest」", "sub": "", "mac": "02:00:00:00:00:16", "rssi": -58, "ch": 6, "up": 0,
     "why": "同一個名稱還有加密的基地台，這一台沒有加密。\n"}])
_PROBES_DEMO = {"ver": 3, "on": False, "sec": 300, "left": 0, "ch": 6, "frames": 486, "src": 63, "fixed": 9, "directed": 57,
                "full": False, "ssids": [
    {"src": 4, "f": 14, "fx": False, "r": -52, "n": "Cafe_Free_WiFi"},
    {"src": 3, "f": 9, "fx": False, "r": -61, "n": "Hotel-Guest"},
    {"src": 2, "f": 7, "fx": True, "r": -49, "n": "示範公司-員工"},
    {"src": 1, "f": 6, "fx": True, "r": -55, "n": "王小明的家"},
    {"src": 1, "f": 3, "fx": False, "r": -70, "n": "Airport-Free"}]}
_MEET_DEMO = dict(MEET_ALERT, devs=[dict(MEET_ALERT["devs"][0], nm="示範用的 iPhone"), MEET_ALERT["devs"][1]],
                  wg=[dict(MEET_ALERT["wg"][0], nm="示範用的 Galaxy")])
_HIST_DEMO = dict(HIST_PATH, name="BLE-Tracker-0000", places={"3": "家", "9": "辦公室"})

DEMO = [
    {"key": "clear", "title": "沒有發現", "desc": "附近沒有追蹤器，畫面顯示最近一次掃描與周圍的裝置數",
     "tab": "scan", "status": _NO_TRACKER},
    {"key": "alert", "title": "警示", "desc": "一個與主人分開的 Find My 配件持續跟著你，觸發警示",
     "tab": "scan", "status": {}},
    {"key": "history", "title": "警示歷史", "desc": "觸發過警示的追蹤器、出現的時段與依序經過的地點",
     "tab": "hist", "status": {"patrolLogVer": 1}, "hist": _HIST_DEMO, "patrolLog": PATROL_LOG_DEMO},
    {"key": "room", "title": "房間檢查", "desc": "旅館房間裡可能是攝影機的裝置，每一個都寫出判斷理由",
     "tab": "room", "status": dict(_NO_TRACKER, roomVer=4), "room": _ROOM_DONE, "scroll": "roomHead"},
    {"key": "meeting", "title": "會議室檢查", "desc": "建立基準之後，房間裡多出一支還開著藍牙的手機",
     "tab": "room", "status": dict(_NO_TRACKER, meetPhase=2, meetVer=9, meetAlert=True), "meeting": _MEET_DEMO},
    {"key": "probes", "title": "周圍手機洩漏的 Wi-Fi 名稱", "desc": "手機找 Wi-Fi 時送出的網路名稱，看得出去過哪些地方",
     "tab": "room", "status": dict(_NO_TRACKER, probeVer=3), "probes": _PROBES_DEMO, "scroll": "probeSum"},
    {"key": "leak", "title": "這支手機給熱點看到的資訊", "desc": "連上偵測器熱點的手機報上的名稱與查詢過的網域",
     "tab": "room", "status": _NO_TRACKER, "leak": LEAK_DEMO, "scroll": "leakSum"},
]


# 網站上簡體中文與英文的情境：標題、說明與假資料裡的中文換成翻譯（demo_for()）。假資料裡由韌體產生的文字
# （裝置類型、房間檢查的判斷理由）照 i18n/firmware.toml 的翻譯拼出來，跟那個語系的韌體實際顯示的一樣。
# 使用者自己取的名稱（地點、記號、裝置名稱）與 Wi-Fi 名稱換成那個語系常見的寫法
DEMO_TEXT = {
    "zh-CN": {
        "沒有發現": "没有发现", "附近沒有追蹤器，畫面顯示最近一次掃描與周圍的裝置數": "附近没有追踪器，画面显示最近一次扫描与周围的设备数",
        "警示": "警报", "一個與主人分開的 Find My 配件持續跟著你，觸發警示": "一个与主人分开的 Find My 配件持续跟着你，触发警报",
        "警示歷史": "警报历史", "觸發過警示的追蹤器、出現的時段與依序經過的地點": "触发过警报的追踪器、出现的时段与依次经过的地点",
        "房間檢查": "房间检查", "旅館房間裡可能是攝影機的裝置，每一個都寫出判斷理由": "酒店房间里可能是摄像头的设备，每一个都写出判断理由",
        "會議室檢查": "会议室检查", "建立基準之後，房間裡多出一支還開著藍牙的手機": "建立基准之后，房间里多出一部还开着蓝牙的手机",
        "周圍手機洩漏的 Wi-Fi 名稱": "周围手机泄露的 Wi-Fi 名称", "手機找 Wi-Fi 時送出的網路名稱，看得出去過哪些地方": "手机寻找 Wi-Fi 时发出的网络名称，看得出去过哪些地方",
        "這支手機給熱點看到的資訊": "这部手机被热点看到的信息", "連上偵測器熱點的手機報上的名稱與查詢過的網域": "连上探测器热点的手机报上的名称与查询过的域名",
        "出門": "出门", "家": "家", "辦公室": "办公室",
        "示範品牌 的裝置": "演示品牌 的设备", "連在「Room-1203」": "连在“Room-1203”",
        "MAC 位址屬於攝影機品牌 示範品牌\n持續上傳：3 輪監聽有 3 輪在送資料，平均 38 KB/s，送出是收到的 21 倍\n":
            "MAC 地址属于摄像头品牌 演示品牌\n持续上传：3 轮监听有 3 轮在发送数据，平均 38 KB/s，发送量是接收量的 21 倍\n",
        "藍牙裝置": "蓝牙设备", "示範模組廠": "演示模组厂",
        "藍牙廣播的公司代碼或服務屬於 示範模組廠，這家的晶片或模組常用在便宜的 Wi-Fi 攝影機，也用在插座、燈泡等智慧家電\n":
            "蓝牙广播的公司代码或服务属于 演示模组厂，这家的芯片或模块常用在便宜的 Wi-Fi 摄像头上，也用在插座、灯泡等智能家电\n",
        "「Room-1203」": "“Room-1203”", "隨機位址的裝置": "随机地址的设备",
        "位址是隨機產生的，多半是手機、平板或電腦\n": "地址是随机生成的，多半是手机、平板或电脑\n",
        "iPhone 或 iPad（有行動網路）": "iPhone 或 iPad（有移动网络）", "螢幕亮著": "屏幕亮着", "Windows 筆電": "Windows 笔记本电脑",
        "示範用的 iPhone": "演示用的 iPhone", "示範用的 Galaxy": "演示用的 Galaxy",
        "示範公司-員工": "演示公司-员工", "王小明的家": "王小明的家",
        "示範資料：名稱與位址都是虛構的，按鈕不會連到任何裝置": "演示数据：名称与地址都是虚构的，按钮不会连接到任何设备",
        "示範資料沒有記錄可以下載": "演示数据没有记录可以下载",
    },
    "en": {
        "沒有發現": "Nothing found", "附近沒有追蹤器，畫面顯示最近一次掃描與周圍的裝置數": "No trackers nearby; the screen shows the last scan and how many devices are around",
        "警示": "Alert", "一個與主人分開的 Find My 配件持續跟著你，觸發警示": "A Find My accessory separated from its owner keeps following you and triggers an alert",
        "警示歷史": "Alert history", "觸發過警示的追蹤器、出現的時段與依序經過的地點": "Trackers that triggered an alert, when they were seen and the places they passed through",
        "房間檢查": "Room check", "旅館房間裡可能是攝影機的裝置，每一個都寫出判斷理由": "Devices in a hotel room that may be cameras, each with the reason",
        "會議室檢查": "Meeting room check", "建立基準之後，房間裡多出一支還開著藍牙的手機": "After the baseline, one more phone with Bluetooth still on shows up in the room",
        "周圍手機洩漏的 Wi-Fi 名稱": "Wi-Fi names leaked by phones nearby", "手機找 Wi-Fi 時送出的網路名稱，看得出去過哪些地方": "Network names phones send while looking for Wi-Fi reveal places they have been",
        "這支手機給熱點看到的資訊": "What the hotspot sees from this phone", "連上偵測器熱點的手機報上的名稱與查詢過的網域": "The name a phone on the detector’s hotspot reports and the domains it looked up",
        "出門": "Leaving home", "家": "Home", "辦公室": "Office",
        "示範品牌 的裝置": "DemoBrand device", "連在「Room-1203」": "On “Room-1203”",
        "MAC 位址屬於攝影機品牌 示範品牌\n持續上傳：3 輪監聽有 3 輪在送資料，平均 38 KB/s，送出是收到的 21 倍\n":
            "MAC address is from camera brand DemoBrand\nSteady upload: of 3 rounds, 3 sending data, average 38 KB/s, sends 21x what it receives\n",
        "藍牙裝置": "Bluetooth device", "示範模組廠": "DemoModules",
        "藍牙廣播的公司代碼或服務屬於 示範模組廠，這家的晶片或模組常用在便宜的 Wi-Fi 攝影機，也用在插座、燈泡等智慧家電\n":
            "Bluetooth company ID or service is from DemoModules, whose chips are common in cheap Wi-Fi cameras, smart plugs and bulbs\n",
        "「Room-1203」": "“Room-1203”", "隨機位址的裝置": "Random-address device",
        "位址是隨機產生的，多半是手機、平板或電腦\n": "Random address, most likely a phone, tablet or computer\n",
        "iPhone 或 iPad（有行動網路）": "iPhone or iPad (with mobile data)", "螢幕亮著": "Screen on", "Windows 筆電": "Windows laptop",
        "示範用的 iPhone": "Demo iPhone", "示範用的 Galaxy": "Demo Galaxy",
        "示範公司-員工": "DemoCorp-Staff", "王小明的家": "Alex-Home",
        "示範資料：名稱與位址都是虛構的，按鈕不會連到任何裝置": "Demo data: names and addresses are made up, and the buttons are not connected to any device",
        "示範資料沒有記錄可以下載": "Demo data has no log to download",
    },
}


def tr(obj, lang):
    """把假資料裡的中文字串換成 lang 的翻譯（整個字串比對，dict 與 list 往下找）。zh-TW 原樣回傳"""
    if lang == "zh-TW":
        return obj
    if isinstance(obj, str):
        return DEMO_TEXT[lang].get(obj, obj)
    if isinstance(obj, list):
        return [tr(x, lang) for x in obj]
    if isinstance(obj, dict):
        return {k: tr(v, lang) for k, v in obj.items()}
    return obj


def demo_for(lang):
    """網站上 lang 的情境，假資料一起換掉。示範用的 BASE、PLACES 這些也在 demo_script() 裡換"""
    return [tr(s, lang) for s in DEMO]


def demo_script(scn, shot=False, lang="zh-TW"):
    """模擬面板與截圖用的 <script>：換掉 fetch，打開指定的分頁。

    模擬面板放在 sandbox 的 iframe 裡，讀不到 localStorage，所以載入後直接呼叫面板的 showTab()。
    shot=True 時不加「示範資料」的標示，捲到情境指定的元素，給截圖用。
    """
    import json
    fx = tr(dict(_DEMO_BASE, **scn.get("status", {})), lang)
    stub = FETCH_STUB % {"fx": json.dumps(fx, ensure_ascii=False), "rx": json.dumps(scn.get("room", ROOM_IDLE), ensure_ascii=False),
                         "hx": json.dumps(tr(scn.get("hist", _HIST_DEMO), lang), ensure_ascii=False),
                         "px": json.dumps(tr(scn.get("places", PLACES), lang), ensure_ascii=False),
                         "qx": json.dumps(scn.get("probes", {"ver": 0}), ensure_ascii=False),
                         "mx": json.dumps(scn.get("meeting", {"ver": 0}), ensure_ascii=False),
                         "lx": json.dumps(scn.get("leak", LEAK_DEMO), ensure_ascii=False),
                         "tx": json.dumps(scn.get("patrol", PATROL_NONE), ensure_ascii=False),
                         "plx": json.dumps(scn.get("patrolLog", []), ensure_ascii=False)}
    note = ("" if shot else "document.body.insertAdjacentHTML('afterbegin','<p role=\"note\" style=\"margin:0;padding:6px 12px;"
            "font:14px/1.5 system-ui,sans-serif;background:#fff3cd;color:#3d2e00;text-align:center\">"
            + tr("示範資料：名稱與位址都是虛構的，按鈕不會連到任何裝置", lang) + "</p>');")
    # 無頭瀏覽器捲動之後截圖，畫面常常沒畫完。改成把目標所在區塊之前的兄弟元素藏起來，不必捲動
    scroll = ("setTimeout(()=>{let e=document.getElementById(%s);while(e&&e.parentElement&&e.parentElement.tagName!='SECTION')"
              "e=e.parentElement;for(let x=e&&e.previousElementSibling;x;x=x.previousElementSibling)x.hidden=true;},300);"
              % json.dumps(scn["scroll"]) if shot and scn.get("scroll") else "")
    # 不經過 fetch 的請求也擋掉：上傳韌體用 XMLHttpRequest，下載記錄直接換網址
    block = ("window.XMLHttpRequest=function(){this.open=this.send=this.setRequestHeader=()=>{};this.upload={};};"
             "addEventListener('click',e=>{const b=e.target.closest&&e.target.closest('[onclick*=\"location.href\"]');"
             "if(b){e.stopImmediatePropagation();e.preventDefault();toast(" + json.dumps(tr("示範資料沒有記錄可以下載", lang)) + ");}},true);")
    return ("<script>\n%s%s"
            "addEventListener('load',()=>{showTab(%s);%s%s});\n</script>\n") % (stub, block, json.dumps(scn["tab"]), note, scroll)
