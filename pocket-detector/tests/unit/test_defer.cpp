// 自動更新的延後條件的單元測試，編譯韌體用的同一份 defer.h。
#include "../../pocket_detector/defer.h"

#include <cstdio>
#include <string>

static int fails = 0, total = 0;
#define CHECK(cond)                                                  \
  do {                                                               \
    total++;                                                         \
    if (!(cond)) {                                                   \
      fails++;                                                       \
      std::printf("失敗 %s:%d：%s\n", __FILE__, __LINE__, #cond); \
    }                                                                \
  } while (0)

using namespace defer;

// 改寫前 pollAutoUpdate 的條件，依原本運算式的順序。韌體在各功能的檔案登記同樣的代碼與順序
static const int N = 11;
static const char* const REASONS[N] = {"probes", "netupdate", "upload", "ota_wait", "room", "find",
                                       "sound",  "alert",     "patrol", "phone",    "near_alert"};
static const uint8_t ORDERS[N] = {PROBES, NETUPDATE, UPLOAD, OTA_WAIT, ROOM,      FIND,
                                  SOUND,  ALERT,     PATROL, PHONE,    NEAR_ALERT};
static bool state[N];
static uint32_t lastNow = 0;

template <int I>
static bool busy(uint32_t now) {
  lastNow = now;
  return state[I];
}
static const Busy BUSY[N] = {busy<0>, busy<1>, busy<2>, busy<3>, busy<4>, busy<5>,
                             busy<6>, busy<7>, busy<8>, busy<9>, busy<10>};

int main() {
  // 登記的先後打亂，詢問的順序仍照 order
  Registry r;
  const int shuffled[N] = {8, 3, 10, 0, 5, 9, 1, 7, 2, 6, 4};
  for (int k : shuffled) CHECK(r.add(ORDERS[k], REASONS[k], BUSY[k]));
  CHECK(r.n == N);
  for (int i = 0; i < N; i++) CHECK(std::string(r.list[i].reason) == REASONS[i]);

  // 全部不成立時才檢查
  for (bool& s : state) s = false;
  CHECK(r.first(123) == nullptr);
  CHECK(lastNow == 123);  // 時間照樣傳給每個條件

  // 每個條件單獨成立時都會延後，原因就是它
  for (int i = 0; i < N; i++) {
    for (bool& s : state) s = false;
    state[i] = true;
    const char* w = r.first(0);
    CHECK(w && std::string(w) == REASONS[i]);
  }

  // 每一種組合：是否延後跟改寫前的運算式（全部 OR 起來）相同，原因是順序最前面成立的那個
  int mismatch = 0;
  for (uint32_t m = 0; m < (1u << N); m++) {
    bool any = false;
    int firstOn = -1;
    for (int i = 0; i < N; i++) {
      state[i] = m & (1u << i);
      if (state[i] && firstOn < 0) firstOn = i;
      any = any || state[i];
    }
    const char* w = r.first(0);
    if ((w != nullptr) != any || (w && std::string(w) != REASONS[firstOn])) mismatch++;
  }
  CHECK(mismatch == 0);

  // 序列埠列出的順序
  char names[256];
  r.names(names, sizeof(names));
  CHECK(std::string(names) ==
        "probes、netupdate、upload、ota_wait、room、find、sound、alert、patrol、phone、near_alert");
  char tiny[8];
  r.names(tiny, sizeof(tiny));  // 放不下時截斷，不會寫出界
  CHECK(std::string(tiny) == "probes");

  // order 相同時先登記的在前
  {
    Registry s;
    s.add(50, "b", BUSY[0]);
    s.add(50, "c", BUSY[0]);
    s.add(10, "a", BUSY[0]);
    CHECK(std::string(s.list[0].reason) == "a" && std::string(s.list[1].reason) == "b" &&
          std::string(s.list[2].reason) == "c");
  }
  // 滿了或缺欄位時不登記
  {
    Registry s;
    for (int i = 0; i < MAX_CHECKS; i++) CHECK(s.add(1, "x", BUSY[0]));
    CHECK(!s.add(1, "y", BUSY[0]) && s.n == MAX_CHECKS);
    Registry t;
    CHECK(!t.add(1, nullptr, BUSY[0]) && !t.add(1, "x", nullptr) && t.n == 0);
  }

  // 記錄：原因改變時才寫，連續同一個原因只寫一次，中間檢查過就再寫
  {
    Logged l;
    CHECK(l.changed("patrol"));
    CHECK(!l.changed("patrol"));
    CHECK(l.changed("alert"));
    CHECK(!l.changed(nullptr));
    CHECK(l.changed("alert"));
    // 內容相同、指標不同也算同一個原因
    std::string same = "alert";
    CHECK(!l.changed(same.c_str()));
  }

  std::printf("自動更新的延後條件：%d 項，%d 項失敗\n", total, fails);
  return fails ? 1 : 0;
}
