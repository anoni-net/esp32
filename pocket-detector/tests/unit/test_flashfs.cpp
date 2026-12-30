// 記錄分割區能不能自動格式化的單元測試，編譯韌體用的同一份 flashfs.h。
#include "../../pocket_detector/flashfs.h"

#include <cstdio>
#include <cstring>
#include <vector>

static int fails = 0, total = 0;
#define CHECK(cond)                                                  \
  do {                                                               \
    total++;                                                         \
    if (!(cond)) {                                                   \
      fails++;                                                       \
      std::printf("失敗 %s:%d：%s\n", __FILE__, __LINE__, #cond); \
    }                                                                \
  } while (0)

static std::vector<uint8_t> flash;
static size_t readBytes = 0, failAt = ~(size_t)0;

static bool blank(size_t bufLen = 4096) {
  std::vector<uint8_t> buf(bufLen);
  readBytes = 0;
  return flashfs::isBlank(flash.size(), buf.data(), bufLen, [](size_t at, uint8_t* b, size_t n) {
    if (at + n > flash.size()) return false;  // 不能讀超出分割區
    if (failAt < at + n) return false;
    std::memcpy(b, &flash[at], n);
    readBytes += n;
    return true;
  });
}

int main() {
  const size_t size = 64 * 1024;
  flash.assign(size, 0xFF);
  CHECK(blank());
  CHECK(readBytes == size);  // 整片都讀過才能說是空白

  // 任何一個位元組寫過就不是空白：開頭、中間、最後（wear levelling 的狀態在尾端）
  for (size_t at : {(size_t)0, (size_t)4095, (size_t)4096, size / 2 + 7, size - 1}) {
    flash.assign(size, 0xFF);
    flash[at] = 0xFE;
    CHECK(!blank());
  }

  // 抹成 0 的分割區也不是空白
  flash.assign(size, 0x00);
  CHECK(!blank());
  CHECK(readBytes == 4096);  // 讀到寫過的內容就停

  // 長度不是緩衝區的倍數，最後一段也要檢查
  flash.assign(size + 100, 0xFF);
  CHECK(blank());
  CHECK(readBytes == size + 100);
  flash.back() = 0;
  CHECK(!blank());

  // 讀取失敗時當作不是空白，不能因此格式化
  flash.assign(size, 0xFF);
  failAt = size / 2;
  CHECK(!blank());
  failAt = 0;
  CHECK(!blank());
  failAt = ~(size_t)0;

  // 分割區長度是 0
  flash.clear();
  CHECK(!blank());

  std::printf("flash 分割區：%d / %d 通過\n", total - fails, total);
  return fails ? 1 : 0;
}
