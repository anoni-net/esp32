// Apple 自家裝置換位址的串接：iPhone、iPad、Mac 與主人分開時，Find My 廣播的位址約 15 分鐘換一次。
// 每換一次，追蹤表就多一筆從頭累計的新紀錄，帶在身上的裝置一路移動就會被重複警示。
// 2026-11-28 一整天的記錄裡，標準門檻的 3 次警示都來自同一台裝置換出來的 3 個位址。
//
// 換位址時，舊位址消失與新位址出現在同一次掃描，訊號強度相近。這裡在新位址出現的下一次掃描才判斷，
// 偶爾漏掃一次的舊位址不會被誤當成換掉了：
//
// - 舊位址：最後一次出現在 2 到 3 次掃描之前（容許換位址時剛好漏掃一次），之後都沒再出現
// - 新位址：上一次掃描第一次出現，這一次掃描也還在
// - 舊位址最近幾次的平均訊號、新位址最強的訊號都要強於 MIN_RSSI，兩者相差不超過 MAX_DIFF
// - 只接受一對一：一個舊位址只有一個新位址符合、這個新位址也只有這個舊位址符合。
//   好幾台裝置同時換位址、訊號又相近時不串接，寧可多一筆紀錄也不要串錯
//
// 參數用 2026-11-27、11-28 兩天的記錄照這裡的整數算法模擬過：11-28 的 3 次警示變成 1 次，11-27 維持 2 次。
// MAX_DIFF 放寬到 12 時 11-28 是 2 次，參數只用這一天的資料調過，需要更多記錄確認。
// 只處理 Apple 自家裝置，AirTag、DULT 追蹤器維持原本的規則。不依賴 Arduino，韌體與 tests/unit/ 編譯同一份。
#pragma once
#include <stddef.h>
#include <stdint.h>

#include <utility>
#include <vector>

namespace rotation {

static const int MIN_RSSI = -75;  // 只串接訊號夠強、帶在身邊的裝置。路過的裝置很多，弱訊號容易串錯
static const int MAX_DIFF = 10;   // 舊位址平均訊號與新位址最強訊號的差（dB）

struct Entry {
  uint32_t firstScan;  // 第一次出現在第幾次掃描
  uint32_t lastScan;   // 最近一次出現在第幾次掃描
  int avgRssi;         // 最近幾次的平均訊號
  int bestRssi;        // 出現以來最強的訊號
};

// 找出這次掃描（scan）可以串接的舊位址與新位址，回傳 entries 裡的索引（舊, 新）
static inline std::vector<std::pair<size_t, size_t>> match(const std::vector<Entry>& entries, uint32_t scan) {
  std::vector<std::pair<size_t, size_t>> out;
  if (scan < 3) return out;
  std::vector<size_t> gone, fresh;
  for (size_t i = 0; i < entries.size(); i++) {
    const Entry& e = entries[i];
    if (e.firstScan == scan - 1 && e.lastScan == scan && e.bestRssi >= MIN_RSSI) fresh.push_back(i);
    if (e.lastScan + 3 >= scan && e.lastScan + 2 <= scan && e.avgRssi >= MIN_RSSI) gone.push_back(i);
  }
  auto close = [&](size_t g, size_t f) {
    const int d = entries[f].bestRssi - entries[g].avgRssi;
    return d <= MAX_DIFF && d >= -MAX_DIFF;
  };
  for (size_t g : gone) {
    size_t pick = 0, n = 0;
    for (size_t f : fresh) {
      if (close(g, f)) {
        pick = f;
        n++;
      }
    }
    if (n != 1) continue;
    size_t back = 0;
    for (size_t g2 : gone) {
      if (close(g2, pick)) back++;
    }
    if (back == 1) out.push_back({g, pick});
  }
  return out;
}

}  // namespace rotation
