# Volume 2: Pinctrl / GPIO / EINT・PMIC Wrap・MT6357・RT5738・MT6370 完全レジスタ仕様

本書は GPIO/Pinmux/EINT のビット算出式および全 156 ピン定義、PMIC Wrap の SPI コマンド手順、MT6357 メイン PMIC（全 32 レギュレータ／RTC／Fuel Gauge／AUXADC／キー／ACCDET）、外部 RT5738、および MT6370 サブ PMIC（充電器／ADC／WLED／DSV／TCPCI）の完全なレジスタ仕様を収録する。

---

## 2.1 Pinctrl / GPIO / EINT コントローラ（`0x1000B000` + `0x10005000`）

### 2.1.1 GPIO / Pinmux レジスタ算出式（ベース: `0x10005000` `syscfg-pctl` / `0x1000B000` `pinctrl`）

MT8365/MT8168 のピンコントローラは、各レジスタグループが **16 バイト (`0x10`) ストライド** になっており、`+0x0` = RW, `+0x4` = SET, `+0x8` = CLR の構造を持つ（`port_shf = 4`, `port_align = 4`, 1 レジスタあたり 32 bit 格納）。

| 機能 | ベースオフセット (`syscfg-pctl` `0x10005000`) | ピン番号 `pin` (0..155) の計算式 |
| --- | :---: | --- |
| **DIN (入力値 RO)** | `0x0000` | `reg = 0x0000 + (pin / 32) * 0x10`, `bit = pin % 32` |
| **DOUT (出力値)** | `0x00A0` | `reg = 0x00A0 + (pin / 32) * 0x10`, `SET = +4`, `CLR = +8`, `bit = pin % 32` |
| **DIR (方向: 1=出力, 0=入力)** | `0x0140` | `reg = 0x0140 + (pin / 32) * 0x10`, `SET = +4`, `CLR = +8`, `bit = pin % 32` |
| **PINMUX (機能選択 0..7)** | `0x01E0` | 1 レジスタあたり 10 ピン × 3 bit (`GPIO_MODE_BITS = 3`, `mode_per_reg = 10`)：<br>`reg = 0x01E0 + (pin / 10) * 0x10`, `shift = (pin % 10) * 3`, `mask = 0x7 << shift`, `val = (mode & 0x7) << shift`（全 156 ピンが `0x10005000` 空間） |
| **IES (入力イネーブル)** | `0x0410` | 通常ピン: `0x0410 + (pin / 32) * 0x10`（特殊ピンは `spec_ies` テーブル） |
| **SMT (シュミットトリガ)** | `0x0470` | 通常ピン: `0x0470 + (pin / 32) * 0x10`（特殊ピンは `spec_smt` テーブル） |
| **DRV (駆動電流)** | `0x0710`〜`0x0760` | 2〜16 mA グループ設定（`mt8365_pin_drv` テーブル） |
| **PULLEN / PULLSEL** | `0x0860` / `0x0900` | `mt8365_set_clr_mode`: 同一レジスタ RMW で `PULLEN` (有効) と `PULLSEL` (1=Up, 0=Down) を制御（MSDC/I2C/KPCOL 等の特殊ピンは `spec_pupd` にて `R1/R0` プル抵抗選択） |

> **実機確認済みの注意点**:
> - GPIO の `DOUT` / `DIR` / `DIN` をベアメタルから操作する場合、ベースは **`0x10005000`**（`syscfg-pctl`）にある（`0x1000B000` は EINT 割り込みコントローラ側）。実機ダンプ `vendor-regs/v-sys.txt` の `0x10005000`〜`0x1000518C` がまさに GPIO/Pinmux 領域である。
> - **EINT コントローラ (`0x1000B000`, 親 IRQ = SPI 115 Level High)**:
>   - 160 本の EINT（`ap_num = 160`, `ports = 5` × 32 bit）
>   - 主要オフセット: `STA = 0x000`, `ACK = 0x040`, `MASK = 0x080`, `MASK_SET = 0x0C0`, `MASK_CLR = 0x100`, `SENS = 0x140` (`0`=Edge, `1`=Level), `SENS_SET = 0x180`, `SENS_CLR = 0x1C0`, `POL = 0x300` (`0`=Low/Falling, `1`=High/Rising), `POL_SET = 0x340`, `POL_CLR = 0x380`, `DOM_EN = 0x400` (AP ドメイン割当ビットを 1 にすること！), `DBNC_SET = 0x600`, `DBNC_CLR = 0x700`

---

## 2.2 PMIC Wrap（`0x1000D000`, SPI 123 Level High）プロトコル

MT6357 PMIC の全レジスタ（16-bit アドレス / 16-bit データ）は、SoC 内蔵の **PMIC Wrapper (`0x1000D000`)** の **WACS2 チャネル**（AP CPU 専用チャネル）を介して読み書きする。Preloader が SI Strobe キャリブレーションおよび Wrap 有効化を完了しているため、OS / ベアメタルからは即座に WACS2 を使用可能。

### 2.2.1 MT8365/MT8168 PMIC Wrap レジスタオフセット（ベース `0x1000D000`）

| オフセット | 名称 | 用途 |
| :---: | --- | --- |
| `+0x000` | `PWRAP_MUX_SEL` | `0` = Wrapper モード、`1` = Manual モード |
| `+0x004` | `PWRAP_WRAP_EN` | `1` = Wrapper 有効 |
| `+0x09C` | `PWRAP_WACS2_EN` | `1` = WACS2 チャネル有効 |
| `+0x0A0` | `PWRAP_INIT_DONE2` | `1` = WACS2 初期化完了 (RO) |
| `+0x0B4` / `+0x0BC` / `+0x0C0` | `INT_EN` / `INT_FLG` / `INT_CLR` | 割り込み制御（`int_en_all = 0x7f1fffff`） |
| **`+0xC20`** | **`PWRAP_WACS2_CMD`** | **コマンド送信レジスタ** |
| **`+0xC24`** | **`PWRAP_WACS2_RDATA`** | **読出データ＆FSM ステータス** |
| **`+0xC28`** | **`PWRAP_WACS2_VLDCLR`** | **`1` 書込で受信データ有効フラグをクリア** |

### 2.2.2 WACS2 16-bit リード／ライト手順（そのまま実装可能）

- `PWRAP_WACS2_RDATA` (`0x1000DC24`) のビット配置:
  - `bits[15:0]`: `RDATA`（16-bit 読出データ）
  - `bits[18:16]`: `FSM` 状態（`0` = `IDLE`, `6` = `WFVLDCLR` 読出データ準備完了）
- `PWRAP_WACS2_CMD` (`0x1000DC20`) のビット配置:
  - `bit 31`: `1` = Write、`0` = Read
  - `bits[30:16]`: `(pmic_addr >> 1) & 0x7FFF`（MT6357 は偶数 16-bit アドレスのため 1 bit 右シフト）
  - `bits[15:0]`: 書込データ（Read 時は 0）

```c
#define PWRAP_BASE        0x1000D000UL
#define PWRAP_WACS2_CMD   (PWRAP_BASE + 0xC20)
#define PWRAP_WACS2_RDATA (PWRAP_BASE + 0xC24)
#define PWRAP_WACS2_VLDCLR (PWRAP_BASE + 0xC28)

static void pwrap_wait_fsm(uint32_t target) {
    while (((readl(PWRAP_WACS2_RDATA) >> 16) & 0x7) != target) { /* spin */ }
}

uint16_t pmic_read16(uint16_t adr) {
    pwrap_wait_fsm(0);                          // Wait IDLE
    writel(((uint32_t)(adr >> 1) << 16), PWRAP_WACS2_CMD);
    pwrap_wait_fsm(6);                          // Wait WFVLDCLR
    uint16_t val = readl(PWRAP_WACS2_RDATA) & 0xFFFF;
    writel(1, PWRAP_WACS2_VLDCLR);              // Clear valid
    return val;
}

void pmic_write16(uint16_t adr, uint16_t wdata) {
    pwrap_wait_fsm(0);                          // Wait IDLE
    writel((1U << 31) | ((uint32_t)(adr >> 1) << 16) | wdata, PWRAP_WACS2_CMD);
}
```

---

## 2.3 メイン PMIC: MediaTek MT6357 完全レジスタリファレンス

### 2.3.1 システム制御・キー・リセット・DCXO

| PMIC アドレス | 名称 | ビット詳細・用途 |
| :---: | --- | --- |
| `0x000A` | `SWCID` | チップ ID（実測 `0x5721`） |
| `0x000C` / `0x000E` | `PONSTS` / `POFFSTS` | 起動・遮断要因 |
| `0x0014` | `PGSTATUS0` | Power-Good ステータス（実測 `0xFFFE`） |
| `0x0024` | `TOPSTATUS` | **キー読取 (Active-Low)**: `bit 1 == 0` → **Power 押下**, `bit 3 == 0` → **Volume Down (HOMEKEY) 押下** |
| `0x014C` | `TOP_RST_MISC` | PMIC WDT & 長押し強制リセット設定（`ONEKEY_REBOOT_NORMAL_MODE`, `LPRST_TD=2`） |
| `0x0152` | `TOP_RST_STATUS` | PMIC リセットステータス |
| `0x0788`〜`0x07B8` | `DCXO_CW00..CW20` | 26 MHz DCXO バッファ制御（Preloader 初期値: `CW00=0x4E1D, CW02=0x3AEE, CW11=0x8000, CW13=0x98E9, CW14=0x82B5, CW15=0xA2AA, CW16=0x9455, CW20=0x11`） |

### 2.3.2 RTC（`0x0588`〜`0x05C4`, 32k-less モード, `mt6358-irq 64`）

MT6357 の RTC レジスタは **二重バッファ構造** である。`0x0588`〜`0x05C0` へ書き込んだだけでは反映されず、必ず **`RTC_WRTGR (0x05C2)` に `1` を書込み、`RTC_BBPU (0x0588)` の `bit 6 (CBUSY)` が `0` になるまでポーリング** しなければならない。

| PMIC アドレス | 名称 | ビット・内容 |
| :---: | --- | --- |
| `0x0588` | `RTC_BBPU` | `bit 0`: `PWREN` (電源保持), `bit 6`: `CBUSY` (書込中フラグ), 書込時は上位 8 bit にキー `0x4300` が必要な場合あり |
| `0x058A` / `0x058C` | `RTC_IRQ_STA` / `IRQ_EN` | `bit 0`: `AL` (アラーム), `bit 1`: `TC` (ティック) |
| `0x0590` | `RTC_AL_MASK` | アラーム比較マスク（bit 0..6 = SEC/MIN/HOU/DOM/DOW/MTH/YEA、0=比較有効） |
| `0x0592`〜`0x059E` | `RTC_TC_SEC`..`YEA` | 現在時刻（SEC, MIN, HOU, DOM, DOW, MTH, YEA[オフセット1968年]） |
| `0x05A0`〜`0x05AC` | `RTC_AL_SEC`..`YEA` | アラーム設定時刻（`deep` サスペンドからの起床に使用可能） |
| `0x05B0` / `0x05B2` | `POWERKEY1` / `2` | 有効マジック `0xA357` / `0x67D2` |
| **`0x05B4`** | **`RTC_PDN1`** | **`bit 13 (0x2000)` = `RTC_PDN1_FAST_BOOT`**：これを `1` にして `RTC_WRTGR=1` → 再起動すると、LK が fastboot モードに入る |
| `0x05B6` / `0x05B8` / `0x05BA` | `PDN2` / `SPAR0` / `SPAR1` | リセット跨ぎ不揮発レジスタ |
| `0x05C2` | `RTC_WRTGR` | `1` 書込で RTC シャドウレジスタを確定反映 |

### 2.3.3 クーロンカウンタ Fuel Gauge（`0x0D08`〜`0x0D8A`）

| PMIC アドレス | 名称 | ビット・換算式 |
| :---: | --- | --- |
| `0x0D08` | `FGADC_CON0` | `bit 0`: `FG_ON`（稼働確認） |
| `0x0D0A` | `FGADC_CON1` | `bits[3:0]`: SW コマンド（`0x1`=`READ_PRE` ラッチ要求、`0x8`=`SW_CLEAR` クリア）、`bit 15`: `LATCHDATA_ST` |
| `0x0D12` / `0x0D14` | `FGADC_CAR_CON0` / `1` | 32-bit 符号付クーロンカウンタ `car = (CAR1 << 16) | CAR0`。換算: **$\Delta\text{uAh} = \frac{\Delta\text{car} \times 19646 \times 980}{3600000 \times 1000}$** |
| `0x0D8A` | `FGADC_CUR_CON0` | 16-bit 符号付瞬時電流 `raw`。換算: **$I_{\mu\text{A}} = \frac{\text{raw} \times 314331 \times 980}{1000 \times 1000}$**（正=充電、負=放電） |

- **読出シーケンス**: `CON1[3:0] = 0x1` → `CON1[15] == 1` ポーリング → `CUR_CON0`, `CAR_CON0`, `CAR_CON1` 読出 → `CON1[3:0] = 0x8` → `CON1[15] == 0` ポーリング → `CON1[3:0] = 0x0`。

### 2.3.4 MT6357 AUXADC（`0x1088`〜）

| Channel | 名称 | 分解能 | フルスケール (mV) | 用途 |
| :---: | --- | :---: | :---: | --- |
| 0 | `BATADC` (`batt_v`) | 15-bit | 5400 | バッテリー端子電圧（実測: `58500 / 32768 * ...`、`vbat_uv`） |
| 1 | `ISENSE` | 12-bit | 5400 | 電流センス電圧 |
| 3 | `BAT_TEMP` | 12-bit | 1800 | バッテリー NTC 温度（プルアップ `VAUX18` 1.8V / 61.9 kΩ） |
| 4 | `CHIP_TEMP` | 12-bit | 1800 | MT6357 PMIC チップ温度 |
| 5 | `ACCDET` | 12-bit | 1800 | ヘッドセットマイク・ボタン抵抗値判定 |
| 10 / 11 | `VCORE_TEMP` / `VPROC_TEMP` | 12-bit | 1800 | Buck ステージ温度 |

### 2.3.5 MT6357 全 32 レギュレータ完全レジスタ・電圧テーブル

> **重要（VSRAM バグ）**: `ldo-vsram-proc` (`0x19fa`) と `ldo-vsram-others` (`0x19fc`) の書込 VSEL マスクは **`0x007f`**（下位 7 bit）。モニタ読出レジスタ (`DBG0`) 側のみ `0x7f00`（上位側）なので混同しないこと。

| Regulator | Enable Reg (bit 0) | VSEL Reg | VSEL Mask | DBG Reg | Voltage Range / Table (µV) |
| --- | :---: | :---: | :---: | :---: | --- |
| `buck-vcore` (Buck) | `0x1508` | `0x152a` | `0x7f` | `0x1522` | 0.51875–1.3125 V (step 6.25 mV) |
| `buck-vproc` (Buck) | `0x1488` | `0x14aa` | `0x7f` | `0x14a2` | 0.51875–1.3125 V (step 6.25 mV) |
| `buck-vmodem` (Buck) | `0x1588` | `0x15aa` | `0x7f` | `0x15a2` | 0.5–1.2937 V (step 6.25 mV) |
| `buck-vpa` (Buck) | `0x1688` | `0x168a` | `0x3f` | `0x1692` | 0.5–3.65 V (step 50.00 mV) |
| `buck-vs1` (Buck) | `0x1608` | `0x1632` | `0x7f` | `0x1622` | 1.2–2.7875 V (step 12.50 mV) |
| `ldo-vsram-proc` (LDO-lin) | `0x19b2` | `0x19fa` | `0x7f` **(fixed)** | `0x19cc` (`0x7f00`) | 0.51875–1.3125 V (step 6.25 mV) |
| `ldo-vsram-others` (LDO-lin) | `0x19d0` | `0x19fc` | `0x7f` **(fixed)** | `0x19ea` (`0x7f00`) | 0.51875–1.3125 V (step 6.25 mV) |
| `ldo-vcama` (LDO) | `0x1a6c` | `0x1c8c` | `0xf00` | — |  |
| `ldo-vcamd` (LDO) | `0x1a88` | `0x1c94` | `0xf00` | — |  |
| `ldo-vcn33-bt` (LDO) | `0x1b1c` | `0x1c1c` | `0x300` | — |  |
| `ldo-vcn33-wifi` (LDO) | `0x1b2a` | `0x1c1c` | `0x300` | — |  |
| `ldo-vdram` (LDO) | `0x196c` | `0x1cac` | `0x300` | — |  |
| `ldo-vefuse` (LDO) | `0x1a44` | `0x1c90` | `0xf00` | — |  |
| `ldo-vemc` (LDO) | `0x1988` | `0x1c20` | `0x700` | — |  |
| `ldo-vibr` (LDO) | `0x1b08` | `0x1c2c` | `0xf00` | — |  |
| `ldo-vldo28` (LDO) | `0x1b32` | `0x1c24` | `0x300` | — |  |
| `ldo-vmc` (LDO) | `0x1ab0` | `0x1c3c` | `0xf00` | — |  |
| `ldo-vmch` (LDO) | `0x1ac4` | `0x1c38` | `0x700` | — |  |
| `ldo-vsim1` (LDO) | `0x1ad8` | `0x1c30` | `0xf00` | — |  |
| `ldo-vsim2` (LDO) | `0x1aec` | `0x1c34` | `0xf00` | — |  |
| `ldo-vusb33` (LDO) | `0x199c` | `0x1c88` | `0x700` | — |  |
| `ldo-vxo22` (LDO) | `0x1908` | `0x1c18` | `0x300` | — |  |
| `ldo-vaud28` (LDO-fix) | `0x1930` | — | — | — | Fixed 2.8 V |
| `ldo-vaux18` (LDO-fix) | `0x191c` | — | — | — | Fixed 1.8 V |
| `ldo-vcamio18` (LDO-fix) | `0x1a9c` | — | — | — | Fixed 1.8 V |
| `ldo-vcn18` (LDO-fix) | `0x1a58` | — | — | — | Fixed 1.8 V |
| `ldo-vcn28` (LDO-fix) | `0x1b88` | — | — | — | Fixed 2.8 V |
| `ldo-vfe28` (LDO-fix) | `0x1a08` | — | — | — | Fixed 2.8 V |
| `ldo-vio18` (LDO-fix) | `0x1958` | — | — | — | Fixed 1.8 V |
| `ldo-vio28` (LDO-fix) | `0x1944` | — | — | — | Fixed 2.8 V |
| `ldo-vrf12` (LDO-fix) | `0x1a30` | — | — | — | Fixed 1.2 V |
| `ldo-vrf18` (LDO-fix) | `0x1a1c` | — | — | — | Fixed 1.8 V |

---

## 2.4 サブ PMIC: MediaTek MT6370（I2C0 `0x34` & `0x4E`）完全レジスタ仕様

Linux MFD (`mt6370.c`) では内部仮想アドレス `0x1xx` が **I2C アドレス `0x34` のレジスタ `0x00..0xFF`** に対応する（上位バイト `0x1` を除いた下位 8 bit が物理 I2C レジスタ番号）。

### 2.4.1 デバイス識別・充電器（I2C0 `0x34`）

| I2C Reg | 名称 | ビットフィールド・設定仕様 |
| :---: | --- | --- |
| `0x00` | `DEV_INFO` | `bits[7:4]` = Vendor ID (`0xE` = MT6370)、`bits[3:0]` = Rev（実機実測: **`0xE7`**） |
| `0x11` | `CHG_CTRL1` | `bit 6`: `HZ` (High-Z), `bit 0`: `OPA_MODE` (1=OTG Boost) |
| `0x12` | `CHG_CTRL2` | `bit 4`: `TE_EN` (終止検出), `bits[3:2]`: `IINLMTSEL` (`2`=AICR), `bit 1`: `CFO_EN`, `bit 0`: `CHG_EN` |
| `0x13` | `CHG_CTRL3` | `bits[7:2]`: `IAICR` (100〜3250 mA, 50 mA ステップ、`0x08`=500mA, `0x1C`=1500mA), `bit 1`: `AICR_EN`, `bit 0`: `ILIM_EN` |
| `0x14` | `CHG_CTRL4` | `bits[7:1]`: `VOREG` (3.90〜4.71 V, 10 mV ステップ、本機 **4.27 V** = `0x25`<<1) |
| `0x15` | `CHG_CTRL5` | `bits[7:2]`: `VOBST` (OTG ブースト出力電圧 4.425〜5.825 V) |
| `0x16` | `CHG_CTRL6` | `bits[7:1]`: `VMIVR` (3.90〜13.4 V, 100 mV ステップ、本機 **4.50 V**) |
| `0x17` | `CHG_CTRL7` | `bits[7:2]`: `ICHG` (100〜5000 mA, 100 mA ステップ、本機最大 **3000 mA**) |
| `0x18` | `CHG_CTRL8` | `bits[3:0]`: `IPREC` (プリチャージ電流、本機 **150 mA**) |
| `0x19` | `CHG_CTRL9` | `bits[7:4]`: `IEOC` (充電終止電流、本機 **250 mA**) |
| `0x1A` | `CHG_CTRL10` | `bits[2:0]`: `OTG_OC` (OTG 過電流制限 0.5〜3.0 A) |
| `0x1C` | `CHG_CTRL12` | `bits[7:5]`: `WT_FC` (急速充電安全タイマ、`7` = 最大)、`bit 1`: `TMR_EN` |
| `0x21` | `CHG_ADC` | `bits[7:4]`: `ADC_IN_SEL` (`1`=VBUS_DIV5, `2`=VBUS_DIV2, `3`=VSYS, `4`=VBAT, `5`=TS_BAT, `8`=IBUS, `9`=IBAT, `11`=TEMP_JC), `bit 0`: `ADC_START`（変換結果は `0x4C`/`0x4D` 16-bit Big-Endian） |
| `0x22` | `DEVICE_TYPE` | `bit 7`: `USBCHGEN` (BC1.2 検出起動) |
| `0x27` | `USB_STATUS1` | `bits[6:4]`: `USB_STAT` (BC1.2 判定結果: SDP/CDP/DCP), `bit 3`: `CHGDET` |
| `0x4A` | `CHG_STAT` | `bits[7:6]`: `CHG_STAT` (`0`=Ready, `1`=Progress, `2`=Done, `3`=Fault), `bit 5`: `VBAT_LVL`, `bit 3`: `BOOST_STAT` |
| `0xD0` / `0xD8` | `CHG_STAT1` / `OVPCTRL_STAT` | `CHG_STAT1[6]` = MIVR 作動、`OVPCTRL_STAT[4]` = VBUS UVP |

### 2.4.2 WLED バックライト制御（I2C0 `0x34`, `0xA0`〜`0xA7`）

ハードウェア Enable ピン **`GPIO 79` (`bl_en`, Active High)** を High にした上で以下を設定する。

| I2C Reg | 名称 | 実機初期値 | ビット定義 |
| :---: | --- | :---: | --- |
| `0xA0` | `BL_EN` | `0x7E` | `bit 7`: `EXT_EN` (0), `bit 6`: `BL_EN` (1), `bits[5:2]`: `CH_EN` (`0xF` = 全 4ch 有効), `bit 0`: `CODE` (0=11-bit) |
| `0xA1` | `BL_BSTCTRL` | `0xED` | `bit 7`: `OVP_EN` (1), `bits[6:5]`: `OVP_SEL` (`3` = **29 V**), `bit 3`: `OC_EN` (1), `bits[2:1]`: `OC_SEL` (`2` = **1.5 A**) |
| `0xA2` | `BL_PWM` | `0xB0` / `0xB4` | `bit 7`: `PWM_EN` (1), `bit 2`: `PWM_HYS_EN`, `bits[1:0]`: `PWM_HYS_SEL` |
| `0xA3` | `BL_CTRL` | `0x30` | ランプ・フィルタ設定 |
| `0xA4` | `BL_DIM2` (下位 3 bit) | `val & 0x7` | 11-bit 輝度値 (`0`..`2047`、本機上限 `1365`) の下位 3 bit（先に `0xA4`、次に `0xA5` を書くと確定反映） |
| `0xA5` | `BL_DIM1` (上位 8 bit) | `(val >> 3) & 0xFF` | 11-bit 輝度値の上位 8 bit（例: 輝度 `79` → `0xA4=0x04, 0xA5=0x34` 等、最大 `1365 = 0x555` → `0xA4=0x05, 0xA5=0xAA`） |

### 2.4.3 ディスプレイバイアス DSV（I2C0 `0x34`, `0xB0`〜`0xB4`）

| I2C Reg | 名称 | 実機値 | ビット定義・電圧式 |
| :---: | --- | :---: | --- |
| `0xB0` | `DB_CTRL1` | `0x00` | `bit 0`: `DB_EXT_EN` (0 = I2C 制御) |
| `0xB1` | `DB_CTRL2` | `0x7A` | `bit 6`: `VPOS_EN`, `bit 5`: `VPOS_DISG` (本機=1), `bit 3`: `VNEG_EN`, `bit 2`: `VNEG_DISG` (本機=0) |
| `0xB2` | `DB_VBST` | `0xEC` | `bits[5:0]`: 電圧 $4.00 + N \times 0.05\text{ V}$ → **`0x2C` (44) = 6.20 V** |
| `0xB3` | `DB_VPOS` | `0x68` | `bits[5:0]`: 電圧 $+4.00 + N \times 0.05\text{ V}$ → **`0x28` (40) = +6.00 V** |
| `0xB4` | `DB_VNEG` | `0x68` | `bits[5:0]`: 電圧 $-4.00 - N \times 0.05\text{ V}$ → **`0x28` (40) = -6.00 V** |

### 2.4.4 USB Type-C TCPCI（I2C0 `0x4E`）
- 標準 **USB Type-C Port Controller Interface (TCPCI)** レジスタマップに準拠（`VID = 0x29CF`, `PID = 0x5081`, `DID = 0x2486` / `0x2170`, 割り込み `mt-eint 13` Level Low）。
- **固有ベンダーレジスタ**: `0x9B` (`MT6370_REG_SYSCTRL8`) `bit 3` (`AUTOIDLE_MASK`) — 初期化時に `0` クリアしてオートアイドルを無効化しないと I2C/CC 通信が不安定化する。

---

## 2.5 MT8365 / MT8168 全 156 ピン完全マルチプレクス対応表

| Pin | Name | EINT | Func0 | Func1 | Func2 | Func3 | Func4 | Func5 | Func6 | Func7 |
| :-: | --- | :-: | --- | --- | --- | --- | --- | --- | --- | --- |
| 0 | `GPIO0` | 0 | `GPIO0` | `DPI_D0` | `PWM_A` | `I2S2_BCK` | `EXT_TXD0` | `CONN_MCU_TDO` | - | `DBG_MON_A0` |
| 1 | `GPIO1` | 1 | `GPIO1` | `DPI_D1` | `PWM_B` | `I2S2_LRCK` | `EXT_TXD1` | `CONN_MCU_DBGACK_N` | - | `DBG_MON_A1` |
| 2 | `GPIO2` | 2 | `GPIO2` | `DPI_D2` | `PWM_C` | `I2S2_MCK` | `EXT_TXD2` | `CONN_MCU_DBGI_N` | - | `DBG_MON_A2` |
| 3 | `GPIO3` | 3 | `GPIO3` | `DPI_D3` | `CLKM0` | `I2S2_DI` | `EXT_TXD3` | `CONN_MCU_TCK` | `CONN_MCU_AICE_TCKC` | `DBG_MON_A3` |
| 4 | `GPIO4` | 4 | `GPIO4` | `DPI_D4` | `CLKM1` | `I2S1_BCK` | `EXT_TXC` | `CONN_MCU_TDI` | `VDEC_TEST_CK` | `DBG_MON_A4` |
| 5 | `GPIO5` | 5 | `GPIO5` | `DPI_D5` | `CLKM2` | `I2S1_LRCK` | `EXT_RXER` | `CONN_MCU_TRST_B` | `MM_TEST_CK` | `DBG_MON_A5` |
| 6 | `GPIO6` | 6 | `GPIO6` | `DPI_D6` | `CLKM3` | `I2S1_MCK` | `EXT_RXC` | `CONN_MCU_TMS` | `CONN_MCU_AICE_TMSC` | `DBG_MON_A6` |
| 7 | `GPIO7` | 7 | `GPIO7` | `DPI_D7` | - | `I2S1_DO` | `EXT_RXDV` | `CONN_DSP_JCK` | - | `DBG_MON_A7` |
| 8 | `GPIO8` | 8 | `GPIO8` | `DPI_D8` | `SPI_CLK` | `I2S0_BCK` | `EXT_RXD0` | `CONN_DSP_JINTP` | - | `DBG_MON_A8` |
| 9 | `GPIO9` | 9 | `GPIO9` | `DPI_D9` | `SPI_CSB` | `I2S0_LRCK` | `EXT_RXD1` | `CONN_DSP_JDI` | - | `DBG_MON_A9` |
| 10 | `GPIO10` | 10 | `GPIO10` | `DPI_D10` | `SPI_MI` | `I2S0_MCK` | `EXT_RXD2` | `CONN_DSP_JMS` | - | `DBG_MON_A10` |
| 11 | `GPIO11` | 11 | `GPIO11` | `DPI_D11` | `SPI_MO` | `I2S0_DI` | `EXT_RXD3` | `CONN_DSP_JDO` | - | `DBG_MON_A11` |
| 12 | `GPIO12` | 12 | `GPIO12` | `DPI_DE` | `UCTS1` | `I2S3_BCK` | `EXT_TXEN` | `O_WIFI_TXD` | - | `DBG_MON_A12` |
| 13 | `GPIO13` | 13 | `GPIO13` | `DPI_VSYNC` | `URTS1` | `I2S3_LRCK` | `EXT_COL` | `SPDIF_IN` | - | `DBG_MON_A13` |
| 14 | `GPIO14` | 14 | `GPIO14` | `DPI_CK` | `UCTS2` | `I2S3_MCK` | `EXT_MDIO` | `SPDIF_OUT` | `DVFSRC_EXT_REQ` | `DBG_MON_A14` |
| 15 | `GPIO15` | 15 | `GPIO15` | `DPI_HSYNC` | `URTS2` | `I2S3_DO` | `EXT_MDC` | `IRRX` | `EXT_FRAME_SYNC` | `DBG_MON_A15` |
| 16 | `GPIO16` | 16 | `GPIO16` | `DPI_D12` | `USB_DRVVBUS` | `PWM_A` | `CLKM0` | `ANT_SEL0` | `TSF_IN` | `DBG_MON_A16` |
| 17 | `GPIO17` | 17 | `GPIO17` | `DPI_D13` | `IDDIG` | `PWM_B` | `CLKM1` | `ANT_SEL1` | `DVFSRC_EXT_REQ` | `DBG_MON_A17` |
| 18 | `GPIO18` | 18 | `GPIO18` | `DPI_D14` | `EXT_FRAME_SYNC` | `PWM_C` | `CLKM2` | `ANT_SEL2` | `MFG_TEST_CK` | `DBG_MON_A18` |
| 19 | `DISP_PWM` | 19 | `GPIO19` | `DISP_PWM` | `PWM_A` | - | - | - | - | `DBG_MON_A19` |
| 20 | `LCM_RST` | 20 | `GPIO20` | `LCM_RST` | `PWM_B` | - | - | - | - | `DBG_MON_A20` |
| 21 | `DSI_TE` | 21 | `GPIO21` | `DSI_TE` | `PWM_C` | `ANT_SEL0` | `DVFSRC_EXT_REQ` | - | - | `DBG_MON_A21` |
| 22 | `KPROW0` | 22 | `GPIO22` | `KPROW0` | - | - | - | - | - | `DBG_MON_A22` |
| 23 | `KPROW1` | 23 | `GPIO23` | `KPROW1` | `IDDIG` | `WIFI_TXD` | `CLKM3` | `ANT_SEL1` | `EXT_FRAME_SYNC` | `DBG_MON_B0` |
| 24 | `KPCOL0` | 24 | `GPIO24` | `KPCOL0` | - | - | - | - | - | `DBG_MON_A23` |
| 25 | `KPCOL1` | 25 | `GPIO25` | `KPCOL1` | `USB_DRVVBUS` | `APU_JTAG_TRST` | `UDI_NTRST_XI` | `DFD_NTRST_XI` | `CONN_TEST_CK` | `DBG_MON_B1` |
| 26 | `SPI_CS` | 26 | `GPIO26` | `SPI_CSB` | - | `APU_JTAG_TMS` | `UDI_TMS_XI` | `DFD_TMS_XI` | `CONN_TEST_CK` | `DBG_MON_A24` |
| 27 | `SPI_CK` | 27 | `GPIO27` | `SPI_CLK` | - | `APU_JTAG_TCK` | `UDI_TCK_XI` | `DFD_TCK_XI` | `APU_TEST_CK` | `DBG_MON_A25` |
| 28 | `SPI_MI` | 28 | `GPIO28` | `SPI_MI` | `SPI_MO` | `APU_JTAG_TDI` | `UDI_TDI_XI` | `DFD_TDI_XI` | `DSP_TEST_CK` | `DBG_MON_A26` |
| 29 | `SPI_MO` | 29 | `GPIO29` | `SPI_MO` | `SPI_MI` | `APU_JTAG_TDO` | `UDI_TDO` | `DFD_TDO` | `DVFSRC_EXT_REQ` | `DBG_MON_A27` |
| 30 | `JTMS` | 30 | `GPIO30` | `JTMS` | `DFD_TMS_XI` | `UDI_TMS_XI` | `MCU_SPM_TMS` | `CONN_MCU_TMS` | `CONN_MCU_AICE_TMSC` | - |
| 31 | `JTCK` | 31 | `GPIO31` | `JTCK` | `DFD_TCK_XI` | `UDI_TCK_XI` | `MCU_SPM_TCK` | `CONN_MCU_TCK` | `CONN_MCU_AICE_TCKC` | - |
| 32 | `JTDI` | 32 | `GPIO32` | `JTDI` | `DFD_TDI_XI` | `UDI_TDI_XI` | `MCU_SPM_TDI` | `CONN_MCU_TDI` | - | - |
| 33 | `JTDO` | 33 | `GPIO33` | `JTDO` | `DFD_TDO` | `UDI_TDO` | `MCU_SPM_TDO` | `CONN_MCU_TDO` | - | - |
| 34 | `JTRST` | 34 | `GPIO34` | `JTRST` | `DFD_NTRST_XI` | `UDI_NTRST_XI` | `MCU_SPM_NTRST` | `CONN_MCU_TRST_B` | - | - |
| 35 | `URXD0` | 35 | `GPIO35` | `URXD0` | `UTXD0` | - | - | - | - | `DSP_URXD0` |
| 36 | `UTXD0` | 36 | `GPIO36` | `UTXD0` | `URXD0` | - | - | - | - | `DSP_UTXD0` |
| 37 | `URXD1` | 37 | `GPIO37` | `URXD1` | `UTXD1` | `UCTS2` | `DVFSRC_EXT_REQ` | `CONN_UART0_RXD` | `I2S0_MCK` | `DSP_URXD0` |
| 38 | `UTXD1` | 38 | `GPIO38` | `UTXD1` | `URXD1` | `URTS2` | `ANT_SEL2` | `CONN_UART0_TXD` | `I2S1_MCK` | `DSP_UTXD0` |
| 39 | `URXD2` | 39 | `GPIO39` | `URXD2` | `UTXD2` | `UCTS1` | `IDDIG` | `CONN_MCU_DBGACK_N` | `I2S2_MCK` | `DSP_URXD0` |
| 40 | `UTXD2` | 40 | `GPIO40` | `UTXD2` | `URXD2` | `URTS1` | `USB_DRVVBUS` | `CONN_MCU_DBGI_N` | `I2S3_MCK` | `DSP_UTXD0` |
| 41 | `PWRAP_SPI0_MI` | 41 | `GPIO41` | `PWRAP_SPI0_MI` | `PWRAP_SPI0_MO` | - | - | - | - | - |
| 42 | `PWRAP_SPI0_MO` | 42 | `GPIO42` | `PWRAP_SPI0_MO` | `PWRAP_SPI0_MI` | - | - | - | - | - |
| 43 | `PWRAP_SPI0_CK` | 43 | `GPIO43` | `PWRAP_SPI0_CK` | - | - | - | - | - | - |
| 44 | `PWRAP_SPI0_CSN` | 44 | `GPIO44` | `PWRAP_SPI0_CSN` | - | - | - | - | - | - |
| 45 | `RTC32K_CK` | 45 | `GPIO45` | `RTC32K_CK` | - | - | - | - | - | - |
| 46 | `WATCHDOG` | 46 | `GPIO46` | `WATCHDOG` | - | - | - | - | - | - |
| 47 | `SRCLKENA0` | 47 | `GPIO47` | `SRCLKENA0` | `SRCLKENA1` | - | - | - | - | - |
| 48 | `SRCLKENA1` | 48 | `GPIO48` | `SRCLKENA1` | - | - | - | - | - | - |
| 49 | `AUD_CLK_MOSI` | 49 | `GPIO49` | `AUD_CLK_MOSI` | `AUD_CLK_MISO` | `I2S1_MCK` | - | - | - | - |
| 50 | `AUD_SYNC_MOSI` | 50 | `GPIO50` | `AUD_SYNC_MOSI` | `AUD_SYNC_MISO` | `I2S1_BCK` | - | - | - | - |
| 51 | `AUD_DAT_MOSI0` | 51 | `GPIO51` | `AUD_DAT_MOSI0` | `AUD_DAT_MISO0` | `I2S1_LRCK` | - | - | - | - |
| 52 | `AUD_DAT_MOSI1` | 52 | `GPIO52` | `AUD_DAT_MOSI1` | `AUD_DAT_MISO1` | `I2S1_DO` | - | - | - | - |
| 53 | `AUD_CLK_MISO` | 53 | `GPIO53` | `AUD_CLK_MISO` | `AUD_CLK_MOSI` | `I2S2_MCK` | - | - | - | - |
| 54 | `AUD_SYNC_MISO` | 54 | `GPIO54` | `AUD_SYNC_MISO` | `AUD_SYNC_MOSI` | `I2S2_BCK` | - | - | - | - |
| 55 | `AUD_DAT_MISO0` | 55 | `GPIO55` | `AUD_DAT_MISO0` | `AUD_DAT_MOSI0` | `I2S2_LRCK` | - | - | - | - |
| 56 | `AUD_DAT_MISO1` | 56 | `GPIO56` | `AUD_DAT_MISO1` | `AUD_DAT_MOSI1` | `I2S2_DI` | - | - | - | - |
| 57 | `SDA0` | 57 | `GPIO57` | `SDA0_0` | - | - | - | - | - | - |
| 58 | `SCL0` | 58 | `GPIO58` | `SCL0_0` | - | - | - | - | - | - |
| 59 | `SDA1` | 59 | `GPIO59` | `SDA1_0` | - | - | - | - | `USB_SDA` | `DBG_SDA` |
| 60 | `SCL1` | 60 | `GPIO60` | `SCL1_0` | - | - | - | - | `USB_SCL` | `DBG_SCL` |
| 61 | `SDA2` | 61 | `GPIO61` | `SDA2_0` | - | - | - | - | - | - |
| 62 | `SCL2` | 62 | `GPIO62` | `SCL2_0` | - | - | - | - | - | - |
| 63 | `SDA3` | 63 | `GPIO63` | `SDA3_0` | - | - | - | - | - | - |
| 64 | `SCL3` | 64 | `GPIO64` | `SCL3_0` | - | - | - | - | - | - |
| 65 | `CMMCLK0` | 65 | `GPIO65` | `CMMCLK0` | `CMMCLK1` | - | - | - | - | `DBG_MON_A28` |
| 66 | `CMMCLK1` | 66 | `GPIO66` | `CMMCLK1` | `CMMCLK0` | - | - | - | - | `DBG_MON_B2` |
| 67 | `CMPCLK` | 67 | `GPIO67` | `CMPCLK` | `ANT_SEL0` | - | `TDM_RX_BCK` | `I2S0_BCK` | - | `DBG_MON_B3` |
| 68 | `CMDAT0` | 68 | `GPIO68` | `CMDAT0` | `ANT_SEL1` | - | `TDM_RX_LRCK` | `I2S0_LRCK` | - | `DBG_MON_B4` |
| 69 | `CMDAT1` | 69 | `GPIO69` | `CMDAT1` | `ANT_SEL2` | `DVFSRC_EXT_REQ` | `TDM_RX_MCK` | `I2S0_MCK` | - | `DBG_MON_B5` |
| 70 | `CMDAT2` | 70 | `GPIO70` | `CMDAT2` | `ANT_SEL3` | - | `TDM_RX_DI` | `I2S0_DI` | - | `DBG_MON_B6` |
| 71 | `CMDAT3` | 71 | `GPIO71` | `CMDAT3` | `ANT_SEL4` | - | - | - | - | `DBG_MON_B7` |
| 72 | `CMDAT4` | 72 | `GPIO72` | `CMDAT4` | `ANT_SEL5` | - | - | `I2S3_BCK` | - | `DBG_MON_B8` |
| 73 | `CMDAT5` | 73 | `GPIO73` | `CMDAT5` | `ANT_SEL6` | - | - | `I2S3_LRCK` | - | `DBG_MON_B9` |
| 74 | `CMDAT6` | 74 | `GPIO74` | `CMDAT6` | `ANT_SEL7` | - | - | `I2S3_MCK` | - | `DBG_MON_B10` |
| 75 | `CMDAT7` | 75 | `GPIO75` | `CMDAT7` | - | - | - | `I2S3_DO` | - | `DBG_MON_B11` |
| 76 | `CMDAT8` | 76 | `GPIO76` | `CMDAT8` | - | - | - | `PCM_CLK` | - | `DBG_MON_A29` |
| 77 | `CMDAT9` | 77 | `GPIO77` | `CMDAT9` | - | - | - | `PCM_SYNC` | - | `DBG_MON_A30` |
| 78 | `CMHSYNC` | 78 | `GPIO78` | `CMHSYNC` | - | - | - | `PCM_RX` | - | `DBG_MON_A31` |
| 79 | `CMVSYNC` | 79 | `GPIO79` | `CMVSYNC` | - | - | - | `PCM_TX` | - | `DBG_MON_A32` |
| 80 | `MSDC2_CMD` | 80 | `GPIO80` | `MSDC2_CMD` | `TDM_TX_LRCK` | `UTXD1` | `DPI_D19` | `UDI_TMS_XI` | `ADSP_JTAG_TMS` | - |
| 81 | `MSDC2_CLK` | 81 | `GPIO81` | `MSDC2_CLK` | `TDM_TX_BCK` | `URXD1` | `DPI_D20` | `UDI_TCK_XI` | `ADSP_JTAG_TCK` | - |
| 82 | `MSDC2_DAT0` | 82 | `GPIO82` | `MSDC2_DAT0` | `TDM_TX_DATA0` | `UTXD2` | `DPI_D21` | `UDI_TDI_XI` | `ADSP_JTAG_TDI` | - |
| 83 | `MSDC2_DAT1` | 83 | `GPIO83` | `MSDC2_DAT1` | `TDM_TX_DATA1` | `URXD2` | `DPI_D22` | `UDI_TDO` | `ADSP_JTAG_TDO` | - |
| 84 | `MSDC2_DAT2` | 84 | `GPIO84` | `MSDC2_DAT2` | `TDM_TX_DATA2` | `PWM_A` | `DPI_D23` | `UDI_NTRST_XI` | `ADSP_JTAG_TRST` | - |
| 85 | `MSDC2_DAT3` | 85 | `GPIO85` | `MSDC2_DAT3` | `TDM_TX_DATA3` | `PWM_B` | - | `EXT_FRAME_SYNC` | - | - |
| 86 | `MSDC2_DSL` | 86 | `GPIO86` | `MSDC2_DSL` | `TDM_TX_MCK` | `PWM_C` | - | - | - | - |
| 87 | `MSDC1_CMD` | 87 | `GPIO87` | `MSDC1_CMD` | `CONN_MCU_AICE_TMSC` | `DFD_TMS_XI` | `APU_JTAG_TMS` | `MCU_SPM_TMS` | `CONN_DSP_JMS` | `ADSP_JTAG_TMS` |
| 88 | `MSDC1_CLK` | 88 | `GPIO88` | `MSDC1_CLK` | `CONN_MCU_AICE_TCKC` | `DFD_TCK_XI` | `APU_JTAG_TCK` | `MCU_SPM_TCK` | `CONN_DSP_JCK` | `ADSP_JTAG_TCK` |
| 89 | `MSDC1_DAT0` | 89 | `GPIO89` | `MSDC1_DAT0` | `PWM_C` | `DFD_TDI_XI` | `APU_JTAG_TDI` | `MCU_SPM_TDI` | `CONN_DSP_JDI` | `ADSP_JTAG_TDI` |
| 90 | `MSDC1_DAT1` | 90 | `GPIO90` | `MSDC1_DAT1` | `SPDIF_IN` | `DFD_TDO` | `APU_JTAG_TDO` | `MCU_SPM_TDO` | `CONN_DSP_JDO` | `ADSP_JTAG_TDO` |
| 91 | `MSDC1_DAT2` | 91 | `GPIO91` | `MSDC1_DAT2` | `SPDIF_OUT` | `DFD_NTRST_XI` | `APU_JTAG_TRST` | `MCU_SPM_NTRST` | `CONN_DSP_JINTP` | `ADSP_JTAG_TRST` |
| 92 | `MSDC1_DAT3` | 92 | `GPIO92` | `MSDC1_DAT3` | `IRRX` | `PWM_A` | - | - | - | - |
| 93 | `MSDC0_DAT7` | 93 | `GPIO93` | `MSDC0_DAT7` | `NLD7` | - | - | - | - | - |
| 94 | `MSDC0_DAT6` | 94 | `GPIO94` | `MSDC0_DAT6` | `NLD6` | - | - | - | - | - |
| 95 | `MSDC0_DAT5` | 95 | `GPIO95` | `MSDC0_DAT5` | `NLD4` | - | - | - | - | - |
| 96 | `MSDC0_DAT4` | 96 | `GPIO96` | `MSDC0_DAT4` | `NLD3` | - | - | - | - | - |
| 97 | `MSDC0_RSTB` | 97 | `GPIO97` | `MSDC0_RSTB` | `NLD0` | - | - | - | - | - |
| 98 | `MSDC0_CMD` | 98 | `GPIO98` | `MSDC0_CMD` | `NALE` | - | - | - | - | - |
| 99 | `MSDC0_CLK` | 99 | `GPIO99` | `MSDC0_CLK` | `NWEB` | - | - | - | - | - |
| 100 | `MSDC0_DAT3` | 100 | `GPIO100` | `MSDC0_DAT3` | `NLD1` | - | - | - | - | - |
| 101 | `MSDC0_DAT2` | 101 | `GPIO101` | `MSDC0_DAT2` | `NLD5` | - | - | - | - | - |
| 102 | `MSDC0_DAT1` | 102 | `GPIO102` | `MSDC0_DAT1` | `NDQS` | - | - | - | - | - |
| 103 | `MSDC0_DAT0` | 103 | `GPIO103` | `MSDC0_DAT0` | `NLD2` | - | - | - | - | - |
| 104 | `MSDC0_DSL` | 104 | `GPIO104` | `MSDC0_DSL` | - | - | - | - | - | - |
| 105 | `NCLE` | 105 | `GPIO105` | `NCLE` | `TDM_RX_MCK` | - | - | - | - | `DBG_MON_B12` |
| 106 | `NCEB1` | 106 | `GPIO106` | `NCEB1` | `TDM_RX_BCK` | - | - | - | - | `DBG_MON_B13` |
| 107 | `NCEB0` | 107 | `GPIO107` | `NCEB0` | `TDM_RX_LRCK` | - | - | - | - | `DBG_MON_B14` |
| 108 | `NREB` | 108 | `GPIO108` | `NREB` | `TDM_RX_DI` | - | - | - | - | `DBG_MON_B15` |
| 109 | `NRNB` | 109 | `GPIO109` | `NRNB` | `TSF_IN` | - | - | - | - | `DBG_MON_B16` |
| 110 | `PCM_CLK` | 110 | `GPIO110` | `PCM_CLK` | `I2S0_BCK` | `I2S3_BCK` | `SPDIF_IN` | `DPI_D15` | - | - |
| 111 | `PCM_SYNC` | 111 | `GPIO111` | `PCM_SYNC` | `I2S0_LRCK` | `I2S3_LRCK` | `SPDIF_OUT` | `DPI_D16` | - | - |
| 112 | `PCM_RX` | 112 | `GPIO112` | `PCM_RX` | `I2S0_DI` | `I2S3_MCK` | `IRRX` | `DPI_D17` | - | - |
| 113 | `PCM_TX` | 113 | `GPIO113` | `PCM_TX` | `I2S0_MCK` | `I2S3_DO` | `PWM_B` | `DPI_D18` | - | - |
| 114 | `I2S_DATA_IN` | 114 | `GPIO114` | `I2S0_DI` | `I2S1_DO` | `I2S2_DI` | `I2S3_DO` | `PWM_A` | `SPDIF_IN` | `DBG_MON_B17` |
| 115 | `I2S_LRCK` | 115 | `GPIO115` | `I2S0_LRCK` | `I2S1_LRCK` | `I2S2_LRCK` | `I2S3_LRCK` | `PWM_B` | `SPDIF_OUT` | `DBG_MON_B18` |
| 116 | `I2S_BCK` | 116 | `GPIO116` | `I2S0_BCK` | `I2S1_BCK` | `I2S2_BCK` | `I2S3_BCK` | `PWM_C` | `IRRX` | `DBG_MON_B19` |
| 117 | `DMIC0_CLK` | 117 | `GPIO117` | `DMIC0_CLK` | `I2S2_BCK` | - | - | - | - | `DBG_MON_B20` |
| 118 | `DMIC0_DAT0` | 118 | `GPIO118` | `DMIC0_DAT0` | `I2S2_DI` | - | - | - | - | `DBG_MON_B21` |
| 119 | `DMIC0_DAT1` | 119 | `GPIO119` | `DMIC0_DAT1` | `I2S2_LRCK` | - | - | - | - | `DBG_MON_B22` |
| 120 | `DMIC1_CLK` | 120 | `GPIO120` | `DMIC1_CLK` | `I2S2_MCK` | - | - | - | - | `DBG_MON_B23` |
| 121 | `DMIC1_DAT0` | 121 | `GPIO121` | `DMIC1_DAT0` | `I2S1_BCK` | - | - | - | - | `DBG_MON_B24` |
| 122 | `DMIC1_DAT1` | 122 | `GPIO122` | `DMIC1_DAT1` | `I2S1_LRCK` | - | - | - | - | `DBG_MON_B25` |
| 123 | `DMIC2_CLK` | 123 | `GPIO123` | `DMIC2_CLK` | `I2S1_MCK` | - | - | - | - | `DBG_MON_B26` |
| 124 | `DMIC2_DAT0` | 124 | `GPIO124` | `DMIC2_DAT0` | `I2S1_DO` | - | - | - | - | `DBG_MON_B27` |
| 125 | `DMIC2_DAT1` | 125 | `GPIO125` | `DMIC2_DAT1` | `TDM_RX_BCK` | - | - | - | - | `DBG_MON_B28` |
| 126 | `DMIC3_CLK` | 126 | `GPIO126` | `DMIC3_CLK` | `TDM_RX_LRCK` | - | - | - | - | - |
| 127 | `DMIC3_DAT0` | 127 | `GPIO127` | `DMIC3_DAT0` | `TDM_RX_DI` | - | - | - | - | - |
| 128 | `DMIC3_DAT1` | 128 | `GPIO128` | `DMIC3_DAT1` | `TDM_RX_MCK` | `VAD_CLK` | - | - | - | - |
| 129 | `TDM_TX_BCK` | 129 | `GPIO129` | `TDM_TX_BCK` | `I2S3_BCK` | `ckmon1_ck` | - | - | - | - |
| 130 | `TDM_TX_LRCK` | 130 | `GPIO130` | `TDM_TX_LRCK` | `I2S3_LRCK` | `ckmon2_ck` | - | - | - | - |
| 131 | `TDM_TX_MCK` | 131 | `GPIO131` | `TDM_TX_MCK` | `I2S3_MCK` | `ckmon3_ck` | - | - | - | - |
| 132 | `TDM_TX_DATA0` | 132 | `GPIO132` | `TDM_TX_DATA0` | `I2S3_DO` | `ckmon4_ck` | - | - | - | `DBG_MON_B29` |
| 133 | `TDM_TX_DATA1` | 133 | `GPIO133` | `TDM_TX_DATA1` | - | - | - | - | - | `DBG_MON_B30` |
| 134 | `TDM_TX_DATA2` | 134 | `GPIO134` | `TDM_TX_DATA2` | - | - | - | - | - | `DBG_MON_B31` |
| 135 | `TDM_TX_DATA3` | 135 | `GPIO135` | `TDM_TX_DATA3` | - | - | - | - | - | `DBG_MON_B32` |
| 136 | `CONN_TOP_CLK` | 136 | `GPIO136` | `CONN_TOP_CLK` | - | - | - | - | - | - |
| 137 | `CONN_TOP_DATA` | 137 | `GPIO137` | `CONN_TOP_DATA` | - | - | - | - | - | - |
| 138 | `CONN_HRST_B` | 138 | `GPIO138` | `CONN_HRST_B` | - | - | - | - | - | - |
| 139 | `CONN_WB_PTA` | 139 | `GPIO139` | `CONN_WB_PTA` | - | - | - | - | - | - |
| 140 | `CONN_BT_CLK` | 140 | `GPIO140` | `CONN_BT_CLK` | - | - | - | - | - | - |
| 141 | `CONN_BT_DATA` | 141 | `GPIO141` | `CONN_BT_DATA` | - | - | - | - | - | - |
| 142 | `CONN_WF_CTRL0` | 142 | `GPIO142` | `CONN_WF_CTRL0` | - | - | - | - | - | - |
| 143 | `CONN_WF_CTRL1` | 143 | `GPIO143` | `CONN_WF_CTRL1` | - | - | - | - | - | - |
| 144 | `CONN_WF_CTRL2` | 144 | `GPIO144` | `CONN_WF_CTRL2` | - | - | - | - | - | - |
| 145 | `TESTMODE` | 145 | `GPIO145` | - | - | - | - | - | - | - |
| 146 | `SYSRSTB` | 146 | `GPIO146` | - | - | - | - | - | - | - |
| 147 | `BIAS_MSDC0` | 147 | `GPIO147` | - | - | - | - | - | - | - |
| 148 | `BIAS_IO0` | 148 | `GPIO148` | - | - | - | - | - | - | - |
| 149 | `BIAS1_IO1` | 149 | `GPIO149` | - | - | - | - | - | - | - |
| 150 | `BIAS2_IO1` | 150 | `GPIO150` | - | - | - | - | - | - | - |
| 151 | `BIAS_DPI` | 151 | `GPIO151` | - | - | - | - | - | - | - |
| 152 | `BIAS_MSDC2` | 152 | `GPIO152` | - | - | - | - | - | - | - |
| 153 | `BIAS_IO2` | 153 | `GPIO153` | - | - | - | - | - | - | - |
| 154 | `BIAS_IO3` | 154 | `GPIO154` | - | - | - | - | - | - | - |
| 155 | `BIAS1_MSDC1` | 155 | `GPIO155` | - | - | - | - | - | - | - |
