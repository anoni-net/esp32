// Apple 自家裝置換位址串接的單元測試，編譯韌體用的同一份 rotation.h。資料都是虛構的。
#include "../../pocket_detector/rotation.h"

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

using rotation::Entry;
using rotation::match;

int main() {
  // 一般的換位址：舊位址在第 9 次掃描最後出現，新位址第 10 次出現，第 11 次判斷
  {
    std::vector<Entry> e = {{1, 9, -60, -55}, {10, 11, -62, -58}};
    auto m = match(e, 11);
    CHECK(m.size() == 1 && m[0].first == 0 && m[0].second == 1);
  }
  // 換位址時剛好漏掃一次：舊位址最後出現在第 8 次
  {
    std::vector<Entry> e = {{1, 8, -60, -55}, {10, 11, -62, -58}};
    CHECK(match(e, 11).size() == 1);
  }
  // 舊位址只漏掃這一次（上一次掃描還在），不算換掉
  {
    std::vector<Entry> e = {{1, 10, -60, -55}, {10, 11, -62, -58}};
    CHECK(match(e, 11).empty());
  }
  // 舊位址太久沒出現
  {
    std::vector<Entry> e = {{1, 7, -60, -55}, {10, 11, -62, -58}};
    CHECK(match(e, 11).empty());
  }
  // 新位址只出現一次就不見了，或出現已經超過兩次掃描
  {
    std::vector<Entry> e = {{1, 9, -60, -55}, {10, 10, -62, -58}};
    CHECK(match(e, 11).empty());
    std::vector<Entry> e2 = {{1, 9, -60, -55}, {9, 11, -62, -58}};
    CHECK(match(e2, 11).empty());
  }
  // 新位址第一次的訊號偏弱，最強的那次接近舊位址就算
  {
    std::vector<Entry> e = {{1, 9, -60, -55}, {10, 11, -72, -65}};
    CHECK(match(e, 11).size() == 1);
  }
  // 訊號差太多
  {
    std::vector<Entry> e = {{1, 9, -58, -55}, {10, 11, -75, -70}};
    CHECK(match(e, 11).empty());
  }
  // 弱訊號的路過裝置不串接
  {
    std::vector<Entry> e = {{1, 9, -80, -76}, {10, 11, -80, -78}};
    CHECK(match(e, 11).empty());
  }
  // 兩個新位址都接近同一個舊位址：不確定是哪一個，不串接
  {
    std::vector<Entry> e = {{1, 9, -60, -55}, {10, 11, -62, -58}, {10, 11, -64, -61}};
    CHECK(match(e, 11).empty());
  }
  // 兩個舊位址都接近同一個新位址：不串接
  {
    std::vector<Entry> e = {{1, 9, -60, -55}, {2, 9, -63, -57}, {10, 11, -62, -58}};
    CHECK(match(e, 11).empty());
  }
  // 兩台裝置同時換位址，訊號差得夠開：各自串接
  {
    std::vector<Entry> e = {{1, 9, -56, -52}, {2, 9, -72, -68}, {10, 11, -58, -55}, {10, 11, -74, -70}};
    auto m = match(e, 11);
    CHECK(m.size() == 2);
    bool a = false, b = false;
    for (auto& p : m) {
      if (p.first == 0 && p.second == 2) a = true;
      if (p.first == 1 && p.second == 3) b = true;
    }
    CHECK(a && b);
  }
  // 開機後前兩次掃描不判斷
  {
    std::vector<Entry> e = {{1, 1, -60, -55}, {2, 2, -62, -58}};
    CHECK(match(e, 2).empty());
  }

  std::printf("換位址串接測試：%d / %d 通過\n", total - fails, total);
  return fails ? 1 : 0;
}
