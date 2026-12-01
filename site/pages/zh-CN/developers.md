+++
title = "给开发者"
lead = "源代码、从源代码构建、开发板的引脚，以及固件如何发布与验证。只想使用工具的话，看安装固件与连接设备就够了。"
source = "a10193a97d"
+++

## 源代码 {#source}

所有工具的源代码都在 [anoni-net/esp32](https://github.com/anoni-net/esp32)，以 MIT 许可证发布：

| 文件夹 | 内容 |
|---|---|
| `pocket-detector/` | 随身探测器，PlatformIO 项目。固件在 `pocket_detector/`，手机面板的网页是 `pocket_detector/panel.html` |
| `playground/` | 演示固件，体验 ESP32-S3 的各项功能 |
| `lib/` | 共用组件：通过网址更新固件（`netupdate`）、蓝牙文本通道与配对（`phonelink`） |
| `tools/` | 发布脚本 |
| `site/` | 本网站的构建脚本 |

各工具的完整说明（串口命令、研究用的模式、面板的每项功能、记录的格式）在各文件夹的 README 里，例如[随身探测器的说明](https://github.com/anoni-net/esp32/tree/main/pocket-detector)。

## 从源代码构建与烧录 {#build}

装好 [PlatformIO Core](https://platformio.org/install/cli) 之后：

```bash
git clone https://github.com/anoni-net/esp32.git
cd esp32/pocket-detector
pio run -t upload       # 构建并烧录
pio device monitor      # 查看串口输出，波特率 115200
```

平台与库的版本固定在 `platformio.ini`（espressif32 8.0.0，Arduino 核心 3.3.12，NimBLE-Arduino 2.5.2，U8g2 2.36.18）。上传失败时，按住 `BOOT`、按一下 `RST`、松开 `BOOT`，让开发板进入下载模式再试一次。

用 Arduino IDE 的话，先把 `lib/` 下的文件夹复制到 Arduino 的 `libraries` 文件夹，开发板选 `ESP32S3 Dev Module`，Flash Size 选 16MB、PSRAM 选 OPI PSRAM、Partition Scheme 选 16M Flash（3MB APP/9.9MB FATFS），细节见[随身探测器的说明](https://github.com/anoni-net/esp32/tree/main/pocket-detector#arduino-ide)。

## 开发板与引脚 {#pins}

目前只正式支持 ESP32-S3 N16R8（16 MB flash、8 MB Octal PSRAM）的 44 针 DevKitC 兼容板，芯片规格见 [ESP32 是什么]({root}about-esp32/#specs)。随身探测器用到的引脚：

| 引脚 | 用途 |
|---|---|
| GPIO0 | BOOT 键：长按开关 Wi-Fi、短按确认警报或打标记、双击寻找 |
| GPIO4 | 蜂鸣器（有源，高电平触发） |
| GPIO8、GPIO9 | OLED 的 SDA、SCL（SSD1306，I2C 地址 `0x3C` 或 `0x3D`） |
| GPIO48 | 板载 RGB LED（部分开发板是 GPIO38） |

接线时避开这几个引脚：

| 引脚 | 原因 |
|---|---|
| GPIO0、3、45、46 | 启动模式的 strapping pin |
| GPIO19、20 | USB |
| GPIO35 到 37 | N16R8 的 PSRAM |
| GPIO43、44 | `COM` 口的串口 |

OLED 的 `VCC` 接 3.3V，ESP32-S3 的引脚不耐 5V。完整的接线说明见[随身探测器的接线](https://github.com/anoni-net/esp32/tree/main/pocket-detector#接線)。

分区表使用 `app3M_fat9M_16MB.csv`：

| 分区 | 地址 | 大小 | 用途 |
|---|---|---|---|
| nvs | `0x9000` | 20 KB | 设置（名称、密码、阈值、更新用的 Wi-Fi） |
| otadata | `0xE000` | 8 KB | 当前从哪个程序槽启动 |
| app0、app1 | `0x10000`、`0x310000` | 各 3 MB | 两个程序槽，更新时写入另一个，验证通过才切换 |
| ffat | `0x610000` | 约 9.9 MB | flash 记录、警报历史、地点 |

## 固件的发布与验证 {#release}

固件发布在 assets.anoni.net，分成两个通道：

| 通道 | 网址 | 内容 |
|---|---|---|
| 正式 | `https://assets.anoni.net/esp32-tracker/` | 实机测试通过的版本，网页安装与自动更新都从这里读取 |
| 测试 | `https://assets.anoni.net/esp32-tracker-test/` | 每次修改都会发布，供开发测试用的开发板使用 |

随身探测器有繁体中文、简体中文与英文三个版本，分别构建，各有自己的两个通道：简体中文是 `esp32-tracker-zh-cn/` 与 `esp32-tracker-zh-cn-test/`，英文是 `esp32-tracker-en/` 与 `esp32-tracker-en-test/`。各语言版本的固件只从自己的通道更新，翻译的做法见[随身探测器的说明](https://github.com/anoni-net/esp32/tree/main/pocket-detector#多語系)。

每个通道都有 `latest.json`（联网更新时读取）与 `manifest.json`（网页安装时读取），记录构建时间、commit、SHA-256 与文件名。固件文件名带有 SHA-256 的前 12 位，同一个文件名的内容不会改变。开发板下载时一边写入另一个程序槽一边计算 SHA-256，与 `latest.json` 一致才切换。网址写死在固件里，即使知道热点密码，也只能装上社区发布的版本。

安装页分成两层：`/esp32/install/` 选择工具，`/esp32/install/<工具>/` 选择语言并安装。每个工具在 `site.toml` 里用 `[[firmware]]` 列出各语言版本的固件（语言、按钮上的名称、发布通道），新增语言时另外构建、发布到自己的通道，再加一段 `[[firmware]]`，安装页就会多一个按钮。

新版本先用 `tools/publish_firmware.sh` 发布到测试通道，开发测试用的开发板从测试通道更新、实机测试（`tests/hil/run_hil.py --update`）通过之后，才用 `tools/promote_firmware.sh` 把同一个文件原样复制到正式通道。

正式通道当前的版本：

<!-- versions -->

固件里写有构建时间，自己从同一个 commit 构建的文件，SHA-256 不会与发布的相同。要核对发布的版本，可以对照该 commit 的源代码，或用 `esptool image-info` 查看下载的文件。

## 测试 {#tests}

```bash
cd pocket-detector
./tools/run_tests.sh                    # 单元测试、面板测试、对比测试
./tools/run_tests.sh --hil /dev/cu.xxx  # 加上连在电脑上的开发板做实机测试
```

GitHub Actions 在每个 PR 上编译所有工具，运行不需要开发板的测试，并构建本网站、用 320、390、1280 三种宽度检查页面布局。

## 开发用的工具 {#devtools}

<!-- devtools -->

## 参与 {#contribute}

问题与建议欢迎到 [GitHub 的 issue](https://github.com/anoni-net/esp32/issues) 反馈。代码规范与隐私方面的规则写在 repo 的 [AGENTS.md](https://github.com/anoni-net/esp32/blob/main/AGENTS.md) 里：实测记录不进版本控制，路人设备的地址只使用加盐的哈希值。
