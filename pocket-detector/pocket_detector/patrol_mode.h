// 巡查模式的狀態與函式（規則見 patrol.h）。
//
// 這個檔案是 pocket_detector.ino 的一部分，用到主程式的全域變數與函式，不能單獨編譯，
// 電腦上的單元測試測的是 patrol.h。主程式 include 這個檔案兩次：
//   - 第一次在「執行中可調整的設定」段，放巡查的狀態，後面的出現紀錄、警示判斷都讀得到
//   - 第二次在「巡查模式」段，放函式，這時用到的追蹤器紀錄、自動發聲的佇列都已經宣告
// 在第二次 include 之前呼叫的函式，宣告寫在主程式前面的函式宣告區。
#ifndef PATROL_MODE_H_STATE
#define PATROL_MODE_H_STATE

// 巡查模式（patrol.h）：只要出現就列出，不判斷是否跟著你。不存進 NVS，重新開機回到一般模式
static bool patrolOn = false;
// 巡查不存進 NVS，重新開機就停了，在外面巡查到一半停掉也不會發現（2026-12-06 一次巡查就這樣中斷）
static const defer::Reg patrolDefer(defer::PATROL, "patrol", [](uint32_t) { return patrolOn; });
static uint32_t patrolStartedAt = 0;
static uint32_t patrolSeen = 0;        // 巡查開始後新看到的追蹤器數
static uint32_t patrolNewThisScan = 0;  // 這次掃描新看到的，掃描結束後合併成一則提醒
// 這次巡查讓它響成功的位址。清單最多 MAX_TRACKED 筆，巡查開太久時較早的追蹤器會被擠出清單，
// 結果跟著消失，響了幾個另外累計（2026-12-07 巡查 26 小時，成功 11 次，清單上只剩 1 個）
static std::vector<std::string> patrolRang;
static uint32_t patrolVer = 0;
// 巡查時自動讓它響：巡查中新出現、響得起來的追蹤器，每個在這次巡查自動響一次，響完繼續巡查。
// 會讓路人的追蹤器響，面板要先看說明再開啟。不存進 NVS，預設關閉
static bool patrolSound = false;
// 巡查紀錄（patrol.h）：每一次巡查一筆，存在 flash，關掉巡查或重新開機後在「歷史」分頁看得到。
// 巡查中每 2 分鐘，或有新的追蹤器、讓它響的結果變了就存一次，斷電也只少最後一段
static const char* PATROL_LOG = "/patrol_log.json";
static const char* PATROL_LOG_TMP = "/patrol_log.json.tmp";
static const uint32_t PATROL_SAVE_MS = 2UL * 60 * 1000;
static std::string patrolLog = "[]";
static bool patrolLogged = false;  // 這次巡查已經存過一筆，之後取代它
static uint32_t patrolSavedAt = 0, patrolSoundSig = 0, patrolLogVer = 0, patrolStartEpoch = 0;

#elif !defined(PATROL_MODE_H_FUNCS)
#define PATROL_MODE_H_FUNCS

// 巡查清單：巡查期間看過的每一個追蹤器（Apple 自家裝置只計數），交給面板的 /api/patrol。
// 這次掃描有新的追蹤器時，藍牙文字通道合併成一則提醒，記錄寫一行不含位址的 PATROL
static inline void patrolRows(std::vector<patrol::Row>& rows, uint32_t& apple) {
  apple = 0;
  for (const auto& t : table) {
    if (t.type == TrackerType::AppleDevice && !t.alerted) {
      apple++;
      continue;
    }
    patrol::Row r{t.addr, trackerShort(t.type), t.rssi, t.firstSeen, t.lastSeen, t.windows};
    r.sound = t.sound;  // 讓它響的結果，追蹤器的紀錄沒有時（這次開機前響的）用歷史的
    if (r.sound < 0)
      if (const TrackHist* h = findHistory(t.addr)) r.sound = h->sound;
    rows.push_back(r);
  }
  patrol::sortRows(rows);
}

static inline void publishPatrolLog() {
  webpanel::publishPatrolLog(String(patrolLog.c_str()));
  patrolLogVer++;
}

// 把這次巡查存成一筆巡查紀錄。final 為 true 是巡查結束時存的最後一筆
static inline void savePatrolRecord(uint32_t now, bool final) {
  std::vector<patrol::Row> rows;
  uint32_t apple;
  patrolRows(rows, apple);
  const std::string rec = patrol::recordJson(!final, patrolStartEpoch, patrolStartedAt, now, patrolSeen, apple, rows,
                                                patrolRang.size());
  patrolLog = patrol::upsertLog(patrolLog, rec, patrolLogged);
  patrolLogged = true;
  patrolSavedAt = now;
  if (logMounted && !writeFileAtomic(PATROL_LOG, PATROL_LOG_TMP, String(patrolLog.c_str()))) {
    out.printf("PATROL,%lu,save_failed\n", (unsigned long)scanCount);
  }
  publishPatrolLog();
}

static inline void clearPatrolLog() {
  if (logMounted) FFat.remove(PATROL_LOG);
  patrolLog = "[]";
  patrolLogged = false;
  out.printf("PATROL,%lu,log_cleared\n", (unsigned long)scanCount);
  flushLog();
  publishPatrolLog();
  publishSnapshot();
}

// 開機時讀出巡查紀錄。上一次開機巡查到一半就斷電的那筆，標成已結束
static inline void loadPatrolLog() {
  if (!logMounted) return;
  const String raw = readFileText(PATROL_LOG);
  patrolLog = patrol::closeInterrupted(std::string(raw.c_str()));
  if (raw.length() && patrolLog != std::string(raw.c_str())) {
    writeFileAtomic(PATROL_LOG, PATROL_LOG_TMP, String(patrolLog.c_str()));
  }
  publishPatrolLog();
}

static inline void publishPatrolList(uint32_t now) {
  std::vector<patrol::Row> rows;
  uint32_t apple;
  patrolRows(rows, apple);
  if (patrolOn) {
    uint32_t sig = rows.size();
    for (const auto& r : rows) sig = sig * 31 + (uint8_t)(r.sound + 1);
    if (!patrolLogged || patrolNewThisScan || sig != patrolSoundSig || now - patrolSavedAt >= PATROL_SAVE_MS) {
      patrolSoundSig = sig;
      savePatrolRecord(now, false);
    }
  }
  webpanel::publishPatrol(patrol::json(patrolOn, now, patrolStartedAt, patrolSeen, apple, rows, patrolRang.size(),
                                           MAX_TRACKED)
                              .c_str());
  patrolVer++;
  if (patrolOn && patrolNewThisScan) {
    // PATROL,掃描次數,new,這次新出現的數量,巡查開始後看過的數量
    out.printf("PATROL,%lu,new,%lu,%lu\n", (unsigned long)scanCount, (unsigned long)patrolNewThisScan,
               (unsigned long)patrolSeen);
    phonelink::send(String(TR("巡查：新出現 ")) + patrolNewThisScan + TR(" 個追蹤器，這次巡查共看過 ") + patrolSeen +
                    TR(" 個\n"));
  }
  patrolNewThisScan = 0;
}

// 巡查模式的開關。不存進 NVS。關掉之後回到一般的偵測：巡查期間一直跟著你的追蹤器，
// 下一次掃描就可能觸發警示，30 分鐘沒出現的在下一次掃描移除
static inline void setPatrol(bool on) {
  if (on == patrolOn) return;
  if (!on) savePatrolRecord(millis(), true);  // 結束前存下這次巡查的最後一筆
  patrolOn = on;
  patrolLogged = false;
  if (on) {
    patrolStartedAt = millis();
    patrolStartEpoch = timeKnown ? epochNow() : 0;
    patrolSeen = patrolNewThisScan = 0;
    patrolRang.clear();
  }
  // 每個追蹤器在一次巡查裡最多自動響一次：清掉上一次巡查排的
  autoSoundList.erase(std::remove_if(autoSoundList.begin(), autoSoundList.end(),
                                     [](const AutoSoundRec& a) { return a.patrol; }),
                      autoSoundList.end());
  // PATROL,掃描次數,on 或 off,巡查開始後看過的數量
  out.printf("PATROL,%lu,%s,%lu\n", (unsigned long)scanCount, on ? "on" : "off", (unsigned long)patrolSeen);
  flushLog();
  publishPatrolList(millis());
  publishSnapshot();
}

// 序列埠的 patrol status，給實機測試比對，不含位址。假追蹤器在清單上時附上它讓它響的結果：
// PATROLSTAT,巡查中,自動讓它響,看過的數量,響了幾個,清單筆數,假追蹤器的結果（不在清單是 none）,
// 紀錄筆數,最新一筆還在巡查,最新一筆的 up,最新一筆響了幾個
static inline void printPatrolStatus() {
  std::vector<patrol::Row> rows;
  uint32_t apple;
  patrolRows(rows, apple);
  String fake = "none";
  for (const auto& r : rows)
    if (r.addr == FAKE_ADDR) fake = String((int)r.sound);
  const patrol::LogSummary l = patrol::summarize(patrolLog);
  Serial.printf("PATROLSTAT,%d,%d,%lu,%lu,%u,%s,%u,%d,%ld,%ld\n", patrolOn, patrolSound, (unsigned long)patrolSeen,
                (unsigned long)patrolRang.size(), (unsigned)rows.size(), fake.c_str(), (unsigned)l.count, l.running,
                l.up, l.rang);
}

// 巡查時自動讓它響的開關。面板在開啟前先顯示說明，確認後才送出
static inline void setPatrolSound(bool on) {
  if (on == patrolSound) return;
  patrolSound = on;
  // PATROL,掃描次數,sound_on 或 sound_off
  out.printf("PATROL,%lu,%s\n", (unsigned long)scanCount, on ? "sound_on" : "sound_off");
  flushLog();
  publishSnapshot();
}

#endif
