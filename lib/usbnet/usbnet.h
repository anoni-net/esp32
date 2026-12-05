// USB 網路卡：手機用 USB 線接上開發板標 USB 的孔，不經過 Wi-Fi 也能打開面板。
//
// ESP32-S3 內建的 USB 用 TinyUSB 模擬一張 CDC-NCM 網路卡。偵測器端固定 192.168.7.1（熱點是
// 192.168.4.1，網段不同，兩個同時開著也不衝突），DHCP 發 192.168.7.2 起的位址給接上的手機，
// 不發預設閘道與 DNS：手機插著線仍照原本的行動網路或 Wi-Fi 上網，偵測器不經手手機的流量。
//
// 建置時要 ARDUINO_USB_MODE=0（USB 孔用 TinyUSB），序列埠留在 COM 孔（ARDUINO_USB_CDC_ON_BOOT=0）。
// 用 ARDUINO_USB_MODE=1（USB-Serial-JTAG，Arduino IDE 的預設）建置時，這裡的函式都不做事。
//
// 2026-12-05 的試驗（anoni-net/esp32#8）：Mac 與 USB-C 的 iPhone（iOS 17 以上）都認得，
// iPhone 只接這一條線、由手機供電，Safari 打得開 http://192.168.7.1。
//
// TinyUSB 的網路回呼（tud_network_*）定義在這裡，只能由一個 .ino/.cpp include。
#pragma once
#include <Arduino.h>
#include <atomic>

#if CONFIG_TINYUSB_NCM_ENABLED && !ARDUINO_USB_MODE
#define USBNET_AVAILABLE 1
#include <Network.h>
#include <USB.h>

#include "class/net/net_device.h"
#include "device/usbd_pvt.h"
#include "freertos/queue.h"
#include "esp32-hal-tinyusb.h"
#include "esp_event.h"
#include "esp_netif.h"
#include "esp_heap_caps.h"
#include "esp_ipc.h"
#include "esp_random.h"
#include "tusb.h"

// 主機端看到的網路卡位址（描述元的 iMACAddress）。lwIP 自己用另一個，相同的話 ARP 不會通。
// 兩個都在 begin() 隨機產生，每次開機不同，接過的電腦或手機不能用位址認出同一塊板子
uint8_t tud_network_mac_address[6] = {0x02, 0x02, 0x84, 0x6A, 0x96, 0x00};

namespace usbnet {

inline uint8_t ownMac[6] = {0x02, 0x02, 0x84, 0x6A, 0x96, 0x01};
inline constexpr const char URL[] = "http://192.168.7.1";

inline esp_netif_t* netif = nullptr;
inline volatile uint32_t rxFrames = 0, txFrames = 0, rxDrop = 0, leases = 0, txFail = 0, resets = 0;
inline bool wasMounted = false;

// TinyUSB 0.21 的 NCM 送出（tud_network_can_xmit、tud_network_xmit）沒有上鎖，又會直接啟動 USB 傳輸，
// 只能在 TinyUSB 的工作裡呼叫。原本從 lwIP 的工作直接送時，iPhone 在房間檢查途中面板會卡住。
// 所以 lwIP 那一側只把訊框複製進佇列，由 usbd_defer_func 在 TinyUSB 的工作裡依序送出。
// 同一時間只排一個 drainTx（drainQueued）：usbd_defer_func 不在中斷裡呼叫時，TinyUSB 的事件佇列
// 滿了會一直等。重複排入的 drainTx 送不出去時又各自重排，佇列很快就滿，lwIP 的工作卡在這裡，
// 整台跟著沒有回應（2026-12-06 實測：房間檢查途中重現）
struct TxFrame {
  void* buf;
  uint16_t len;
};
inline QueueHandle_t txQueue = nullptr;
inline std::atomic<bool> drainQueued{false};
inline volatile uint32_t lastTxMs = 0;  // 最近一次成功交給 TinyUSB 的時間

static inline uint16_t loadDescriptor(uint8_t* dst, uint8_t* itf) {
  const uint8_t strIdx = tinyusb_add_string_descriptor("USB Ethernet");
  char macStr[13];
  snprintf(macStr, sizeof(macStr), "%02X%02X%02X%02X%02X%02X", tud_network_mac_address[0], tud_network_mac_address[1],
           tud_network_mac_address[2], tud_network_mac_address[3], tud_network_mac_address[4], tud_network_mac_address[5]);
  const uint8_t macIdx = tinyusb_add_string_descriptor(macStr);
  const uint8_t epNotif = tinyusb_get_free_in_endpoint();
  const uint8_t epData = tinyusb_get_free_duplex_endpoint();
  if (!epNotif || !epData) return 0;
  uint8_t d[TUD_CDC_NCM_DESC_LEN] = {TUD_CDC_NCM_DESCRIPTOR(*itf, strIdx, macIdx, (uint8_t)(0x80 | epNotif), 64, epData,
                                                            (uint8_t)(0x80 | epData), 64, 1514, 50, 0)};
  *itf += 2;  // 控制介面與資料介面
  memcpy(dst, d, sizeof(d));
  return sizeof(d);
}

static inline void freeRx(void*, void* buffer) { free(buffer); }

// USB 中斷所在的核心（USB.begin() 時決定）。TinyUSB 的 DWC2 驅動照單核心寫：IN 傳輸由工作啟動、
// 先寫一部分進 FIFO，其餘由中斷補寫。TinyUSB 的工作沒有綁定核心，在另一顆核心上啟動下一筆時，
// 中斷可能還在處理上一筆，兩邊同時寫 FIFO，寫進去的資料就不見了，端點從此停住
// （2026-12-06 讀暫存器確認：還有封包沒送、待寫入的位元組是 0、FIFO 是空的）。
// 所以會啟動 IN 傳輸的呼叫都搬到中斷所在的核心做，中斷只會打斷它，不會同時跑
inline int isrCore = -1;

// 把佇列裡的訊框交給 NCM，直到送空或送不出去（上一筆還在傳）。傳回 true 代表送不出去。
// 在中斷所在的核心上執行，不能等待
static inline bool drainSome() {
  TxFrame f;
  while (txQueue && xQueuePeek(txQueue, &f, 0) == pdTRUE) {
    if (!tud_mounted()) {  // 拔掉了：佇列清空
      xQueueReceive(txQueue, &f, 0);
      free(f.buf);
      continue;
    }
    if (!tud_network_can_xmit(f.len)) return true;
    xQueueReceive(txQueue, &f, 0);
    tud_network_xmit(f.buf, f.len);
    free(f.buf);
    txFrames = txFrames + 1;
    lastTxMs = millis();
  }
  return false;
}

static void drainSomeIpc(void* arg) { *(bool*)arg = drainSome(); }

// 在 TinyUSB 的工作裡執行。送不出去就讓出 1 ms 再重新排一次，等上一筆傳完的事件處理過再試。
// TinyUSB 的工作優先權最高，不讓出的話會一直空轉，把同一顆核心上的 Wi-Fi 與 lwIP 擠掉
static inline void drainTx(void*) {
  for (;;) {
    bool blocked;
    if (isrCore < 0 || xPortGetCoreID() == isrCore) blocked = drainSome();
    else esp_ipc_call_blocking(isrCore, drainSomeIpc, &blocked);
    if (blocked) {
      // drainQueued 維持 true，只重排這一個
      vTaskDelay(1);
      usbd_defer_func(drainTx, nullptr, false);
      return;
    }
    // 佇列送空了才放掉。放掉之前 lwIP 可能又放進一筆（看到 true 就沒有排），所以再檢查一次
    drainQueued = false;
    if (!txQueue || !uxQueueMessagesWaiting(txQueue)) return;
    if (drainQueued.exchange(true)) return;  // lwIP 那一側已經排了
  }
}

static inline void scheduleDrain() {
  if (!drainQueued.exchange(true)) usbd_defer_func(drainTx, nullptr, false);
}

// lwIP 要送出一個訊框：複製一份放進佇列就回傳，不在這個工作裡碰 TinyUSB。
// 沒接 USB 或佇列滿了就丟掉（TCP 會重送）
static inline esp_err_t transmit(void*, void* buffer, size_t len) {
  if (!tud_mounted() || !txQueue || len > 1514) return ESP_FAIL;
  // 每個訊框的副本放在 PSRAM：USB 是 12 Mbps，PSRAM 夠快，也不讓內部記憶體被切碎
  TxFrame f{heap_caps_malloc(len, MALLOC_CAP_SPIRAM), (uint16_t)len};
  if (!f.buf) {
    txFail = txFail + 1;
    return ESP_FAIL;
  }
  memcpy(f.buf, buffer, len);
  if (xQueueSend(txQueue, &f, 0) != pdTRUE) {
    free(f.buf);
    txFail = txFail + 1;
    return ESP_FAIL;
  }
  scheduleDrain();
  return ESP_OK;
}

static inline void onIpEvent(void*, esp_event_base_t, int32_t, void* data) {
  // 熱點與 USB 的 DHCP 伺服器發位址時都送這個事件，用網卡分辨
  const ip_event_ap_staipassigned_t* e = (const ip_event_ap_staipassigned_t*)data;
  if (e && e->esp_netif == netif) leases = leases + 1;
}

static inline bool startNetif() {
  txQueue = xQueueCreate(16, sizeof(TxFrame));
  if (!txQueue) return false;
  // 交給 Arduino 核心初始化。直接呼叫 esp_netif_init() 的話，核心之後的 Network.begin()
  // 會因為重複初始化而失敗，Wi-Fi 就起不來
  if (!Network.begin()) return false;
  esp_event_loop_create_default();  // 核心已經建立時傳回錯誤，不影響
  esp_netif_ip_info_t ip = {};
  ip.ip.addr = ESP_IP4TOADDR(192, 168, 7, 1);
  ip.netmask.addr = ESP_IP4TOADDR(255, 255, 255, 0);
  ip.gw.addr = 0;  // 不當閘道
  esp_netif_inherent_config_t base = ESP_NETIF_INHERENT_DEFAULT_ETH();
  base.flags = (esp_netif_flags_t)(ESP_NETIF_DHCP_SERVER | ESP_NETIF_FLAG_AUTOUP);
  base.ip_info = &ip;
  base.get_ip_event = 0;
  base.lost_ip_event = 0;
  base.if_key = "USB_NCM";
  base.if_desc = "usb ncm";
  base.route_prio = 1;
  esp_netif_config_t cfg = {.base = &base, .driver = nullptr, .stack = ESP_NETIF_NETSTACK_DEFAULT_ETH};
  netif = esp_netif_new(&cfg);
  if (!netif) return false;
  esp_netif_driver_ifconfig_t drv = {};
  drv.handle = (void*)1;
  drv.transmit = transmit;
  drv.driver_free_rx_buffer = freeRx;
  esp_netif_set_driver_config(netif, &drv);
  esp_netif_set_mac(netif, ownMac);
  esp_netif_dhcps_stop(netif);
  uint8_t offer = 0;  // DHCP 不發預設閘道與 DNS
  esp_netif_dhcps_option(netif, ESP_NETIF_OP_SET, ESP_NETIF_ROUTER_SOLICITATION_ADDRESS, &offer, sizeof(offer));
  esp_netif_dhcps_option(netif, ESP_NETIF_OP_SET, ESP_NETIF_DOMAIN_NAME_SERVER, &offer, sizeof(offer));
  esp_event_handler_register(IP_EVENT, IP_EVENT_AP_STAIPASSIGNED, onIpEvent, nullptr);
  esp_netif_action_start(netif, nullptr, 0, nullptr);
  esp_netif_action_connected(netif, nullptr, 0, nullptr);
  return esp_netif_dhcps_start(netif) == ESP_OK;
}

// setup() 裡呼叫一次。USB 在這之後才交給主機列舉
static inline bool begin() {
  // 本地管理、單播的隨機位址，主機端與偵測器端各一個
  esp_fill_random(tud_network_mac_address, 6);
  tud_network_mac_address[0] = (tud_network_mac_address[0] & 0xFC) | 0x02;
  memcpy(ownMac, tud_network_mac_address, 6);
  ownMac[5] ^= 0x01;
  const bool ok = startNetif();
  tinyusb_enable_interface(USB_INTERFACE_CUSTOM, TUD_CDC_NCM_DESC_LEN, loadDescriptor);
  USB.usbPower(100);  // 宣告的耗電量。iOS 可能拒絕耗電太高的配件
  // 接上的電腦或手機看得到這些名稱，寫成不起眼的通用名稱。序號預設是晶片的 MAC，換成固定值
  USB.productName("USB Ethernet");
  USB.manufacturerName("Generic");
  USB.serialNumber("0");
  isrCore = xPortGetCoreID();  // USB.begin() 在這個核心上配置 USB 中斷
  USB.begin();
  return ok;
}

// 主機掛載了這張網路卡（手機或電腦接上 USB 孔並完成列舉）
static inline bool mounted() { return tud_mounted(); }

static inline void linkUp(void*) { tud_network_link_state(0, true); }
static inline void linkDown(void*) { tud_network_link_state(0, false); }

// loop() 裡呼叫。掛載狀態改變時回報網路線接上或拔掉，iOS 收到「接上」才會開始要位址。
// 傳回 true 代表狀態改變了
static inline bool poll() {
  // 保險：接著 USB、佇列有東西，卻連續 3 秒一筆都送不出去，就讓 USB 斷開再接上。主機重新列舉時
  // TinyUSB 的 NCM 狀態會整個重設。啟動 IN 傳輸的呼叫搬到中斷所在的核心之後沒有再遇到，但 ZLP 傳完後
  // TinyUSB 自己續送的那一筆仍在它的工作裡啟動，所以保留。手機鎖定螢幕時主機會讓 USB 暫停（suspend），
  // 不算卡住
  static uint32_t stuckSince = 0;
  const uint32_t now = millis();
  if (tud_mounted() && !tud_suspended() && txQueue && uxQueueMessagesWaiting(txQueue)) {
    if (!stuckSince) stuckSince = now;
    if (now - stuckSince > 3000 && now - lastTxMs > 3000) {
      stuckSince = 0;
      resets = resets + 1;
      tud_disconnect();
      delay(50);
      tud_connect();
      lastTxMs = millis();
    }
  } else {
    stuckSince = 0;
  }
  const bool m = tud_mounted();
  if (m == wasMounted) return false;
  wasMounted = m;
  // 通知主機網路線接上或拔掉。這會用到 NCM 的通知端點，跟送出一樣放進 TinyUSB 的工作裡做
  usbd_defer_func(m ? linkUp : linkDown, nullptr, false);
  // lwIP 這一側也跟著標成接上或拔掉，拔掉時不會再往 USB 送
  if (netif) {
    if (m) esp_netif_action_connected(netif, nullptr, 0, nullptr);
    else esp_netif_action_disconnected(netif, nullptr, 0, nullptr);
  }
  return true;
}

}  // namespace usbnet

extern "C" uint16_t tud_network_xmit_cb(uint8_t* dst, void* ref, uint16_t arg) {
  memcpy(dst, ref, arg);
  return arg;
}

// 主機送來一個訊框：複製一份交給 lwIP，TinyUSB 的緩衝區馬上還回去
extern "C" bool tud_network_recv_cb(const uint8_t* src, uint16_t size) {
  if (size && usbnet::netif) {
    void* buf = heap_caps_malloc(size, MALLOC_CAP_SPIRAM);  // 同 transmit()，放在 PSRAM
    if (buf) {
      memcpy(buf, src, size);
      usbnet::rxFrames = usbnet::rxFrames + 1;
      if (esp_netif_receive(usbnet::netif, buf, size, buf) != ESP_OK) free(buf);
    } else {
      usbnet::rxDrop = usbnet::rxDrop + 1;
    }
  }
  tud_network_recv_renew();
  return true;
}

extern "C" void tud_network_init_cb(void) {}

#else  // 沒有 TinyUSB 的 NCM，或 USB 孔是 USB-Serial-JTAG 模式

#define USBNET_AVAILABLE 0
namespace usbnet {
inline constexpr const char URL[] = "http://192.168.7.1";
inline volatile uint32_t rxFrames = 0, txFrames = 0, rxDrop = 0, leases = 0, txFail = 0, resets = 0;
static inline bool begin() { return false; }
static inline bool mounted() { return false; }
static inline bool poll() { return false; }
}  // namespace usbnet

#endif
