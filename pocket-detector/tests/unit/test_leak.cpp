// 連上熱點的手機洩漏的資訊：封包解析與每支手機紀錄的單元測試，編譯韌體用的同一份 leak.h。
// 封包是照 IPv4、UDP、DHCP、DNS 的格式組出來的，位址、名稱與網域都是虛構的。
#include "../../pocket_detector/leak.h"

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

using namespace leak;
typedef std::vector<uint8_t> Bytes;

static const uint8_t RAND_MAC[6] = {0x02, 0x11, 0x22, 0x33, 0x44, 0x55};   // 本地管理（隨機）
static const uint8_t FIXED_MAC[6] = {0x00, 0x1A, 0x2B, 0x3C, 0x4D, 0x5E};  // 廠商的固定位址
static const uint32_t IP_A = 0xC0A80402;  // 192.168.4.2
static const uint32_t IP_B = 0xC0A80403;

static void put16(Bytes& b, uint16_t v) {
  b.push_back(v >> 8);
  b.push_back(v & 0xFF);
}
static void put32(Bytes& b, uint32_t v) {
  put16(b, v >> 16);
  put16(b, v & 0xFFFF);
}

// 乙太網路 + IPv4 + 傳輸層
static Bytes frame(const uint8_t mac[6], uint32_t src, uint8_t proto, const Bytes& l4) {
  Bytes f = {0x02, 0, 0, 0, 0, 0x01};  // 目的：熱點
  f.insert(f.end(), mac, mac + 6);
  put16(f, 0x0800);
  f.push_back(0x45);
  f.push_back(0);
  put16(f, (uint16_t)(20 + l4.size()));
  put16(f, 0);
  put16(f, 0);
  f.push_back(64);
  f.push_back(proto);
  put16(f, 0);
  put32(f, src);
  put32(f, 0xC0A80401);
  f.insert(f.end(), l4.begin(), l4.end());
  return f;
}

static Bytes udp(uint16_t dport, const Bytes& payload) {
  Bytes u;
  put16(u, 50000);
  put16(u, dport);
  put16(u, (uint16_t)(8 + payload.size()));
  put16(u, 0);
  u.insert(u.end(), payload.begin(), payload.end());
  return u;
}

static Bytes dnsQuery(const std::string& name, uint16_t flags = 0x0100) {
  Bytes d;
  put16(d, 0x1234);
  put16(d, flags);
  put16(d, 1);
  put16(d, 0);
  put16(d, 0);
  put16(d, 0);
  size_t start = 0;
  while (start <= name.size()) {
    size_t dot = name.find('.', start);
    if (dot == std::string::npos) dot = name.size();
    const std::string label = name.substr(start, dot - start);
    if (!label.empty()) {
      d.push_back((uint8_t)label.size());
      d.insert(d.end(), label.begin(), label.end());
    }
    start = dot + 1;
  }
  d.push_back(0);
  put16(d, 1);
  put16(d, 1);
  return d;
}

static Bytes dhcpRequest(const std::vector<std::pair<uint8_t, std::string>>& opts) {
  Bytes d(236, 0);
  d[0] = 1;
  d.push_back(0x63);
  d.push_back(0x82);
  d.push_back(0x53);
  d.push_back(0x63);
  d.push_back(53);
  d.push_back(1);
  d.push_back(3);
  for (const auto& o : opts) {
    d.push_back(o.first);
    d.push_back((uint8_t)o.second.size());
    d.insert(d.end(), o.second.begin(), o.second.end());
  }
  d.push_back(255);
  return d;
}

static bool see(Table& t, const Bytes& f, uint32_t now = 1000) { return t.observe(f.data(), f.size(), now); }

int main() {
  // 一般的流程：DHCP（來源 0.0.0.0）、DNS 查詢、加密 DNS 的嘗試
  {
    Table t;
    t.clear(42);
    CHECK(see(t, frame(RAND_MAC, 0, 17, udp(67, dhcpRequest({{12, "Example-Phone"}, {60, "android-dhcp-14"}}))), 1000));
    CHECK(see(t, frame(RAND_MAC, IP_A, 17, udp(53, dnsQuery("Connectivitycheck.Example.com"))), 2000));
    CHECK(see(t, frame(RAND_MAC, IP_A, 17, udp(53, dnsQuery("connectivitycheck.example.com"))), 2500));
    CHECK(see(t, frame(RAND_MAC, IP_A, 17, udp(53, dnsQuery("_dns.resolver.arpa"))), 3000));
    Bytes syn;
    put16(syn, 40000);
    put16(syn, 853);
    put32(syn, 1);
    put32(syn, 0);
    syn.push_back(0x50);
    syn.push_back(0x02);  // SYN
    put16(syn, 1024);
    put32(syn, 0);
    CHECK(see(t, frame(RAND_MAC, IP_A, 6, syn), 3500));
    syn[13] = 0x12;  // SYN+ACK 不算
    CHECK(see(t, frame(RAND_MAC, IP_A, 6, syn), 3600));
    CHECK(see(t, frame(RAND_MAC, IP_A, 17, udp(853, Bytes(20, 0))), 3700));  // DNS over QUIC
    const Client* c = t.byIp(IP_A);
    CHECK(c && t.count() == 1);
    CHECK(c->randomMac && c->dhcpSeen && c->hostSent && c->host == "Example-Phone" && c->vendor == "android-dhcp-14");
    CHECK(c->dns == 3 && c->ddr && c->dot == 2);
    CHECK(c->domains.size() == 2 && c->domains[0].name == "connectivitycheck.example.com" && c->domains[0].count == 2);
    const std::string j = toJson(c, 4000, true);
    CHECK(j.find("\"found\":true") != std::string::npos && j.find("\"rand\":true") != std::string::npos);
    CHECK(j.find("\"host\":\"Example-Phone\"") != std::string::npos);
    CHECK(j.find("[\"connectivitycheck.example.com\",2]") != std::string::npos);
    CHECK(j.find("\"since\":3,") != std::string::npos);
    // 位址不出現在 JSON
    CHECK(j.find("02:11") == std::string::npos && j.find("021122") == std::string::npos);
    CHECK(toJson(nullptr, 0, false) == "{\"found\":false,\"captive\":false}");
  }

  // 固定位址、沒有送出名稱
  {
    Table t;
    see(t, frame(FIXED_MAC, 0, 17, udp(67, dhcpRequest({}))));
    see(t, frame(FIXED_MAC, IP_B, 17, udp(53, dnsQuery("example.org"))));
    const Client* c = t.byIp(IP_B);
    CHECK(c && !c->randomMac && c->dhcpSeen && !c->hostSent && !c->vendorSent);
    const std::string j = toJson(c, 1000, false);
    CHECK(j.find("\"host\":null") != std::string::npos && j.find("\"vendor\":null") != std::string::npos);
  }

  // DHCP 把同一個 IP 發給另一支手機：新手機不能看到上一支的紀錄
  {
    Table t;
    see(t, frame(RAND_MAC, IP_A, 17, udp(53, dnsQuery("first.example"))), 1000);
    see(t, frame(FIXED_MAC, IP_A, 17, udp(53, dnsQuery("second.example"))), 2000);
    const Client* c = t.byIp(IP_A);
    CHECK(c && !c->randomMac && c->domains.size() == 1 && c->domains[0].name == "second.example");
    CHECK(t.count() == 1);
  }

  // 斷線、逾時、換鹽清除
  {
    Table t;
    see(t, frame(RAND_MAC, IP_A, 17, udp(53, dnsQuery("a.example"))), 1000);
    see(t, frame(FIXED_MAC, IP_B, 17, udp(53, dnsQuery("b.example"))), 1000);
    t.forgetMac(RAND_MAC);
    CHECK(!t.byIp(IP_A) && t.byIp(IP_B));
    t.expire(1000 + FORGET_MS + 1);
    CHECK(t.count() == 0);
    see(t, frame(RAND_MAC, IP_A, 17, udp(53, dnsQuery("a.example"))), 5000);
    const uint64_t k1 = t.c[0].key;
    t.clear(7);
    CHECK(t.count() == 0 && t.keyOf(RAND_MAC) != k1);
  }

  // 連上 10 分鐘後不再記錄，結果保留
  {
    Table t;
    see(t, frame(RAND_MAC, IP_A, 17, udp(53, dnsQuery("early.example"))), 1000);
    see(t, frame(RAND_MAC, IP_A, 17, udp(53, dnsQuery("late.example"))), 1000 + WINDOW_MS + 5);
    const Client* c = t.byIp(IP_A);
    CHECK(c && c->dns == 1 && c->domains.size() == 1);
    CHECK(toJson(c, 1000 + WINDOW_MS + 5, true).find("\"left\":0,") != std::string::npos);
  }

  // 網域的上限、太長的網域只計數
  {
    Table t;
    for (int i = 0; i < 60; i++) see(t, frame(RAND_MAC, IP_A, 17, udp(53, dnsQuery("d" + std::to_string(i) + ".example"))));
    see(t, frame(RAND_MAC, IP_A, 17, udp(53, dnsQuery(std::string(60, 'a') + "." + std::string(60, 'b') + ".example"))));
    const Client* c = t.byIp(IP_A);
    CHECK(c && c->domains.size() == MAX_DOMAINS && c->moreDomains == 13 && c->dns == 61);
  }

  // 手機數的上限：換掉最久沒收到封包的
  {
    Table t;
    for (int i = 0; i < 8; i++) {
      uint8_t m[6] = {0x02, 0, 0, 0, 0, (uint8_t)i};
      see(t, frame(m, IP_A + i, 17, udp(53, dnsQuery("x.example"))), 1000 + i);
    }
    CHECK(t.count() == MAX_CLIENTS && !t.byIp(IP_A) && !t.byIp(IP_A + 1) && t.byIp(IP_A + 7));
  }

  // 名稱裡的不可信內容：控制字元去掉、引號跳脫
  {
    Table t;
    see(t, frame(RAND_MAC, 0, 17, udp(67, dhcpRequest({{12, "a\"b\\c\n<i>"}}))));
    see(t, frame(RAND_MAC, IP_A, 17, udp(53, dnsQuery("ok.example"))));
    const Client* c = t.byIp(IP_A);
    CHECK(c && c->host == "a\"b\\c<i>");
    CHECK(toJson(c, 1000, true).find("\"host\":\"a\\\"b\\\\c<i>\"") != std::string::npos);
  }

  // DNS 名稱：壓縮指標、不合法的字元、回覆、不是一般查詢的都不記名稱
  {
    Table t;
    Bytes ptr = dnsQuery("x.example");
    ptr[12] = 0xC0;
    ptr[13] = 0x0C;
    see(t, frame(RAND_MAC, IP_A, 17, udp(53, ptr)));
    see(t, frame(RAND_MAC, IP_A, 17, udp(53, dnsQuery("bad<name>.example"))));
    see(t, frame(RAND_MAC, IP_A, 17, udp(53, dnsQuery("resp.example", 0x8180))));
    see(t, frame(RAND_MAC, IP_A, 17, udp(53, dnsQuery("notify.example", 0x2000))));
    const Client* c = t.byIp(IP_A);
    CHECK(c && c->domains.empty() && c->dns == 2);
    std::string name;
    size_t end = 0;
    const Bytes deep = dnsQuery(std::string(200, 'a') + "." + std::string(60, 'b'));
    CHECK(!dnsName(deep.data(), deep.size(), 12, name, end));  // 標籤超過 63 bytes 的長度會被當成壓縮
  }

  // 截斷與長度說謊的封包：不讀出界，不記錄
  {
    Table t;
    const Bytes good = frame(RAND_MAC, IP_A, 17, udp(53, dnsQuery("trunc.example")));
    for (size_t n = 0; n < good.size(); n++) t.observe(good.data(), n, 1000);
    // 截斷到名稱中間的查詢不記名稱
    for (const auto& x : t.c) {
      for (const auto& d : x.domains) CHECK(d.name != "trunc.example" || false);
    }
    Bytes lie = frame(RAND_MAC, IP_A, 17, udp(53, dnsQuery("lie.example")));
    lie[14 + 2] = 0xFF;
    lie[14 + 3] = 0xFF;  // IPv4 總長度說謊
    lie[14 + 20 + 4] = 0xFF;
    lie[14 + 20 + 5] = 0xFF;  // UDP 長度說謊
    see(t, lie);
    Bytes ihl = good;
    ihl[14] = 0x4F;  // IHL 60 bytes，超過封包
    see(t, ihl);
    Bytes dh = frame(RAND_MAC, 0, 17, udp(67, dhcpRequest({{12, "Name"}})));
    dh[dh.size() - 6] = 200;  // option 12 的長度說謊
    see(t, dh);
    Bytes frag = good;
    frag[14 + 7] = 0x08;  // 分段的後續片段
    CHECK(!see(t, frag));
    Bytes arp = good;
    arp[12] = 0x08;
    arp[13] = 0x06;
    CHECK(!see(t, arp));
    Bytes mc = good;
    mc[6] = 0x01;  // 群播的來源位址
    CHECK(!see(t, mc));
    Bytes udpShort = frame(RAND_MAC, IP_A, 17, Bytes{0xC3, 0x50, 0x00, 0x35, 0x00, 0x04, 0, 0});
    see(t, udpShort);
  }

  std::printf("連上熱點的手機洩漏的資訊：%d 項，%d 項失敗\n", total, fails);
  return fails ? 1 : 0;
}
