// 外來的文字（藍牙、Wi-Fi 封包裡的名稱）顯示或記錄之前的清理。
//
// 到第一個 0 為止，最多 maxBytes。只留合法的 UTF-8，去掉控制字元（C0、DEL、C1）與改變文字方向、
// 換行的字元，前後的空白去掉。結果仍然是不可信的內容：寫進 JSON 要跳脫引號，面板要當成純文字顯示。
//
// 只依賴 C++ 標準函式庫，單元測試在電腦上編譯同一份。
#pragma once
#include <stddef.h>
#include <stdint.h>
#include <string>

namespace safetext {

static inline bool bidiOrSeparator(uint32_t cp) {
  return cp == 0x061C || cp == 0x200E || cp == 0x200F || (cp >= 0x2028 && cp <= 0x202E) ||
         (cp >= 0x2066 && cp <= 0x2069) || cp == 0xFEFF;
}

static inline std::string clean(const uint8_t* d, size_t n, size_t maxBytes) {
  if (n > maxBytes) n = maxBytes;
  std::string o;
  size_t i = 0;
  while (i < n && d[i]) {
    const uint8_t b = d[i];
    uint32_t cp = 0;
    size_t len = 0;
    if (b < 0x80) { cp = b; len = 1; }
    else if (b >= 0xC2 && b <= 0xDF) { cp = b & 0x1F; len = 2; }
    else if (b >= 0xE0 && b <= 0xEF) { cp = b & 0x0F; len = 3; }
    else if (b >= 0xF0 && b <= 0xF4) { cp = b & 0x07; len = 4; }
    else { i++; continue; }  // 不合法的開頭 byte
    bool ok = i + len <= n;
    for (size_t k = 1; ok && k < len; k++) {
      const uint8_t c = d[i + k];
      if ((c & 0xC0) != 0x80) ok = false;
      else cp = cp << 6 | (c & 0x3F);
    }
    // 過長的編碼、代理對、超出範圍的都不收
    if (ok && ((len == 3 && cp < 0x800) || (len == 4 && (cp < 0x10000 || cp > 0x10FFFF)) ||
               (cp >= 0xD800 && cp <= 0xDFFF)))
      ok = false;
    if (!ok) { i++; continue; }
    const bool control = cp < 0x20 || cp == 0x7F || (cp >= 0x80 && cp <= 0x9F);
    if (!control && !bidiOrSeparator(cp)) o.append((const char*)d + i, len);
    i += len;
  }
  const size_t a = o.find_first_not_of(' '), z = o.find_last_not_of(' ');
  return a == std::string::npos ? std::string() : o.substr(a, z - a + 1);
}

// 寫進 JSON 字串：跳脫引號與反斜線。clean() 之後已經沒有控制字元
static inline std::string json(const std::string& s) {
  std::string o;
  for (char c : s) {
    if (c == '"' || c == '\\') o += '\\';
    o += c;
  }
  return o;
}

}  // namespace safetext
