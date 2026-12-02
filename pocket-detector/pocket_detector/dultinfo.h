// DULT 追蹤器的產品資訊：廠商、型號、類別、電量與電池種類。
//
// 依據 draft-ietf-dult-accessory-protocol-01（2026-10-27）的 3.11、3.12 與第 4 節：
//   - 與發聲共用非擁有者服務的特徵值（trackersound.h），寫入 2 bytes 的 opcode（little-endian），
//     追蹤器用 indication 回覆「opcode | 0x0800」加上內容
//   - 只在與主人分開時開放。主人在附近、選用的命令不支援或不認得的 opcode，追蹤器回
//     Command_Response（0x0302），參數是對應的 opcode 與 Invalid_command（0xFFFF）
//   - 廠商與型號是最多 64 bytes 的 UTF-8，比較短時可能剛好結束，也可能補 0 到 64 bytes
//   - 類別 8 bytes，只用第 0 個 byte。韌體版本 4 bytes：byte 0 修訂、byte 1 次版本、byte 2–3 主版本
//
// 藍牙沒有認證，任何裝置都可以回覆任意內容。名稱只留合法的 UTF-8，去掉控制字元與改變文字方向的字元，
// 寫進 JSON 時仍要跳脫，面板顯示時仍要轉成純文字。廠商與型號是產品的名稱（追蹤器一出廠就固定），
// 不是主人取的名字，記錄裡也寫一份（logFields() 的最後兩欄，逗號換成空白）。
//
// 只依賴 C++ 標準函式庫，tests/unit/test_dultinfo.cpp 在電腦上編譯同一份。
#pragma once
#include <stdint.h>
#include <stdio.h>
#include <string>

namespace dultinfo {

static const uint16_t OP_GET_PRODUCT_DATA = 0x0003;
static const uint16_t OP_GET_MANUFACTURER_NAME = 0x0004;
static const uint16_t OP_GET_MODEL_NAME = 0x0005;
static const uint16_t OP_GET_ACCESSORY_CATEGORY = 0x0006;
static const uint16_t OP_GET_ACCESSORY_CAPABILITIES = 0x0008;
static const uint16_t OP_GET_NETWORK_ID = 0x0009;
static const uint16_t OP_GET_FIRMWARE_VERSION = 0x000A;
static const uint16_t OP_GET_BATTERY_TYPE = 0x000B;
static const uint16_t OP_GET_BATTERY_LEVEL = 0x000C;
static const uint16_t RESPONSE_BIT = 0x0800;
static const uint16_t OP_COMMAND_RESPONSE = 0x0302;
static const uint16_t STATUS_INVALID_COMMAND = 0xFFFF;
static const size_t NAME_BYTES = 64;

// 讀取的順序：使用者最需要的放前面，時間不夠時後面的可以放棄
static const uint16_t READ_ORDER[] = {
    OP_GET_MANUFACTURER_NAME, OP_GET_MODEL_NAME,    OP_GET_ACCESSORY_CATEGORY,     OP_GET_BATTERY_LEVEL,
    OP_GET_BATTERY_TYPE,      OP_GET_FIRMWARE_VERSION, OP_GET_PRODUCT_DATA, OP_GET_NETWORK_ID,
    OP_GET_ACCESSORY_CAPABILITIES,
};
static const size_t READ_COUNT = sizeof(READ_ORDER) / sizeof(READ_ORDER[0]);

struct Info {
  uint16_t got = 0;      // 讀到了哪些：第 op 個位元代表 Get_ 命令 op 的回覆
  uint16_t refused = 0;  // 回了 Invalid_command 的命令
  std::string manufacturer, model;
  bool manufacturerCut = false, modelCut = false;  // 回覆被 MTU 截斷，名稱可能不完整
  uint8_t productData[8] = {};
  uint8_t category = 0;
  uint32_t capabilities = 0;
  uint8_t networkId = 0;
  uint32_t firmware = 0;
  uint8_t batteryType = 0, batteryLevel = 0;

  bool has(uint16_t op) const { return op < 16 && (got >> op & 1); }
  bool any() const { return got != 0; }
};

// 讀取命令的 2 bytes
static inline void request(uint16_t op, uint8_t out[2]) {
  out[0] = (uint8_t)(op & 0xFF);
  out[1] = (uint8_t)(op >> 8);
}

static inline bool bidiOrSeparator(uint32_t cp) {
  return cp == 0x061C || cp == 0x200E || cp == 0x200F || (cp >= 0x2028 && cp <= 0x202E) ||
         (cp >= 0x2066 && cp <= 0x2069) || cp == 0xFEFF;
}

// 名稱：到第一個 0 為止，最多 64 bytes。只留合法的 UTF-8，去掉控制字元（C0、DEL、C1）與
// 改變文字方向、換行的字元，前後的空白去掉
static inline std::string cleanName(const uint8_t* d, size_t n) {
  if (n > NAME_BYTES) n = NAME_BYTES;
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

// 名稱是否可能被截斷：沒有結尾的 0、還不到 64 bytes，而且剛好塞滿一個 indication
static inline bool nameCut(const uint8_t* d, size_t n, size_t maxPayload) {
  if (n >= NAME_BYTES || n < maxPayload) return false;
  for (size_t i = 0; i < n; i++) {
    if (!d[i]) return false;
  }
  return true;
}

static inline uint32_t u32le(const uint8_t* d) {
  return (uint32_t)d[0] | (uint32_t)d[1] << 8 | (uint32_t)d[2] << 16 | (uint32_t)d[3] << 24;
}

enum Kind : uint8_t {
  OTHER,    // 不是產品資訊的回覆（例如發聲的回覆）
  VALUE,    // 讀到一項
  REFUSED,  // 這個命令回了 Invalid_command 或其他失敗的狀態碼
  BAD,      // 是產品資訊的回覆，但長度不對
};

struct Reply {
  Kind kind = OTHER;
  uint16_t op = 0;      // 對應的讀取命令
  uint16_t status = 0;  // REFUSED 時的狀態碼
};

static inline bool isInfoOp(uint16_t op) {
  for (size_t i = 0; i < READ_COUNT; i++) {
    if (READ_ORDER[i] == op) return true;
  }
  return false;
}

// 解析一則 indication，讀到的寫進 info。maxPayload 是一則 indication 最多幾 bytes（MTU - 3），
// 用來判斷名稱是否被截斷
static inline Reply feed(const uint8_t* d, size_t n, size_t maxPayload, Info& info) {
  Reply r;
  if (n < 2) return r;
  const uint16_t op = d[0] | d[1] << 8;
  if (op == OP_COMMAND_RESPONSE) {
    if (n < 6) return r;
    const uint16_t req = d[2] | d[3] << 8;
    if (!isInfoOp(req)) return r;
    r.op = req;
    r.status = d[4] | d[5] << 8;
    // 讀取命令成功時回的是 0x08xx，不會是成功的 Command_Response。收到任何狀態都當成讀不到
    r.kind = REFUSED;
    info.refused |= 1u << req;
    return r;
  }
  if (!(op & RESPONSE_BIT)) return r;
  const uint16_t req = op & ~RESPONSE_BIT;
  if (!isInfoOp(req)) return r;
  r.op = req;
  const uint8_t* p = d + 2;
  const size_t m = n - 2;
  const size_t payloadMax = maxPayload > 2 ? maxPayload - 2 : 0;
  r.kind = BAD;
  switch (req) {
    case OP_GET_MANUFACTURER_NAME:
      info.manufacturer = cleanName(p, m);
      info.manufacturerCut = nameCut(p, m, payloadMax);
      r.kind = VALUE;
      break;
    case OP_GET_MODEL_NAME:
      info.model = cleanName(p, m);
      info.modelCut = nameCut(p, m, payloadMax);
      r.kind = VALUE;
      break;
    case OP_GET_PRODUCT_DATA:
      if (m >= 8) {
        for (int i = 0; i < 8; i++) info.productData[i] = p[i];
        r.kind = VALUE;
      }
      break;
    case OP_GET_ACCESSORY_CATEGORY:
      if (m >= 1) { info.category = p[0]; r.kind = VALUE; }
      break;
    case OP_GET_ACCESSORY_CAPABILITIES:
      if (m >= 4) { info.capabilities = u32le(p); r.kind = VALUE; }
      break;
    case OP_GET_NETWORK_ID:
      if (m >= 1) { info.networkId = p[0]; r.kind = VALUE; }
      break;
    case OP_GET_FIRMWARE_VERSION:
      if (m >= 4) { info.firmware = u32le(p); r.kind = VALUE; }
      break;
    case OP_GET_BATTERY_TYPE:
      if (m >= 1) { info.batteryType = p[0]; r.kind = VALUE; }
      break;
    case OP_GET_BATTERY_LEVEL:
      if (m >= 1) { info.batteryLevel = p[0]; r.kind = VALUE; }
      break;
  }
  if (r.kind == VALUE) info.got |= 1u << req;
  return r;
}

// 版本號 x[.y[.z]]：次版本與修訂是 0 時省略，修訂不是 0 時次版本也要寫出來
static inline std::string versionText(uint32_t v) {
  const unsigned major = v >> 16, minor = (v >> 8) & 0xFF, rev = v & 0xFF;
  char b[20];
  if (rev) snprintf(b, sizeof(b), "%u.%u.%u", major, minor, rev);
  else if (minor) snprintf(b, sizeof(b), "%u.%u", major, minor);
  else snprintf(b, sizeof(b), "%u", major);
  return b;
}

static inline std::string hex(const uint8_t* d, size_t n) {
  static const char* H = "0123456789abcdef";
  std::string o;
  for (size_t i = 0; i < n; i++) {
    o += H[d[i] >> 4];
    o += H[d[i] & 0xF];
  }
  return o;
}

// 記錄裡的名稱：逗號換成空白，避免多出欄位。cleanName() 已經去掉換行與控制字元，沒讀到寫 -
static inline std::string logName(const std::string& s, bool got) {
  if (!got) return "-";
  std::string o = s;
  for (char& c : o) {
    if (c == ',') c = ' ';
  }
  return o;
}

// 記錄用的一行：
// 讀到的項目（十六進位位元）,類別,電量,電池種類,韌體版本,尋找網路,功能,Product Data,廠商,型號
// 沒讀到的項目寫 -
static inline std::string logFields(const Info& i) {
  char b[24];
  std::string o;
  snprintf(b, sizeof(b), "0x%04X", i.got);
  o += b;
  auto num = [&](uint16_t op, unsigned v) {
    o += ',';
    if (i.has(op)) o += std::to_string(v);
    else o += '-';
  };
  num(OP_GET_ACCESSORY_CATEGORY, i.category);
  num(OP_GET_BATTERY_LEVEL, i.batteryLevel);
  num(OP_GET_BATTERY_TYPE, i.batteryType);
  o += ',';
  o += i.has(OP_GET_FIRMWARE_VERSION) ? versionText(i.firmware) : "-";
  num(OP_GET_NETWORK_ID, i.networkId);
  o += ',';
  if (i.has(OP_GET_ACCESSORY_CAPABILITIES)) {
    snprintf(b, sizeof(b), "0x%X", (unsigned)i.capabilities);
    o += b;
  } else {
    o += '-';
  }
  o += ',';
  o += i.has(OP_GET_PRODUCT_DATA) ? hex(i.productData, 8) : "-";
  o += ',';
  o += logName(i.manufacturer, i.has(OP_GET_MANUFACTURER_NAME));
  o += ',';
  o += logName(i.model, i.has(OP_GET_MODEL_NAME));
  return o;
}

}  // namespace dultinfo
