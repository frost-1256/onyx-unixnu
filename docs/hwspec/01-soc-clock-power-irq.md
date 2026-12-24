# Volume 1: SoC コア・クロック・電源ドメイン・割り込み・タイマ・WDT・IOMMU レジスタリファレンス

対象 SoC: **MediaTek MT8168**（`APHW_CODE = 0x8168`、Mainline Linux では **MT8365** とレジスタ／クロック／SCPSYS／Pinctrl 完全互換）。
本書はベアメタル・独自 OS・BSD・Linux ドライバをゼロから実装する際に必要なレジスタオフセット、ビットフィールド、算出式、および初期化シーケンスを網羅する。

---

## 1.1 CPU・チップ識別・システムタイマ・TRNG・eFUSE

### 1.1.1 チップ識別レジスタ（`0x08000000`, RO）

| 物理アドレス | 名称 | 内容 |
| :---: | --- | --- |
| `0x08000000` | `APHW_CODE` | `0x00008168` (MT8168) |
| `0x08000004` | `APHW_SUBCODE` | ハードウェアサブコード |
| `0x08000008` | `APHW_VER` | ハードウェアリビジョン |
| `0x0800000C` | `APSW_VER` | ソフトウェアステップ（実機: `chip_ver[1]`） |

### 1.1.2 Cortex-A53 クラスタ & PSCI v1.1 / SMCCC v1.1

- **構成**: 4 × Arm Cortex-A53 r0p4 (`MIDR_EL1 = 0x410fd034`, `MPIDR_EL1` = `0x0, 0x1, 0x2, 0x3`)
- **ARMv8 Generic Timer**: `CNTFRQ_EL0 = 13,000,000` (13 MHz)、GICv3 PPI 30 (Non-Secure Physical Timer, Level Low)
- **セカンダリコア起動 (`PSCI_CPU_ON` SMC)**:
  - Conduit: `smc #0` (EL3 ATF @ `0x54601000` が処理)
  - `PSCI_VERSION` (`0x84000000`) → `0x00010001` (v1.1)
  - `CPU_ON` (64-bit: `0xC4000003`, `x1 = mpidr (1..3)`, `x2 = entry_phys`, `x3 = context_id`)
  - `CPU_SUSPEND` (64-bit: `0xC4000001`): `power_state` パラメータは `0x00010001` (`cpu-mcdi`), `0x01010001` (`cluster-mcdi`), `0x01010004` (`cluster-dpidle`)
  - `SYSTEM_OFF` (`0x84000008`) / `SYSTEM_RESET` (`0x84000009`) / `SYSTEM_SUSPEND` (`0xC400000E`) すべて実装済

### 1.1.3 MediaTek System Timer（`0x10017000`, 13 MHz, SPI 138 Level Low）

Deep Idle 中も停止しない常時稼働ダウンカウンタタイマ（`timer-mediatek.c` の `SYST`）。

| オフセット | 名称 | ビット定義 |
| :---: | --- | --- |
| `+0x40` | `SYST_CON` | `bit 0`: `SYST_CON_EN` (クロック有効化・カウント開始)<br>`bit 1`: `SYST_CON_IRQ_EN` (割り込み有効)<br>`bit 4`: `SYST_CON_IRQ_CLR` (割り込みクリア) |
| `+0x44` | `SYST_VAL` | 32-bit タイムアウトティック数（13 MHz 駆動、`SYST_CON_EN=1` の状態で書込するとカウントダウン開始） |

- **ワンショット設定手順**:
  1. `writel(SYST_CON_EN, base + 0x40)`
  2. `writel(ticks, base + 0x44)`
  3. `writel(SYST_CON_EN | SYST_CON_IRQ_EN, base + 0x40)`
- **割り込みクリア手順**:
  1. `writel(SYST_CON_EN, base + 0x40)`
  2. `writel(SYST_CON_EN | SYST_CON_IRQ_CLR, base + 0x40)`

### 1.1.4 ハードウェア乱数生成器 TRNG（`0x1020F000`, `mtk-rng`）

| オフセット | 名称 | ビット定義 |
| :---: | --- | --- |
| `+0x00` | `RNG_CTRL` | `bit 0`: `RNG_EN` (有効化)、`bit 31`: `RNG_READY` (1=乱数準備完了、ポーリング間隔 2 µs / 上限 60 µs) |
| `+0x08` | `RNG_DATA` | 32-bit 乱数出力（`RNG_READY=1` 確認後に読出） |

※ クロックゲートは `INFRACFG` の `CLK_IFR_TRNG` を有効化する必要がある。

### 1.1.5 eFUSE バンク（`0x11C50000`, RO）

直接 32-bit MMIO 読出可能（特別アンロック不要）。

| オフセット | 実機実測値 | 用途 |
| :---: | :---: | --- |
| `+0x000` / `+0x004` | `0x80000001` / `0x80030000` | チップ属性・セグメント |
| `+0x180`〜`+0x188` | `0x08e67479`, `0x7e5fb274`, `0x1f67fe74` | **サーマルキャリブレーションデータ 3 ワード**（Volume 3 の温度換算式で使用。ストック DTB の `0x580` ではなく **`0x180`** が正） |

---

## 1.2 割り込みコントローラ（GICv3 & `MT_SYSIRQ` 極性反転器）

### 1.2.1 GICv3（`0x0C000000`）
- `GICD`: `0x0C000000` (64 KiB) — 256 SPIs (INTID 32〜287)、`GICD_CTLR.DS=0` (Non-Secure Group 1 使用)
- `GICR`: CPU0 `0x0C080000`, CPU1 `0x0C0A0000`, CPU2 `0x0C0C0000`, CPU3 `0x0C0E0000`（各コア 128 KiB ストライド、16 PPIs）
- `ICC_*_EL1` システムレジスタインタフェース使用（`GICC 0x0C400000` は互換領域）

### 1.2.2 `MT_SYSIRQ` 極性反転器（`0x10200A80`, サイズ `0x20` = 256 bit）

GICv3 の SPI 入力は **Active-High (Level High) / Rising Edge** のみを受け付けるが、MediaTek SoC ペリフェラルの多くは **Active-Low (Level Low) / Falling Edge** で割り込みを出力する。そのため GIC の前段に 1 ビット/SPI の極性反転レジスタ `INTPOL` が挿入されている。

- **レジスタ計算式**（SPI 番号 `spi = 0..255`、すなわち GIC INTID `32 + spi`）:
  - ワードアドレス: `0x10200A80 + (spi / 32) * 4`
  - ビット位置: `BIT(spi % 32)`
- **極性設定ルール**:
  - `IRQ_TYPE_LEVEL_HIGH` または `IRQ_TYPE_EDGE_RISING` → 該当ビットを **`0`**（非反転）
  - `IRQ_TYPE_LEVEL_LOW` または `IRQ_TYPE_EDGE_FALLING` → 該当ビットを **`1`**（反転して GIC 側を High / Rising に設定）
- **ベアメタル移植時の最大の罠**: `INTPOL` を設定せずに GIC で SPI 割り込みを有効化すると、Active-Low 周辺機器（UART0, I2C0..3, MSDC0/1, USB, AFE, GPU, OVL, DSI 等）で割り込み嵐（IRQ storm）または不達が発生する。必ず `INTPOL` に `1` を書いた後、GIC の `GICD_ICFGR` には Level-High / Edge-Rising を設定すること。

---

## 1.3 TOPRGU Watchdog & SW リセットコントローラ（`0x10007000`）

すべての制御レジスタ書き込みには上位ビットに **マジックキー** が必須（キー不一致の書込はハードウェアが無視する）。

| オフセット | レジスタ名 | マジックキー / 主要ビット |
| :---: | --- | --- |
| `+0x00` | `WDT_MODE` | **キー `0x22000000`**<br>`bit 0`: `WDT_MODE_EN` (WDT有効)<br>`bit 1`: `EXT_POL` (0=Low, 1=High)<br>`bit 2`: `EXRST_EN` (外部リセット出力)<br>`bit 3`: `IRQ_EN` (リセットの代わりにIRQ)<br>`bit 4`: `AUTO_START`<br>`bit 6`: `DUAL_EN` (初回IRQ、2回目でリセット) |
| `+0x04` | `WDT_LENGTH` | **キー `0x00000008`** (bit 3..0)、`bits[15:5]`: タイムアウト値（最大 31 秒、`val = (ticks << 5) | 0x8`） |
| `+0x08` | `WDT_RST` | **`0x1971`** 書込でカウンタリロード（キック） |
| `+0x0C` | `WDT_STA` | リセット要因ステータス（RO） |
| `+0x14` | `WDT_SWRST` | **`0x1209`** 書込で即座に SoC フルソフトウェアリセット実行 |
| `+0x18` | `WDT_SWSYSRST` | **キー `0x88000000`**、`bits[14:0]`: **15 本のサブシステム SW リセット線**（`1`=アサート、`0`=デアサート。**bit 12 = CONNSYS MCU リセット**） |
| `+0x24` | `WDT_NONRST_REG2` | リセット跨ぎ保持用 32-bit レジスタ |
| `+0x40` | `WDT_DEBUG_CTL` | DDR Reserve Mode / デバッグ制御 |

- **ベアメタル起動直後の WDT 停止**: Preloader/LK/U-Boot は WDT を有効（60秒等）のまま遷移する場合がある。カーネル初期化で WDT を止めるには `writel(0x22000000, 0x10007000)`（または既存値 `& ~1 | 0x22000000`）を書き込む。
- **即座に再起動する最小コード**:
  ```c
  writel(0x22000000 | 0x04 | 0x01, 0x10007000); // EXRST_EN | EN
  writel(0x1209, 0x10007014);                   // WDT_SWRST
  ```

---

## 1.4 クロックコントローラ（APMIXEDSYS / TOPCKGEN / INFRACFG / PERICFG / Subsys）

### 1.4.1 APMIXEDSYS（`0x1000C000`）PLL 制御と周波数算出式

基準クロック $f_{\text{in}} = 26\text{ MHz}$ (`clk26m`)、VCO 動作範囲 $f_{\text{VCO}} \in [1500, 3800]\text{ MHz}$。

#### PLL 周波数算出式（`clk-pll.c`）
- 整数部ビット幅 `pcwibits = 8`、総ビット幅 `pcwbits`（標準 PLL = `22` → 小数部 `14` bit、APLL1/2 = `32` → 小数部 `24` bit）。
- ポスト分周比 $\text{postdiv} = 2^{\text{pd}}$（`pd = (CON1 >> 24) & 0x7`, $\text{pd} \in \{0,1,2,3,4\}$）。
- 出力周波数:
  $$f_{\text{out}} = \frac{f_{\text{in}} \times \text{PCW}}{\text{postdiv} \times 2^{\text{pcwbits} - 8}}$$
- 逆算（`f_out` から `PCW` 算出）:
  $$\text{PCW} = \left\lfloor \frac{f_{\text{out}} \times \text{postdiv} \times 2^{\text{pcwbits} - 8}}{26{,}000{,}000} \right\rfloor$$

#### 全 11 PLL レジスタ定義テーブル（ベース `0x1000C000`）

| PLL 名 | `CON0` (EN) | `PWR_CON0` | `CON1` (PD/PCW) | `pcwbits` | `EN_MASK` | `RST_BAR` / 備考 |
| --- | :---: | :---: | :---: | :---: | :---: | --- |
| `armpll` | `+0x30C` | `+0x318` | `+0x310` | 22 | `0x00000001` | `PLL_AO`、CPU 用（div_table: >1500M pd=0, >750M pd=1, >375M pd=2） |
| `mainpll` | `+0x228` | `+0x234` | `+0x22C` | 22 | `0xFF000001` | `RST_BAR = BIT(23)` (CON0)、1092 MHz 固定 |
| `univpll2` | `+0x208` | `+0x214` | `+0x20C` | 22 | `0xFF000001` | `RST_BAR = BIT(23)` (CON0)、1248 MHz 固定 |
| `mfgpll` | `+0x218` | `+0x224` | `+0x21C` | 22 | `0x00000001` | GPU 用（div_table: >1600M pd=0, >800M pd=1, >400M pd=2） |
| `msdcpll` | `+0x350` | `+0x35C` | `+0x354` | 22 | `0x00000001` | 400 MHz（eMMC/SD 用） |
| `mmpll` | `+0x330` | `+0x33C` | `+0x334` | 22 | `0x00000001` | 457 MHz（Display/MM 用） |
| `apll1` | `+0x31C` | `+0x32C` | PD `+0x320`, PCW `+0x324` | **32** | `0x00000001` | Tuner `+0x040`, Tuner EN `+0x00C` bit 0、180.6336 MHz |
| `apll2` | `+0x360` | `+0x370` | PD `+0x364`, PCW `+0x368` | **32** | `0x00000001` | Tuner `+0x04C`, Tuner EN `+0x00C` bit 5、196.608 MHz |
| `lvdspll` | `+0x374` | `+0x380` | `+0x378` | 22 | `0x00000001` | 300 MHz |
| `dsppll` | `+0x390` | `+0x39C` | `+0x394` | 22 | `0x00000001` | 600 MHz |
| `apupll` | `+0x3A0` | `+0x3AC` | `+0x3A4` | 22 | `0x00000001` | 624 MHz |

- **PLL パワーオン手順**:
  1. `PWR_CON0 |= BIT(0)` (`PLL_PWR_ON`) → 1 µs 待機
  2. `PWR_CON0 &= ~BIT(1)` (`PLL_ISO_EN` 解除) → 1 µs 待機
  3. `CON1` に `PCW | (pd << 24) | BIT(31)` (`PCW_CHG`) を書込
  4. `CON0 |= en_mask` → 20 µs 待機（ロック待ち）
  5. `HAVE_RST_BAR` 付き PLL は `CON0 |= BIT(23)`

### 1.4.2 TOPCKGEN（`0x10000000`）クロックマルチプレクサとゲート

- **Mux 制御方式 (`CLR/SET/UPD`)**: 各 `CLK_CFG_n` は 1 ワードに 4 つの 8-bit フィールド（`bits[7:0], [15:8], [23:16], [31:24]`）を持つ。各バイトの下位ビットが親選択、**bit 7 がゲート（1=停止, 0=稼働）**。
  - `CLK_CFG_n` (`+0x040 + n*0x10`), `SET` (`+4`), `CLR` (`+8`)、更新トリガ `CLK_CFG_UPDATE` (`+0x004`) / `CLK_CFG_UPDATE1` (`+0x008`) の該当ビットへ `1` 書込でグリッチレス切替。
- **TOPCKGEN ゲートレジスタ（`no_setclr`、bit=1 でゲート停止）**: `+0x000`, `+0x104`, `+0x320`

### 1.4.3 INFRACFG（`0x10001000`）・PERICFG（`0x10003000`）・サブシステム CG 極性一覧

> **重要（ゲート極性の違い）**: MediaTek のクロックゲートは「**Set/Clr 非反転（`setclr`: SET=1 で停止、CLR=1 で有効、STA=0 で有効）**」と「**反転（`setclr_inv`: SET=1 で有効、CLR=1 で停止、STA=1 で有効）**」がサブシステムごとに混在する。

| ブロック | ベースアドレス | STA オフセット | SET オフセット | CLR オフセット | 極性（クロック ON 操作） |
| --- | :---: | :---: | :---: | :---: | --- |
| `INFRACFG` CG0 (IFR2) | `0x10001000` | `+0x090` | `+0x080` | `+0x084` | **CLR に `1` 書込で ON** (`STA=0` が ON) |
| `INFRACFG` CG1 (IFR3) | `0x10001000` | `+0x094` | `+0x088` | `+0x08C` | **CLR に `1` 書込で ON** |
| `INFRACFG` CG2 (IFR4) | `0x10001000` | `+0x0AC` | `+0x0A4` | `+0x0A8` | **CLR に `1` 書込で ON** |
| `INFRACFG` CG3 (IFR5) | `0x10001000` | `+0x0C8` | `+0x0C0` | `+0x0C4` | **CLR に `1` 書込で ON** |
| `INFRACFG` CG4 (IFR6) | `0x10001000` | `+0x0D8` | `+0x0D0` | `+0x0D4` | **CLR に `1` 書込で ON** |
| `PERICFG` (`periaxi`) | `0x10003000` | `+0x20C` | `+0x20C` (RMW) | `+0x20C` (RMW) | bit 31 = `0` で ON |
| `MFG` CG0 / CG1 | `0x13000000` | `+0x000` / `+0x280` | `+0x004` / RMW | `+0x008` / RMW | **CLR に `1` 書込で ON** |
| `MMSYS` CG0 / CG1 | `0x14000000` | `+0x100` / `+0x110` | `+0x104` / `+0x114` | `+0x108` / `+0x118` | **CLR に `1` 書込で ON**（OVL0=CG0 bit7, RDMA0=bit10, COLOR=bit12, CCORR=bit13, AAL=bit14, GAMMA=bit15, DITHER=bit16, DSI0=bit17, RDMA1=bit18） |
| `IMGSYS/CAM` | `0x15000000` | `+0x000` | `+0x004` | `+0x008` | **CLR に `1` 書込で ON** |
| `VDECSYS` CG0 / CG1 | `0x16000000` | `+0x000` / `+0x008` | `+0x000` / `+0x008` | `+0x004` / `+0x00C` | **反転！SET に `1` 書込で ON** (`STA=1` が ON) |
| `VENCSYS` CG | `0x17000000` | `+0x000` | `+0x004` | `+0x008` | **反転！SET に `1` 書込で ON** (VENC=bit4, JPGENC=bit8) |
| `APU` CG | `0x19020000` | `+0x000` | `+0x004` | `+0x008` | **CLR に `1` 書込で ON** |

- **MCUCFG (`0x10200000`) CPU クロック選択**: `+0x7C0` (`bits[10:9]`, `mcu_bus_sel`) で `ARMPLL` 直結と中間クロック（`MAINPLL` 分周）を切替える。CPUFreq で `ARMPLL` 周波数を変更する際は、一時的に中間親へ退避 → `ARMPLL` 変更＆ロック待ち → `ARMPLL` へ復帰する手順が必須。

---

## 1.5 SCPSYS（`0x10006000`）電源ドメイン（MTCMOS）制御シーケンス

### 1.5.1 `PWR_CON` 共通ビット定義

| ビット | 名称 | 意味 |
| :---: | --- | --- |
| `bit 0` | `PWR_RST_B` | リセット解除（1=通常動作、0=リセット保持） |
| `bit 1` | `PWR_ISO` | 電源アイソレーション（1=遮断、0=接続） |
| `bit 2` | `PWR_ON` | 1次電源スイッチ ON |
| `bit 3` | `PWR_ON_2ND` | 2次電源スイッチ ON |
| `bit 4` | `PWR_CLK_DIS` | ドメインクロック遮断（1=遮断、0=供給） |
| `bits[15:8]` | `SRAM_PDN` | ドメイン内蔵 SRAM パワーダウン（ドメイン固有ビット幅） |
| `bits[21:12]` | `SRAM_PDN_ACK` | SRAM パワーダウン完了 ACK（RO） |

### 1.5.2 MT8365/MT8168 全 9 ドメインのレジスタ・バス保護設定

ステータス確認: `PWR_STATUS` (`0x10006180`) および `PWR_STATUS_2ND` (`0x10006184`) の両方で `sta_mask` が `1` になるまでポーリングする。

| ドメイン | `ctl_offs` | `sta_mask` | `sram_pdn` / `ack` | バス保護（`INFRACFG` / `INFRA_NAO` / `SMI`） |
| --- | :---: | :---: | :---: | --- |
| `mm` | `+0x30C` | `BIT(3)` | `BIT(8)` / `BIT(12)` | `TOPAXI_1` (`BIT(16)|BIT(17)`), `TOPAXI` (`BIT(1)|BIT(2)|BIT(6)|BIT(10)|BIT(11)`), `SI0_CTL(0x200)` `BIT(6)` ↔ `NAO(0x1020E000)+0x0` `BIT(24)`, `SI2_CTL(0x234)` `BIT(5)` ↔ `NAO+0x28` `BIT(14)` (`STRICT_BUS_PROTECTION`) |
| `venc` | `+0x304` | `BIT(21)` | `BIT(8)` / `BIT(12)` | `SMI_COMMON (0x14002000)` `CLAMP_EN` (`0x3C0`/`0x3C4`/`0x3C8`) `BIT(1)` |
| `audio` | `+0x314` | `BIT(24)` | `[12:8]` / `[17:13]` | `TOPAXI_1` (`BIT(27)|BIT(28)`) |
| `conn` | `+0x32C` | `BIT(1)` | なし (0) | `TOPAXI` (`BIT(13)|BIT(14)`), `TOPAXI_1` (`BIT(18)|BIT(21)`) |
| `mfg` | `+0x338` | `BIT(4)` | `[9:8]` / `[13:12]` | `TOPAXI` (`BIT(25)`, `BIT(21)|BIT(22)`) |
| `cam` | `+0x344` | `BIT(25)` | `[9:8]` / `[13:12]` | `TOPAXI_1` (`BIT(19)`), `SMI CLAMP BIT(2)`（親: `mm`） |
| `vdec` | `+0x370` | `BIT(31)` | `BIT(8)` / `BIT(12)` | `SMI CLAMP BIT(3)`（親: `mm`）※ベンダー 4.14 の clkdbg は `0x300` も参照 |
| `apu` | `+0x378` | `BIT(16)` | `[14:8]` / `[21:15]` | `TOPAXI_1` (`BIT(2)|BIT(20)`), `SMI CLAMP BIT(4)`（親: `mm`） |
| `dsp` | `+0x37C` | `BIT(17)` | `[11:8]` / `[15:12]` | `TOPAXI_1` (`BIT(24)|BIT(30)|BIT(31)`) |

- **`INFRACFG` バス保護レジスタ**: `TOPAXI_PROTECTEN_SET = 0x2A0`, `CLR = 0x2A4`, `STA1 = 0x228` / `TOPAXI_PROTECTEN_1_SET = 0x2A8`, `CLR = 0x2AC`, `STA1 = 0x258`
- **パワーオン厳密手順**:
  1. 親ドメインおよび基本クロックを有効化
  2. `PWR_CON |= PWR_ON` → `PWR_STATUS & sta_mask` 待ち
  3. `PWR_CON |= PWR_ON_2ND` → `PWR_STATUS_2ND & sta_mask` 待ち
  4. `PWR_CON &= ~PWR_CLK_DIS`
  5. `PWR_CON &= ~PWR_ISO`
  6. `PWR_CON |= PWR_RST_B`
  7. サブシスクロック有効化（`STRICT_BUS_PROTECTION` の `mm` はバス保護解除後に実施）
  8. `PWR_CON &= ~sram_pdn_bits` → `(PWR_CON & sram_pdn_ack_bits) == 0` 待ち
  9. バス保護解除（`CLR` レジスタへマスク書込 → `STA1` クリア待ち）

---

## 1.6 M4U マルチメディア IOMMU（`0x10205000`, SPI 102 Level Low）

M4U は Arm Short-Descriptor (ARMv7s 互換 32-bit 2段ページテーブル、ページサイズ 4 KiB / 64 KiB / 1 MiB / 16 MiB) を使用する。

### 1.6.1 M4U 主要レジスタ一覧

| オフセット | 名称 | ビット・役割 |
| :---: | --- | --- |
| `+0x000` | `REG_MMU_PT_BASE_ADDR` | 16 KiB アラインされた L1 ページテーブル物理ベースアドレス |
| `+0x020` | `REG_MMU_INVALIDATE` | `0x2` = `F_ALL_INVLD` (全 TLB 無効化)、`0x1` = `F_MMU_INV_RANGE` (範囲無効化) |
| `+0x024` / `+0x028` | `INVLD_START_A` / `END_A` | 範囲無効化の開始・終了 IOVA |
| `+0x038` | `REG_MMU_INV_SEL_GEN1` | MT8365/MT8168 の無効化対象選択（`BIT(0) | BIT(1)`） |
| `+0x048` | `REG_MMU_MISC_CTRL` | `BIT(1)|BIT(17)`: In-order write、`BIT(3)|BIT(19)`: Standard AXI mode |
| `+0x050` | `REG_MMU_DCM_DIS` | `BIT(8)`: DCM 無効化 |
| `+0x110` | `REG_MMU_CTRL_REG` | `bits[5:4]=2`: Translation Fault 時にプログラム済み保護 PA (`IVRP_PADDR`) へリダイレクト |
| `+0x114` | `REG_MMU_IVRP_PADDR` | フォールト時のダミー保護物理アドレス（4 KiB 確保領域） |
| `+0x120` | `REG_MMU_INT_CONTROL0` | 割り込み有効化（`bit 12`: `F_INT_CLR_BIT`） |
| `+0x124` | `REG_MMU_INT_MAIN_CONTROL` | メインフォールト割り込みマスク（`BIT(0)|BIT(7)` = Translation Fault） |
| `+0x12C` | `REG_MMU_CPE_DONE` | 範囲 TLB 無効化完了ポーリング（`bit 0 == 1` → `0` 書込でクリア） |
| `+0x134` | `REG_MMU_FAULT_ST1` | フォールト発生ユニット（MMU0 `[6:0]`, MMU1 `[13:7]`） |

### 1.6.2 SMI LARB のポート単位 IOMMU 有効化（`larb0..3`）
各 LARB（`0x14003000`, `0x17010000`, `0x15001000`, `0x16010000`）のオフセット **`+0x380 + 4 * port_id`** に `1` を書くとそのポートの M4U 変換が ON、`0` を書くと物理アドレスパススルーになる。
- **ベアメタル／独自 OS のヒント**: 独自 OS でディスプレイやカメラを最速で動かす場合、M4U を有効にせず（各 LARB の `+0x380 + 4*port` を `0` のまま）物理連続メモリをそのまま OVL0 / RDMA0 / CAMSV へ渡すことも可能。逆に M4U を有効にする場合は、LK がスキャンアウト中のフレームバッファ領域 `0xB7850000` (サイズ `0xBB8000`) を事前に 1:1 恒等マッピングしてから LARB0 port 0 (`OVL0`) を有効化すること（さもないと OVL0 の読込が即座に M4U フォールトを起こす）。
