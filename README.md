# MT05_5IN1_V2 Air Quality Detector — MH-Z19B 真 CO2 改裝韌體

將市售廉價 `MT05_5IN1_V2` 五合一空氣品質偵測器改裝為真正的 **Winsen MH-Z19B NDIR 紅外線 CO2 偵測器**。

原廠低價版本並未焊接 CO2 感測器，開機前 2 分鐘僅產生假亂數，之後完全由單顆類比 MEMS VOC 感測器推算 CO2，導致頻繁誤報超標。本專案保留高顏值彩色段碼 VA 螢幕、18650 充電與電源自鎖電路，並為板載 **Puya PY32F002BF15P6**（ARM Cortex-M0+ @ 24 MHz）重新撰寫乾淨的裸機 C 韌體與 ST-Link 燒錄工具。

---

## 功能特色

- **真實 NDIR CO2 量測**：透過 `USART1` (9600 bps) 每秒讀取 MH-Z19B 原始數值並驗證 Checksum；開機自動啟用 ABC 24 小時自動基線校正；感測器斷線 5 秒自動顯示 `----` 並關閉警報。
- **居家／書房實用示警（含 `50 ppm` 遲滯防抖）**：避免數值在門檻邊緣反覆跳動造成色條與蜂鳴器亂叫。
- **獨立 CO2 警報開關**：側邊按鈕連按 2 下即可啟用／關閉 CO2 警報，螢幕右上角 **喇叭圖示** 即時同步顯示，不影響按鍵與校準回饋音。
- **開機跑馬燈＋多音高同步旋律**：利用板載無源蜂鳴器（`TIM1_CH4` PWM 調頻），開機時播放與 3 階段 LCD 跑馬動畫同步的五聲音階旋律，並為各操作與警告等級配置不同音高提示音。
- **5 連按 400 ppm 歸零校準**：內建 3 秒可取消倒數，防止誤觸。
- **保留原有周邊功能**：NTC 溫度、HR202 濕度、MEMS TVOC / HCHO、4 段背光調光、電池電量／充電動畫、電池低於 `3.15V` 自動關機保護。
- **完整原廠備份與獨立 LCD 驅動**：內附原廠 24 KB Flash 完整備份，以及零外部依賴、可直接移植至 ESP32 / STM32 / RP2040 的 `mt05_lcd` 螢幕驅動。

---

## 使用說明

### 按鈕操作對照（側邊按鍵 `S1`）

| 操作方式 | 功能 | 螢幕／音效回饋 |
| :--- | :--- | :--- |
| **按 1 下** | 切換溫度單位（`°C` / `°F`） | 螢幕即時切換單位 |
| **連按 2 下** | **切換 CO2 警報開關（啟用／關閉）** | **開啟**：喇叭圖示亮起＋上升雙音<br>**關閉**：喇叭圖示熄滅＋下降雙音，立即停止所有 CO2 警報 |
| **連按 3 下** | 切換 LCD 背光亮度 | 依序循環 `100% → 50% → 20% → 關閉` |
| **連按 5 下** | **MH-Z19B 400 ppm 歸零校準** | 顯示 `C-03 → C-02 → C-01`（倒數期間按一下可取消），執行完成顯示 `CAL / donE` 並播放三音和弦 |
| **長按 1.5 秒** | 關機／進入充電待機 | 播放下降雙音後關機；若插著 USB 則轉為低亮度充電動畫畫面（按任一下重新喚醒） |

> 註：關閉 CO2 警報開關後，螢幕下方四色警示條仍會正常依濃度變色，僅靜音橘區與紅區的自動警報聲。

---

### CO2 顏色示警與蜂鳴規則（含 `50 ppm` 遲滯區間）

| 色條顏色 | 升格門檻 | 降格門檻（遲滯） | 意義 | 蜂鳴器行為（需開啟警報開關） |
| :--- | :--- | :--- | :--- | :--- |
| **綠** | `< 800 ppm` | `< 750 ppm` | 空氣清新、通風良好 | 靜音 |
| **黃** | `800 ~ 1199 ppm` | `< 1150 ppm` | 正常室內範圍，可留意通風 | 靜音 |
| **橘** | `1200 ~ 1799 ppm` | `< 1750 ppm` | 通風偏弱、開始容易嗜睡 | 不持續吵；**由綠／黃升入橘區時僅溫和雙音提示一次**（`E7 → G7`） |
| **紅** | `≥ 1800 ppm` | — | 明顯悶氣、應立即開窗通風 | **每 3 秒慢速高音提醒一聲**（`A7 / 3520 Hz`，`50 ms` 響 / `2950 ms` 停） |

---

### MH-Z19B 手動歸零校準步驟（400 ppm）

若長時間在室內密閉環境使用導致基線飄移，或初次安裝新感測器想立即對齊基準：

1. 將偵測器移至**戶外空曠通風處**（或完全打開的窗邊，避免對著人吹氣）。
2. 通電靜置 **至少 20 分鐘**，待 MH-Z19B 紅外線腔體溫度與讀數完全穩定。
3. **連按側邊按鈕 5 下**：
   - 螢幕開始倒數 `C-03 → C-02 → C-01` 並顯示 `CAL`。
   - 若誤觸，於倒數期間**按一下按鈕**即可立即取消。
4. 倒數結束後自動送出 MH-Z19B 歸零命令（`0x87`），螢幕顯示 `CAL / donE` 並響起完成音，隨即讀數將歸零校正至 `~400 ppm`。

> 註：本韌體預設開啟 MH-Z19B 內建 **ABC（24 小時自動基線校正）**，平時只要每 24 小時有開窗通風讓環境降回接近室外濃度，感測器會自動微調基準，無須頻繁手動歸零。

---

## 硬體改裝接線（`J3` 焊盤 ↔ MH-Z19B）

主板上預留的 `J3` 焊盤已實測具備穩定 `5V` 供電，且絲印為**感測器視角標示**（已透過萬用表與實機通訊確認），請依下列對應直接焊接 4 條線：

| 主板 `J3` 絲印 | MCU (`U5`) 腳位 | 對應 MH-Z19B 腳位 | 說明 |
| :--- | :--- | :--- | :--- |
| `5V` | 來自 `U6` 升壓 | `Vin` | 5V 電源正極 |
| `GND` | `VSS` | `GND` | 共地 |
| `CO2-TX` | Pin 10 (`PB5` / `USART1_RX` AF1) | `Tx` | **TX 對 TX**（感測器發送 → MCU 接收） |
| `CO2-RX` | Pin 11 (`PB4` / `USART1_TX` AF1) | `Rx` | **RX 對 RX**（MCU 發送 → 感測器接收） |

- MH-Z19B 其餘腳位（`HD`、`PWM`、`Vo`）**皆留空不接**。
- 詳細電路逆向分析、完整 TSSOP20 接腳定義與 1621 螢幕段碼映射表請參閱 [HARDWARE_NOTES.md](HARDWARE_NOTES.md)。

---

## 專案目錄結構

```text
air_tvoc_detector/
├── README.md                  # 本說明文件
├── HARDWARE_NOTES.md          # 硬體逆向解析、接腳表與 LCD 段碼說明
├── firmware/                  # PY32F002B 獨立裸機 C 韌體專案
│   ├── config.h               # 所有可調參數（CO2 門檻、遲滯、音效開關、溫度補償等）
│   ├── main.c                 # 主迴圈、按鍵多擊狀態機、遲滯示警、歸零校準流程
│   ├── mhz19b.c / .h          # MH-Z19B UART 中斷驅動（讀取、ABC、歸零校準）
│   ├── buzzer.c / .h          # TIM1 PWM 多音高蜂鳴器引擎與非阻塞旋律播放器
│   ├── sensors.c / .h         # NTC / HR202 (1 kHz AC 激勵) / VBAT / MEMS VOC 驅動
│   ├── sensor_tables.h        # 自原廠 Flash 抽出的 NTC 與 HR202 查找表
│   ├── lcd_anim.c / .h        # 開機 3 階段 LCD 跑馬燈動畫
│   ├── py32f002b_reg.h        # PY32F002B 暫存器定義
│   ├── py32f002b.ld           # 連結腳本（24 KB Flash / 3 KB SRAM）
│   ├── startup.c              # Cortex-M0+ 啟動與中斷向量表
│   └── build.ps1              # Windows PowerShell 編譯腳本
├── lcd_driver/                # 零依賴可攜式 MT05 VA LCD 驅動（127/128 bit 完整映射）
│   ├── mt05_lcd.h
│   └── mt05_lcd.c
├── tools/                     # PY32F002B 專用 ST-Link V2 + OpenOCD 燒錄工具
│   ├── py32_flash.py          # 分頁擦寫與 SHA-256 位元回讀驗證腳本
│   └── flash_stub.c           # 載入 SRAM 執行的 PY32F002B Flash 編程 Stub
├── firmware_backup/           # 原廠韌體與系統資訊雙重驗證備份（24 KB Flash / 3 KB SRAM / SysInfo）
└── pics/                      # 主板拆解與元件照片
```

---

## 自訂參數、編譯與燒錄

### 環境需求（Windows）
- **Arm GNU Toolchain**：`arm-none-eabi-gcc`（預設路徑配置於 `firmware/build.ps1` 與 `tools/py32_flash.py`）
- **OpenOCD（支援 ST-Link DAPDirect SWD）** 與 **Python 3**
- **ST-Link V2** 燒錄器（接至主板 `SWD`、`SWC`、`GND`、`3V3`）

### 1. 修改自訂設定
編輯 `firmware/config.h` 即可調整常用設定，例如：
- `CO2_THRESH_YELLOW` / `CO2_THRESH_ORANGE` / `CO2_THRESH_RED` / `CO2_HYSTERESIS_PPM`
- `BOOT_MARQUEE_ENABLED`、`BOOT_SOUND_ENABLED`
- `DEFAULT_ALARM_ENABLED`、`DEFAULT_DEG_F`、`TEMP_OFFSET_C`
- `MHZ19_ENABLE_ABC_ON_BOOT`、`MHZ19_ZERO_CAL_COUNTDOWN`

### 2. 編譯韌體
```powershell
powershell -ExecutionPolicy Bypass -File firmware/build.ps1
```
編譯完成後會在 `firmware/build/` 產生 `mt05_mhz19b.bin`、`mt05_mhz19b.hex` 與 `mt05_mhz19b.elf`。

### 3. 燒錄至主板
先確認偵測器處於**開機狀態**且 ST-Link SWD 排針接觸良好：
```powershell
python tools/py32_flash.py firmware/build/mt05_mhz19b.bin
```
燒錄腳本會自動關閉中斷與餵看門狗、透過 SRAM Stub 分頁擦寫，並在燒錄後執行 **100% SHA-256 讀回驗證** 再自動重啟執行。

### 4. 還原原廠韌體
```powershell
python tools/py32_flash.py firmware_backup/py32f002b_flash_24k.bin
```

> **安全提醒**：請勿修改 Option Bytes（`0x1FFF0080`），也勿將 `PA2` (`SWCLK`) / `PB6` (`SWDIO`) 改作一般 GPIO，以確保隨時可透過 ST-Link 重新燒錄或還原。
