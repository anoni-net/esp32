// 自動更新的延後條件。自動更新會重新開機，使用者正在做事時要延後（auto_update.h 的 pollAutoUpdate）。
//
// 各功能在自己的檔案登記「現在不適合重新開機」的條件與原因，pollAutoUpdate 依順序詢問，用第一個成立的原因。
// 新功能只要會讓重新開機打斷使用者，就在自己的檔案加一行登記，不必改 pollAutoUpdate：
//
//   static const defer::Reg patrolDefer(defer::PATROL, "patrol", [](uint32_t) { return patrolOn; });
//
// 原因的代碼寫進記錄（OTA,掃描次數,auto_defer,代碼）與狀態 JSON 的 autoWait，面板照代碼顯示說明，
// 新的代碼要在 panel.html 的 WAIT_TEXT 補上說明。
//
// 只依賴 C++ 標準函式庫，tests/unit/test_defer.cpp 在電腦上測。
#pragma once
#include <stdint.h>
#include <string.h>

namespace defer {

// 詢問的順序，數字小的先問。原因只記第一個，順序決定記錄與面板寫哪一個，不影響是否延後。
// 先問使用者正在操作的（監聽、更新、上傳、房間檢查、尋找、發聲），再問偵測的狀態。
// 新功能挑一個沒用過的數字，排在相近的功能旁邊
enum Order : uint8_t {
  PROBES = 10,       // 探測請求的監聽
  NETUPDATE = 20,    // 從網址更新：等著開始或正在進行
  UPLOAD = 30,       // 正在上傳韌體
  OTA_WAIT = 40,     // 等使用者按 BOOT 確認更新，或開放上傳的期限內
  ROOM = 50,         // 房間檢查：排隊中或進行中
  FIND = 60,         // 尋找（藍牙或 Wi-Fi）
  SOUND = 70,        // 正在讓追蹤器響
  ALERT = 80,        // 有還沒確認的警示
  PATROL = 90,       // 巡查
  PHONE = 100,       // 手機連著熱點
  NEAR_ALERT = 110,  // 有追蹤器離警示過半
};

typedef bool (*Busy)(uint32_t now);

struct Check {
  uint8_t order;
  const char* reason;
  Busy busy;
};

static const uint8_t MAX_CHECKS = 24;

struct Registry {
  Check list[MAX_CHECKS] = {};
  uint8_t n = 0;

  // 依 order 插入，order 相同時先登記的在前。滿了回傳 false
  bool add(uint8_t order, const char* reason, Busy busy) {
    if (n >= MAX_CHECKS || !reason || !busy) return false;
    uint8_t at = n;
    while (at > 0 && list[at - 1].order > order) {
      list[at] = list[at - 1];
      at--;
    }
    list[at] = Check{order, reason, busy};
    n++;
    return true;
  }

  // 第一個成立的原因，都不成立時是 nullptr（可以檢查更新）
  const char* first(uint32_t now) const {
    for (uint8_t i = 0; i < n; i++) {
      if (list[i].busy(now)) return list[i].reason;
    }
    return nullptr;
  }

  // 依詢問的順序列出原因，用頓號分隔。序列埠的 autoupdate 印出來，實機測試確認每個條件都有登記。
  // 放不下的整段不寫，不會把頓號切在 UTF-8 的中間
  void names(char* out, size_t size) const {
    if (!size) return;
    out[0] = 0;
    size_t len = 0;
    for (uint8_t i = 0; i < n; i++) {
      const char* sep = i ? "、" : "";
      const size_t add = strlen(sep) + strlen(list[i].reason);
      if (len + add >= size) break;
      strcat(out, sep);
      strcat(out, list[i].reason);
      len += add;
    }
  }
};

// 韌體用的那一份。放在函式裡，各檔案的登記在程式開始前執行時，不必管初始化的先後
static inline Registry& registry() {
  static Registry r;
  return r;
}

// 在功能自己的檔案裡登記，見檔案開頭的例子
struct Reg {
  Reg(uint8_t order, const char* reason, Busy busy) { registry().add(order, reason, busy); }
};

// 延後的原因改變時才寫記錄，連續因為同一個原因延後只寫一次。可以檢查之後再延後，即使原因相同也再寫一次
struct Logged {
  const char* last = nullptr;

  // reason 是這次的原因（nullptr 代表沒有延後），回傳是否要寫一行記錄
  bool changed(const char* reason) {
    const bool write = reason && (!last || strcmp(reason, last) != 0);
    last = reason;
    return write;
  }
};

}  // namespace defer
