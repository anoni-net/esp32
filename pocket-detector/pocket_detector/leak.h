// 連上熱點的手機洩漏的資訊：偵測器的熱點從每支手機收到的封包裡看得到什麼。
//
// 熱點收到的乙太網路訊框（webpanel.h 包在熱點網路介面的收包函式上）交給 Table::observe()，
// 每支手機記下：
//   - 位址是否隨機（第一個 byte 的 locally administered 位元）。位址本身只用加鹽的雜湊當鍵，不存原文
//   - DHCP 請求的 option 12（host name）與 option 60（vendor class）
//   - DNS 查詢的網域與次數，以及 _dns.resolver.arpa（RFC 9462，找加密 DNS 伺服器）的查詢
//   - 往 853 埠的連線（DNS over TLS、DNS over QUIC），代表手機試著用加密 DNS
// 連上後 WINDOW_MS 內才記錄，之後凍結。手機斷線、熱點關閉或重開，或 FORGET_MS 沒收到它的封包時清除。
//
// 這些封包來自任何連上熱點的人，每個長度欄位都對照實際收到的長度，DNS 名稱的壓縮指標一律不收。
// 只依賴 C++ 標準函式庫，tests/unit/test_leak.cpp 在電腦上編譯同一份。
#pragma once
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <string>
#include <vector>

#include "safetext.h"

namespace leak {

static const size_t MAX_CLIENTS = 6;
static const size_t MAX_DOMAINS = 48;   // 每支手機最多記幾個網域，之後只計數
static const size_t MAX_DOMAIN_LEN = 100;  // 比這長的網域只計數
static const size_t NAME_BYTES = 64;    // 裝置名稱、vendor class 最多幾 bytes
static const uint32_t WINDOW_MS = 10UL * 60 * 1000;
static const uint32_t FORGET_MS = 10UL * 60 * 1000;

struct Domain {
  std::string name;
  uint16_t count;
};

struct Client {
  bool used = false;
  uint64_t key = 0;        // 位址的加鹽雜湊
  bool randomMac = false;  // 位址是本地管理的（隨機產生）
  uint32_t ip = 0;         // 最近一次送出封包的 IPv4 位址（a.b.c.d 依序放在高位到低位）
  uint32_t firstMs = 0, lastMs = 0;
  bool dhcpSeen = false, hostSent = false, vendorSent = false;
  std::string host, vendor;
  std::vector<Domain> domains;
  uint16_t moreDomains = 0;  // 超過上限或太長，沒有記下名稱的網域數
  uint32_t dns = 0;          // DNS 查詢次數
  uint32_t dot = 0;          // 往 853 埠的連線
  bool ddr = false;          // 查詢過 _dns.resolver.arpa
};

static inline uint16_t be16(const uint8_t* p) { return (uint16_t)(p[0] << 8 | p[1]); }

static inline uint32_t be32(const uint8_t* p) {
  return (uint32_t)p[0] << 24 | (uint32_t)p[1] << 16 | (uint32_t)p[2] << 8 | p[3];
}

// DNS 查詢的第一個名稱。只收英數字、- 與 _，轉成小寫，有壓縮指標、超出長度或其他字元時回傳 false。
// end 是名稱之後的位置
static inline bool dnsName(const uint8_t* p, size_t n, size_t at, std::string& out, size_t& end) {
  out.clear();
  size_t i = at;
  for (int labels = 0; labels < 128; labels++) {
    if (i >= n) return false;
    const uint8_t len = p[i++];
    if (len == 0) {
      end = i;
      return true;
    }
    if (len & 0xC0) return false;  // 壓縮指標或保留的格式
    if (i + len > n || out.size() + len + 1 > 253) return false;
    if (!out.empty()) out += '.';
    for (size_t k = 0; k < len; k++) {
      char c = (char)p[i + k];
      if (c >= 'A' && c <= 'Z') c = (char)(c - 'A' + 'a');
      const bool ok = (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '-' || c == '_';
      if (!ok) return false;
      out += c;
    }
    i += len;
  }
  return false;
}

struct Table {
  Client c[MAX_CLIENTS];
  uint64_t salt = 0x9E3779B97F4A7C15ULL;

  uint64_t keyOf(const uint8_t mac[6]) const {
    uint64_t h = 1469598103934665603ULL;
    for (int i = 0; i < 8; i++) {
      h ^= (uint8_t)(salt >> (i * 8));
      h *= 1099511628211ULL;
    }
    for (int i = 0; i < 6; i++) {
      h ^= mac[i];
      h *= 1099511628211ULL;
    }
    return h;
  }

  // 換一個鹽，全部清除（熱點關閉或重開時）
  void clear(uint64_t newSalt) {
    for (auto& x : c) x = Client();
    salt = newSalt;
  }

  size_t count() const {
    size_t k = 0;
    for (const auto& x : c) k += x.used;
    return k;
  }

  void forgetMac(const uint8_t mac[6]) {
    const uint64_t k = keyOf(mac);
    for (auto& x : c) {
      if (x.used && x.key == k) x = Client();
    }
  }

  void expire(uint32_t now) {
    for (auto& x : c) {
      if (x.used && now - x.lastMs > FORGET_MS) x = Client();
    }
  }

  // 用 IP 找手機：最近一次用這個 IP 送出封包的那一支。IP 換人時舊的已經在 touch() 清掉
  const Client* byIp(uint32_t ip) const {
    if (!ip) return nullptr;
    for (const auto& x : c) {
      if (x.used && x.ip == ip) return &x;
    }
    return nullptr;
  }

  // 找到或建立這個位址的紀錄。滿了就換掉最久沒收到封包的
  Client* touch(const uint8_t mac[6], uint32_t ip, uint32_t now) {
    const uint64_t k = keyOf(mac);
    Client* hit = nullptr;
    for (auto& x : c) {
      if (x.used && x.key == k) hit = &x;
    }
    if (!hit) {
      Client* slot = nullptr;
      for (auto& x : c) {
        if (!x.used) { slot = &x; break; }
      }
      if (!slot) {
        slot = &c[0];
        for (auto& x : c) {
          if (now - x.lastMs > now - slot->lastMs) slot = &x;
        }
      }
      *slot = Client();
      slot->used = true;
      slot->key = k;
      slot->randomMac = mac[0] & 0x02;
      slot->firstMs = now;
      hit = slot;
    }
    hit->lastMs = now;
    if (ip) {
      // DHCP 把這個 IP 發給了另一支手機：上一支的紀錄不能讓新的手機看到
      for (auto& x : c) {
        if (x.used && &x != hit && x.ip == ip) x = Client();
      }
      hit->ip = ip;
    }
    return hit;
  }

  static bool inWindow(const Client& x, uint32_t now) { return now - x.firstMs < WINDOW_MS; }

  static void addDomain(Client& x, const std::string& name) {
    for (auto& d : x.domains) {
      if (d.name == name) {
        if (d.count < 0xFFFF) d.count++;
        return;
      }
    }
    if (x.domains.size() >= MAX_DOMAINS || name.size() > MAX_DOMAIN_LEN) {
      if (x.moreDomains < 0xFFFF) x.moreDomains++;
      return;
    }
    x.domains.push_back(Domain{name, 1});
  }

  static void dhcp(Client& x, const uint8_t* p, size_t n) {
    // BOOTP 固定的 236 bytes、magic cookie，之後是選項
    if (n < 240 || p[0] != 1) return;
    if (p[236] != 0x63 || p[237] != 0x82 || p[238] != 0x53 || p[239] != 0x63) return;
    x.dhcpSeen = true;
    size_t i = 240;
    while (i < n) {
      const uint8_t code = p[i];
      if (code == 0) { i++; continue; }
      if (code == 255 || i + 1 >= n) break;
      const size_t len = p[i + 1];
      if (i + 2 + len > n) break;
      const uint8_t* d = p + i + 2;
      if (code == 12) {
        x.hostSent = true;
        x.host = safetext::clean(d, len, NAME_BYTES);
      } else if (code == 60) {
        x.vendorSent = true;
        x.vendor = safetext::clean(d, len, NAME_BYTES);
      }
      i += 2 + len;
    }
  }

  static void dns(Client& x, const uint8_t* p, size_t n) {
    if (n < 12) return;
    const uint16_t flags = be16(p + 2);
    if ((flags & 0x8000) || ((flags >> 11) & 0x0F) != 0) return;  // 回覆，或不是一般的查詢
    if (be16(p + 4) == 0) return;
    x.dns++;
    std::string name;
    size_t end = 0;
    if (!dnsName(p, n, 12, name, end) || end + 4 > n || name.empty()) return;
    if (name == "_dns.resolver.arpa") x.ddr = true;
    addDomain(x, name);
  }

  // 熱點收到的一個乙太網路訊框。回傳是否記下了這支手機
  bool observe(const uint8_t* f, size_t n, uint32_t now) {
    if (n < 14 + 20 || be16(f + 12) != 0x0800) return false;
    const uint8_t* ip = f + 14;
    const size_t ihl = (size_t)(ip[0] & 0x0F) * 4;
    if ((ip[0] >> 4) != 4 || ihl < 20 || 14 + ihl > n) return false;
    const size_t total = be16(ip + 2);
    if (total < ihl) return false;
    const size_t ipEnd = 14 + (total < n - 14 ? total : n - 14);
    if (be16(ip + 6) & 0x1FFF) return false;  // 分段的後續片段沒有傳輸層標頭
    const uint8_t* mac = f + 6;
    if (mac[0] & 0x01) return false;  // 來源不會是群播位址
    Client* x = touch(mac, be32(ip + 12), now);
    if (!inWindow(*x, now)) return true;
    const uint8_t* l4 = ip + ihl;
    const size_t l4len = ipEnd - (14 + ihl);
    const uint8_t proto = ip[9];
    if (proto == 17 && l4len >= 8) {
      const uint16_t dport = be16(l4 + 2), ulen = be16(l4 + 4);
      if (ulen < 8) return true;
      const size_t plen = (ulen < l4len ? ulen : l4len) - 8;
      if (dport == 67) dhcp(*x, l4 + 8, plen);
      else if (dport == 53) dns(*x, l4 + 8, plen);
      else if (dport == 853) x->dot++;  // DNS over QUIC
    } else if (proto == 6 && l4len >= 14) {
      const uint16_t dport = be16(l4 + 2);
      const uint8_t tf = l4[13];
      if (dport == 853 && (tf & 0x02) && !(tf & 0x10)) x->dot++;  // DNS over TLS 的 SYN
    }
    return true;
  }
};

// 給面板的 JSON。找不到這支手機時只有 found:false。位址不輸出，只輸出是否隨機
static inline std::string toJson(const Client* x, uint32_t now, bool captive) {
  std::string j = "{\"found\":";
  if (!x) return j + "false,\"captive\":" + (captive ? "true" : "false") + "}";
  char b[96];
  const uint32_t since = (now - x->firstMs) / 1000;
  const uint32_t left = Table::inWindow(*x, now) ? (WINDOW_MS - (now - x->firstMs)) / 1000 : 0;
  snprintf(b, sizeof(b), "true,\"since\":%lu,\"left\":%lu,\"dns\":%lu,\"dot\":%lu,\"more\":%u",
           (unsigned long)since, (unsigned long)left, (unsigned long)x->dns, (unsigned long)x->dot,
           (unsigned)x->moreDomains);
  j += b;
  j += std::string(",\"rand\":") + (x->randomMac ? "true" : "false");
  j += std::string(",\"dhcp\":") + (x->dhcpSeen ? "true" : "false");
  j += std::string(",\"ddr\":") + (x->ddr ? "true" : "false");
  j += std::string(",\"captive\":") + (captive ? "true" : "false");
  j += ",\"host\":";
  j += x->hostSent ? "\"" + safetext::json(x->host) + "\"" : std::string("null");
  j += ",\"vendor\":";
  j += x->vendorSent ? "\"" + safetext::json(x->vendor) + "\"" : std::string("null");
  j += ",\"domains\":[";
  for (size_t i = 0; i < x->domains.size(); i++) {
    if (i) j += ",";
    snprintf(b, sizeof(b), ",%u]", (unsigned)x->domains[i].count);
    j += "[\"" + safetext::json(x->domains[i].name) + "\"" + b;
  }
  j += "]}";
  return j;
}

}  // namespace leak
