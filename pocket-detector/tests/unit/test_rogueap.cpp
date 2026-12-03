// 假基地台檢查的單元測試，編譯韌體用的同一份 rogueap.h。基地台的位址與名稱都是虛構的。
#include "../../pocket_detector/rogueap.h"

#include <cstdio>

static int fails = 0, total = 0;
#define CHECK(cond)                                                  \
  do {                                                               \
    total++;                                                         \
    if (!(cond)) {                                                   \
      fails++;                                                       \
      std::printf("失敗 %s:%d：%s\n", __FILE__, __LINE__, #cond); \
    }                                                                \
  } while (0)

using namespace rogueap;

static Seen ap(uint8_t last, const std::string& ssid, int8_t rssi, bool open, uint8_t ch = 6) {
  Seen s;
  const uint8_t b[6] = {0x02, 0xAA, 0xBB, 0xCC, 0xDD, last};
  memcpy(s.bssid, b, 6);
  s.ssid = ssid;
  s.ch = ch;
  s.rssi = rssi;
  s.open = open;
  return s;
}

int main() {
  // 探測用的名稱：16 個小寫英數字，亂數不同名稱就不同
  uint8_t r1[PROBE_LEN], r2[PROBE_LEN];
  for (size_t i = 0; i < PROBE_LEN; i++) {
    r1[i] = (uint8_t)(i * 37 + 11);
    r2[i] = (uint8_t)(i * 53 + 7);
  }
  const std::string p1 = probeName(r1), p2 = probeName(r2);
  CHECK(p1.size() == 16 && p1 != p2);
  bool ok = true;
  for (char c : p1) ok &= (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9');
  CHECK(ok);

  // 用探測的名稱回覆的才算，同一個 BSSID 只留最強的一筆
  {
    std::vector<Seen> replies = {ap(1, p1, -70, true), ap(1, p1, -55, true), ap(2, "Hotel-Guest", -50, true),
                                 ap(3, p1, -80, false, 11)};
    const std::vector<Seen> hits = karmaHits(replies, p1);
    CHECK(hits.size() == 2);
    CHECK(hits[0].bssid[5] == 1 && hits[0].rssi == -55);
    CHECK(hits[1].bssid[5] == 3 && hits[1].ch == 11);
    CHECK(karmaHits(replies, p2).empty());
    CHECK(karmaHits(replies, "").empty());
    CHECK(karmaHits({}, p1).empty());
  }

  // 同名而加密方式不同：沒加密的那一台
  {
    std::vector<Seen> aps = {ap(1, "Hotel-Guest", -50, false), ap(2, "Hotel-Guest", -60, false),
                             ap(3, "Hotel-Guest", -45, true), ap(4, "Cafe", -70, true), ap(5, "Cafe", -72, true),
                             ap(6, "", -40, true), ap(7, "", -40, false), ap(8, "Office", -65, false)};
    const std::vector<size_t> t = openTwins(aps);
    CHECK(t.size() == 1 && t[0] == 2);
  }
  // 全部都有加密，或全部都沒加密（旅館常見的開放網路）都不算
  {
    CHECK(openTwins({ap(1, "Lobby", -50, true), ap(2, "Lobby", -60, true)}).empty());
    CHECK(openTwins({ap(1, "Lobby", -50, false), ap(2, "Lobby", -60, false)}).empty());
    CHECK(openTwins({}).empty());
  }

  std::printf("假基地台檢查：%d 項，%d 項失敗\n", total, fails);
  return fails ? 1 : 0;
}
