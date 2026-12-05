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
#include <algorithm>
#include <string>
#include <vector>

namespace patrol {

static const uint32_t PATROL_INTERVAL_MS = 15000;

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
// apple 是沒有列出的 Apple 自家裝置數。位址與類型都是偵測器自己產生的文字，不需要跳脫
static inline std::string json(bool on, uint32_t now, uint32_t startedMs, uint32_t seen, uint32_t apple,
                               const std::vector<Row>& rows) {
  char b[160];
  snprintf(b, sizeof(b), "{\"on\":%s,\"sec\":%lu,\"seen\":%lu,\"apple\":%lu,\"trk\":[", on ? "true" : "false",
           (unsigned long)(on ? (now - startedMs) / 1000 : 0), (unsigned long)seen, (unsigned long)apple);
  std::string j = b;
  for (size_t i = 0; i < rows.size(); i++) {
    const Row& r = rows[i];
    snprintf(b, sizeof(b), "%s{\"addr\":\"%s\",\"type\":\"%s\",\"rssi\":%d,\"first\":%lu,\"ago\":%lu,\"win\":%u}",
             i ? "," : "", r.addr.c_str(), r.type, r.rssi, (unsigned long)((now - r.firstMs) / 1000),
             (unsigned long)((now - r.lastMs) / 1000), (unsigned)r.windows);
    j += b;
  }
  j += "]}";
  return j;
}

}  // namespace patrol
