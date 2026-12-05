// 巡查模式的單元測試，編譯韌體用的同一份 patrol.h。位址都是虛構的。
#include "../../pocket_detector/patrol.h"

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

using namespace patrol;

int main() {
  const uint32_t FORGET = 30UL * 60 * 1000;
  // 巡查中：追蹤器一直保留，Apple 自家裝置照原本的規則移除
  CHECK(keep(true, false, 10UL * 3600 * 1000, 0, FORGET));
  CHECK(!keep(true, true, FORGET + 1, 0, FORGET));
  CHECK(keep(true, true, FORGET, 0, FORGET));
  // 一般模式：30 分鐘沒出現就移除
  CHECK(!keep(false, false, FORGET + 1, 0, FORGET));
  CHECK(keep(false, false, FORGET, 0, FORGET));
  // millis() 溢位時以差值計算
  CHECK(keep(false, false, 5000, 0xFFFFF000u, FORGET));

  // 掃描間隔：巡查中 15 秒，存檔的設定不變
  CHECK(intervalMs(true, 60000) == 15000 && intervalMs(false, 60000) == 60000);

  // 排序：新看到的在前，同一時間依位址。最近一次出現與訊號強度改變不影響順序
  std::vector<Row> rows = {{"02:00:00:00:00:01", "Tile", -80, 1000, 9000, 2},
                           {"02:00:00:00:00:02", "Apple", -60, 2000, 5000, 3},
                           {"02:00:00:00:00:04", "Tile", -40, 3000, 9000, 1},
                           {"02:00:00:00:00:03", "DULT", -90, 3000, 3000, 1}};
  sortRows(rows);
  CHECK(rows[0].addr == "02:00:00:00:00:03" && rows[1].addr == "02:00:00:00:00:04");
  CHECK(rows[2].addr == "02:00:00:00:00:02" && rows[3].addr == "02:00:00:00:00:01");
  std::vector<Row> again = rows;
  again[3].lastMs = 20000;  // 最早看到的又出現了，位置不變
  again[3].rssi = -30;
  sortRows(again);
  CHECK(again[3].addr == "02:00:00:00:00:01");

  // JSON：全部列出，時間是幾秒前
  const std::string j = json(true, 11000, 1000, 4, 7, rows);
  CHECK(j.find("\"on\":true,\"sec\":10,\"seen\":4,\"apple\":7") != std::string::npos);
  CHECK(j.find("{\"addr\":\"02:00:00:00:00:01\",\"type\":\"Tile\",\"rssi\":-80,\"first\":10,\"ago\":2,\"win\":2}") !=
        std::string::npos);
  size_t n = 0;
  for (size_t p = 0; (p = j.find("\"addr\"", p)) != std::string::npos; p++) n++;
  CHECK(n == 4);
  CHECK(json(false, 5000, 1000, 0, 0, {}) == "{\"on\":false,\"sec\":0,\"seen\":0,\"apple\":0,\"trk\":[]}");

  std::printf("巡查模式：%d 項，%d 項失敗\n", total, fails);
  return fails ? 1 : 0;
}
