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
  CHECK(j.find("{\"addr\":\"02:00:00:00:00:01\",\"type\":\"Tile\",\"rssi\":-80,\"first\":10,\"ago\":2,\"win\":2,\"sound\":-1}") !=
        std::string::npos);
  size_t n = 0;
  for (size_t p = 0; (p = j.find("\"addr\"", p)) != std::string::npos; p++) n++;
  CHECK(n == 4);
  rows[0].sound = 0;  // 讓它響的結果也給面板
  CHECK(json(true, 11000, 1000, 4, 7, rows).find("\"addr\":\"02:00:00:00:00:03\",\"type\":\"DULT\",\"rssi\":-90,\"first\":8,\"ago\":8,\"win\":1,\"sound\":0}") != std::string::npos);
  CHECK(json(false, 5000, 1000, 0, 0, {}) == "{\"on\":false,\"sec\":0,\"seen\":0,\"apple\":0,\"near\":-80,\"rang\":0,\"max\":0,\"trk\":[]}");
  // 讓它響成功的數量另外累計（擠出清單的也算），清單的上限給面板寫明清單滿了
  CHECK(json(true, 11000, 1000, 4, 7, rows, 3, 160).find("\"near\":-80,\"rang\":3,\"max\":160,\"trk\":[{") != std::string::npos);

  // 巡查時自動讓它響與面板提示的訊號門檻
  CHECK(nearEnough(-80) && nearEnough(-60) && !nearEnough(-81) && !nearEnough(-95));

  // 巡查紀錄：時間是巡查開始後的秒數，巡查前就在清單上的是負的，讓它響成功的計數
  {
    std::vector<Row> r = {{"02:00:00:00:00:01", "Tile", -70, 4000, 64000, 5, 0},
                          {"02:00:00:00:00:02", "DULT", -80, 1000, 9000, 2, 7}};
    const std::string rec = recordJson(false, 1795500000, 3000, 123000, 1, 9, r);
    CHECK(rec.find("{\"on\":false,\"epoch\":1795500000,\"up\":3,\"dur\":120,\"seen\":1,\"apple\":9,\"rang\":1,\"trk\":[") == 0);
    CHECK(rec.find("\"first\":1,\"last\":61,\"win\":5,\"sound\":0}") != std::string::npos);
    CHECK(rec.find("\"first\":-2,\"last\":6,\"win\":2,\"sound\":7}") != std::string::npos);
    // 響成功的追蹤器被擠出清單時，用另外累計的數量；累計的比清單上的少時用清單上的
    CHECK(recordJson(false, 1795500000, 3000, 123000, 1, 9, r, 4).find("\"rang\":4,") != std::string::npos);
    CHECK(recordJson(false, 1795500000, 3000, 123000, 1, 9, r, 0).find("\"rang\":1,") != std::string::npos);
  }
  // 合併：新的在前，同一次巡查取代第一筆，超過 10 筆丟最舊的
  {
    std::string log = "[]";
    for (int i = 0; i < 12; i++) log = upsertLog(log, "{\"on\":false,\"n\":" + std::to_string(i) + "}", false);
    std::vector<std::string> l = splitObjects(log);
    CHECK(l.size() == LOG_KEEP && l[0] == "{\"on\":false,\"n\":11}" && l.back() == "{\"on\":false,\"n\":2}");
    log = upsertLog(log, "{\"on\":true,\"n\":12}", false);
    log = upsertLog(log, "{\"on\":true,\"n\":12,\"more\":1}", true);
    l = splitObjects(log);
    CHECK(l.size() == LOG_KEEP && l[0] == "{\"on\":true,\"n\":12,\"more\":1}" && l[1] == "{\"on\":false,\"n\":11}");
    // 字串裡的大括號不影響拆分
    CHECK(splitObjects("[{\"a\":\"}{\\\"\"},{\"b\":1}]").size() == 2);
    // 壞掉的檔案當成空的
    CHECK(splitObjects("").empty() && splitObjects("[{\"a\":").empty());
    // 太大時丟最舊的，至少留最新的一筆
    const std::string big(LOG_MAX_BYTES, 'x');
    log = upsertLog("[{\"a\":1}]", "{\"b\":\"" + big + "\"}", false);
    CHECK(splitObjects(log).size() == 1);
  }
  // 開機時，巡查到一半斷電的那筆標成已結束
  CHECK(closeInterrupted("[{\"on\":true,\"n\":1},{\"on\":false,\"n\":0}]") ==
        "[{\"on\":false,\"cut\":true,\"n\":1},{\"on\":false,\"n\":0}]");
  CHECK(closeInterrupted("") == "[]");
  // 序列埠 patrol status 的摘要：看最新的一筆
  {
    const LogSummary a = summarize("[{\"on\":true,\"epoch\":0,\"up\":42,\"dur\":5,\"seen\":1,\"apple\":0,\"rang\":2,"
                                   "\"trk\":[]},{\"on\":false,\"up\":7,\"rang\":9}]");
    CHECK(a.count == 2 && a.running && a.up == 42 && a.rang == 2);
    const LogSummary b = summarize("[{\"on\":false,\"cut\":true,\"up\":7,\"rang\":0}]");
    CHECK(b.count == 1 && !b.running && b.up == 7 && b.rang == 0);
    const LogSummary c = summarize("[]");
    CHECK(c.count == 0 && !c.running && c.up == -1 && c.rang == -1);
  }

  std::printf("巡查模式：%d 項，%d 項失敗\n", total, fails);
  return fails ? 1 : 0;
}
