+++
title = "ESP32 是什么"
lead = "ESP32 工坊的工具都做在 ESP32-S3 开发板上。买开发板之前，先了解它是什么、能做什么，以及该选哪一款。"
source = "602e5294eb"
+++

## 一颗带 Wi-Fi 与蓝牙的微控制器

微控制器是一颗把处理器、内存与各种接口集成在一起的小芯片，常见于家电、玩具与传感器里。它没有操作系统，通电之后直接运行烧录进去的一个程序，所以开机只要一两秒，耗电也很少，接上充电宝就能随身带着。

ESP32 是上海乐鑫科技（Espressif）推出的微控制器系列，特点是 Wi-Fi 与蓝牙集成在同一颗芯片上，价格便宜、资料公开，开发工具也是开源的。用它做的设备可以接收周围的蓝牙广播、扫描 Wi-Fi 接入点，也能自己开一个热点，让手机连上来操作。

和手机相比，它少了很多东西：没有屏幕（可以另外接一块小的 OLED）、没有 GPS、没有移动网络，也没法安装 App。对隐私工具来说，少反而是优点，开发板只做烧录进去的那件事，源代码公开，任何人都能检查它发出了什么、记录了什么。

## 社区选用 ESP32-S3

ESP32 有好几个型号，社区的工具都做在 ESP32-S3 上。它同时有 Wi-Fi 与蓝牙，能收到 AirTag、SmartTag、Tile 这些追踪器使用的低功耗蓝牙广播，处理速度与内存也足够放下手机操作页面与记录。

购买时要选型号后面写着 `N16R8` 的开发板，代表存储空间够大：16 MB 用来存固件与记录，断电不会丢失，8 MB 用于运行时暂存数据。存储较小的开发板（例如 `N8R2`，或没有 PSRAM 的版本）装不下随身探测器。

ESP32-S3 的 Wi-Fi 只支持 2.4 GHz。联网更新时要连接 2.4 GHz 的 Wi-Fi，大部分家用路由器两个频段都有。

## 芯片、模组与开发板 {#parts}

商品名称里常同时出现 ESP32-S3、WROOM-1 与 DevKitC-1，它们从小到大是三层东西：

- **芯片**：ESP32-S3 本身是一颗 7 mm 见方的芯片，处理器、Wi-Fi 与蓝牙都在里面
- **模组**：芯片加上 flash、天线与其他元件，罩在一片金属壳下面，就是照片左边印着 ESPRESSIF 与 ESP32-S3-WROOM-1 的那一块。芯片在金属壳里，从外面看不到
- **开发板**：模组焊在一块电路板上，加上 USB 接口、BOOT 与 RESET 两个按键、指示灯与两排排针，接上 USB 线就能使用

<figure class="board"><img src="{static:esp32-s3-devkitc-1.png}" width="750" height="410" alt="Espressif 的 ESP32-S3-DevKitC-1 开发板照片，英文标注指出各个元件：左边的 ESP32-S3-WROOM-1 模组、中间的 RGB LED、右侧的两个 USB 接口与 Reset、Boot 两个按键，以及上下两排排针"><figcaption>Espressif 原厂的 ESP32-S3-DevKitC-1，左边标着 ESP32-S3-WROOM-1 的就是模组（照片取自 <a href="https://docs.espressif.com/projects/esp-dev-kits/en/latest/esp32s3/esp32-s3-devkitc-1/user_guide.html">Espressif 的文档</a>）。</figcaption></figure>

要买的是开发板。存储的大小写在模组的型号里，例如 `ESP32-S3-WROOM-1-N16R8` 的 `N16` 是 16 MB flash，`R8` 是 8 MB PSRAM。开发板的商品名称会沿用这段代号，所以挑选时看 `N16R8` 这几个字。

## 挑选开发板 {#choose}

上面的照片是原厂开发板，社区常用的兼容板外形相同，接口换成 USB-C。

- 型号写明 `ESP32-S3` 与 `N16R8`，商品名称常写成“ESP32-S3-DevKitC-1 N16R8”或“ESP32-S3 N16R8 开发板”
- 选有两个 USB-C 接口的版本，一个标 `COM`（原厂板标 `UART`），安装固件时接这个口，另一个标 `USB`
- 最好选 44 针的 DevKitC 兼容板。想加装蜂鸣器或小屏幕（OLED）又不想焊接，可以另买一块能直接插上的扩展板，接线方式见[给开发者](../developers/#pins)
- 另外准备一条能传数据的 USB-C 线，只能充电的线没法烧录固件

## 其他型号

目前只支持 ESP32-S3 N16R8。其他型号（ESP32-C3、第一代 ESP32、ESP32-C6 等）还没有在实际的开发板上测试过，先不要买。

## 给开发者：规格 {#specs}

根据 Espressif 公开的规格：

| 项目 | 规格 |
|---|---|
| 处理器 | 双核 Xtensa LX7，最高 240 MHz，另有支持向量指令的扩展，可以加速信号处理与神经网络的运算 |
| 内存 | 片内 512 KB SRAM、384 KB ROM，另外可以外接 flash 与 PSRAM |
| Wi-Fi | 2.4 GHz，802.11 b/g/n，不支持 5 GHz |
| 蓝牙 | 蓝牙 5 的低功耗蓝牙（Bluetooth LE），没有经典蓝牙 |
| USB | 芯片内置全速 USB OTG 与 USB Serial/JTAG 控制器 |
| 引脚 | 45 个可编程 GPIO |

其他芯片的情况：ESP32-C3、第一代 ESP32、ESP32-C6 用 4 MB flash 的分区表试编译过，还没有在实机上运行。只有蓝牙、没有 Wi-Fi 的芯片做不了操作页面与联网更新，不在支持范围内。

### N16R8 的存储

同一款芯片的开发板会配不同大小的存储，型号后面的 `N16R8` 是 16 MB 的 flash 与 8 MB 的 PSRAM（Octal SPI 接口）：

- **flash**：存放固件与数据，断电不会丢失。随身探测器把它分成两个各 3 MB 的程序槽与约 9.9 MB 的数据区，更新时先写入另一个程序槽，确认无误才切换，更新失败也不会变砖。数据区存放警报历史与记录
- **PSRAM**：额外的工作内存，断电就会丢失。下载更新时的加密连接、探测请求的统计与会议室检查的暂存数据都放在这里

## 参考资料

- [ESP32-S3 产品页](https://www.espressif.com/en/products/socs/esp32-s3)
- [ESP32-S3 Datasheet](https://documentation.espressif.com/esp32-s3_datasheet_en.pdf)
- [ESP32 产品页](https://www.espressif.com/en/products/socs/esp32)
