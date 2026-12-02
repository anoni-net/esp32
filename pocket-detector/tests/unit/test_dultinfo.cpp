// DULT 產品資訊解析的單元測試，編譯韌體用的同一份 dultinfo.h。回覆是照草案的格式組出來的，
// 廠商與型號都是虛構的名稱。
#include "../../pocket_detector/dultinfo.h"

#include <cstdio>
#include <string>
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

using namespace dultinfo;

static std::vector<uint8_t> reply(uint16_t op, std::initializer_list<int> body) {
  std::vector<uint8_t> v{(uint8_t)(op & 0xFF), (uint8_t)(op >> 8)};
  for (int b : body) v.push_back((uint8_t)b);
  return v;
}

static std::vector<uint8_t> named(uint16_t op, const std::string& s, size_t padTo = 0) {
  std::vector<uint8_t> v{(uint8_t)(op & 0xFF), (uint8_t)(op >> 8)};
  for (char c : s) v.push_back((uint8_t)c);
  while (v.size() - 2 < padTo) v.push_back(0);
  return v;
}

static Reply give(const std::vector<uint8_t>& v, Info& i, size_t maxPayload = 244) {
  return feed(v.data(), v.size(), maxPayload, i);
}

int main() {
  // 讀取命令是 little-endian 的 2 bytes
  uint8_t req[2];
  request(OP_GET_MODEL_NAME, req);
  CHECK(req[0] == 0x05 && req[1] == 0x00);
  request(OP_GET_FIRMWARE_VERSION, req);
  CHECK(req[0] == 0x0A && req[1] == 0x00);

  // 一般的回覆
  Info a;
  CHECK(give(named(0x0804, "Example Tags"), a).kind == VALUE);
  CHECK(a.manufacturer == "Example Tags" && !a.manufacturerCut);
  // 補 0 到 64 bytes 的寫法
  CHECK(give(named(0x0805, "Demo Tag 1", 64), a).kind == VALUE);
  CHECK(a.model == "Demo Tag 1" && !a.modelCut);
  // 類別 8 bytes，只看第 0 個
  CHECK(give(reply(0x0806, {1, 9, 9, 9, 9, 9, 9, 9}), a).kind == VALUE && a.category == 1);
  // 草案的例子：1.0.0 是 0x00010000
  CHECK(give(reply(0x080A, {0x00, 0x00, 0x01, 0x00}), a).kind == VALUE && a.firmware == 0x00010000);
  CHECK(versionText(a.firmware) == "1");
  CHECK(versionText(0x00010200) == "1.2" && versionText(0x00010203) == "1.2.3" && versionText(0x00010003) == "1.0.3");
  CHECK(versionText(0xFFFF0000) == "65535");
  CHECK(give(reply(0x080C, {0x02}), a).kind == VALUE && a.batteryLevel == 2);
  CHECK(give(reply(0x080B, {0x01}), a).kind == VALUE && a.batteryType == 1);
  CHECK(give(reply(0x0809, {0x05}), a).kind == VALUE && a.networkId == 5);
  // 草案的例子：發聲、移動偵測、藍牙查詢識別碼是 0b1011
  CHECK(give(reply(0x0808, {0x0B, 0, 0, 0}), a).kind == VALUE && a.capabilities == 11);
  CHECK(give(reply(0x0803, {0x10, 0x20, 0x30, 0x40, 0x50, 0x60, 0x70, 0x80}), a).kind == VALUE);
  CHECK(hex(a.productData, 8) == "1020304050607080");
  CHECK(a.has(OP_GET_MANUFACTURER_NAME) && a.has(OP_GET_ACCESSORY_CAPABILITIES) && a.any());
  CHECK(logFields(a) == "0x1F78,1,2,1,1,5,0xB,1020304050607080,Example Tags,Demo Tag 1");

  // 主人在附近或不支援：Command_Response 帶 Invalid_command
  Info b;
  Reply r = give(reply(0x0302, {0x0C, 0x00, 0xFF, 0xFF}), b);
  CHECK(r.kind == REFUSED && r.op == OP_GET_BATTERY_LEVEL && r.status == 0xFFFF);
  CHECK(!b.any() && (b.refused >> OP_GET_BATTERY_LEVEL & 1));
  CHECK(logFields(b) == "0x0000,-,-,-,-,-,-,-,-,-");
  // 發聲的 Command_Response、Sound_Completed 不是產品資訊
  CHECK(give(reply(0x0302, {0x00, 0x03, 0x00, 0x00}), b).kind == OTHER);
  CHECK(give(reply(0x0303, {}), b).kind == OTHER);
  // 不在讀取清單裡的回覆（Network_Version、保留的 opcode）不收
  CHECK(give(reply(0x080D, {1, 0, 1, 0}), b).kind == OTHER);
  CHECK(give(reply(0x0850, {1}), b).kind == OTHER);
  CHECK(!b.any());

  // 過短的回覆
  Info c;
  CHECK(give(reply(0x080A, {1, 2}), c).kind == BAD);
  CHECK(give(reply(0x0803, {1, 2, 3}), c).kind == BAD);
  CHECK(give(reply(0x080C, {}), c).kind == BAD);
  CHECK(give(reply(0x0302, {0x0C, 0x00}), c).kind == OTHER);
  CHECK(give(std::vector<uint8_t>{0x04}, c).kind == OTHER);
  CHECK(!c.any());
  // 空的名稱也算讀到
  CHECK(give(named(0x0804, ""), c).kind == VALUE && c.manufacturer.empty());

  // 不可信的內容：HTML 照原樣留著（顯示時才跳脫），換行與控制字元去掉，不會在記錄裡多出一行
  Info d;
  give(named(0x0805, "<img src=x onerror=alert(1)>"), d);
  CHECK(d.model == "<img src=x onerror=alert(1)>");
  give(named(0x0805, "Tag\nSOUND,1,aa:bb:cc:dd:ee:ff,0\r\t\x1b[31m"), d);
  CHECK(d.model == "TagSOUND,1,aa:bb:cc:dd:ee:ff,0[31m");
  // 寫進記錄時逗號換成空白，不會多出欄位，也不會多出一行
  {
    const std::string line = logFields(d);
    int commas = 0;
    for (char ch : line) commas += ch == ',';
    CHECK(commas == 9 && line.find('\n') == std::string::npos);
    const std::string tail = ",-,TagSOUND 1 aa:bb:cc:dd:ee:ff 0[31m";
    CHECK(line.size() > tail.size() && line.compare(line.size() - tail.size(), tail.size(), tail) == 0);
  }
  // 改變文字方向的字元（U+202E）、行分隔（U+2028）、BOM 去掉，正常的中文留著
  give(named(0x0805, "\xE2\x80\xAE" "gaT" "\xE2\x80\xA8" "\xEF\xBB\xBF" "追蹤器"), d);
  CHECK(d.model == "gaT追蹤器");
  // C1 控制字元（U+0085）去掉
  give(named(0x0805, "A\xC2\x85" "B"), d);
  CHECK(d.model == "AB");
  // 不合法的 UTF-8：孤立的接續 byte、過長的編碼、代理對、截斷的多 byte 字元
  give(named(0x0805, "A\x80" "B\xC0\xAF" "C\xED\xA0\x80" "D\xE8\xBF"), d);
  CHECK(d.model == "ABCD");
  // 前後空白去掉，第一個 0 之後的內容不看
  std::vector<uint8_t> z = named(0x0804, "  Acme  ");
  z.push_back(0);
  for (char ch : std::string("hidden")) z.push_back((uint8_t)ch);
  give(z, d);
  CHECK(d.manufacturer == "Acme");
  // 超過 64 bytes 只取前 64
  give(named(0x0804, std::string(100, 'x')), d);
  CHECK(d.manufacturer == std::string(64, 'x') && !d.manufacturerCut);

  // MTU 太小：回覆剛好塞滿一個 indication、沒有結尾的 0、不到 64 bytes，可能被截斷
  Info e;
  give(named(0x0805, std::string(18, 'm')), e, 20);
  CHECK(e.model.size() == 18 && e.modelCut);
  // 有結尾的 0，或沒塞滿，就是完整的
  give(named(0x0805, std::string(17, 'm'), 18), e, 20);
  CHECK(!e.modelCut);
  give(named(0x0805, std::string(10, 'm')), e, 20);
  CHECK(!e.modelCut);
  // 64 bytes 剛好是上限，不算截斷
  give(named(0x0805, std::string(64, 'm')), e, 66);
  CHECK(!e.modelCut);

  std::printf("dultinfo：%d 項，%d 項失敗\n", total, fails);
  return fails ? 1 : 0;
}
