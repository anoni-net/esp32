// 房間檢查的假基地台檢查：冒充任何網路的基地台（karma），以及同名但沒有加密的基地台。
//
// karma：Wi-Fi Pineapple 這類設備會回應手機探測請求裡的每一個網路名稱，手機存過的公共 Wi-Fi
// 被它冒充之後會自動連上，之後的流量都經過它。偵測器送出指定名稱的探測請求，名稱每次隨機產生、
// 不可能存在，有基地台用這個名稱回覆，就代表它對任何名稱都回應。
//
// 同名而沒有加密：同一個名稱有加密的基地台，也有沒加密的。有人可能架了同名的開放網路，等手機連上。
// 旅館常見的同名基地台都是同一套系統，加密方式一致，所以只看加密方式不同的情況。
//
// 只依賴 C++ 標準函式庫，tests/unit/test_rogueap.cpp 在電腦上編譯同一份。
#pragma once
#include <stddef.h>
#include <stdint.h>
#include <string.h>
#include <string>
#include <vector>

namespace rogueap {

static const size_t PROBE_LEN = 16;

struct Seen {
  uint8_t bssid[6];
  std::string ssid;
  uint8_t ch;
  int8_t rssi;
  bool open;  // 沒有加密（不含 OWE 這類加密的開放網路）
};

// 探測用的名稱：16 個小寫英數字，由 16 bytes 的亂數產生
static inline std::string probeName(const uint8_t rnd[PROBE_LEN]) {
  static const char A[] = "abcdefghijklmnopqrstuvwxyz0123456789";
  std::string s;
  for (size_t i = 0; i < PROBE_LEN; i++) s += A[rnd[i] % 36];
  return s;
}

// 用探測的名稱回覆的基地台，同一個 BSSID 只留訊號最強的一筆
static inline std::vector<Seen> karmaHits(const std::vector<Seen>& replies, const std::string& probe) {
  std::vector<Seen> out;
  if (probe.empty()) return out;
  for (const auto& r : replies) {
    if (r.ssid != probe) continue;
    bool merged = false;
    for (auto& o : out) {
      if (memcmp(o.bssid, r.bssid, 6) == 0) {
        if (r.rssi > o.rssi) o = r;
        merged = true;
      }
    }
    if (!merged) out.push_back(r);
  }
  return out;
}

// 同一個名稱同時有加密與沒加密的基地台時，傳回沒加密的那些在 aps 裡的編號。沒有名稱的不比對
static inline std::vector<size_t> openTwins(const std::vector<Seen>& aps) {
  std::vector<size_t> out;
  for (size_t i = 0; i < aps.size(); i++) {
    if (!aps[i].open || aps[i].ssid.empty()) continue;
    for (size_t k = 0; k < aps.size(); k++) {
      if (k != i && !aps[k].open && aps[k].ssid == aps[i].ssid) {
        out.push_back(i);
        break;
      }
    }
  }
  return out;
}

}  // namespace rogueap
