# MT05_5IN1_V2 Air Quality Detector — 硬體與韌體逆向解析筆記

## 1. 韌體備份檔案清單

所有原始資料皆透過 ST-Link V2 + OpenOCD 完整讀出，並完成兩次讀取 SHA-256 位元比對驗證：

| 檔案 | 記憶體位址 | 大小 | 說明 |
| :--- | :--- | :--- | :--- |
| `firmware_backup/py32f002b_flash_24k.bin` | `0x08000000` | 24 KB (`0x6000`) | 完整 Flash 映像（SHA-256: `B18C25AED9D6C1CA58460BB46FD94401F6B3615C1117A3B84F293A96A4EAE041`） |
| `firmware_backup/py32f002b_flash_24k.hex` | `0x08000000` | Intel HEX | 同上之 HEX 格式 |
| `firmware_backup/py32f002b_sram_3k.bin` | `0x20000000` | 3 KB (`0x0C00`) | 執行中 SRAM 快照（用於驗證螢幕段碼對照表） |
| `firmware_backup/py32f002b_sysinfo.bin` | `0x1FFF0000` | 768 B (`0x0300`) | 工廠校正資料、UID、晶片型號字串、Option Bytes (`0x1FFF0080`) |

- **實際程式區**：`0x08000000 .. 0x08004B8F`（19,344 bytes）
- **NVM 儲存頁**：`0x08005C00 .. 0x08005C7F`（128 bytes，儲存設定與校正資料）
- **讀保護狀態**：Option Byte `OPTR = 0x0000D0AA`（**RDP Level 0，完全未加密鎖定**）

---

## 2. 主板硬體架構 (`MT05_5IN1_V2`)

| 元件編號 | 型號 / 種類 | 功能說明 |
| :--- | :--- | :--- |
| **U5** | **Puya PY32F002BF15P6** (TSSOP20) | ARM Cortex-M0+ @ 24 MHz HSI，24 KB Flash / 3 KB SRAM，`DBGMCU_IDCODE = 0x20220064`，`0x1FFF0200` 標示 `PY32F002F15P6000` |
| **U7** | **1621 系列** (HT1621 / TM1621 / VK1621, SSOP48) | 32×4 段碼式 VA LCD 驅動 IC（彩色背膜 + 白光 LED 背光） |
| **SENSOR2** | 雙孔金屬殼 MEMS 類比 VOC 感測器 | 搭配 `R10` (10 kΩ) + `C5` 接至 `PC0` (`ADC_IN5`)，旁邊穩壓器提供加熱電壓 |
| **溫度 / 濕度** | NTC 熱敏電阻 (`R37`) + HR202 濕敏電阻 (`R36`) | NTC 接 `PA3` (`ADC_IN1`)；HR202 由 `PA1` / `PB3` 輸出 1 kHz 交流方波激勵，中點接 `PA4` (`ADC_IN2`) |
| **J3** | 預留焊盤 (`5V`, `GND`, `CO2-RX`, `CO2-TX`) | 原本設計給 NDIR CO2 模組（如 MH-Z19 / CM1106 / Senseair S8）的 UART 介面，低價版未焊 |
| **U6** | SOT23-5 穩壓 / 升壓 IC (`C8`, `C9`) | 供電至 `J3` 的 `5V` 焊盤 |
| **U2** | 4056 系列鋰電充電 IC | 透過 USB-C 對 18650 (3.7V 1200mAh) 充電 |
| **U3** | SOT-23 3.3V LDO (`C3`, `C6`) | 供給主控 U5 與螢幕驅動 U7 |
| **Q1** | SOT-23 電晶體 (`R3`, `R9`) | LCD 白光背光開關（`BL-`），由 `PB2` 進行 200 Hz PWM 調光 |
| **Q4** | SOT-23 電晶體 (`R25`) | 無源蜂鳴器驅動（`BE-`），由 `PA7` (`TIM1_CH4`) 輸出 3 kHz PWM |
| **S1** | 側邊輕觸按鍵 | 接 `PB7`（內部上拉，按下為 LOW） |

### 原廠為何頻繁誤報 CO2？
從反組譯程式碼 (`0x080041E4`、`0x08004084`) 確認：
1. **未啟用任何 UART (`USART1`)**，板子上的 `J3` CO2 介面完全沒用到。
2. **開機前 120 秒直接產生假亂數**：`CO2 = (rand() % 10) + 410`、`HCHO = (rand() % 10) + 1`、`TVOC = (rand() % 3) + 1`。
3. **120 秒後全部由單一類比 MEMS VOC 感測器 (`SENSOR2`) 推算**，對酒精、油煙、清潔劑或溫濕度飄移極度敏感，因此經常誤報 CO2 超標（門檻：`≥700` 黃、`≥1000` 橘並觸發警報、`≥1600` 紅）。

---

## 3. PY32F002BF15P6 (TSSOP20) 完整接腳定義

| TSSOP20 Pin | 腳位名稱 | 原廠模式 | 功能說明 |
| :---: | :--- | :--- | :--- |
| 1 | `PA5` | Output PP | **主電源自鎖 (`PWR_EN`)**：開機長按後拉 HIGH 鎖住供電，關機時拉 LOW 斷電 |
| 2 | `PA6` | Analog (`ADC_IN3`) | 電池電壓分壓偵測 (`VBAT/2`，搭配內部 `ADC_IN9` 1.2V VREFINT 換算，低於 3.15V 關機) |
| 3 | `PA7` | AF2 (`TIM1_CH4`) | **蜂鳴器 PWM**（3 kHz，50% duty，驅動 `Q4`） |
| 4 | `PC0` | Analog (`ADC_IN5`) | **MEMS TVOC 感測器 (`SENSOR2`)** 類比輸出 |
| 5 | `PC1` | Input | **USB 5V / 充電插拔偵測**（HIGH = 插入 USB） |
| 6 | `PB7` | Input (Pull-Up) | **側邊按鍵 (`S1`)**（按下 = LOW） |
| 7 | `VSS` | Power | GND |
| 8 | `PB6` | AF0 (`SWDIO`) | **SWD 燒錄腳 (`SWD`)** |
| 9 | `VDD` | Power | 3.3V |
| 10 | `PB5` | **未使用 (Analog)** | **`J3` `CO2-TX`**（實測導通！支援 `USART1_RX` AF1 → 接 Sensor 的 `TX`） |
| 11 | `PB4` | **未使用 (Analog)** | **`J3` `CO2-RX`**（實測導通！支援 `USART1_TX` AF1 → 接 Sensor 的 `RX`） |
| 12 | `PB3` | Output PP | HR202 濕度感測器 1 kHz 交流激勵端 B（支援 `I2C_SCL`） |
| 13 | `PB2` | Output PP (Soft PWM) | **LCD 背光 (`Q1` -> `BL-`)**，200 Hz 軟體 PWM（100% / 50% / 0%） |
| 14 | `PB1` | Output PP | **1621 LCD `CS`**（低電位致能） |
| 15 | `PB0` | Output PP | **1621 LCD `WR`**（上升緣鎖存資料） |
| 16 | `PA0` | Output PP | **1621 LCD `DATA`**（MSB-first） |
| 17 | `PA1` | Output PP | HR202 濕度感測器 1 kHz 交流激勵端 A |
| 18 | `PA2` | AF0 (`SWCLK`) | **SWD 燒錄腳 (`SWC`)** |
| 19 | `PA3` | Analog (`ADC_IN1`) | **NTC 溫度感測器**（搭配 `R37` 分壓） |
| 20 | `PA4` | Analog (`ADC_IN2`) | **HR202 濕度感測器** ADC 取樣點 |

### 原廠按鍵功能（供參考）
- **單擊**：切換 `°C` / `°F`
- **連按 2 下**：開關警報蜂鳴器（喇叭圖示）
- **連按 3 下**：啟動 60 秒零點校正倒數
- **連按 4 下**：關閉螢幕與背光（任一鍵喚醒）
- **連按 7 下**：進入溫度偏移微調模式（`-20 .. +20`）
- **長按**：關機（插電時轉為充電畫面）

---

## 4. 螢幕驅動程式 (`lcd_driver/mt05_lcd.h` / `.c`)

已將原廠螢幕驅動與 138 組 Segment 對照表（覆蓋 HT1621 全部 128 bit 中的 127 bit，僅 `B02.b4` 未使用）抽出並改寫為**零外部依賴的標準 C 驅動**，與實機執行中抓取的 SRAM 畫面緩衝區 (`AF 76 4F 17 D8 3D E6 FB 7F FD 6B FD FD BF DF DD`) **100% 位元完全一致**。

### 使用重點
- **介面協定**：3 線串列 MSB-first（`CS`、`WR`、`DATA`），上升緣寫入。
- **初始化命令**：`SYS_EN (0x01)` → `LCD_OFF (0x02)` → `TIMER_DIS (0x04)` → `WDT_DIS (0x05)` → `BIAS 1/3 4-COM (0x29)` → 寫入 16 bytes (32×4 bit) → `LCD_ON (0x03)`。
- **玻璃物理限制**（原廠為了節省段碼腳位的硬體設計）：
  - **TVOC 整數位 (`Digit 4`)**：只有 2 個實體段碼（`B13.b7` 與 `B14.b7`），只能顯示 `'0'`、`'1'` 或空白（即範圍 `0.000 ~ 1.999`）。
  - **溫度百位 (`Digit 12`)**：只有 1 個實體段碼（`B05.b7`），只能顯示 `'1'` 或空白（給華氏 `>99°F` 使用）。
  - **CO2 (4位)、HCHO (4位)、溫度十/個位、濕度十/個位**：皆為完整 7 段顯示。

---

## 5. 後續改造方向建議

### 方案 A：沿用板載 PY32F002B，直接換裝真感測器（最省工、保留充電與電源管理）
1. **真 CO2 感測器（UART）**：將 MH-Z19C / Senseair S8 / CM1106 直接依絲印對接至 `J3`（已實測確認 `J3` `5V`/`GND` 有電，且 `CO2-TX` → `PB5 / USART1_RX` 接 Sensor `TX`、`CO2-RX` → `PB4 / USART1_TX` 接 Sensor `RX`）。
2. **高精度 I2C 感測器**（如 **SCD40/SCD41** 真光聲 NDIR CO2+溫濕度、**SHT40/SHT30**、**SGP41** VOC）：
   - 若拆掉 HR202 濕敏電阻，原本的 `PB3` (`I2C_SCL`) 與空閒的 `PB4` (`I2C_SDA`) **正好是一組原生硬體 I2C1**！
   - 若不想拆 HR202，也可用 `PB4` + `PB5` 跑軟體 I2C，完全不衝突。
3. **開發與燒錄工具**：可使用 `IOsetting/py32f0-template`（GCC + OpenOCD / PyOCD）或 Keil MDK + Puya DFP，直接套用本專案的 `lcd_driver/mt05_lcd.c`。

### 方案 B：換裝 ESP32 / STM32 / RP2040（若需要 Wi-Fi / Home Assistant / MQTT）
- 只需要拆掉（或保持重設/移除）`U5`，把 **4 條線**接到新主控即可完整控制這塊漂亮螢幕：
  1. `DATA`（原 `U5` Pin 16 / `PA0`）
  2. `WR`（原 `U5` Pin 15 / `PB0`）
  3. `CS`（原 `U5` Pin 14 / `PB1`）
  4. `Backlight`（原 `U5` Pin 13 / `PB2`，接 `Q1` 基極）
- 再加上 `GND` 與 `3.3V`（U7 使用 3.3V 邏輯相容），直接引用 `mt05_lcd.h/.c` 即可點亮。
