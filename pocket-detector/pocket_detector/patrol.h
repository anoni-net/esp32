// 巡查模式：帶著偵測器在路上檢查有沒有被放了追蹤器，只要出現就列出來，不判斷是否跟著你。
//
// 打開時：
//   - 掃描間隔改成 PATROL_INTERVAL_MS，不改存檔的設定，關掉或重新開機就回到原本的間隔
//   - 不觸發新的警示，也不自動發聲，「讓它響」照常可以按
//   - 巡查期間看過的追蹤器不因為 30 分鐘沒出現而移除，清單一直留著（總數仍受 MAX_TRACKED 限制）
//   - 清單依第一次出現排序，新看到的在前。已經在清單上的位置不再變動，面板每次更新時畫面不會跳
// Apple 自家裝置（iPhone、Mac 等與主人分開時的 Find My 廣播）路上到處都是，平常只在觸發警示時列出，
// 巡查不警示，所以不列出，只計數。
//
// 只依賴 C++ 標準函式庫，tests/unit/test_patrol.cpp 在電腦上編譯同一份。
#pragma once
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <algorithm>
#include <string>
#include <vector>

namespace patrol {

static const uint32_t PATROL_INTERVAL_MS = 15000;

// 巡查時自動讓它響與面板的新追蹤器提示，只看訊號強於這個值的追蹤器（大約幾公尺內）。
// 2026-12-06 兩次帶出門巡查，自動讓它響成功的都在 -92 到 -96 dBm，響的是很遠的路人包包，
// 分不出是哪一個。一路上新出現的追蹤器，訊號強過 -80 dBm 的約十分之一
static const int NEAR_RSSI = -80;
static inline bool nearEnough(int rssi) { return rssi >= NEAR_RSSI; }

// 追蹤器的紀錄要不要保留：巡查中，Apple 自家裝置以外的一律保留，其他照原本 forgetMs 移除
static inline bool keep(bool patrolOn, bool appleDevice, uint32_t now, uint32_t lastSeen, uint32_t forgetMs) {
  if (patrolOn && !appleDevice) return true;
  return now - lastSeen <= forgetMs;
}

// 排程用的掃描間隔：巡查中用 PATROL_INTERVAL_MS，否則用存檔的設定
static inline uint32_t intervalMs(bool patrolOn, uint32_t savedMs) { return patrolOn ? PATROL_INTERVAL_MS : savedMs; }

struct Row {
  std::string addr;
  const char* type;
  int rssi;
  uint32_t firstMs, lastMs;
  uint16_t windows;
  int8_t sound = -1;  // 最近一次讓它響的結果（trackersound::Result），-1 代表沒有響過
};

// 新看到的在前（第一次出現的時間），同一時間再依位址。只看不會變的欄位，順序固定，
// 追蹤器出現或離開都不會讓已經列出的換位置
static inline void sortRows(std::vector<Row>& v) {
  std::sort(v.begin(), v.end(), [](const Row& a, const Row& b) {
    if (a.firstMs != b.firstMs) return a.firstMs > b.firstMs;
    return a.addr < b.addr;
  });
}

// 給面板的 JSON（/api/patrol）。first、ago 是幾秒前，seen 是巡查開始後新看到的追蹤器數，
// apple 是沒有列出的 Apple 自家裝置數，near 是面板提示新追蹤器的訊號門檻（NEAR_RSSI），
// rang 是這次巡查讓它響成功的數量（另外累計，擠出清單的也算），max 是清單最多幾筆（滿了之後
// 最久沒出現的移出清單），sound 是最近一次讓它響的結果（-1 是沒有響過）。
// 位址與類型都是偵測器自己產生的文字，不需要跳脫
static inline std::string json(bool on, uint32_t now, uint32_t startedMs, uint32_t seen, uint32_t apple,
                               const std::vector<Row>& rows, uint32_t rang = 0, uint32_t maxRows = 0) {
  char b[200];
  snprintf(b, sizeof(b),
           "{\"on\":%s,\"sec\":%lu,\"seen\":%lu,\"apple\":%lu,\"near\":%d,\"rang\":%lu,\"max\":%lu,\"trk\":[",
           on ? "true" : "false", (unsigned long)(on ? (now - startedMs) / 1000 : 0), (unsigned long)seen,
           (unsigned long)apple, NEAR_RSSI, (unsigned long)rang, (unsigned long)maxRows);
  std::string j = b;
  for (size_t i = 0; i < rows.size(); i++) {
    const Row& r = rows[i];
    snprintf(b, sizeof(b), "%s{\"addr\":\"%s\",\"type\":\"%s\",\"rssi\":%d,\"first\":%lu,\"ago\":%lu,\"win\":%u,\"sound\":%d}",
             i ? "," : "", r.addr.c_str(), r.type, r.rssi, (unsigned long)((now - r.firstMs) / 1000),
             (unsigned long)((now - r.lastMs) / 1000), (unsigned)r.windows, (int)r.sound);
    j += b;
  }
  j += "]}";
  return j;
}

// ---- 巡查紀錄：每一次巡查存成一筆，寫進 flash，關掉巡查或重新開機後也看得到 ----

static const size_t LOG_KEEP = 10;               // 最多保留幾次巡查
static const size_t LOG_MAX_BYTES = 160 * 1024;  // 合計的上限，超過就丟最舊的

// 一次巡查的紀錄。epoch 是開始的時間（沒對時是 0），up 是開始時開機後的秒數，dur 是巡查多久。
// 每個追蹤器的 first、last 是巡查開始後的秒數，巡查前就在清單上的是負的。
// on 為 true 是還在巡查中存的，rang 是讓它響成功的數量：清單上響成功的，和另外累計的
// rangSoFar（擠出清單的也算）取大的
static inline std::string recordJson(bool on, uint32_t startEpoch, uint32_t startMs, uint32_t now, uint32_t seen,
                                     uint32_t apple, const std::vector<Row>& rows, uint32_t rangSoFar = 0) {
  uint32_t rang = 0;
  for (const auto& r : rows) rang += r.sound == 0;
  rang = std::max(rang, rangSoFar);
  char b[200];
  snprintf(b, sizeof(b), "{\"on\":%s,\"epoch\":%lu,\"up\":%lu,\"dur\":%lu,\"seen\":%lu,\"apple\":%lu,\"rang\":%lu,\"trk\":[",
           on ? "true" : "false", (unsigned long)startEpoch, (unsigned long)(startMs / 1000),
           (unsigned long)((now - startMs) / 1000), (unsigned long)seen, (unsigned long)apple, (unsigned long)rang);
  std::string j = b;
  for (size_t i = 0; i < rows.size(); i++) {
    const Row& r = rows[i];
    snprintf(b, sizeof(b), "%s{\"addr\":\"%s\",\"type\":\"%s\",\"rssi\":%d,\"first\":%ld,\"last\":%ld,\"win\":%u,\"sound\":%d}",
             i ? "," : "", r.addr.c_str(), r.type, r.rssi, (long)(int32_t)(r.firstMs - startMs) / 1000,
             (long)(int32_t)(r.lastMs - startMs) / 1000, (unsigned)r.windows, (int)r.sound);
    j += b;
  }
  j += "]}";
  return j;
}

// 把 JSON 陣列拆成最外層的物件，字串裡的大括號不算
static inline std::vector<std::string> splitObjects(const std::string& a) {
  std::vector<std::string> list;
  int depth = 0;
  long start = -1;
  bool inStr = false, esc = false;
  for (size_t i = 0; i < a.size(); i++) {
    const char c = a[i];
    if (inStr) {
      if (esc) esc = false;
      else if (c == '\\') esc = true;
      else if (c == '"') inStr = false;
      continue;
    }
    if (c == '"') {
      inStr = true;
    } else if (c == '{') {
      if (depth++ == 0) start = (long)i;
    } else if (c == '}' && depth > 0 && --depth == 0 && start >= 0) {
      list.push_back(a.substr(start, i + 1 - start));
      start = -1;
    }
  }
  return list;
}

// 把這次巡查的紀錄放到最前面。replaceFirst 為 true 時取代第一筆（同一次巡查之前存的），
// 超過 LOG_KEEP 筆或 LOG_MAX_BYTES 時丟最舊的，至少留這一筆
static inline std::string upsertLog(const std::string& file, const std::string& rec, bool replaceFirst) {
  std::vector<std::string> list = splitObjects(file);
  if (replaceFirst && !list.empty()) list.erase(list.begin());
  list.insert(list.begin(), rec);
  size_t total = 0;
  for (const auto& j : list) total += j.size() + 1;
  while (list.size() > LOG_KEEP || (total > LOG_MAX_BYTES && list.size() > 1)) {
    total -= list.back().size() + 1;
    list.pop_back();
  }
  std::string a = "[";
  for (size_t i = 0; i < list.size(); i++) {
    if (i) a += ",";
    a += list[i];
  }
  return a + "]";
}

// 開機時：上一次開機巡查到一半就斷電的那筆，改成已結束並標示 cut
static inline std::string closeInterrupted(const std::string& file) {
  std::vector<std::string> list = splitObjects(file);
  std::string a = "[";
  for (size_t i = 0; i < list.size(); i++) {
    std::string j = list[i];
    const std::string open = "{\"on\":true,";
    if (j.compare(0, open.size(), open) == 0) j = "{\"on\":false,\"cut\":true," + j.substr(open.size());
    if (i) a += ",";
    a += j;
  }
  return a + "]";
}

// 巡查紀錄的摘要，給序列埠的 patrol status（實機測試用）：幾筆、最新一筆是否還在巡查、
// 最新一筆開始時開機後的秒數（up，用來認出同一次巡查）與響了幾個。不含位址
struct LogSummary {
  size_t count = 0;
  bool running = false;
  long up = -1, rang = -1;
};

static inline long numberAfter(const std::string& j, const char* key) {
  const size_t at = j.find(key);
  return at == std::string::npos ? -1 : strtol(j.c_str() + at + strlen(key), nullptr, 10);
}

static inline LogSummary summarize(const std::string& file) {
  LogSummary s;
  const std::vector<std::string> list = splitObjects(file);
  s.count = list.size();
  if (list.empty()) return s;
  const std::string& j = list[0];
  s.running = j.compare(0, 10, "{\"on\":true") == 0;
  s.up = numberAfter(j, "\"up\":");
  s.rang = numberAfter(j, "\"rang\":");
  return s;
}

}  // namespace patrol
