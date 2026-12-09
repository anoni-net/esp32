// 自動發聲的設定、佇列與函式。佇列有三種來源：觸發警示、協助周圍的人、巡查時自動讓它響，
// 每個位址只排一次，掃描結束後一次處理一個（processAutoSound）。
//
// 這個檔案是 pocket_detector.ino 的一部分，用到主程式的全域變數與函式，不能單獨編譯。
// 主程式 include 這個檔案兩次：
//   - 第一次在「flash 記錄」段，放設定與佇列，前面宣告的巡查狀態、後面的警示判斷都讀得到
//   - 第二次在「自動發聲」段，放函式，這時追蹤器紀錄與發聲的函式都已經宣告
// 在第二次 include 之前呼叫的函式，宣告寫在主程式前面的函式宣告區。
#ifndef AUTO_SOUND_H_STATE
#define AUTO_SOUND_H_STATE

// 發現時自動發聲：觸發警示時自動走 DULT 發聲流程。預設關閉，存在 NVS
// 自動發聲：0 關閉（只能手動）、1 跟著我移動時（要開移動判斷）、2 也協助周圍的人
// 2026-11-26 實測，敏感門檻又沒開移動判斷時，辦公室裡不動的 DULT 追蹤器觸發警示，自動響了兩次，
// 旁人聽到也不知道是誰的。所以只有確認一直跟著你（經過好幾個地點）才自動發聲。
// 協助周圍的人要自己打開：DULT 追蹤器與主人分開、在很近的距離出現一段時間，也讓它響一次
static uint8_t autoMode = 0;
static const int HELP_RSSI = -70;                      // 協助周圍的人：訊號要強於這個值
static const uint32_t HELP_SPAN_MS = 10UL * 60 * 1000;  // 協助周圍的人：至少出現這麼久
static const uint8_t AUTO_SOUND_TRIES = 3;
static std::vector<AutoSoundRec> autoSoundList;

#elif !defined(AUTO_SOUND_H_FUNCS)
#define AUTO_SOUND_H_FUNCS

// 加進自動發聲的佇列。每個位址只排一次，重新開機前不會再自動響第二次
static inline void queueAutoSound(const std::string& addr, bool help, bool patrol) {
  for (const auto& a : autoSoundList) {
    if (a.addr == addr) return;
  }
  autoSoundList.push_back({addr, 0, false, help, patrol});
}

// 讓它響的結果也記在追蹤器的紀錄（巡查清單讀它），歷史滿了被擠掉時結果不會跟著消失
static inline void noteSoundResult(const std::string& addr, int r) {
  for (auto& t : table) {
    if (t.addr == addr) t.sound = (int8_t)r;
  }
  if (patrolOn && r == trackersound::OK &&
      std::find(patrolRang.begin(), patrolRang.end(), addr) == patrolRang.end())
    patrolRang.push_back(addr);
}

// 每次掃描完，對一個觸發過警示、這次也有出現的追蹤器自動發聲。找不到、連不上、沒回覆時
// 之後的掃描再試，最多 AUTO_SOUND_TRIES 次。成功、不支援或明確拒絕就不再嘗試。
// 一次掃描只處理一個（發聲會讓主程式停住數秒），優先挑嘗試次數最少的，
// 一直連不上的追蹤器不會卡住其他追蹤器。windowMs 是這次掃描整理藍牙結果的時間（finishScanWindow 的 now），
// 這次有出現的追蹤器 lastSeen 就是它。不能用掃描做完的時間：打開移動判斷時，之後的 Wi-Fi 掃描
// 要約 2 秒，2026-12-09 實機測試時跟著我移動時的自動發聲因此一次都沒有響
static inline void processAutoSound(uint32_t windowMs) {
  // 巡查中只處理巡查時自動讓它響的，巡查前排進佇列的不在巡查中自己響。一般模式不處理巡查排的
  const bool patrolRing = patrolOn && patrolSound;
  if (!patrolRing && (autoMode == 0 || patrolOn)) return;
  AutoSoundRec* pick = nullptr;
  for (auto& a : autoSoundList) {
    if (a.done || a.attempts >= AUTO_SOUND_TRIES) continue;
    if (a.patrol != patrolRing) continue;
    bool present = false;
    for (const auto& t : table) {
      // 協助周圍的人，發聲時也要在很近的距離
      // 巡查時自動讓它響也一樣，太遠的響了也分不出是哪一個（patrol::NEAR_RSSI），之後靠近時再試
      if (t.addr == a.addr && t.lastSeen == windowMs && (!a.help || t.rssi >= HELP_RSSI) &&
          (!a.patrol || patrol::nearEnough(t.rssi)))
        present = true;
    }
    if (!present) continue;
    // 只對可能響得起來的追蹤器發聲：收過 DULT 廣播的、AirTag、Pebblebee，而且廣播接受連線。
    // 2026-11-25 實測，其他 Apple 裝置 336 次嘗試沒有一次成功，去連它們只會讓偵測停下來，
    // 又打擾到陌生人的裝置。AirPods 可能正戴在別人耳朵上，不自動發聲
    TrackHist* h = findHistory(a.addr);
    const bool capable = h && h->connectable &&
                         (h->dult || h->hint == trackersound::HINT_AIRTAG || h->type == TrackerType::Pebblebee);
    if (!capable) {
      a.done = true;
      if (h) {
        h->sound = trackersound::SKIPPED;
        histDirty = true;
      }
      noteSoundResult(a.addr, trackersound::SKIPPED);
      out.printf("AUTOSOUND,%lu,%s,skip\n", (unsigned long)scanCount, CROWD_MODE ? "-" : a.addr.c_str());
      continue;
    }
    if (!pick || a.attempts < pick->attempts) pick = &a;  // 次數相同時維持觸發警示的先後
  }
  if (!pick) return;
  pick->attempts++;
  // AUTOSOUND,掃描次數,位址,try 次數,follow（跟著你）、help（協助周圍的人）或 patrol（巡查）
  out.printf("AUTOSOUND,%lu,%s,try %u,%s\n", (unsigned long)scanCount, CROWD_MODE ? "-" : pick->addr.c_str(),
             pick->attempts, pick->patrol ? "patrol" : pick->help ? "help" : "follow");
  // 先提醒帶著板子的人：附近有追蹤器要響了，可以留意四周
  if (pick->attempts == 1) {
    for (int i = 0; i < 2; i++) {
      beep(60);
      delay(120);
    }
    phonelink::send(String(TR("自動發聲：讓附近的")) +
                    (pick->patrol ? TR("追蹤器（巡查）") : pick->help ? TR("追蹤器（協助周圍的人）") : TR("追蹤器")) +
                    TR("響，留意四周\n"));
  }
  // 產品資訊只對觸發警示或使用者手動選的追蹤器讀取，協助周圍的人與巡查自動響的不讀
  const trackersound::Result r = soundTracker(pick->addr, !pick->help && !pick->patrol);
  pick->done = r == trackersound::OK || r == trackersound::NO_SERVICE || r == trackersound::REFUSED ||
               r == trackersound::NOT_CONNECTABLE;
}

#endif
