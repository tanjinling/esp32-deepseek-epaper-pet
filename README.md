# 用 ESP32-S3 和小米之家淘汰墨水屏价签做 DeepSeek 电子宠物

用手机网页和像素猫聊天、喂食或摸头。ESP32-S3-CAM 生成黑白红画面，再通过蓝牙把同一帧更新到 2.13 英寸墨水屏价签。

![手机网页与横放墨水屏的显示示意](docs/images/pet-preview.png)

*图 1　按工程界面绘制的示意图。对话与状态数值均为演示数据。*

## 1. 准备硬件

| 硬件 | 本工程使用的规格 |
| --- | --- |
| 墨水屏价签 | 小米价签，PCB 板号 `HS_EL5102`，主控 `TLSR8359`，2.13 英寸黑白红屏 |
| 开发板 | GOOUUU ESP32-S3-CAM，16 MB Flash、8 MB Octal PSRAM、OV2640 摄像头 |
| USB-TTL 串口模块 | 3.3 V 供电及 3.3 V TX 逻辑，用于价签首次刷机 |
| 数据线和接线 | ESP32 使用 USB-C 数据线，价签刷机另需三根短线 |

先核对 PCB 板号和测试点。相似外壳可能搭配不同屏幕或主控，其他 ESP32-S3-CAM 板型也可能采用不同的摄像头引脚。本款 ESP32-S3-CAM 使用标有 **OTG** 的 USB-C 口烧录和查看串口日志。

## 2. 给价签刷入 BLE 传图固件

价签需要支持 BLE 传图的 `ATC_BLE_OEPL` 固件。若原来的时钟固件只有 128 KiB OTA 空间，交接测试所用的 160,900 字节版本放不下，可走以下 SWS 线刷流程。

### 接线与写入

1. 拆下价签电池并断开 USB-TTL。确认模块的 **TX 逻辑也是 3.3 V**，按图连接。先在刷写器页面查看 **Flashing Pinout**，对照 PCB 确认测试点，再插入 USB-TTL。
2. 从作者页面获取 [ATC_BLE_OEPL.bin](https://atc1441.github.io/ATC_BLE_OEPL.bin)。该链接会随上游更新，文件大小可能变化。
3. 在桌面 Chrome 或 Edge 打开 [TLSR8359 SWS 刷写工具](https://atc1441.github.io/ATC_TLSR_Paper_UART_Flasher.html)，手动选择 **460800**，点击 **Open** 并选择 USB-TTL 对应串口。
4. 在 **Select Firmware** 选择下载的 `.bin`，点击 **Write to Flash**。若首次写入提示闪存受保护，按 [上游刷写说明](https://github.com/atc1441/ATC_TLSR_Paper#flashing) 解锁后重试。若日志停在激活阶段，按网页提示触发复位或短暂断开价签 3.3 V 后恢复供电，再观察写入日志。
5. 等待写入完成与复位。拔下 USB-TTL，拆除三根刷写线，再恢复价签正常供电。

![USB-TTL 与价签的 3.3 V、TX/SWS 和 GND 信号连线](docs/images/sws-wiring.png)

*图 2　信号连接图。线条按功能排列，焊盘位置以所持 PCB 和上游引脚图为准。*

### 核对屏参并做一次独立传图测试

1. 打开 [ATC BLE OEPL 传图工具](https://atc1441.github.io/ATC_BLE_OEPL_Image_Upload.html)，用 `ATC_` 前缀过滤并点击 **Connect**。若要配置多块价签，先记下当前这一块的广播名称，供后面本地配置使用。
2. 打开 **Advanced View → HW Config**，核对下表。如果价签仍未正确绘图，先确认硬件型号，再按下表选型和测试。网页按钮与菜单可能随上游版本调整。

| 参数 | 本项目价签的设置 |
| --- | --- |
| Special Screen Type | `16: 213 HS BWR SSD` |
| OEPL Type / Controller | `0055` / `SSD` |
| Width / Height | `128` / `256` |
| Colors (Exc. White) | `2` |
| 方向 | 勾选 **Invert W/H Display** 和 **Invert Black**，GUI Rotation 为 `0` |
| EPD Pinout | RESET `PD4`，DC `PD7`，BUSY `PA1`，CS `PB4`，CLK `PB5`，MOSI `PB6`，ENABLE `PC5`，ENABLE1 `PB7` |

3. 若顶部出现残影或边缘错位，可试 `Width Offset = 6`。先用 **Test Config** 检查上下边缘和裁切，显示正确后再点 **Save Config & Reboot**。这是原硬件使用的偏移值。
4. 回到传图界面，上传一张含黑、白、红色块的测试图。确认三色正常后，点 **Disconnect** 并关闭网页，释放 BLE 连接给 ESP32。

![价签线刷、屏参核对、三色传图和释放 BLE 的流程](docs/images/tag-workflow.png)

*图 3　价签独立验收流程。完成后再调试 ESP32，便于定位故障。*

## 3. 配置并烧录 ESP32-S3-CAM

### 3.1 下载源码并在 VS Code 打开工程

1. 在 GitHub 仓库首页选择 **Code → Download ZIP**。如果手里已有 `Esp32DeepSeekPet.zip`，直接用它。在 Windows 资源管理器里右键 ZIP，选择**全部解压缩**。 [GitHub 下载源码说明](https://docs.github.com/en/repositories/working-with-files/using-files/downloading-source-code-archives)
2. 安装 VS Code，在左侧**扩展**搜索 `platformio.platformio-ide`，安装 **PlatformIO IDE**，等扩展完成初始化。Windows 可在终端运行 `git --version` 检查 Git 是否可用。 [PlatformIO 安装说明](https://docs.platformio.org/en/latest/integration/ide/vscode.html)
3. 在 VS Code 选 **文件 → 打开文件夹**，打开直接包含 `platformio.ini` 的那一层。解压后可能有两层目录，可以继续往里找。这个工程已经配置好，打开整个文件夹即可导入；只打开 `Esp32DeepSeekPet.ino` 会缺少其余源码和构建配置。
4. 在左侧文件列表确认下列文件同级。再点 **PlatformIO** 图标，展开 **Project Tasks**，确认能看到 `esp32-s3-cam` 环境。

```text
工程根目录/
├── platformio.ini
├── Esp32DeepSeekPet.ino
├── secrets.example.h
├── ble_epd.cpp
├── deepseek_client.cpp
├── web_ui.h
└── 其余 .cpp 和 .h 文件
```

### 3.2 创建 `secrets.h` 并填写自己的配置

首次跑通教程时，需要编辑的文件只有本地的 `secrets.h`。在资源管理器复制 [secrets.example.h](secrets.example.h) 并将副本重命名为 `secrets.h`，两个文件放在 `platformio.ini` 同一层。也可以在 VS Code 的 PowerShell 终端中运行下面的命令。已有 `secrets.h` 时，命令会保留原文件。

```powershell
if (-not (Test-Path -LiteralPath '.\secrets.h')) {
    Copy-Item -LiteralPath '.\secrets.example.h' -Destination '.\secrets.h'
}
```

打开新建的 `secrets.h`。把示例中的 Wi-Fi 名、密码和 Key 换成自己的值，保留英文双引号和每行末尾的分号。字符串中有双引号时写成 `\"`，反斜杠写成 `\\`。已配置好的文件结构如下，所有值都是示例。

```cpp
#pragma once

constexpr char WIFI_SSID[] = "YOUR_2_4G_WIFI";
constexpr char WIFI_PASSWORD[] = "YOUR_WIFI_PASSWORD";
constexpr char DEEPSEEK_API_KEY[] = "YOUR_DEEPSEEK_API_KEY";
constexpr char DEEPSEEK_MODEL[] = "deepseek-flash";
constexpr char PET_NAME[] = "墨墨";
constexpr char TAG_NAME[] = "";
```

需要聊天功能时，在 DeepSeek 开放平台的 **API keys** 页面创建 Key，将它填入本地 `secrets.h`。API 调用会计费，模型与费率以官方文档为准。 [创建 API Key](https://platform.deepseek.com/api_keys) · [模型与定价](https://api-docs.deepseek.com/quick_start/pricing/)

| 配置 | 填写方式 |
| --- | --- |
| `WIFI_SSID` | 必填，填写 ESP32 能连接的 2.4 GHz Wi-Fi 名称，字母大小写和空格要对应 |
| `WIFI_PASSWORD` | 填该网络的密码。无密码网络可用空字符串 |
| `DEEPSEEK_API_KEY` | 聊天需要自己的 Key。只验证手机网页和价签同步时，可暂填空字符串 `""` |
| `DEEPSEEK_MODEL` | 首次使用保留 `deepseek-flash`。请求关闭思考模式以生成短回复 |
| `TAG_NAME` | 附近只有一块价签时留空，程序会选首个广播名以 `ATC_` 开头的设备。有多块时，填第 2 节连接列表中看到的目标完整广播名，包括前缀 |
| `PET_NAME` | 可选，修改墨水屏标题和 DeepSeek 对话中的宠物名。网页固定文字和开机欢迎语的修改位置见下表 |

### 3.3 按需修改其他文件

使用第 1 节所列硬件时，保存 `secrets.h` 就可以编译。同款板的构建环境、USB CDC、PSRAM 和摄像头引脚已经配好。手机打开的 HTTP 地址由局域网分配，烧录后从串口日志读取。

| 你想改什么 | 改哪里 |
| --- | --- |
| 网页里显示的宠物名 | 在 [web_ui.h](web_ui.h) 搜索 `墨墨`，更新预览标题、输入框提示和等待提示 |
| 刚开机时的第一句欢迎语 | 修改 [pet_state.h](pet_state.h) 中 `PetState` 的 `lastReply` 初始值 |
| 宠物说话的语气和用词 | 修改 [deepseek_client.cpp](deepseek_client.cpp) 的 `systemPrompt`。保留情绪标签格式，屏幕会据此切换表情 |
| 换用另一款 ESP32-S3-CAM | 对照新板原理图检查 [camera_dither.cpp](camera_dither.cpp) 的 `CAM_PIN_*`，再核对 [platformio.ini](platformio.ini) 的板型、Flash 和 PSRAM 设置 |

### 3.4 编译、烧录并查看串口日志

1. 保存 `secrets.h`。打开 **PlatformIO → Project Tasks → esp32-s3-cam → General → Build**。首次构建需要联网下载工具链和库。等终端出现 `[SUCCESS]` 后继续。
2. 用 USB-C 数据线把开发板的 **OTG** 口接到电脑。若串口监视器已打开，先关闭它。在同一组任务里点击 **Upload**，等待烧录成功。
3. 点击 **Monitor**。如果没看到启动日志，点按开发板的 **RST**。确认串口速率是 **115200**，找到 `Wi-Fi connected!` 后的 HTTP 地址。

也可以点击 VS Code 底部的 **PlatformIO Core CLI** 图标，在工程根目录中依次运行以下命令。每条成功后再运行下一条。

```sh
pio run -e esp32-s3-cam
pio run -e esp32-s3-cam -t upload
pio device monitor -b 115200
```

如果上传时找不到设备，先确认用了 OTG 口和可传数据的线，再关闭串口监视器。按住 **BOOT**、点按 **RST**、松开 **BOOT**，重新上传。电脑接了多个串口设备时，可先运行 `pio device list`，对比开发板插拔前后的列表来识别端口。

Wi-Fi、API Key 或其他源码配置属于编译时设置。修改后重新运行 **Upload**，等板子重启，再从串口读取当前地址。

## 4. 从手机验收

1. 手机接入同一局域网，在浏览器打开串口日志中的 HTTP 地址。先确认可见黑白红预览和心情、饥饿度、精力三项状态。
2. 点击 **同步墨水屏**，等页面报告同步结果，并比对实体墨水屏和网页预览。聊天、喂食、摸头和拍照引起画面重绘时，程序也会安排一次推送。
3. 发送一句简短消息，确认屏幕显示回复。再点 **喂食** 或 **摸头**，确认对应状态变化。
4. 点击 **拍照配文**，检查画面是否换成三色照片。照片在 ESP32 本地裁剪和抖动，DeepSeek 收到的是拍照事件描述，并据此生成一句旁白。

> [!IMPORTANT]
> 这是局域网原型。网页使用 HTTP 且没有登录认证，DeepSeek 客户端使用 HTTPS 但跳过服务器证书验证。请在可信、隔离的测试网络中使用，避免公网端口转发和发送敏感内容。发布源码时只提交模板，`secrets.h` 和含本机配置的编译产物留在本地。

## 5. 常见问题

| 现象 | 排查顺序 |
| --- | --- |
| 价签刷写停在激活或写入失败 | 核对 TX → SWS、共地、3.3 V 逻辑和所选串口。检查电源和接线接触，再按网页提示复位 |
| 价签显示 `No AP` | 先用 BLE 传图工具执行三色图测试。本项目的手机网页由 ESP32 提供，价签接收 BLE 图像 |
| VS Code 找不到 `esp32-s3-cam` | 检查 PlatformIO IDE 是否初始化完成，确认打开的目录中直接可见 `platformio.ini` |
| 编译提示 `secrets.h: No such file or directory` | 复制模板并确认副本和 `platformio.ini` 同级。Windows 可开启文件扩展名显示，排查 `secrets.h.txt` |
| 页面提示未扫到价签或同步到错误的屏 | 关闭上游网页的 BLE 连接，给价签供电并移近 ESP32。若有多块，填入准确的 `TAG_NAME` 后重新烧录 |
| 上传成功但串口没日志 | 检查是否使用 OTG 数据口、监视器是否为 115200、项目是否保留 USB CDC 构建选项，然后点按 RST |
| 串口一直显示 `Waiting for Wi-Fi...` | 核对 `secrets.h` 中的 SSID 和密码，确认路由器提供 2.4 GHz 网络。改完配置后重新上传 |
| 手机打不开网页 | 确认读取了最新串口地址，手机和开发板可在局域网互访。检查访客网络隔离和浏览器是否强制使用 HTTPS |
| 网页正常但聊天失败 | 核对本地 Key、模型名和 API 账户额度。查看串口中的 HTTP 状态码，再查 [DeepSeek 错误码](https://api-docs.deepseek.com/quick_start/error_codes/) |
| 聊天成功但实体屏不刷新 | 先用 **同步墨水屏** 重试，再关闭其他 BLE 客户端。若独立上传也失败，回到第 2 节核对屏型、黑红色层与方向 |

## 工程结构

- [Esp32DeepSeekPet.ino](Esp32DeepSeekPet.ino) 提供局域网 HTTP 接口和同步调度。横屏预览用两个 1-bit 色层，共 8192 字节，画布接口使用静态缓冲区。
- [epd_canvas.cpp](epd_canvas.cpp) 绘制中文、像素猫和两层画面，[ble_epd.cpp](ble_epd.cpp) 把 `256×128` 横屏画布旋转为 `128×256`，经 BLE 特征 `0x1337` 写入价签。
- [camera_dither.cpp](camera_dither.cpp) 将 OV2640 画面裁成 `80×80` 后做黑白红抖动，[deepseek_client.cpp](deepseek_client.cpp) 处理文本 API 请求，[web_ui.h](web_ui.h) 内嵌手机网页。
