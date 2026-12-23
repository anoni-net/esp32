// flash 記錄、警示歷史、地點與巡查紀錄共用的 FAT 分割區：什麼情況可以格式化。
//
// 這些是使用者留作舉證的資料，掛載失敗時不能直接格式化。只有分割區整片是空白（沒有寫過，
// 讀出來都是 0xFF）才代表第一次使用。寫過任何東西就分不出是壞掉的記錄還是別的韌體留下的
// 內容，一律交給使用者決定。
//
// 要在掛載之前檢查：掛載時 wear levelling 會在分割區的尾端寫入自己的狀態，之後就不再是空白。
// 寫在獨立的標頭檔，只依賴標準函式庫，tests/unit/ 在電腦上編譯同一份。

#pragma once

#include <cstddef>
#include <cstdint>

namespace flashfs {

// 記錄分割區的狀態
enum State : uint8_t {
  OK,       // 已掛載
  MISSING,  // 分割表裡沒有這個分割區（Arduino IDE 選錯 Partition Scheme）
  FAILED,   // 分割區在，但是掛載失敗。不自動格式化，等使用者決定
};

// 整片都是 0xFF 才算空白。read(位置, 緩衝區, 長度) 讀不到時回傳 false，當作不是空白。
// 讀到第一個寫過的位元組就停，用過的分割區很快就有結果，整片讀完只發生在第一次使用
template <typename Read>
inline bool isBlank(size_t size, uint8_t* buf, size_t bufLen, Read read) {
  if (!size || !bufLen) return false;
  for (size_t at = 0; at < size; at += bufLen) {
    const size_t n = size - at < bufLen ? size - at : bufLen;
    if (!read(at, buf, n)) return false;
    for (size_t i = 0; i < n; i++) {
      if (buf[i] != 0xFF) return false;
    }
  }
  return true;
}

}  // namespace flashfs
