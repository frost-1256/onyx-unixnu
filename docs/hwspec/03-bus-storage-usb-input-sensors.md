# Volume 3: UART・APDMA・I2C・MSDC (eMMC/SD)・USB (MTU3/T-PHY)・Keypad・Thermal・センサ レジスタ仕様

本書はバスコントローラ・ストレージ・USB・入力・温度・各種 I2C センサのドライバをスクラッチで記述するための全レジスタ定義、計算式、DMA デスクリプタ形式、初期化シーケンスを記載する。

---

## 3.1 UART0（`0x11002000`, SPI 35 Level Low）および UART APDMA（`0x11000280`）

### 3.1.1 8250 互換拡張レジスタ（`8250_mtk.c`, 32-bit アライン = 16550 reg × 4）

クロック入力は `clk26m` (**26,000,000 Hz**)。標準 8250 の `THR/RBR (+0x00)`, `IER (+0x04)`, `IIR/FCR (+0x08)`, `LCR (+0x0C)`, `MCR (+0x10)`, `LSR (+0x14)`, `MSR (+0x18)` に加え、以下の MediaTek 独自拡張レジスタ（オフセット = `idx * 4`）を持つ:

| オフセット | `idx` | 名称 | 機能 |
| :---: | :---: | --- | --- |
| `+0x24` | `0x09` | `MTK_UART_HIGHS` | 高速モード選択（`0`=標準 `/16`, **`3`=高速 `/sample_count`**） |
| `+0x28` | `0x0A` | `MTK_UART_SAMPLE_COUNT` | 1 ビットあたりのサンプル数 - 1 |
| `+0x2C` | `0x0B` | `MTK_UART_SAMPLE_POINT` | RX サンプリング位置（通常 `(sample_count + 1) / 2 - 1`） |
| `+0x34` | `0x0D` | `MTK_UART_RATE_FIX` | クロック分周補正（`0` 固定） |
| `+0x4C` | `0x13` | `MTK_UART_DMA_EN` | `0x2` = TX DMA EN, `0x5` = RX DMA EN |
| `+0x54` / `+0x58` | `0x15` / `0x16` | `FRACDIV_L` / `M` | 小数分周補正テーブル値 |

- **高速ボーレート（≥ 115200 bps、例: コンソール **921,600 bps**）の設定式**:
  1. `HIGHS (+0x24) = 3`
  2. `quot = ceil(26000000 / (256 * baud))`（921600 bps なら `quot = 1`）
  3. `sample_count = (26000000 / (quot * baud)) - 1`（921600 bps なら `28 - 1 = 27 = 0x1B`）
  4. `sample_point = (sample_count + 1) / 2 - 1`（`13 = 0x0D`）
  5. `LCR |= 0x80 (DLAB)` → `DLL = quot & 0xFF`, `DLM = quot >> 8` → `LCR = 0x03 (8N1)`
  6. **ポーリング TX 最小実装**: `while (!(readl(0x11002014) & 0x20)); writel(ch, 0x11002000);`（LK/U-Boot が既に 921600 bps 8N1 で初期化済のため、ベアメタル起動直後は即座に出力可能！）

### 3.1.2 UART APDMA VFF レジスタ（`0x11000280`, 各チャネル `0x80` バイト）

| オフセット | 名称 | 用途 |
| :---: | --- | --- |
| `+0x00` / `+0x04` | `VFF_INT_FLAG` / `INT_EN` | 割り込みステータス / 有効化 |
| `+0x08` / `+0x0C` / `+0x10` / `+0x14` | `VFF_EN` / `RST` / `STOP` / `FLUSH` | チャネル制御 (`BIT(0)`) |
| `+0x1C` / `+0x54` | `VFF_ADDR` / `VFF_ADDR2` | リングバッファ物理ベース（下位32bit / 上位bit） |
| `+0x24` / `+0x28` | `VFF_LEN` / `VFF_THRE` | リング長 / 割り込み閾値 |
| `+0x2C` / `+0x30` | `VFF_WPT` / `VFF_RPT` | ライト／リードポインタ（bit 16 = Wrap bit `0x10000`） |
| `+0x3C` / `+0x40` | `VFF_VALID_SIZE` / `VFF_LEFT_SIZE` | 格納済データ量 / 空き容量 |

---

## 3.2 I2C コントローラ（`i2c-mt65xx`, `mt8168_compat` = `regs_v1`）

物理ベース: I2C0 `0x11007000` (DMA `0x11000080`), I2C1 `0x11008000` (`0x11000100`), I2C2 `0x11009000` (`0x11000180`), I2C3 `0x1100F000` (`0x11000200`)。ソースクロック `i2c_sel = 124.8 MHz`。

### 3.2.1 I2C 本体レジスタマップ（`mt_i2c_regs_v1`）

| オフセット | 名称 | ビット定義・役割 |
| :---: | --- | --- |
| `+0x00` | `DATA_PORT` | FIFO データポート（FIFO 深度 8〜16 B、PIO 時アクセス） |
| `+0x04` | `SLAVE_ADDR` | `(addr_7bit << 1) | rw_bit`（`0`=Write, `1`=Read） |
| `+0x08` / `+0x0C` | `INTR_MASK` / `INTR_STAT` | `bit 0`: `TRANSAC_COMP`, `bit 1`: `ACKERR`, `bit 2`: `HS_NACKERR`, `bit 3`: `ARB_LOST`, `bit 4`: `RS_TRANSFER`（W1C でクリア） |
| `+0x10` | `CONTROL` | `bit 1`: `RS` (Repeated Start), `bit 2`: `DMA_EN`, `bit 3`: `CLK_EXT_EN`, `bit 4`: `DIR_CHANGE` (WR→RD 複合転送), `bit 5`: `ACKERR_DET_EN`, `bit 6`: `TRANSFER_LEN_CHANGE` |
| `+0x14` / `+0x6C` | `TRANSFER_LEN` / `TRANSFER_LEN_AUX` | 1 トランザクション目のバイト長 / `DIR_CHANGE` 時の 2 トランザクション目（Read）長 |
| `+0x18` / `+0x1C` | `TRANSAC_LEN` / `DELAY_LEN` | トランザクション数（単独=`1`, WRRD=`2`）/ 遅延長（`2`） |
| `+0x20` / `+0x70` | `TIMING` / `CLOCK_DIV` | `CLOCK_DIV` = 入力分周 - 1（例: 124.8 MHz ÷ 5 = 24.96 MHz なら `CLOCK_DIV=4`）、`TIMING`: `bits[10:8]`=sample_cnt-1, `bits[5:0]`=step_cnt-1（Preloader 100 kHz 実測: `CLOCK_DIV=4`, `TIMING=0x418`） |
| `+0x24` | `START` | `bit 0 = 1` 書込で転送開始 |
| `+0x28` | `EXT_CONF` | スタート／ストップホールド時間（標準 100 kHz: `0x8001`、Fast 400 kHz: `0x1800`） |
| `+0x30` / `+0x38` | `FIFO_STAT` / `FIFO_ADDR_CLR` | FIFO 状態 / `1` 書込で FIFO クリア |
| `+0x40` | `IO_CONFIG` | **`0x0003`** = Open-Drain（標準 I2C 必須） |
| `+0x50` | `SOFTRESET` | `1` 書込でソフトリセット |

### 3.2.2 I2C APDMA チャネルレジスタ（`+0x00`〜`+0x58`）
- `INT_FLAG (+0x00)`, `INT_EN (+0x04)`, `EN (+0x08)`, `RST (+0x0C)`, `CON (+0x18)` (`0x0`=TX, `0x1`=RX, `0x200`=DIR_CHANGE WRRD), `TX_MEM_ADDR (+0x1C)`, `RX_MEM_ADDR (+0x20)`, `TX_LEN (+0x24)`, `RX_LEN (+0x28)`, `TX_4G_MODE (+0x54)`, `RX_4G_MODE (+0x58)`。
- **最小 PIO 読み書き手順（例: 1 バイト Write + 1 バイト Read）**:
  1. `FIFO_ADDR_CLR = 1`, `INTR_STAT = 0x1F`
  2. `SLAVE_ADDR = (addr << 1) | 0`
  3. `CONTROL = (1<<5)|(1<<4)|(1<<3)|(1<<1)` (`ACKERR_DET | DIR_CHANGE | CLK_EXT | RS` = `0x3A`)
  4. `TRANSFER_LEN = 1`, `TRANSFER_LEN_AUX = 1`, `TRANSAC_LEN = 2`, `DELAY_LEN = 2`
  5. `DATA_PORT = reg_offset`
  6. `START = 1` → `INTR_STAT & 0x03` ポーリング → `ACKERR(bit1)` なし確認 → `val = DATA_PORT & 0xFF`

---

## 3.3 MSDC0 (eMMC) & MSDC1 (microSD) コントローラ（`mtk-sd`, `mt8183_compat`）

- **MMIO**: MSDC0 MAC `0x11230000` + TOP `0x11CD0000` (SPI 23) / MSDC1 MAC `0x11240000` + TOP `0x11C90000` (SPI 24)
- **クロック**: MSDC0 `msdc50_0_sel = 400 MHz`（HS400 時 200 MHz 出力）、MSDC1 `msdc30_1_sel = 200 MHz`（SDR104 時 200 MHz 出力）。

### 3.3.1 MSDC 主要レジスタマップ

| オフセット | 名称 | 主なビット・役割 |
| :---: | --- | --- |
| `+0x00` | `MSDC_CFG` | `bit 0`: `MODE` (1=SD/MMC), `bit 1`: `CKPDN` (1=CLK ON), `bit 2`: `RST` (ソフトリセット), `bit 3`: `PIO` (1=PIO, 0=DMA), `bits[19:8]`: `CKDIV` (12-bit), `bits[21:20]`: `CKMOD` (`0`=2×div分周, `1`=divなし1:1, `2`=DDR, `3`=HS400) |
| `+0x04` | `MSDC_IOCON` | 立ち上がり/立ち下がりサンプルエッジ選択 |
| `+0x08` | `MSDC_PS` | `bit 15`: `CDSTS`、データ線状態 |
| `+0x0C` / `+0x10` | `MSDC_INT` / `INTEN` | `bit 8`: `CMDRDY`, `bit 9`: `CMDTO`, `bit 10`: `RSPCRCERR`, `bit 12`: `XFER_COMPL`, `bit 13`: `DXFER_DONE`, `bit 14`: `DATTMO`, `bit 15`: `DATCRCERR` |
| `+0x14` | `MSDC_FIFOCS` | `bits[7:0]`: `RXCNT`, `bits[23:16]`: `TXCNT`, `bit 31`: `CLR` |
| `+0x18` / `+0x1C` | `MSDC_TXDATA` / `RXDATA` | PIO 時 32-bit データポート |
| `+0x30` | `SDC_CFG` | `bits[17:16]`: `BUSWIDTH` (`0`=1-bit, `1`=4-bit, `2`=8-bit), `bits[31:24]`: `DTOC` |
| `+0x34` / `+0x38` | `SDC_CMD` / `SDC_ARG` | コマンド発行（`CMD` に書込で即実行、`bits[5:0]`=cmd index, `bits[10:7]`=resp type, `bits[12:11]`=dtype, `bit 13`=RW, `bits[27:16]`=blksz） |
| `+0x3C` | `SDC_STS` | `bit 0`: `SDCBUSY`, `bit 1`: `CMDBUSY` |
| `+0x40`〜`+0x4C` | `SDC_RESP0`..`3` | レスポンス格納（R2 以外は `RESP0`） |
| `+0x50` | `SDC_BLK_NUM` | マルチブロック転送数 |
| `+0x90` / `+0x98` / `+0x9C` | `DMA_SA` / `DMA_CTRL` / `DMA_CFG` | DMA 開始アドレス、Start/Stop/Burst (`BURST_64B = 6`), Basic/Descriptor モード選択 |
| `+0xB0`/`+0xB4`/`+0xB8` | `PATCH_BIT0..2` | 内部タイミング補正（`async_fifo=true`, `stop_dly_sel=3`, `enhance_rx=true`） |
| `+0xF0` | `MSDC_PAD_TUNE0` | パッド遅延チューニング（`DATRRDLY`, `CMDRDLY`） |
| TOP `+0x00`/`+0x04`/`+0x0C` | `EMMC_TOP_CONTROL` / `CMD` / `PAD_DS_TUNE` | **MT8183/MT8365/MT8168 必須**: TOP レジスタ (`0x11CD0000` / `0x11C90000`) 側で `PAD_DAT_RD_RXDLY`, `PAD_CMD_RXDLY`, HS400 Data Strobe 遅延 (`PAD_DS_TUNE`) を制御 |

### 3.3.2 MSDC GPD / BD スキャッタギャザー DMA デスクリプタ構造（32-bit アライン、キャッシュフラッシュ必須）

```c
struct mt_gpdma_desc {
    uint32_t gpd_info;     // bit0: HWO(1=HW所有), bit1: BDP(1=BD使用), bits[15:8]: checksum, bit16: INT, bits[27:24]: next[35:32], bits[31:28]: ptr[35:32]
    uint32_t next;         // 次 GPD 物理アドレス[31:0]
    uint32_t ptr;          // BD 先頭またはバッファ物理アドレス[31:0]
    uint32_t gpd_data_len; // bits[15:0]: buflen
    uint32_t arg;          // 未使用 (0)
    uint32_t blknum;       // 未使用 (0)
    uint32_t cmd;          // 未使用 (0)
};

struct mt_bdma_desc {
    uint32_t bd_info;      // bit0: EOL(最終BD=1), bits[15:8]: checksum, bits[27:24]: next[35:32], bits[31:28]: ptr[35:32]
    uint32_t next;         // 次 BD 物理アドレス[31:0]
    uint32_t ptr;          // データバッファ物理アドレス[31:0]
    uint32_t bd_data_len;  // bits[23:0]: 転送バイト長 (最大 16 MiB-1)
};
```
※ チェックサムは先頭 16 バイト（checksum バイト自体は 0 扱い）のバイト総和の 1 の補数 `(~sum) & 0xFF`（DMA_CFG でチェックサム有効時）。

---

## 3.4 USB 2.0 MTU3 / xHCI / T-PHY（`0x11200000`, `0x11201000`, `0x11CC0000`）

- **IPPC (`0x11203E00`, サイズ `0x100`)**: Host (xHCI `0x11200000`)・Device (MTU3 `0x11201000`) 共通の電源・リセット・クロック・ポートゲート制御ユニット。
  - `IP_PW_CTRL0 (+0x00)`: `bit 0` = `IP_SW_RST`（1→0 で IP 全体リセット）
  - `IP_PW_CTRL1 (+0x04)`: `bit 0` = `IP_HOST_PDN`（**0 にして Host 有効化**）
  - `IP_PW_CTRL2 (+0x08)`: `bit 0` = `IP_DEV_PDN`（**0 にして Device 有効化**）
  - `IP_PW_STS1 (+0x10)`: クロック安定ステータス（`SYSPLL_STABLE`, `REF_RST_B`, `SYS125_RST_B`, `XHCI_RST_B`, `U3_MAC_RST_B` 等を確認）
  - `U2_CTRL_0P (+0x50)`: USB2 Port0 制御（`PORT_PDN`, `PORT_DIS`, `PORT_HOST_SEL`=`1`でHost / `0`でDevice）
- **Device モード (MTU3) の QMU/EP**: `EP0CSR (+0x100)`、EP 割り込み `EPISR (+0x80)` / `EPIER (+0x84)` / `EPIESR (+0x88)` / `EPIECR (+0x8C)`。
- **Host モード (xHCI)**: IPPC の `IP_HOST_PDN=0`, `U2_CTRL_0P` で `PORT_HOST_SEL=1, PORT_PDN=0, PORT_DIS=0` にすれば、`0x11200000` は標準 **xHCI 1.0** ホストコントローラとしてそのまま動作する。加えて OTG 給電には `GPIO 18` (`NCP3902`) → 3 ms → `GPIO 17` (`OTG_VBUS`) + MT6370 `OPA_MODE=1` を有効化する。

---

## 3.5 SoC Keypad（`0x10010000`, SPI 124 Edge Falling）

ボリューム (+) ボタン専用（1×1 マトリクス、`KPCOL0` = GPIO 24）。

| オフセット | 名称 | 設定・読取 |
| :---: | --- | --- |
| `+0x00` | `KP_STA` | 割り込みステータス |
| **`+0x04`** | **`KP_MEM1`** | **`bit 0 == 0` で Vol+ 押下中**、`1` で離している（Active-Low） |
| `+0x18` | `KP_DEBOUNCE` | デバウンス時間（32 ms = `0x0400`、`val = ms * 32`） |
| `+0x20` | `KP_SEL` | `BIT(10) | BIT(4)` (`0x0410`) = Row0 / Col0 有効化（LK 初期値 `0x1C70`） |
| `+0x24` | `KP_EN` | `1` 書込でキースキャン有効化 |

---

## 3.6 CPU Thermal Controller（`0x1100B000`）& SoC AUXADC（`0x11001000`）

MT8365/MT8168 の CPU 温度は 3 基のオンダイセンサ（`TS1`, `TS2`, `TS3`）を `AUXADC ch11` 経由で `thermal@1100b000` がハードウェア自動ポーリングして読み出す。

- **APMIXEDSYS バッファ有効化**: `0x1000C600` (`APMIXED_SYS_TS_CON0`) の `bits[29:28]` を `0` クリアして温度センサアナログバッファをオンにする。
- **eFUSE キャリブレーション値デコード（`0x11C50180`〜`0x11C50188` の 3 ワード `buf[0..2]`）**:
  - `adc_ge_t = (buf[0] >> 22) & 0x3FF`, `adc_oe_t = (buf[0] >> 12) & 0x3FF`
  - `degc_cali = (buf[0] >> 1) & 0x3F`, `o_slope = (buf[0] >> 26) & 0x3F` 等（`auxadc_thermal.c` `MTK_THERMAL_V1` 仕様、`cali_val = 164`）
- **生値 `raw` (12-bit) → ミリ摂氏換算式 (`raw_to_mcelsius_v1`)**:
  $$\text{temp}_{\text{m}^\circ\text{C}} = \text{degc\_cali} \times 500 - \left\lfloor \frac{\left(\frac{203450520 \times 8}{164 + o_{\text{slope}}} / (10000 + \text{adc\_ge})\right) \times (\text{raw} - \text{vts}_i - 3350)}{8} \right\rfloor$$

---

## 3.7 I2C 接続ペリフェラルチップ詳細レジスタ仕様

### 3.7.1 Goodix GT9110 タッチスクリーン（I2C1 `0x5D`, 16-bit レジスタアドレス Big-Endian）

- **ハードウェアリセット＆アドレス決定シーケンス**:
  1. `AVDD28 (VLDO28)` = 2.8 V ON、`RST (GPIO 4)` = Low, `INT (GPIO 5)` = Output Low → 10 ms 待機
  2. `INT` を **Low のまま**（`0x5D` 選択。High だと `0x14` になる）`RST` = High → 55 ms 待機 → `INT` を Input 割り込みモードへ切替
- **主要レジスタ（16-bit アドレス）**:
  - `0x8140` (6 B RO): Product ID ASCII `"9110"` (4 B) + FW Version 16-bit LE (`0x4033`)
  - `0x814E` (`READ_COOR_ADDR`, 1 B): `bit 7` = `BUFFER_STATUS_READY` (データ準備完了), `bits[3:0]` = 検出タッチ点数 `0..10`
  - `0x814F`〜 (1 点あたり 8 バイト × 最大 10 点):
    - `[+0]`: Track ID, `[+1..2]`: X 座標 (LE), `[+3..4]`: Y 座標 (LE), `[+5..6]`: Size (LE), `[+7]`: Reserved
  - **読出完了ハンドシェイク**: タッチ座標読出後、必ず **`0x814E` へ `0x00` を書込** して次フレームの更新を許可すること（忘れると二度と割り込みが来ない）。

### 3.7.2 mCube MC3416 3 軸加速度センサ（I2C2 `0x4C`, 8-bit レジスタアドレス）

| Reg | 名称 | 設定・値 |
| :---: | --- | --- |
| `0x06` | `INTR_CTRL` | `0x00`（割り込み無効・ポーリング動作） |
| `0x07` | `MODE` | `0x43` = Standby（設定変更前に必須）、**`0x41` = Wake（計測稼働）** |
| `0x08` | `SR` | `bits[2:0] = 5` (2048 Hz サンプリング) |
| `0x0D`〜`0x12` | `XOUT_L..ZOUT_H` | 6 バイト連続バースト読出（各軸 16-bit 符号付 LE） |
| `0x18` | `CHIP_ID` | **`0xA0`** 固定（検出確認用） |
| `0x20` | `RANGE` | `bits[7:4] = 2` (±8g、`0.002394202 m/s²/LSB`)、`bits[3:0] = 9` (LPF `rate/16`) → 書込値 `0x29` |

- **基板実装座標変換 (`mount-matrix`)**: $X_{\text{disp}} = -Y_{\text{raw}},\; Y_{\text{disp}} = -X_{\text{raw}},\; Z_{\text{disp}} = -Z_{\text{raw}}$。

### 3.7.3 Lite-On LTR-559 環境光・近接センサ（I2C2 `0x23`, 8-bit レジスタアドレス）

| Reg | 名称 | 内容 |
| :---: | --- | --- |
| `0x80` | `ALS_CONTR` | `bit 2`: SW Reset, `bit 1`: Active, `bits[4:2]`: Gain |
| `0x81` | `PS_CONTR` | `bit 1`: Active, `bits[3:2]`: PS Gain |
| `0x84` / `0x85` | `PS_MEAS_RATE` / `ALS_MEAS_RATE` | 計測周期・積分時間 |
| `0x86` / `0x87` | `PART_ID` / `MANUFAC_ID` | Part ID (`0x92` for LTR-559) / Manuf ID (`0x05` Lite-On) |
| `0x88..0x8B` | `ALS_DATA1` (IR) / `ALS_DATA0` (Vis+IR) | 各 16-bit LE（**必ず `0x88` から `0x8B` の順で連続読出**してラッチ解除） |
| `0x8C` | `ALS_PS_STATUS` | `bit 3`: ALS_INTR, `bit 2`: ALS_RDY, `bit 1`: PS_INTR, `bit 0`: PS_RDY |
| `0x8D..0x8E` | `PS_DATA` | 11-bit 近接値 (`& 0x7FF`、本機近接閾値 = `750`) |
| `0x8F` / `0x90..0x93` | `INTR` / `PS_THRESH_UP/LOW` | 割り込み極性（Active-Low → `mt-eint 10` Falling）および閾値 |
