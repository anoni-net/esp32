// 自動更新的排程：開關、下一次檢查的時間，以及延後的條件（pollAutoUpdate 的 wait）。
// 新功能會讓重新開機打斷使用者正在做的事時，把條件加進 wait，例如巡查、尋找、房間檢查。
// 下載與安裝和手動從網址更新共用，在主程式的 pollNetUpdate()。
//
// 這個檔案是 pocket_detector.ino 的一部分，用到主程式的全域變數與函式，不能單獨編譯。
// 主程式 include 這個檔案兩次：
//   - 第一次在「執行中可調整的設定」段，放開關與排程的狀態
//   - 第二次在「韌體更新」段，放函式，這時延後條件用到的尋找、房間檢查與巡查的狀態都已經宣告
// 在第二次 include 之前呼叫的函式，宣告寫在主程式前面的函式宣告區。
#ifndef AUTO_UPDATE_H_STATE
#define AUTO_UPDATE_H_STATE

// 自動更新，預設關閉。開啟後從網址更新不必按 BOOT，上傳檔案仍要按
static bool autoUpdate = false;
static bool netAuto = false;      // 這一次檢查是自動更新發起的
static bool netLastAuto = false;  // 面板顯示的上一次結果是不是自動檢查
static uint32_t netDoneAt = 0;    // 上一次檢查結束的時間
static uint32_t autoNextAt = 0;   // 下一次自動檢查的時間
static bool autoNonetLogged = false;  // 附近沒有 Wi-Fi 連續發生時只記一次
static String autoSkip;           // 自動安裝後沒有正常開機的建置時間
static String autoFrom;           // 這次開機是自動更新上來的，更新前的版本

#elif !defined(AUTO_UPDATE_H_FUNCS)
#define AUTO_UPDATE_H_FUNCS

static inline void setAutoUpdate(bool on) {
  autoUpdate = on;
  prefs.putBool("autoupd", on);
  if (on) autoNextAt = millis() + AUTO_FIRST_MS;
  autoNonetLogged = false;
  out.printf("OTA,%lu,auto_%s\n", (unsigned long)scanCount, on ? "on" : "off");
  publishSnapshot();
}

// 自動更新：時間到了就在背景檢查一次。有人正在用板子、或重新開機會讓偵測中斷時延後
static inline void pollAutoUpdate(uint32_t now) {
  if (!autoUpdate || netSsid.length() == 0 || before(autoNextAt, now)) return;
  bool wait = probeOn || netPending || netupdate::busy() || webpanel::otaActive || otaWaitUntil ||
              (webpanel::otaArmedUntil && (int32_t)(webpanel::otaArmedUntil - now) > 0) || roomPending || roomStage ||
              findOn || findWifi || soundBusy || unackedAlert() ||
              // 巡查不存進 NVS，重新開機就停了，在外面巡查到一半停掉也不會發現（2026-12-06 一次巡查就這樣中斷）
              patrolOn;
  // 手機連著熱點時，連上基地台會換頻道讓手機斷線，重新開機也會打斷正在看的面板
  if (!wait && linkWifi && WiFi.softAPgetStationNum() > 0) wait = true;
  for (const auto& t : table) {
    if (wait) break;
    if (!t.alerted && trackerPct(t) >= AUTO_DEFER_PCT) wait = true;
  }
  if (wait) {
    autoNextAt = now + AUTO_DEFER_MS;
    return;
  }
  autoNextAt = now + AUTO_FAIL_MS;  // 萬一沒有開始，也不要每一圈都重試
  requestNetUpdate(false, true);
}

#endif
