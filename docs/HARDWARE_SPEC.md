# Amazon Fire HD 8 (2020 / 第10世代, `amazon-onyx`) ハードウェア詳細仕様書

本書は、Amazon Fire HD 8（2020年・第10世代、コードネーム `onyx`、型番 `KFONWI`）の実機ダンプ（Preloader / LK ログ、Linux 7.4 稼働時 `/proc`・`/sys`・`debugfs`・FDT、ベンダーレジスタダンプ、ストック DTB 群）および本リポジトリ（`onyx-linux` / `mainline` / `uboot` / `aports`）のソースコード・パッチ群に基づき、SoC 構成、物理メモリ／MMIO／割り込み／クロック／電源ドメイン、PMIC・サブ PMIC レジスタ、全ペリフェラル・GPIO・ピンマルチプレクス、ブートチェーン（BROM〜Preloader〜ATF/TEE〜LK〜U-Boot）、パーティション構造、およびドライバ・カーネル設定のすべてを体系化した技術仕様書である。

---

## ドライバ開発・独自 OS 移植向け 詳細リファレンスマニュアル（分冊 Volume 1〜5）

ベアメタル・独自カーネル・BSD・Rust OS などの移植や、データシートなしでドライバをゼロから実装する際に参照できる **全レジスタビット定義・算出式・DMA デスクリプタ・パネル初期化コマンド全列・移植レシピ・シリコンエラッタ集** を以下の 5 分冊に収録している。

| 分冊 | ファイル | 収録内容 |
| :---: | --- | --- |
| **Vol. 1** | [`docs/hwspec/01-soc-clock-power-irq.md`](docs/hwspec/01-soc-clock-power-irq.md) | SoC コア、PSCIv1.1 SMC、System Timer、TRNG、eFUSE、`MT_SYSIRQ` 極性反転器、TOPRGU マジックキー、APMIXEDSYS PLL 算出式、全クロックゲート極性（反転含む）、SCPSYS MTCMOS パワーオン手順・バス保護、M4U IOMMU & LARB 制御 |
| **Vol. 2** | [`docs/hwspec/02-pinctrl-gpio-pmic-subpmic.md`](docs/hwspec/02-pinctrl-gpio-pmic-subpmic.md) | Pinctrl/GPIO/EINT レジスタ算出式、**MT8365/MT8168 全 156 ピン完全マルチプレクス表**、PMIC Wrap WACS2 リード／ライト C 実装、MT6357 **全 32 レギュレータ完全アドレス＆電圧表**・RTC 書込トリガ・FGADC・AUXADC、MT6370 (`0x34`/`0x4E`) 全レジスタ |
| **Vol. 3** | [`docs/hwspec/03-bus-storage-usb-input-sensors.md`](docs/hwspec/03-bus-storage-usb-input-sensors.md) | UART0 高速ボーレート算出式 & APDMA、I2C `regs_v1` PIO/DMA 手順、MSDC0/1 eMMC HS400 / SD SDR104 レジスタ＆**GPD/BD DMA デスクリプタ構造体**、USB MTU3/xHCI IPPC 初期化、Keypad、Thermal 換算式、GT9110 / MC3416 / LTR-559 レジスタ |
| **Vol. 4** | [`docs/hwspec/04-display-gpu-media-audio-connsys.md`](docs/hwspec/04-display-gpu-media-audio-connsys.md) | Display MMSYS ルーティング・Mutex・OVL0 安全停止手順・GAMMA 角丸マスク・MIPI-TX0 PLL 算出式・DSI0 タイミング補正・**JD9365D & ILI9881C 全初期化コマンド列**、Mali-G52、AFE & 外部アンプ/ACCDET、ISP 3.0 SENINF/CAMSV & GC2375H、VCODEC/MM21、MT6631 Connsys EMI/WMT/BTIF |
| **Vol. 5** | [`docs/hwspec/05-bootchain-memory-porting-guide.md`](docs/hwspec/05-bootchain-memory-porting-guide.md) | **ベアメタル／独自 OS 移植ハンドブック**：LK/U-Boot 遷移直後の正確な HW 状態、最小 UART/FB/WDT/PSCI/GIC/ボタン/Fastboot コード、禁止メモリ領域、Boot Image v1 & トランポリン仕様、**実機で確認された 14 のハードウェア罠・エラッタ集** |
| **Memo** | [`docs/hwspec/unixnu-porting-memo.md`](docs/hwspec/unixnu-porting-memo.md) | **UniXNU (iOS 16.x / Darwin) 移植メモ**：`UniXNU-MT6768-common` / `Dracen-W/Mali-G52` / `UniXNU-merlinx` 流用方針と `amazon-onyx` 実機パラメータ対応表 |
| **Memo** | [`docs/hwspec/os-porting-ideas-memo.md`](docs/hwspec/os-porting-ideas-memo.md) | **各種 OS 移植検討メモ**：WoA (Windows 10 ARM64) / LiberNT / Windows RT・WP8.1 / Plan 9 (9front) / ChromeOS / Haiku / Redox / BSD の実機相性・壁・攻略法まとめ |

---

## 目次

1. [製品概要・システム構成・ボードリビジョン差分](#1-製品概要システム構成ボードリビジョン差分)
2. [SoC アーキテクチャ（MediaTek MT8168 / MT8365）](#2-soc-アーキテクチャmediatek-mt8168--mt8365)
3. [物理アドレスマップ・MMIO・割り込み・DMA・IOMMU](#3-物理アドレスマップmmio割り込みdmaiommu)
4. [クロック・リセット・電源ドメイン（SCPSYS）](#4-クロックリセット電源ドメインscpsys)
5. [電源管理・充電・バッテリー・サーマル仕様](#5-電源管理充電バッテリーサーマル仕様)
6. [ペリフェラル・サブシステム詳細仕様](#6-ペリフェラルサブシステム詳細仕様)
7. [GPIO・ピンマルチプレクス完全対応表](#7-gpioピンマルチプレクス完全対応表)
8. [ブートチェーン・ブートローダー・ストレージ・DRAM マップ](#8-ブートチェーンブートローダーストレージdram-マップ)
9. [Linux カーネル・ドライバ設定仕様とハードウェア固有制約](#9-linux-カーネルドライバ設定仕様とハードウェア固有制約)

---

## 1. 製品概要・システム構成・ボードリビジョン差分

### 1.1 デバイス識別情報

| 項目 | 仕様・実測値 |
| --- | --- |
| 製品名 | Amazon Fire HD 8 (10th Generation, 2020) / Fire HD 8 Plus |
| 型番 / コードネーム | `KFONWI` / `onyx` (`amazon,onyx-2g`, `amazon,onyx`) |
| 対象実機ボードリビジョン | `pvt1_1`（IDME `board_id`: `0058001410000020`、2 GiB RAM モデル） |
| SoC | MediaTek **MT8168**（ハードウェアコード `0x8168`、Mainline Linux では兄弟チップ **MT8365** とレジスタ／クロック／Pinctrl／電源ドメイン互換） |
| メイン PMIC | MediaTek **MT6357**（PMIC Wrap 接続、Chip ID `0x5721` / `mrv=1`） |
| サブ PMIC / 充電 / Type-C / 液晶電源 | MediaTek **MT6370**（I2C0 `0x34` メイン / `0x4e` TCPC、Chip ID `0xE7`） |
| 外部 DRAM Buck コンバータ | Richtek **RT5738 (MT6691)**（I2C0、LPDDR4 `VDD2` 1.125 V 供給） |
| 無線チップ (Connsys) | MediaTek **MT6631**（SoC 統合 / 内部 AXI + BTIF 接続、Wi-Fi 802.11a/b/g/n/ac + Bluetooth + GPS + FM） |
| DRAM | 2 GiB（無印）または 3 GiB（Plus）LPDDR4、Dual-Channel（CH0/CH1）、最大 1600 MHz (LPDDR4-3200) |
| 内蔵ストレージ | 32 GB（または 64 GB）eMMC 5.1（実機: SK Hynix `hB8aP>`、`manfid=0x90`, `oemid=0x014a`, HS400 200 MHz 8-bit） |
| 外部ストレージ | microSDXC スロット（UHS-I SDR104 200 MHz 4-bit 対応） |
| ディスプレイ | 8.0 インチ IPS 液晶、800 × 1280 (WXGA)、108 × 172 mm、MIPI DSI 4-lane |
| タッチパネル | Goodix **GT9110** 静電容量式タッチ（I2C1 `0x5d`、FW `4033`；ストック DTB には FocalTech `0x38` 定義あり） |
| バッテリー | Li-ion 1セル、公称 3.8 V / 設計容量 4561 mAh、終止充電電圧 4.27 V、最小設計電圧 3.40 V |

### 1.2 システム全体ブロック図

```text
                       +-------------------------------------------------------+
                       |             MediaTek MT8168 (MT8365互換)              |
                       |  Quad-Core Arm Cortex-A53 r0p4 (ARMv8.0-A, up to 2GHz)|
                       |  Arm Mali-G52 r1p0 MC1 (Bifrost, 450/560/800 MHz)     |
                       |  GICv3 | M4U IOMMU + SMI (LARB0..3) | ISP 3.0 | VCODEC|
                       +--+----+----+----+----+----+----+----+----+----+-------+
                          |    |    |    |    |    |    |    |    |    |
  +-----------------------+    |    |    |    |    |    |    |    |    +------------------+
  | PWRAP (SPI)                |I2C0|I2C1|I2C2|I2C3|DSI0|CSI0|MSDC|USB2| AXI/BTIF (Connsys)
  v                            v    v    v    v    v    v    v    v    v
+--------------------+  +--------+  |  +------+  +----+  |  +----+  |  +----------------+
| MediaTek MT6357    |  | MT6370 |  |  |MC3416|  |MUX |  |  |eMMC|  |  | MediaTek MT6631|
| - 5 Buck / 27 LDO  |  | (0x34) |  |  |(0x4c)|  |4/5 |  |  |HS400  |  | Wi-Fi (gen4m)  |
| - RTC (32k-less)   |  | Charger|  |  |LTR559|  |2x  |  |  |MSDC0  |  | BT (STP/H4)    |
| - Fuel Gauge (CAR) |  | WLED BL|  |  |(0x23)|  |GC23|  |  +----+  |  | GPS / FM       |
| - AUXADC / ACCDET  |  | DSV±6V |  |  +------+  |75H |  |  +----+  |  +----------------+
| - Audio Codec      |  | TCPC   |  |            |(17)|  |  |uSD |  |
| - PWR/VOL- Keys    |  | (0x4e) |  |            +----+  |  |SDR |  |  +----------------+
| - DCXO 26 MHz      |  +--------+  v                    v  |104 |  +->| USB-C (MTU3 +  |
+--------------------+  | RT5738 | +--------+      +------+ +----+     | xHCI + T-PHY + |
                        | (VDD2) | |GT9110  |      |800x  |            | NCP3902 OTG)   |
                        +--------+ |(0x5d)  |      |1280  |            +----------------+
                                   +--------+      |Panel |
                                                   +------+
```

### 1.3 ボードリビジョンおよびモデル間ハードウェア差分

ストック boot イメージに含まれるマルチ DTB（`proto`, `hvt`, `evt`, `dvt`, `pvt1_1`）および実機・Mainline ポートの検証結果から、以下の差分が確認されている。

| 項目 | Fire HD 8 (2020 無印・実機 `pvt1_1`) | Fire HD 8 Plus (`dvt` 3 GiB モデル) |
| --- | --- | --- |
| DRAM 容量 | 2 GiB (`0x40000000`〜`0xbfffffff`) | 3 GiB (`0x40000000`〜`0xffffffff`) |
| LK フレームバッファ位置 | `0xb7850000`（3面 × 4 MB ≒ `0xbb8000`〜`0xdb0000`） | `0xf7850000` |
| 搭載液晶パネル | Jadard **JD9365D** (FITI/TAH/TG/BOE, `lcd_id=0xd`) | Ilitek **ILI9881C** (KD/HSD, `vendor_id=7`) 等複数ベンダー |
| リアカメラ | GalaxyCore **GC2375H** (I2C3 `0x17`, 2 MP) | GalaxyCore **GC02M1** (I2C3 `0x10`, 2 MP) |
| フロントカメラ | GalaxyCore **GC2375H** (I2C3 `0x17`, 2 MP) | GalaxyCore **GC2375H** (I2C3 `0x17`, 2 MP) |
| ワイヤレス充電 (WPC) | なし（DTB 上は `disabled`） | Qi ワイヤレス充電対応（IDT P922x 系 WPC クーラー定義あり） |
| ボード ID 判定 | LK が IDME `board_id` から `version` プロパティ一致の DTB を選択 | 同左（`proto`, `hvt`, `evt`, `dvt`, `pvt1_1`） |

---

## 2. SoC アーキテクチャ（MediaTek MT8168 / MT8365）

### 2.1 チップ識別レジスタ（`0x08000000`）

ストックデバイスツリー（`chipid@08000000`）およびベンダーチップドライバ（`mtk_chip.c`）により、チップ識別レジスタは以下の 4 本（各 32-bit）にマッピングされる。

| 物理アドレス | レジスタ名 | 内容・役割 |
| --- | --- | --- |
| `0x08000000` | `APHW_CODE` | ハードウェアコード（`0x8168` = 33128） |
| `0x08000004` | `APHW_SUBCODE` | ハードウェアサブコード |
| `0x08000008` | `APHW_VER` | ハードウェアバージョン |
| `0x0800000C` | `APSW_VER` | ソフトウェア／ステップバージョン（Preloader 実測: `chip_ver[1]` = E2 相当） |

### 2.2 CPU コア・クラスタ仕様

| 項目 | 仕様・実測値 |
| --- | --- |
| アーキテクチャ | Armv8.0-A (AArch64 / AArch32 EL0 対応) |
| コア構成 | 4 × **Arm Cortex-A53**（シングルクラスタ SMP、`cpu@0`〜`cpu@3`） |
| MIDR_EL1 | `0x410fd034`（Implementer `0x41` Arm、Variant `0x0`、Part `0xd03` Cortex-A53、Revision `0x4` = **r0p4**） |
| CPU Features | `fp asimd evtstrm aes pmull sha1 sha2 crc32 cpuid`, PMUv3 |
| アーキテクチャタイマ | ARMv8 Generic Timer、周波数 **13.0 MHz**（`BogoMIPS: 26.00`、GIC PPI 割り込み） |
| 電源管理・起動方式 | **PSCI v1.1** / **SMCCC v1.1**（conduit: `smc`、EL3 ATF 実装、`SYSTEM_SUSPEND` 対応） |

#### CPUFreq 動作周波数・電圧テーブル（OPP Table, `mtk-cpufreq`）

全 4 コア共通ドメイン（`policy0: affected_cpus = 0 1 2 3`）。電圧供給は `VPROC`（MT6357 Buck）および `VSRAM_PROC`（MT6357 LDO、トラッキング供給）。ブートローダ（LK）終了時の初期状態は **1400 MHz / 0.800 V**。

| OPP Index | 周波数 (MHz) | VPROC 電圧 (mV) | 備考 |
| :---: | :---: | :---: | --- |
| 0 | 850 | 650.00 | 最小周波数 |
| 1 | 918 | 668.75 | |
| 2 | 987 | 687.50 | |
| 3 | 1056 | 706.25 | |
| 4 | 1125 | 725.00 | |
| 5 | 1216 | 750.00 | |
| 6 | 1308 | 775.00 | |
| 7 | 1400 | 800.00 | LK ブート時初期値 |
| 8 | 1466 | 825.00 | |
| 9 | 1533 | 850.00 | |
| 10 | 1633 | 887.50 | |
| 11 | 1700 | 912.50 | |
| 12 | 1767 | 937.50 | |
| 13 | 1834 | 962.50 | |
| 14 | 1917 | 993.75 | |
| 15 | 2001 | 1025.00 | 最大周波数（`armpll` 実測 2000.998 MHz） |

#### CPUIdle ステート（`psci-cpuidle`）

| State | 名称 | PSCI Suspend Param | Entry Latency | Exit Latency | Min Residency | 説明 |
| :---: | --- | :---: | :---: | :---: | :---: | --- |
| state0 | `WFI` | — | 1 µs | — | 1 µs | ARM `WFI` 命令 |
| state1 | `cpu-mcdi` | `0x00010001` | 300 µs | 200 µs | 1000 µs | コア単位パワーダウン |
| state2 | `cluster-mcdi` | `0x01010001` | 350 µs | 250 µs | 1200 µs | クラスタ単位パワーダウン |
| state3 | `cluster-dpidle` | `0x01010004` | 300 µs | 800 µs | 3300 µs | クラスタ Deep Idle |

### 2.3 GPU サブシステム（Arm Mali-G52）

| 項目 | 仕様・実測値 |
| --- | --- |
| IP コア | **Arm Mali-G52 r1p0 MC1**（Bifrost アーキテクチャ、シェーダコア 1 基） |
| MMIO ベース | `0x13040000` (サイズ `0x4000`)、MFG クロック制御 `0x13000000` (`mfgcfg`) |
| ハードウェア ID | `id=0x7402`, `major=0x1`, `minor=0x0`, `status=0x0` |
| 機能レジスタ（実測） | `features=0x00000df7`, `issues=0x00000400`, `L2=0x07110206`, `Shader=0x00000003`, `Tiler=0x00000209`, `Mem=0x1`, `MMU=0x00002823`, `AS=0xff`, `JS=0x7`, `shader_present=0x1`, `l2_present=0x1` |
| 割り込み (MT_SYSIRQ) | Job: SPI 203, MMU: SPI 202, GPU: SPI 201（DT上第4割り込み SPI 204） |
| 電源ドメイン / 電源レール | `MFG` (`PWR_CON 0x10006338`) / `mt6357_vcore_reg` |
| ドライバ | Mainline: `panfrost` (Mesa Panfrost OpenGL ES) / ストック 4.14: Arm Mali kbase r16p0 |
| Devfreq OPP テーブル | **450 MHz**, **560 MHz**, **800 MHz**（ガバナー `simple_ondemand`, ポーリング 50 ms） |

> **ハードウェア電圧制約（VCORE 固定 0.80 V）**: ストックテーブル上では GPU OPP 450/560/800 MHz はそれぞれ 0.65 / 0.70 / 0.80 V だが、`VCORE` は SoC 全体（MM 457 MHz、DRAM 最高速動作）と共有されている。Mainline Linux には DRAM/MM DVFS がないため、`panfrost` が 450 MHz 時に `VCORE` を 0.65 V へ下げるとシステムが不安定化する。そのため Mainline DTS では `mt6357_vcore_reg` および全 GPU OPP を **800 mV 固定** としている。

### 2.4 DRAM コントローラ（DRAMC / EMI）

Preloader 実測ログ（`hwspec/boot/pl.txt`）より、実機の DRAM 構成およびキャリブレーション設定は以下の通り。

| 項目 | 仕様・実測値 |
| --- | --- |
| メモリ規格 | **LPDDR4** Dual-Channel（`CH0` + `CH1`、各 Single Rank `RK0`） |
| 容量構成 | 2 GiB (`0x80000000` bytes、物理ベース `0x40000000`〜`0xbfffffff`)、`CUSTOM_CONFIG_MAX_DRAM_SIZE = 0xC0000000` (3 GiB) |
| EMI 設定 | `(8)+(8) setting`, `EMI_CONA = 0xF050F154` |
| 動作周波数ステップ（DVFS Shuffle） | `SHU2`: **800 MHz** (`VCORE` step 25) / `SHU1`: **1333 MHz** (step 37) / `SHU0`: **1600 MHz** (step 45, 0.800 V) |
| DRAM 電源 | `VDD2 = 1.125 V`（外部 Richtek RT5738 / MT6691 供給）、`VCORE = 0.800 V` |
| キャリブレーション保存先 | eMMC `boot_para` パーティション（`0x03680000`、`FAST_K` 高速キャリブレーション対応） |
| 有効化ランタイム機能 | TX/RX Tracking, HW Gating, Dummy Read for Tracking, Lowpower DCM, Impedance Tracking, Temp Sensor, Per-Bank Refresh, HW Save for SR, Read ODT Tracking, DQS Precalc for DVFS |

---

## 3. 物理アドレスマップ・MMIO・割り込み・DMA・IOMMU

### 3.1 SoC MMIO 物理アドレス空間マップ

ライブ FDT（`hwspec/live/fdt.dtb`）、`/proc/iomem`、およびストック DTB から抽出した全ペリフェラルレジスタベースアドレス一覧。

| 物理アドレス | サイズ | デバイス / ブロック名 | Compatible / ドライバ | 状態 |
| --- | :---: | --- | --- | :---: |
| `0x08000000` | `0x10` | Chip ID (`APHW_CODE/SUBCODE/VER/SW_VER`) | `mediatek,chipid` | 常駐 |
| `0x0C000000` | `0x10000` | GICv3 Distributor (`GICD`) | `arm,gic-v3` | 有効 |
| `0x0C080000` | `0x80000` | GICv3 Redistributor (`GICR` CPU0..3: `+0/+20k/+40k/+60k`) | `arm,gic-v3` | 有効 |
| `0x0C400000` | `0x2000` | GICv3 CPU Interface (`GICC`) | `arm,gic-v3` | 有効 |
| `0x0C410000` | `0x1000` | GICv3 Hypervisor (`GICH`) | `arm,gic-v3` | 有効 |
| `0x0C420000` | `0x2000` | GICv3 Virtual CPU (`GICV`) | `arm,gic-v3` | 有効 |
| `0x10000000` | `0x1000` | `topckgen` (Top Clock Generator) | `mediatek,mt8365-topckgen` | 有効 |
| `0x10001000` | `0x1000` | `infracfg` (Infra Bus & Clock/Reset) | `mediatek,mt8365-infracfg` | 有効 |
| `0x10003000` | `0x1000` | `pericfg` (Peripheral Config) | `mediatek,mt8365-pericfg` | 有効 |
| `0x10005000` | `0x1000` | `syscfg-pctl` (IOCFG / Pin Config) | `mediatek,mt8365-syscfg` | 有効 |
| `0x10006000` | `0x1000` | `scpsys` (SPM / MTCMOS Power Controller) | `mediatek,mt8365-scpsys` | 有効 |
| `0x10007000` | `0x100` | `toprgu` / Watchdog & SW Reset (15 lines) | `mediatek,mt8365-wdt` | 有効 |
| `0x10009000` | `0x1000` | eFUSE Controller (BROM 参照ベース) | BROM/PL 制御 | — |
| `0x1000A000` | `0x1000` | SEJ (Security Engine / AES) | BROM/TEE 暗号エンジン | — |
| `0x1000B000` | `0x1000` | `pinctrl` / GPIO / EINT (156 pins) | `mediatek,mt8365-pinctrl` | 有効 |
| `0x1000C000` | `0x1000` | `apmixedsys` (PLL Controllers) | `mediatek,mt8365-apmixedsys` | 有効 |
| `0x1000D000` | `0x1000` | `pwrap` (PMIC Wrapper SPI Bridge → MT6357) | `mediatek,mt8365-pwrap` | 有効 |
| `0x10010000` | `0x1000` | `keypad` (SoC Key Matrix, 1×1 Vol+) | `mediatek,mt8365-keypad` | 有効 |
| `0x10011C00` | — | SRAMROM Secure Config | Preloader/TZ 設定 | — |
| `0x10017000` | `0x100` | `systimer` (System Timer, 13 MHz) | `mediatek,mt8365-systimer` | 有効 |
| `0x10200000` | `0x2000` | `mcucfg` (CPU Cluster Config & Mux) | `mediatek,mt8365-mcucfg` | 有効 |
| `0x10200A80` | `0x20` | `sysirq` (IRQ Polarity Inverter `MT_SYSIRQ`) | `mediatek,mt8365-sysirq` | 有効 |
| `0x10205000` | `0x1000` | `iommu` (M4U Multimedia IOMMU) | `mediatek,mt8365-m4u` | 有効 |
| `0x1020E000` | `0x1000` | `infracfg-nao` (Infra Non-AO) | `mediatek,mt8365-infracfg-nao` | 有効 |
| `0x1020F000` | `0x100` | `rng` (Hardware TRNG) | `mediatek,mt8365-rng` | 有効 |
| `0x1023C000` | `0x4000` | `gce` / Mailbox (CMDQ Display/MM) | `mediatek,mt8365-gce` | 有効 |
| `0x10241000` | `0x1000` | GCPU (Crypto Engine) | BROM/TEE | — |
| `0x11000080` | `0x200` | I2C0..3 APDMA Channels (`+0x80` 刻み×4) | `i2c-mt65xx` DMA | 有効 |
| `0x11000280` | `0x400` | UART / BTIF APDMA Channels (6ch UART + 2ch BTIF) | `mediatek,mt8365-uart-dma` | 有効 |
| `0x11001000` | `0x1000` | `auxadc` (SoC AUXADC, Thermal 経由参照) | `mediatek,mt8365-auxadc` | 参照用 |
| `0x11002000` | `0x1000` | `uart0` (Console / ATF / PL / LK UART, 921600 bps) | `mediatek,mt8365-uart` | 有効 |
| `0x11003000` | `0x1000` | `uart1` | `mediatek,mt8365-uart` | 無効 |
| `0x11004000` | `0x1000` | `uart2` | `mediatek,mt8365-uart` | 無効 |
| `0x11006000` | `0x1000` | `pwm` (General PWM, 3 channels) | `mediatek,mt8365-pwm` | 有効 |
| `0x11007000` | `0xA0` | `i2c0` (MT6370 `0x34`/`0x4e`, RT5738) | `mediatek,mt8365-i2c` | 有効 |
| `0x11008000` | `0xA0` | `i2c1` (Goodix GT9110 Touch `0x5d`) | `mediatek,mt8365-i2c` | 有効 |
| `0x11009000` | `0xA0` | `i2c2` (LTR-559 `0x23`, MC3416 `0x4c`) | `mediatek,mt8365-i2c` | 有効 |
| `0x1100A000` | `0x100` | `spi0` | `mediatek,mt8365-spi` | 無効 |
| `0x1100B000` | `0x1000` | `thermal` (CPU Thermal Controller) | `mediatek,mt8365-thermal` | 有効 |
| `0x1100C000` | `0x1000` | `btif` (Connsys BTIF + DMA `0x11000480`/`0x500`) | `mediatek,btif` | 有効 |
| `0x1100E000` | `0x1000` | `disp-pwm` (Display PWM, 1 channel) | `mediatek,mt8365-disp-pwm` | 有効 |
| `0x1100F000` | `0xA0` | `i2c3` (Cameras via pinctrl-mux → I2C4/5) | `mediatek,mt8365-i2c` | 有効 |
| `0x11200000` | `0x1000` | `usb_host` (xHCI Host MAC) | `mediatek,mt8365-xhci` | 有効 |
| `0x11201000` | `0x2E00` | `ssusb` (MTU3 Dual-Role MAC) | `mediatek,mt8365-mtu3` | 有効 |
| `0x11203E00` | `0x100` | `ssusb` IPPC (IP Power & Clock Control) | `mediatek,mt8365-mtu3` | 有効 |
| `0x11220000` | `0x1000` | `afe` (Audio Front End Controller) | `mediatek,mt8365-afe-pcm` | 有効 |
| `0x11230000` | `0x1000` | `mmc0` (MSDC0 eMMC + TOP `0x11CD0000`) | `mediatek,mt8365-mmc` | 有効 |
| `0x11240000` | `0x1000` | `mmc1` (MSDC1 microSD + TOP `0x11C90000`) | `mediatek,mt8365-mmc` | 有効 |
| `0x11250000` | `0x1000` | `mmc2` (MSDC2 SDIO + TOP `0x11C60000`) | `mediatek,mt8365-mmc` | 無効 |
| `0x112A0000` | `0x1000` | `ethernet` (GMAC) | `mediatek,mt8365-eth` | 無効 |
| `0x11C00000` | `0x800` | `dsi-phy` (MIPI TX0 D-PHY) | `mediatek,mt8365-mipi-tx` | 有効 |
| `0x11C10000` | `0x2000` | `mipi-csi0` (MIPI CSI0 / CSI0B RX PHY) | `mediatek,mt8365-csi-rx` | 有効 |
| `0x11C12000` | `0x2000` | `mipi-csi1` (MIPI CSI1 RX PHY) | `mediatek,mt8365-csi-rx` | 無効 |
| `0x11C50000` | `0x1000` | `efuse` (eFUSE Data Bank / Thermal Calib `0x180`) | `mediatek,mt8365-efuse` | 有効 |
| `0x11CC0000` | `0x400` | `u2port0` (USB T-PHY Port 0) | `mediatek,mt8365-tphy` | 有効 |
| `0x11CC1000` | `0x400` | `u2port1` (USB T-PHY Port 1) | `mediatek,mt8365-tphy` | 有効 |
| `0x13000000` | `0x1000` | `mfgcfg` (GPU Clock Gate) | `mediatek,mt8365-mfgcfg` | 有効 |
| `0x13040000` | `0x4000` | `gpu` (Arm Mali-G52 MC1) | `arm,mali-g52` | 有効 |
| `0x14000000` | `0x1000` | `mmsys` (Display Routing & MM Clock) | `mediatek,mt8365-mmsys` | 有効 |
| `0x14001000` | `0x1000` | `disp-mutex` (DDP Frame Sync Mutex) | `mediatek,mt8365-disp-mutex` | 有効 |
| `0x14002000` | `0x1000` | `smi-common` (SMI Bus Arbiter) | `mediatek,mt8365-smi-common` | 有効 |
| `0x14003000` | `0x1000` | `larb0` (Display / MDP / APU Local Arbiter) | `mediatek,mt8365-smi-larb` | 有効 |
| `0x1400B000` | `0x1000` | `ovl0` (Display Overlay Engine, 4 layers) | `mediatek,mt8365-disp-ovl` | 有効 |
| `0x1400D000` | `0x1000` | `rdma0` (Display Read DMA 0) | `mediatek,mt8365-disp-rdma` | 有効 |
| `0x1400F000` | `0x1000` | `color0` (Display Color Enhancement) | `mediatek,mt8365-disp-color` | 有効 |
| `0x14010000` | `0x1000` | `ccorr0` (Color Correction Matrix) | `mediatek,mt8365-disp-ccorr` | 有効 |
| `0x14011000` | `0x1000` | `aal0` (Adaptive Ambient Light) | `mediatek,mt8365-disp-aal` | 有効 |
| `0x14012000` | `0x1000` | `gamma0` (Display Gamma LUT + Corner Mask) | `mediatek,mt8365-disp-gamma` | 有効 |
| `0x14013000` | `0x1000` | `dither0` (Display Dither) | `mediatek,mt8365-disp-dither` | 有効 |
| `0x14014000` | `0x1000` | `dsi0` (MIPI DSI0 Host Controller) | `mediatek,mt8365-dsi` | 有効 |
| `0x14016000` | `0x1000` | `rdma1` (Display Read DMA 1) | `mediatek,mt8365-disp-rdma` | 有効 |
| `0x14018000` | `0x1000` | `dpi0` (Parallel DPI Output) | `mediatek,mt8365-dpi` | 無効 |
| `0x15000000` | `0x1000` | `imgsys` / `camsys` (Camera Clocks) | `mediatek,mt8365-imgsys` | 有効 |
| `0x15001000` | `0x1000` | `larb2` (ISP / Camera Local Arbiter) | `mediatek,mt8365-smi-larb` | 有効 |
| `0x15040000` | `0x6000` | `seninf` (Sensor Interface, ISP 3.0) | `mediatek,mt8365-seninf` | 有効 |
| `0x15050000` | 分割 | `camsv1` (`15050000+40`, `15050208+20`, `15050400+100`) | `mediatek,mt8365-camsv` | 有効 |
| `0x15050800` | 分割 | `camsv2` (`15050800+40`, `15050228+20`, `15050c00+100`) | `mediatek,mt8365-camsv` | 有効 |
| `0x16000000` | `0x1000` / `0x40000` | `vdecsys` & `vcu` (VDEC Clock & VCU Region) | `mediatek,mt8365-vdecsys` / `vcu` | 有効 |
| `0x16010000` | `0x1000` | `larb3` (VDEC Local Arbiter) | `mediatek,mt8365-smi-larb` | 有効 |
| `0x16025000` | `0x1000` | `vcodec-dec` (Video Decoder Core) | `mediatek,mt8365-vcodec-dec` | 有効 |
| `0x17000000` | `0x1000` | `vencsys` (VENC Clock Gate) | `mediatek,mt8365-vencsys` | 有効 |
| `0x17010000` | `0x1000` | `larb1` (VENC / JPEG Local Arbiter) | `mediatek,mt8365-smi-larb` | 有効 |
| `0x17020000` | `0x1000` | `vcodec-enc` (Video Encoder Core) | `mediatek,mt8365-vcodec-enc` | 有効 |
| `0x18000000` | `0x100000` | `wifi` (MT6631 Connsys AXI-BUS Window) | `mediatek,wifi` | 有効 |
| `0x18002000` | 複数領域 | `consys` (Connsys MCU / Host CSR / WMT) | `mediatek,mt8168-consys` | 有効 |
| `0x19020000` | `0x1000` | `apu` (APU Clock Controller) | `mediatek,mt8365-apu` | 有効 |

### 3.2 割り込みアーキテクチャと完全割り込みマップ

GICv3（SPI 256 本、PPI 16 本、Split EOI/Deactivate、`GICD_CTLR.DS=0`, `SCR_EL3.FIQ=1`）の下に、MediaTek 極性反転器 `MT_SYSIRQ` (`0x10200a80`)、GPIO 外部割り込み `mt-eint` (`0x1000b000`)、PMIC 割り込み `mt6358-irq`、およびサブ PMIC 割り込み `mt6370-irqs` の 4 階層割り込みドメインが構成される。

#### SoC SPI 割り込み（`MT_SYSIRQ` → `GICv3`）

| SPI 番号 | トリガ | デバイス / 機能 | 備考 |
| :---: | :---: | --- | --- |
| 16 | Level Low | `11201000.usb` (MTU3) | USB Dual-Role |
| 22 | Level Low | `1100b000.thermal` | CPU サーマルコントローラ |
| 23 | Level Low | `11230000.mmc` (MSDC0) | eMMC |
| 24 | Level Low | `11240000.mmc` (MSDC1) | microSD |
| 28 | Level Low | `11007000.i2c` (I2C0) | MT6370, RT5738 |
| 29 | Level Low | `11008000.i2c` (I2C1) | Goodix GT9110 |
| 30 | Level Low | `11009000.i2c` (I2C2) | LTR-559, MC3416 |
| 31 | Level Low | `1100f000.i2c` (I2C3) | Cameras |
| 35 | Level Low | `11002000.serial` (UART0) | コンソール UART |
| 45〜48, 51, 52 | Level Low | `11000280.dma-controller` | UART APDMA 6ch |
| 49, 50 | Level Low | `1100c000.btif` | BTIF TX / RX DMA |
| 56 | Level Low | `1100c000.btif` | BTIF 本体 |
| 67 | Level Low | `11200000.usb` (xHCI) | USB Host |
| 76 | Level Low | `11006000.pwm` | 汎用 PWM |
| 83 | Edge Falling | `10007000.toprgu` | Watchdog / RGU（ストック DTB） |
| 97 | Level Low | `11220000.audio-controller` | AFE (`Afe_ISR_Handle`) |
| 98 | Level Low | `1023c000.mailbox` | GCE / CMDQ |
| 102 | Level Low | `10205000.iommu` | M4U Fault IRQ |
| 115 | Level High | `1000b000.pinctrl` | `mt-eint` 親割り込み |
| 123 | Level High | `1000d000.pwrap` | PMIC Wrap エラー／完了 |
| 124 | Edge Falling | `10010000.keypad` | SoC Keypad (Vol+) |
| 138 | Level Low | `10017000.timer` | MediaTek System Timer |
| 154 | Level Low | `14001000.mutex` | DISP Mutex |
| 161 | Level Low | `1400b000.ovl` | DISP OVL0 |
| 162 | Level Low | `1400d000.rdma` | DISP RDMA0 |
| 164〜168 | Level Low | `color0`/`ccorr0`/`aal0`/`gamma0`/`dither0` | DDP パイプライン各ブロック |
| 169 | Level Low | `14014000.dsi` | MIPI DSI0 |
| 174 | Level Low | `17020000.video-codec` | VENC |
| 177 | Level Low | `16025000.video-codec` | VDEC |
| 186, 187 | Level Low | `15050000.camsv`, `15050800.camsv` | ISP CAMSV0 / CAMSV1 |
| 195 | Level Low | `14016000.rdma` | DISP RDMA1 |
| 201, 202, 203, 204 | Level Low | `13040000.gpu` | Mali-G52 GPU / MMU / Job |
| 210 | Level Low | `15040000.seninf` | Camera SENINF |
| 211 | Level Low | `18002000.consys` | `BTIF_WAKEUP_IRQ` (Connsys) |
| 212 | Level Low | `18000000.wifi` | `wlan0` (MT6631 Wi-Fi) |
| 213, 214 | Level Low / Edge Rising | `18002000.consys` | Connsys WDT / 補助割り込み |
| 221 (`0xdd`) | Edge Rising | `atf_logger` | ATF ログ割り込み（Preloader: `atf_irq_num=281` → GIC INTID 281 = SPI 249 系統） |

#### 下位割り込みコントローラ（EINT / MT6357 / MT6370）

| ドメイン | 番号 | トリガ | 接続先・機能 |
| --- | :---: | :---: | --- |
| `mt-eint` | 5 | Edge | Goodix GT9110 タッチスクリーン (`1-005d`) |
| `mt-eint` | 7 | Edge | microSD カード検出 (`11240000.mmc cd`) |
| `mt-eint` | 9 | Edge | マグネットカバー Hall センサ (`Lid`, `SW_LID`, Wakeup対応) |
| `mt-eint` | 10 | Edge Falling | Lite-On LTR-559 光／近接センサ (`ltr501_thresh_event`) |
| `mt-eint` | 12 | Level Low | MT6370 メイン割り込み (`mt6370-irqs`) |
| `mt-eint` | 13 | Level Low | MT6370 USB Type-C TCPC (`mt6370-tcpc`) |
| `mt-eint` | 145 | Level High | MT6357 PMIC 親割り込み (`mt6358-irq`) |
| `mt6358-irq` | 48, 49, 50, 51 | Edge | `mtk-pmic-keys`（PWRKEY 押下/解放、HOMEKEY(Vol-) 押下/解放） |
| `mt6358-irq` | 64 | Edge | `mt6397-rtc`（RTC アラーム、サスペンド起床対応） |
| `mt6358-irq` | 134 | Edge | `mt6357-accdet`（ヘッドセットジャック挿抜検出） |
| `mt6370-irqs` | 6, 48, 68 | Edge | `mt6370-charger` (`mivr`, `attach_i`, `uvp_d_evt`) |
| `mt6370-irqs` | 103, 123〜127 | Edge | `mt6370-regulator` (`ldo_oc`, `db_vneg/vpos/vbst_ocp`, `db_vneg/vpos_scp`) |

### 3.3 M4U IOMMU および SMI LARB 構成

マルチメディア系 DMA マスタはすべて `10205000.iommu`（M4U, ページサイズ 4K / 64K / 1M / 16M, 単一 IOMMU グループ `iommu_group 0`）と `14002000.smi`（SMI Common）配下の 4 つの LARB を経由して DRAM へアクセスする。

| LARB ID | 物理アドレス | 電源ドメイン | 接続モジュールと主要 M4U ポート ID (`MTK_M4U_ID(larb, port)`) |
| :---: | :---: | :---: | --- |
| **LARB0** | `0x14003000` | `mm` | `0`: DISP_OVL0, `1`: DISP_OVL0_2L, `2`: DISP_RDMA0, `3`: DISP_WDMA0, `4`: DISP_RDMA1, `5..8`: MDP, `10..11`: APU |
| **LARB1** | `0x17010000` | `venc` | `32..38` (port 0..6), `45..50` (port 13..18): VENC (`RCPU`, `REC`, `BSDMA`, `COMV`, `NBM`, `LUMA/CHROMA`), `39..44`: JPEG |
| **LARB2** | `0x15001000` | `cam` | `64..68` (port 0..4): ISP IMGO/RRZO/AAO, **`69` (port 5): CAM_SV0**, **`70` (port 6): CAM_SV1**, `71..87`: ISP/WPE/FD |
| **LARB3** | `0x16010000` | `vdec` | `96..106` (port 0..10): VDEC (`MC`, `UFO`, `PP`, `PRED_RD/WR`, `PPWRAP`, `TILE`, `VLD`, `VLD2`, `AVC_MV`, `RG_CTRL_DMA`) |

### 3.4 Watchdog / TOPRGU (`0x10007000`) および eFUSE (`0x11C50000`)

#### TOPRGU 主要レジスタ（Preloader 実測値含む）

| オフセット | レジスタ名 | Preloader 実測値 | 機能・備考 |
| :---: | --- | :---: | --- |
| `+0x00` | `WDT_MODE` | `0x00000004` → `0x22000010` | モード設定（書込キー `0x22000000`） |
| `+0x04` | `WDT_LENGTH` | `0x0000FFE0` | タイムアウト長 |
| `+0x0C` | `WDT_STA` | `0x40000000` | リセット要因ステータス（SW/WDT/Thermal 等） |
| `+0x10` | `WDT_INTERVAL` | `0x00000FFF` | リセット間隔 |
| `+0x18` | `WDT_SWSYSRST` | `0x00009000` | **15 本の SW リセット線**（bit 0〜14、**bit 12 = CONNSYS MCU リセット**） |
| `+0x24` | `WDT_NONRST_REG2` | `0xA0000004` → `0x60000004` | リセット保持レジスタ（ブート段階・RPMB プログラム状態） |
| `+0x30` | `WDT_REQ_MODE` | `0x00370032` | リセット要求有効化マスク |
| `+0x34` | `WDT_REQ_IRQ_EN` | `0x003B0030` | リセット要求 IRQ/RST 切替 |
| `+0x40` | `WDT_DEBUG_CTL` | `0x000200F1` | DDR Reserve Mode 制御 |
| `+0x44` | `WDT_LATCH_CTL` | `0x0000B871` | LastPC / LastBus ラッチ制御 |
| `+0xA0` | `WDT_DEBUG_CTL2` | `0x000000FF` | デバッグ制御 2 |

#### eFUSE (`0x11C50000`) 実測主要オフセット

ベンダーダンプ（`vendor-regs/v-efuse.txt`）および Mainline DTS より確認された重要フィールド:

- `0x11C50180`〜`0x11C5018B`（12 バイト、`calib@180`）: **サーマルセンサキャリブレーションデータ**
  - 実機値: `0x11C50180 = 0x08e67479`, `0x11C50184 = 0x7e5fb274`, `0x11C50188 = 0x1f67fe74`
  - **注意**: ストック DTB には `0x580` と記載されている箇所があるが、実際のベンダー・Mainline ドライバともに **`0x180`** を参照する。
- `0x11C50000`: `0x80000001`, `0x11C50004`: `0x80030000`（チップ基本属性／セグメント情報）
- `0x11C50060`: `0x00000946`, `0x11C50068`: `0x00000007`（SBC / セキュリティ設定等）

---

## 4. クロック・リセット・電源ドメイン（SCPSYS）

### 4.1 基準発振器と APMIXEDSYS (`0x1000C000`) PLL 一覧

基準クロックは MT6357 内蔵 DCXO から供給される **`clk26m` (26.0 MHz)**。実機 `clk_summary` および `vendor-regs/v-clkdbg.txt` から取得した全 PLL レジスタと稼働時周波数:

| PLL 名 | `CON0` | `CON1` | `PWR_CON0` | 実測周波数 (Hz) | 主な供給先 |
| --- | :---: | :---: | :---: | ---: | --- |
| **ARMPLL** | `0x1000C30C` | `0x1000C310` | `0x1000C318` | 2,000,998,658 (850〜2001 MHz可変) | Cortex-A53 クラスタ |
| **MAINPLL** | `0x1000C228` | `0x1000C22C` | `0x1000C234` | 1,092,000,000 | `axi_sel` (156 MHz), `aud_intbus_sel` (136.5 MHz), `atb_sel` (273 MHz) |
| **UNIVPLL** | `0x1000C208` | `0x1000C20C` | `0x1000C214` | 1,248,000,000 | `i2c_sel` (124.8 MHz), `disp_pwm_sel` (104 MHz), `spi_sel` (208 MHz), `scp_sel` (416 MHz), `camtg/1_sel` (24 MHz = 192M/8) |
| **MFGPLL** | `0x1000C218` | `0x1000C21C` | `0x1000C224` | 449,999,634 (450/560/800 MHz可変) | Mali-G52 GPU (`mfg_sel`) |
| **MMPLL** | `0x1000C330` | `0x1000C334` | `0x1000C33C` | 456,999,909 | `mm_sel` (457 MHz), `mem_sel` (457 MHz) |
| **MSDCPLL** | `0x1000C350` | `0x1000C354` | `0x1000C35C` | 399,999,939 | `msdc50_0_sel` (400 MHz → eMMC 200 MHz), `msdc30_1_sel` (200 MHz → SD) |
| **APLL1** | `0x1000C31C` | `0x1000C320` | `0x1000C32C` | 180,633,600 | オーディオ 44.1 kHz 系 (`aud_1_sel`) |
| **APLL2** | `0x1000C360` | `0x1000C364` | `0x1000C370` | 196,608,001 | オーディオ 48 kHz 系 (`aud_2_sel`, `aud_engen2_sel` 24.576 MHz) |
| **MPLL** | `0x1000C340` | `0x1000C344` | `0x1000C34C` | DRAM 系 | EMI / DRAMC 用 |
| **LVDSPLL** | `0x1000C374` | `0x1000C378` | `0x1000C380` | 299,999,955 | LVDS / DPI 出力用（本機未使用） |
| **DSPPLL** | `0x1000C390` | `0x1000C394` | `0x1000C39C` | 599,999,909 | Audio DSP (`dsp_sel`) |
| **APUPLL** | `0x1000C3A0` | `0x1000C3A4` | `0x1000C3AC` | 624,000,000 | APU (`apu_sel`) |
| **MIPI_TX0_PLL** | `0x11C00000` 内 | — | — | 468,000,000 | MIPI DSI0 4-lane ビットクロック（468 Mbps/lane） |

### 4.2 主要クロックゲート／マルチプレクサレジスタ（実測値）

| ブロック | レジスタ | 物理アドレス | ベンダー稼働時実測値 |
| --- | --- | :---: | :---: |
| TOPCKGEN | `CLK_CFG_0`〜`CLK_CFG_11` | `0x10000040`〜`0x100000EC` (`+0x10`刻み、`11`のみ`+0xEC`) | 例: `CFG_0=0x86018101`, `CFG_1=0x82828281`, `CFG_5=0x02018183` |
| INFRACFG | `MODULE_SW_CG_0`..`4` | `0x10001090`, `0x1094`, `0x10AC`, `0x10C8`, `0x10D8` | `0x95bf8001`, `0x0104491e`, `0x08000001`, `0x7fc00f87`, `0x000001ff` |
| MMSYS | `MMSYS_CG_CON0` / `CON1` | `0x14000100` / `0x14000110` | `0x7c38005f` / `0x0003fffe` |
| AUDIO | `AUDIO_TOP_CON0` / `CON1` | `0x11220000` / `0x11220004` | `0x80fd4038` / `0x00000000` |
| MFG / CAM / VDEC / VENC | `MFG_CG` / `CAMSYS_CG` / `VDEC_CKEN` / `VENCSYS_CG` | `0x13000000`, `0x15000000`, `0x16000000`, `0x17000004` | アイドル時 `0x00000000` |

### 4.3 SCPSYS (`0x10006000`) 電源ドメイン（MTCMOS）構成

ステータスレジスタ: `PWR_STATUS` (`0x10006180`) および `PWR_STATUS_2ND` (`0x10006184`)（ベンダー実測 `0x0580D7CC`）。

| ドメイン名 | 親ドメイン | `PWR_CON` 物理アドレス | 所属主要デバイス |
| --- | :---: | :---: | --- |
| `mm` | — | `0x1000630C` (`DIS_PWR_CON`) | `mutex`, `disp-pwm`, `smi-common`, `larb0`, `ovl0`, `rdma0/1`, `color/ccorr/aal/gamma/dither`, `dsi0` |
| `cam` | `mm` | `0x10006344` (`CAM_PWR_CON`) | `larb2`, `seninf`, `camsv1`, `camsv2` |
| `vdec` | `mm` | `0x10006300` (`VDEC_PWR_CON`) | `larb3`, `vcodec-dec` |
| `venc` | `mm` | `0x10006304` (`VENC_PWR_CON`) | `larb1`, `vcodec-enc` |
| `apu` | `mm` | `0x10006378` (`APU_PWR_CON`) | APU（Mainline では未使用） |
| `mfg` | — | `0x10006338` (`MFG_PWR_CON`) | `13040000.gpu` (Mali-G52) |
| `audio` | — | `0x10006314` (`AUD_PWR_CON`) | `11220000.audio-controller` (AFE) |
| `conn` | — | `0x1000632C` (`CONN_PWR_CON`) | `18002000.consys` (MT6631) |
| `dsp` | — | `0x1000637C` (`DSP_PWR_CON`) | Audio DSP（Mainline ではメモリ開放済・未使用） |

---

## 5. 電源管理・充電・バッテリー・サーマル仕様

### 5.1 メイン PMIC: MediaTek MT6357（PMIC Wrap `0x1000D000` 接続）

PMIC Wrap（専用 SPI ブリッジ）を介して接続。Preloader が SI Strobe キャリブレーション（`rdata=0x5AA5`、`si_en_sel=0, si_ck_sel=1, si_sample_ctrl=20`）を実施し、`SWCID (0x000A) = 0x5721`（Chip Code `0x57`, Revision `mrv=1`）を検出する。

#### 5.1.1 MT6357 全 32 電源レール（5 Buck + 27 LDO）仕様

| 種別 | レール名 | 電圧設定範囲 (V) | Always-On | 主な供給先・ハードウェア備考 |
| :---: | --- | :---: | :---: | --- |
| Buck | `vproc` | 0.51875〜1.3125 | ○ | Cortex-A53 コア電源（6.25 mV ステップ、LK時 0.80 V、最大 1.025 V） |
| Buck | `vcore` | **0.800 固定** (HW: 0.51875〜1.3125) | ○ | SoC コア／MM／DRAM／GPU 共通電源（Mainline では 0.80 V 固定） |
| Buck | `vmodem` | 0.500〜1.19375 | — | Preloader 初期化時 0.80 V（モデム非搭載） |
| Buck | `vs1` | 1.200〜2.200 | ○ | LDO 入力用中間降圧（2.0 V 系） |
| Buck | `vpa` | 0.500〜3.650 | — | PA 用（タブレット未使用） |
| LDO | `vsram-proc` | 0.51875〜1.3125 | ○ | CPU SRAM（6.25 mV ステップ、**VOSEL マスク `0x7f` 修正必須**、LK時 0.90 V） |
| LDO | `vsram-others` | 0.51875〜1.3125 | ○ | SoC SRAM（**VOSEL マスク `0x7f` 修正必須**、LK時 0.90 V） |
| LDO | `vio18` | 1.800 | ○ | SoC 1.8 V IO、eMMC `vqmmc`、I2C プルアップ、LTR-559 `vddio` |
| LDO | `vio28` | 2.800 | — | センサ電源（MC3416 `vdd`、LTR-559 `vdd`；未要求だと起動 31 秒後に停止） |
| LDO | `vaux18` | 1.800 | ○ | バッテリー NTC サーミスタプルアップ（未要求で停止すると -40 ℃ 誤検出） |
| LDO | `vaud28` | 2.800 | — | MT6357 オーディオコーデックアナログ電源 |
| LDO | `vemc` | 2.900〜3.000 | ○ | eMMC 5.1 コア電源 (`vmmc`) |
| LDO | `vmch` | 2.900〜3.000 | — | microSD カード本体電源 (`vmmc`) |
| LDO | `vmc` | 1.800〜3.000 | — | microSD IO シグナル電源 (`vqmmc`, UHS-I 時 1.8 V へ切替) |
| LDO | `vusb33` | 3.000〜3.100 | — | USB T-PHY / MTU3 / xHCI アナログ 3.3 V |
| LDO | `vsim1` | 1.800 | — | 液晶パネル IOVCC (`vccio-supply`, ストック DTB で 1.8 V 固定) |
| LDO | `vldo28` | 2.800〜3.000 | — | Goodix GT9110 タッチパネルアナログ電源 (`AVDD28`) |
| LDO | `vcama` | 2.800 | — | カメラセンサアナログ電源 (`avdd`) |
| LDO | `vcamd` | 1.800 | — | カメラセンサデジタル電源 (`dvdd`) |
| LDO | `vcamio` | 1.800 | — | カメラセンサ IO 電源 (`dovdd`) |
| LDO | `vcn18` | 1.800 | — | MT6631 Connsys 1.8 V 電源 |
| LDO | `vcn28` | 2.800 | — | MT6631 Connsys 2.8 V 電源 |
| LDO | `vcn33-bt` | 3.300〜3.500 | — | MT6631 Bluetooth 3.3 V 電源 |
| LDO | `vcn33-wifi` | 3.300〜3.500 | — | MT6631 Wi-Fi 3.3 V 電源 |
| LDO | `vdram` | 1.100〜1.200 | — | DRAM 補助電源（主 `VDD2` は外部 RT5738） |
| LDO | `vxo22` / `vfe28` / `vrf18` / `vrf12` / `vefuse` / `vsim2` / `vibr` | 各規定値 | — | DCXO / 予備 / 未使用レール |

> **MT6357 VSRAM レジスタ不具合修正（パッチ 0044）**: Upstream Linux の `mt6357-regulator.c` は `MT6357_LDO_VSRAM_CON0` (`VSRAM_PROC`) および `CON1` (`VSRAM_OTHERS`) の `vosel_mask` を誤って `0x7f00` としていたが、実ハードウェアでは下位 7 bit の **`0x007f`** である。

#### 5.1.2 MT6357 主要レジスタマップ（PMIC 16-bit 空間）

| PMIC アドレス | レジスタ名 | 主なビット・役割・実測値 |
| :---: | --- | --- |
| `0x000A` | `SWCID` | チップ ID（実測 `0x5721`） |
| `0x000C` / `0x000E` | `PONSTS` / `POFFSTS` | 電源投入／遮断要因ステータス |
| `0x0014` | `PGSTATUS0` | 各レール Power-Good（実測 `0xFFFE`） |
| `0x0024` | `TOPSTATUS` | 物理キー状態（Active-Low: **bit 1 = PWRKEY**, **bit 3 = HOMEKEY / Vol-**） |
| `0x014C` | `TOP_RST_MISC` | PMIC WDT / 長押し強制リセット制御（`ONEKEY_REBOOT_NORMAL_MODE`, `LPRST_TD=2`） |
| `0x0152` | `TOP_RST_STATUS` | リセット状態（実測 `0x4F`） |
| `0x0588`〜`0x05C4` | `RTC_*` (`BBPU`..`CON`) | RTC 本体（**32k-less モード**: 外部 32 kHz 水晶なし、DCXO + EOSC キャリブレーション動作） |
| `0x05B0` / `0x05B2` | `RTC_POWERKEY1` / `2` | RTC 有効マジック（`0xA357` / `0x67D2`） |
| `0x05B4` | `RTC_PDN1` | ブートモード保持レジスタ（**bit 13 = `RTC_PDN1_FAST_BOOT`**, `reboot bootloader` でセットし LK を fastboot 起動） |
| `0x05B8` / `0x05BA` | `RTC_SPAR0` / `SPAR1` | リセット保持スペア（`mt6397_rtc_spare0` NVMEM 公開） |
| `0x05C2` | `RTC_WRTGR` | RTC 書込トリガ（`1` 書込でシャドウ反映） |
| `0x0788`〜`0x07B8` | `DCXO_CW00`..`CW20` | 26 MHz DCXO クロックバッファ設定（Connsys 向け PWRAP 自動書換: `0x44A`） |
| `0x0D08` | `FGADC_CON0` | Fuel Gauge 有効化（bit 0 = `FG_ON`、実測 `0x0129`） |
| `0x0D0A` | `FGADC_CON1` | SW コマンド（`0x1`=READ_PRE, `0x8`=CLEAR, bit 15=`LATCHDATA_ST`） |
| `0x0D12` / `0x0D14` | `FGADC_CAR_CON0` / `1` | 32-bit クーロンカウンタ（1 LSB = **19,646 nC** × `gain_permille / 1000`） |
| `0x0D8A` | `FGADC_CUR_CON0` | 16-bit 符号付瞬時電流（1 LSB = **314.331 µA** × `gain_permille / 1000`） |
| `0x1088`〜 | `AUXADC_ADC0`.. | PMIC AUXADC（ch0: `bat_adc` 15-bit, ch1: `isense`, ch3: `batt_temp` 12-bit, ch4: `chip_temp`, ch5: `acc_det`, ch8: `hp_ofs_cal`, ch10/11: `vcore/vproc_temp`, ch12: `batt_v`） |
| `0x208C`〜`0x2338` | `AUD_TOP_*` / `ACCDET_*` | オーディオコーデック／ACCDET 制御（6.4 節詳述） |

#### 5.1.3 バッテリー・Fuel Gauge 設計パラメータ

- **バッテリーセル**: Li-ion、設計満充電容量 **4,561,000 µAh**、終止充電電圧 **4.27 V**、最大定電流 **3.0 A**、プリチャージ **150 mA**、終止電流 **250 mA**、工場内部抵抗 **95 mΩ**、最小設計電圧 **3.40 V**
- **Fuel Gauge 較正**: `mediatek,current-gain-permille = 980`（ストック `CAR_TUNE_VALUE = 98`、`R_FG = 100 mΩ`、`FG_METER_RESISTANCE = 75 mΩ`）
- **バッテリー温度 NTC**: プルアップ `VAUX18` (1.80 V)、プルアップ抵抗 **61.9 kΩ**、-40 ℃（1,747,920 Ω）〜高温側までの NTC 抵抗テーブルで算出

### 5.2 外部 DRAM Buck: Richtek RT5738 (MT6691)

- **接続**: I2C0 バス（Preloader にて `mt6691_vdd2(0)` のみ検出、`Chip ID = 0`；`vddq` `0x50` と `ma5748` `0x54` は非搭載で NACK）
- **初期レジスタ値**（Preloader `mt6691_vdd2_hw_init`）: `[0x0]=0xA5, [0x1]=0xA5, [0x2]=0x92, [0x3]=0x00, [0x4]=0x00, [0x5]=0x81, [0x6]=0x63`
- **出力**: LPDDR4 `VDD2 = 1.125 V`

### 5.3 サブ PMIC: MediaTek MT6370（I2C0 `0x34` / `0x4E`）

MT6370 は I2C0（バス電源 `VIO18` 1.8 V）上に 2 つの I2C アドレスを持つ多機能サブ PMIC（実測 `REG[0x00] = 0xE7`）。

1. **メイン MFD (`0x34`)** — 割り込み `mt-eint 12` (Level Low):
   - **スイッチング充電器 (`mt6370-charger`)**:
     - 最大充電電流 3.0 A（HW 上限 5.0 A）、充電電圧 4.27 V（HW 上限 4.71 V）、MIVR 4.50 V
     - 入力電流制限 (AICR): デフォルト 500 mA、Type-C Rp 広告（`tcpm`）または BC1.2（SDP/CDP/DCP）に基づき最大 **1.5 A**（ストック壁充電器 AC 1.8 A / TA 3.0 A）
     - **充電再開パッチ（パッチ 0045）**: レジスタ `MT6370_REG_CHG_CTRL12` (`0x11C`) の急速充電安全タイマ設定（`WT_FC_MAX = 7`）と満充電後のリチャージ制御を補正
     - **OTG ブースト**: `mt6370-usb-otg-vbus` (4.35〜5.80 V, 0.5〜3.0 A) に加え、外部保護スイッチ **NCP3902**（GPIO 18: `regulator-usb-ncp3902-off`、3 ms 起動遅延）および OTG VBUS イネーブル（GPIO 17: `regulator-usb-otg-vbus`）で VBUS 出力を制御
   - **ADC (`mt6370-adc`)**: `vbusdiv5` (25 mV/LSB), `vbusdiv2` (10 mV/LSB), `vsys` (5 mV/LSB), `vbat` (5 mV/LSB), `ts_bat`, `ibus` (50 mA/LSB), `ibat` (50 mA/LSB), `chg_vddp`, `temp_jc`（接合部温度）
   - **WLED バックライト (`mt6370-backlight`)**:
     - 使用チャンネル: 4ch すべて有効（`0x0f`）、OVP **29 V**、OCP **1.5 A**、PWM 調光 + ヒステリシス有効（`input-th-steps = 1`）
     - 輝度レンジ: `0`〜`1365`（11-bit、デフォルト 1365）、ハードウェア有効化ピン **`GPIO 79`**（`bl_en`, Active High）
     - LK 初期化時のレジスタ書込値: `0xA0=0x7E`, `0xA1=0xED`, `0xA2=0xB4` (動作時 `0xB0`), `0xA3=0x30`, `0xA4/0xA5` (輝度上下位), `0xA6=0x00`, `0xA7=0x08`
   - **ディスプレイバイアス DSV (`mt6370-regulator`)**:
     - `dsvbst` (`mt6370-dsv-vbst`): **6.20 V**
     - `dsvpos` (`mt6370-dsv-vpos`, AVDD): **+6.00 V**、`regulator-active-discharge = <1>`
     - `dsvneg` (`mt6370-dsv-vneg`, AVEE): **-6.00 V**、active-discharge なし
2. **USB Type-C ポートコントローラ (`0x4E`, `mt6370-tcpc`)** — 割り込み `mt-eint 13` (Level Low):
   - USB Type-C Rev 1.2 / TCPCI 準拠（`power-role="dual"`, `data-role="dual"`, `try-power-role="sink"`, `pd-disable`、`typec-power-opmode="1.5A"`）
   - `11201000.usb` (MTU3) の `usb-role-switch` と連携して Host/Device を自動切替

### 5.4 サーマル制御仕様

| 項目 | Mainline 7.4 設定 | ストック 4.14 設定 |
| --- | --- | --- |
| CPU サーマルセンサ | `1100b000.thermal` (`mtk-thermal`) + `11001000.auxadc` + eFUSE `0x11c50180` | 同左 |
| ポーリング周期 | 通常 1000 ms / パッシブ 250 ms | — |
| スロットリング開始 (Passive) | **70.0 ℃**（ヒステリシス 2.0 ℃）→ `cpufreq-cpu0` (15段) | 65 ℃（独自 Power Budget Governor）、85/95 ℃ で強制限 |
| 緊急シャットダウン (Critical) | **115.0 ℃**（ヒステリシス 2.0 ℃） | 117 ℃ でハードウェアリセット |
| バッテリー温度ゾーン | `thermal_zone1` (`battery`, MT6357 AUXADC ch3 NTC) | 同左 |
| クーリングデバイス | `cooling_device0`: `cpufreq-cpu0` (max=15), `cooling_device1`: `devfreq-13040000.gpu` (max=2) | CPU + GPU + 充電電流制限 (BCCT) |

---

## 6. ペリフェラル・サブシステム詳細仕様

### 6.1 I2C バスおよび接続デバイス一覧

全 4 物理コントローラ（ソースクロック `i2c_sel` = 124.8 MHz、DMA チャネル割当済）+ カメラ用 pinctrl-mux 2 仮想バス。

| バス | 物理アドレス | 割り込み | ピン (SDA / SCL) | 接続デバイス (7-bit アドレス) |
| :---: | :---: | :---: | :---: | --- |
| `i2c-0` | `0x11007000` | SPI 28 | GPIO 57 / 58 | `0x34` MT6370 MFD, `0x4E` MT6370 TCPC, RT5738 (VDD2 Buck) |
| `i2c-1` | `0x11008000` | SPI 29 | GPIO 59 / 60 | `0x5D` Goodix GT9110 Touch（セカンドソース: `0x38` FocalTech） |
| `i2c-2` | `0x11009000` | SPI 30 | GPIO 61 / 62 | `0x23` Lite-On LTR-559 ALS/PS, `0x4C` mCube MC3416 加速度センサ |
| `i2c-3` | `0x1100F000` | SPI 31 | GPIO 63 / 64 | `camera-i2c-mux` (`i2c-mux-pinctrl`、CMMCLK0/1 切替) |
| `i2c-4` | (`i2c-3` ch0) | — | MCLK: GPIO 65 | `0x17` GalaxyCore GC2375H リアカメラ（3 GiB モデルは `0x10` GC02M1） |
| `i2c-5` | (`i2c-3` ch1) | — | MCLK: GPIO 66 | `0x17` GalaxyCore GC2375H フロントカメラ |

### 6.2 ディスプレイ・MIPI DSI パイプライン

#### DDP (Display Data Path) 構成
```text
DRAM (M4U LARB0) -> OVL0 (0x1400b000, 4 planes) -> RDMA0 (0x1400d000) -> COLOR0 (0x1400f000)
                 -> CCORR0 (0x14010000) -> AAL0 (0x14011000) -> GAMMA0 (0x14012000)
                 -> DITHER0 (0x14013000) -> DSI0 (0x14014000) -> MIPI-TX0 (0x11c00000, 4-lane) -> Panel
```

#### 対応パネル詳細仕様

| パラメータ | Jadard **JD9365D** (TAH/TG/BOE, 2 GiB 実機) | Ilitek **ILI9881C** (KD/HSD, 3 GiB モデル) |
| --- | --- | --- |
| Compatible / ID | `amazon,onyx-jd9365d-tah-tg-boe` (`lcd_id=0xd`) | `amazon,onyx-ili9881c-kd-hsd` (`vendor_id=7`) |
| 解像度 / 物理寸法 | 800 × 1280 (RGB888, 24 bpp) / 108 × 172 mm | 800 × 1280 (RGB888, 24 bpp) / 108 × 172 mm |
| Pixel Clock / DSI Rate | 78.000 MHz / **468 Mbps/lane** (4 lanes, PLL 234 MHz) | 78.000 MHz / **468 Mbps/lane** (4 lanes, PLL 234 MHz) |
| 水平タイミング (HFP / HSA / HBP) | 40 / 20 / 23 (`htotal = 883`) | 46 / 10 / 46 (`htotal = 902`) |
| 垂直タイミング (VFP / VSA / VBP) | 30 / 4 / 22 (`vtotal = 1336`) | 18 / 4 / 18 (`vtotal = 1320`) |
| DSI モードフラグ | `VIDEO | CLOCK_NON_CONTINUOUS | LPM` (Sync-Event) | `VIDEO | CLOCK_NON_CONTINUOUS | LPM` (Sync-Event) |
| 電源・リセット | `vccio=VSIM1 (1.8V)` → 6ms → `vdd=DSVPOS (+6V)` & `avee=DSVNEG (-6V)` → 5ms → LP11 → 5ms → `RST (GPIO 20 Active-Low)` | `power=VSIM1 (1.8V)` + DSV±6V, `RST (GPIO 20 Active-Low)` |
| DSI PHY タイミング定数 (468 Mbps) | `da_hs_prep=4, zero=5, trail=5, exit=10`, `ta_go=8, get=10`, `clk_hs_prep=3, zero=16, trail=6, post=8, exit=6` | HFP 内に LP↔HS クロック遷移を収容 (`DSI_HSTX_CKL_WC` 補正) |

#### ディスプレイハードウェア固有の重要事項
1. **GAMMA 角丸マスク (`DISP_GAMMA_CORNER_MASK`, `0x14012034`)**: MT8168/MT8365 の GAMMA ブロックは起動時に角丸マスクが不定幅で有効になっている。Relay モード解除（LUT 有効化）と同時に四隅が黒く欠けるため、初期化時に **`0x0` を明示書込** する必要がある（パッチ 0042）。
2. **ブートローダ OVL スキャンアウトの安全停止（パッチ 0066）**: LK/U-Boot は `OVL0` の Layer 0 (`0xb7850000`) と Layer 3 (`0xb7c38000`) を有効のまま Linux へ遷移する。`DISP_REG_OVL_EN` を 0 にしても進行中フレームの DMA 読込は止まらず、この状態でクロックをゲートすると約 1/8 の確率で RDMA がハング（`RDMAn_DBG = 0x40000004`）し `OVL_RST` でも復帰不能になる。`DISP_REG_OVL_SRC_CON = 0` 後、2 回分のフレーム完了割り込み（`OVL_FME_CPL_INT`）を待ってから `OVL_EN = 0` → クロック停止を行う必要がある。
3. **M4U 1:1 プリマッピング（パッチ 0064）**: OVL が物理アドレス `0xb7850000` (`size=0xbb8000`) を読み出し続けている最中に M4U が変換を有効化するため、最初のデバイスアタッチ前に `iommu-addresses` による 1:1 マッピングを完了させて M4U フォールトを防止している。

### 6.3 タッチスクリーン（Goodix GT9110）

- **コントローラ**: Goodix **GT9110**（I2C1 `0x5d`, チップ ID `9110`, ファームウェアバージョン `4033`, Input `Vendor=0x0416 Product=0x2396`）
- **電源・制御ピン**: `AVDD28` = `mt6357_vldo28_reg` (2.8〜3.0 V)、`INT` = **GPIO 5** (`mt-eint 5` Edge)、`RESET` = **GPIO 4** (Active High)
- **ファームウェア**: `/lib/firmware/goodix_firmware.bin` (90,126 B、内蔵フラッシュ済のため Linux 起動時はそのまま動作)

### 6.4 オーディオサブシステム（AFE + MT6357 + 外部アンプ + ACCDET）

| コンポーネント | 詳細 |
| --- | --- |
| AFE コントローラ | `11220000.audio-controller` (`mt8365-afe-pcm`, SPI 97), DAI: `DL1/DL2`, `VUL/VUL2/VUL3`, `AWB`, `TDM_OUT/IN`, `DMIC`, `INT ADDA`, `I2S/2ND I2S`, `PCM1` |
| コーデック | `mt6357-sound` (`vaud28-supply = mt6357_vaud28_reg` 2.8 V), AUD MOSI/MISO ピン（GPIO 49〜56）で AFE と直結 |
| 外部スピーカーアンプ | 昇圧 5 V イネーブル: **GPIO 75** (`spk-pa-5v-en`) → **1 ms 待機** → スピーカー有効化: **GPIO 68** (`tab-spk-en`) → **55 ms ウォームアップ**。ゲイン設定: **GPIO 69 & GPIO 71** = Low/Low (**11 dB**) |
| 外部ヘッドホンアンプ | シャットダウン制御: **GPIO 76** (`apa-sdn`, Active High = ON) |
| ヘッドセット極性切替 | **GPIO 127** (`DMIC3_DAT0`) = Output High (**CTIA** 規格) |
| ジャック検出 (ACCDET) | MT6357 内蔵 `mt6357-accdet` (`mt6358-irq 134`), レジスタ: `AUD_TOP_CKPDN_CON0 (0x208C)`, `AUD_TOP_RST_CON0 (0x209A)`, `AUDENC_ANA_CON6 (0x2194)`, `AUDENC_ANA_CON10 (0x219C = 0x0C07)`, `ACCDET_CTRL (0x230A)`, `ACCDET_STATE_SWCTRL (0x230C)`, `ACCDET_IRQ_STS (0x2320)`, `ACCDET_EINT0_CTL (0x2326)`, `ACCDET_HW_MODE_DFF (0x2338)` |

### 6.5 カメラ・ISP 3.0 サブシステム

| 項目 | リアカメラ (`i2c-4`, `video0`) | フロントカメラ (`i2c-5`, `video1`) |
| --- | --- | --- |
| センサ（2 GiB `pvt1_1`） | GalaxyCore **GC2375H** (`0x17`, 1600×1200, 30 fps) | GalaxyCore **GC2375H** (`0x17`, 1600×1200, 30 fps) |
| センサ（3 GiB `dvt`） | GalaxyCore **GC02M1** (`0x10`, 2 MP) | GalaxyCore **GC2375H** (`0x17`, 2 MP) |
| MIPI CSI-2 レーン | 1 Data Lane + 1 Clock Lane (`seninf_csi0_in`, 390 MHz) | 1 Data Lane + 1 Clock Lane (`seninf_csi0b_in`, 390 MHz) |
| マスタークロック (MCLK) | `CLK_TOP_CAMTG_SEL` = 24 MHz (`USB20_192M_D8`), Pin **GPIO 65 (`CMMCLK0`)** | `CLK_TOP_CAMTG1_SEL` = 24 MHz (`USB20_192M_D8`), Pin **GPIO 66 (`CMMCLK1`)** |
| Reset / Powerdown GPIO | `RST` = **GPIO 2** (Active Low), `PWDN` = **GPIO 3** (Active High) | `RST` = **GPIO 0** (Active Low), `PWDN` = **GPIO 1** (Active High) |
| 電源レール（共通） | `DOVDD` = `VCAMIO` (1.8 V), `DVDD` = `VCAMD` (1.8 V), `AVDD` = `VCAMA` (2.8 V) | 同左 |
| 向き / 回転 | `orientation = 1` (Back), `rotation = 90°` | `orientation = 0` (Front), `rotation = 270°` |
| ISP キャプチャパス | `gc2375h` → `15040000.seninf` (pad0→4) → `15050000.camsv` (`/dev/video0`, LARB2 port 5) | `gc2375h` → `15040000.seninf` (pad3→5) → `15050800.camsv` (`/dev/video1`, LARB2 port 6) |

> **同一アドレス共有制御（2 GiB モデル）**: リア・フロントともに GC2375H（I2C アドレス `0x17` 固定）であるため、`camera-i2c-mux` (`i2c-mux-pinctrl`) で論理バスと MCLK を分離し、ドライバ（パッチ 0056）が排他的に 1 台ずつリセット解除・電源投入を行う。CAMSV はパッチ 0058 により `SBGGR10_1X10` を 8-bit Bayer としてメモリ出力する設定も備える。

### 6.6 ハードウェア動画コーデック（VCODEC / VCU）

- **ハードウェア**: デコーダ `16025000.video-codec` (`/dev/video3`, SPI 177, `vdec` PD, LARB3)、エンコーダ `17020000.video-codec` (`/dev/video2`, SPI 174, `venc` PD, LARB1)
- **制御方式 (VCU)**: `16000000.vcu`（`/dev/vcu`, 共有メモリ 2 MiB）とユーザ空間デーモン `vpud` 間で ioctl (`VCU_GET_OBJECT`, `VCU_MVA_MAP_CACHE`, `VCU_SET_MMAP_TYPE` 等) による RPC 通信を行う（パッチ 0060〜0062）。
- **対応フォーマット**:
  - デコード: **H.264, HEVC (H.265), VP8, VP9, MPEG-2, MPEG-4**（出力ピクセルフォーマットは MediaTek 固有タイル形式 **MM21**）
  - エンコード: **H.264**（ポートレート解像度対応済、パッチ 0027）

### 6.7 ストレージ（eMMC 5.1 & microSD）

| 項目 | `mmc0` (MSDC0: 内蔵 eMMC) | `mmc1` (MSDC1: microSD スロット) |
| --- | --- | --- |
| MMIO ベース | MAC `0x11230000` / TOP `0x11CD0000` | MAC `0x11240000` / TOP `0x11C90000` |
| 割り込み / 電源 | SPI 23 / `VEMC` (3.0 V) + `VIO18` (1.8 V) | SPI 24 / `VMCH` (3.0 V) + `VMC` (3.0 V → 1.8 V) |
| バス幅 / 速度モード | **8-bit, eMMC HS400**, 200 MHz（実測 199.999969 MHz, 1.8 V） | **4-bit, UHS-I SDR104**, 200 MHz（実測 199.999969 MHz, 1.8 V） |
| カード検出 | 固定実装 (`non-removable`) | **GPIO 7** (`mt-eint 7`, Active High) |
| 実機デバイス仕様 | SK Hynix `hB8aP>` (32 GB / 61,071,360 sectors = 29,820 MiB), `rev=0x8` (eMMC 5.1), `boot0/boot1 = 4 MiB` 各, **Enhanced RPMB** (`raw_rpmb_size_mult=0x80` = 16 MiB), `erase_size=512 KiB`, `preferred_erase=4 MiB` | microSDXC（検証用 64 GB `SA64G`） |

### 6.8 USB 2.0 サブシステム（MTU3 Dual-Role + xHCI + T-PHY）

- **コントローラ**: MediaTek **MTU3** (`11201000.usb`, MAC `0x11201000..0x11203DFF`, IPPC `0x11203E00..0x11203EFF`, SPI 16) + 内蔵 **xHCI** (`11200000.usb`, SPI 67)
- **PHY**: `11cc0000.t-phy`（`u2port0` `0x11CC0000`、`u2port1` `0x11CC1000`、電源 `VUSB33` 3.0〜3.1 V）
- **速度 / 役割**: USB 2.0 High-Speed (480 Mbps)、Dual-Role（`dr_mode = "otg"`, MT6370 TCPC から `usb-role-switch` 経由で自動切替）。Mainline OS では Gadget モード時に ConfigFS (NCM/RNDIS/ECM/ACM) による USB ネットワーク (`172.16.42.1`) を提供。
- **サスペンド不具合修正（パッチ 0065）**: ガジェット動作中にシステムサスペンドで D+ プルアップを解除すると IP がスリープ完了フラグを立てないため、`!PMSG_IS_AUTO(msg)` 時は IP スリープ待機をスキップする。

### 6.9 センサ・キー・スイッチ・UART・PWM

| デバイス | 接続 / アドレス | 仕様・レジスタ・設定 |
| --- | --- | --- |
| **加速度センサ** mCube **MC3416** | I2C2 `0x4C` (`VIO28`) | Chip ID `REG[0x18] = 0xA0`, `MODE(0x07)` `0x41`=Wake / `0x43`=Standby, `SR(0x08)=5` (2048 Hz), `RANGE(0x20)`: ±8g (`scale = 0.002394202 m/s²/LSB`) + LPF `rate/16`, `XOUT_L`=`0x0D`〜6B。`mount-matrix = [[0,-1,0],[-1,0,0],[0,0,-1]]` |
| **環境光・近接センサ** Lite-On **LTR-559** | I2C2 `0x23` (`VIO28` / `VIO18`) | 割り込み: **GPIO 10** (`mt-eint 10`, Edge Falling), `proximity-near-level = 750`（ストック: near ≥ 900, far < 600） |
| **電源 / 音量(-) ボタン** | MT6357 PMIC (`0x0024`) | `KEY_POWER` (116, bit 1, Wakeup), `KEY_VOLUMEDOWN` (114, bit 3, Wakeup)。電源長押し強制リセット: `long-press-mode=1`, `power-off-time-sec=2` |
| **音量(+) ボタン** | SoC Keypad `0x10010000` | 1×1 マトリクス、`KPCOL0` (**GPIO 24**), デバウンス 32 ms (`KPD_DEBOUNCE=0x400`, `KPD_SEL=0x410`, `KPD_EN=1`), `KEY_VOLUMEUP` (115), SPI 124, Wakeup |
| **マグネットカバー Hall センサ** | **GPIO 9** (`gpio-keys`) | Active Low, `EV_SW` / `SW_LID` (0), `mt-eint 9`, Wakeup 対応 |
| **デバッグ UART0** | `0x11002000` (SPI 35) | **921,600 bps** 8N1、`URXD0` (GPIO 35) / `UTXD0` (GPIO 36)、BROM/Preloader/ATF/LK/U-Boot 共通コンソール |
| **PWM** | `0x11006000` / `0x1100E000` | 汎用 PWM 3ch (`pwm-mediatek`, SPI 76) / Display PWM 1ch (`mediatek-disp-pwm`, バックライトは MT6370 I2C 制御のため未使用) |

### 6.10 コネクティビティサブシステム（MediaTek MT6631 Connsys）

MT6631 は SoC 内部バス（AXI + BTIF）で接続される Wi-Fi / Bluetooth / GPS / FM 統合サブシステムである（MSDC はすべて `no-sdio` であり SDIO 接続ではない）。

#### 物理リソースと電源
- **MMIO 領域**:
  - `wifi@18000000`: `0x18000000` (1 MiB, SPI 212)
  - `consys@18002000`: `0x18002000`, `0x10007000` (RGU), `0x10001000` (Infra), `0x10006000` (SPM), `0x18007000`, `0x180B1000`, `0x180A3000`, `0x180A5000`, `0x180C1000`, `0x18004000`（SPI 211/213/214）
  - `btif@1100C000`: `0x1100C000` + TX/RX APDMA `0x11000480` / `0x11000500`（SPI 56, 49, 50）
- **電源ドメイン / レール**: `conn` (`0x1000632C`), `VCN18` (1.8 V), `VCN28` (2.8 V), `VCN33_BT` (3.3〜3.5 V), `VCN33_WIFI` (3.3〜3.5 V)
- **予約 EMI メモリ (`no-map`)**:
  - `consys-reserve-memory`: **4 MiB**（実機割当 `0xB3000000`〜`0xB33FFFFF`）
  - `wifi-reserve-memory`: **3 MiB**（実機割当 `0xB4000000`〜`0xB42FFFFF`）

#### ファームウェア配置と起動プロトコル（`wmtboot` / `stpbt-bridge`）

| ファームウェアファイル（`/lib/firmware/`） | サイズ | EMI 配置オフセット | 用途 |
| --- | ---: | :---: | --- |
| `soc1_0_patch_mcu_1a_1_hdr.bin` | 25,518 B | — | Connsys MCU ROM パッチ（`mtsoc1_0_patch_e1_hdr.bin` としても参照） |
| `soc1_0_ram_mcu_1a_1_hdr.bin` | 101,564 B | `EMI + 0x000000` | MCU RAM イメージ |
| `soc1_0_ram_bt_1a_1_hdr.bin` | 570,281 B | `EMI + 0x080000` | Bluetooth RAM パッチ |
| `soc1_0_ram_wifi_1a_1_hdr.bin` | 194,292 B | `EMI + 0x140000` | Wi-Fi ROM パッチ |
| `WIFI_RAM_CODE_soc1_0_1a_1.bin` | 601,216 B | — | Wi-Fi (gen4m) RAM ファームウェア |
| `WMT_SOC.cfg` | 165 B | — | Connsys プラットフォーム設定 |

- **重要仕様**: 各 ROM パッチの EMI オフセットはファイルヘッダ `+0x18` の u32 からバイト 1..3 を抽出しバイト 0 を 0 として `WMT_IOCTL_SET_ROM_PATCH_INFO` (`0x4008a01f`) で渡す必要がある（誤って 0 を渡すと `0x18002600` の ROM シグネチャ `0x1D1E` が出現せず起動失敗）。
- **制御キャラクタデバイス**:
  - `/dev/wmtdetect`: `0x80047700` (chipid query), `0x40047701` (set chipid = **`0x8168`**), `0x80047705` (sdio_detect_exit), `0x80047704` (common_drv_init)
  - `/dev/stpwmt`: `0xc008a015` (WMT_CFG_NAME), `0x4008a004` (PATCH_NAME), `0x4004a00e` (PATCH_NUM), `0x4008a00f` (PATCH_INFO), `0x4008a01f` (ROM_PATCH_INFO), `0x4004a005` (STP_MODE = **`0x23`** BTIF full mode)
  - `/dev/wmtWifi`: `"1"` 書込で Wi-Fi コア電源投入 → `wlan0` (`wlan_drv_gen4m`) 生成
  - `/dev/stpbt`: H:4 生バイトストリームを提供。`stpbt-bridge` が `/dev/vhci` を介して BlueZ `hci0` へブリッジし、MediaTek ベンダー HCI コマンド **`0xFC1A`** で `/proc/idme/bt_mac_addr` の BD_ADDR を設定する。
- **Wi-Fi アソシエーション省電力修正（パッチ 0067）**: アソシエーション直後にファームウェア PM へ通知しない場合、初回ビーコンまで受信部がスリープし DHCP が 20〜50 秒遅延または失敗する問題を修正。

---

## 7. GPIO・ピンマルチプレクス完全対応表

SoC ピンコントローラ `1000b000.pinctrl`（`gpiochip0`: **156 GPIOs**, GPIO 0〜155、電気特性は `10005000.syscfg-pctl`）のうち、実機で割り当てられている全ピン一覧。

| GPIO 番号 | ピン名 | 選択機能 (Func) | 方向 / 極性 / 割り込み | 用途・接続先 |
| :---: | --- | :---: | --- | --- |
| 0 | `GPIO0` | `FUNC0` (GPIO) | Output Active-Low | フロントカメラ GC2375H `RESET` |
| 1 | `GPIO1` | `FUNC0` (GPIO) | Output Active-High | フロントカメラ GC2375H `POWERDOWN` |
| 2 | `GPIO2` | `FUNC0` (GPIO) | Output Active-Low | リアカメラ GC2375H `RESET`（2 GiB） |
| 3 | `GPIO3` | `FUNC0` (GPIO) | Output Active-High | リアカメラ `POWERDOWN`（2 GiB）/ GC02M1 `RESET`（3 GiB） |
| 4 | `GPIO4` | `FUNC0` (GPIO) | Output Active-High | Goodix GT9110 タッチ `RESET` |
| 5 | `GPIO5` | `FUNC0` (GPIO) | Input / `mt-eint 5` | Goodix GT9110 タッチ `IRQ` |
| 7 | `GPIO7` | `FUNC0` (GPIO) | Input Pull-Up / `mt-eint 7` | microSD カード検出 (`CD`) |
| 9 | `GPIO9` | `FUNC0` (GPIO) | Input Active-Low / `mt-eint 9` | マグネットカバー Hall センサ (`SW_LID`, Wakeup) |
| 10 | `GPIO10` | `FUNC0` (GPIO) | Input Pull-Up / `mt-eint 10` | Lite-On LTR-559 光／近接センサ `INT` |
| 12 | `GPIO12` | `FUNC0` (GPIO) | Input / `mt-eint 12` | MT6370 メイン PMIC `IRQ` (Level Low) |
| 13 | `GPIO13` | `FUNC0` (GPIO) | Input / `mt-eint 13` | MT6370 USB Type-C TCPC `IRQ` (Level Low) |
| 17 | `GPIO17` | `FUNC0` (GPIO) | Output Active-High | USB OTG VBUS イネーブル (`regulator-usb-otg-vbus`) |
| 18 | `GPIO18` | `FUNC0` (GPIO) | Output Active-High | USB OTG 保護 IC NCP3902 制御 (`regulator-usb-ncp3902-off`) |
| 20 | `GPIO20` | `FUNC0` (GPIO) | Output Active-Low | 液晶パネル LCM `RESET` |
| 24 | `KPCOL0` | `FUNC1` (`KPCOL0`) | Input Pull-Up | 音量(+) キー（SoC Keypad マトリクス 0,0） |
| 35, 36 | `URXD0` / `UTXD0` | `FUNC1` (`UART0`) | RX / TX | デバッグ UART0（921600 bps） |
| 49〜52 | `AUD_*_MOSI` | `FUNC1` (`AUD_MOSI`) | 6 mA（休止時 `FUNC0`） | AFE → MT6357 オーディオ送信 (`CLK/SYNC/DAT0/DAT1`) |
| 53〜56 | `AUD_*_MISO` | `FUNC1` (`AUD_MISO`) | 6 mA（休止時 `FUNC0`） | MT6357 → AFE オーディオ受信 (`CLK/SYNC/DAT0/DAT1`) |
| 57, 58 | `SDA0` / `SCL0` | `FUNC1` (`I2C0`) | Open-Drain | I2C0 バス（MT6370 `0x34`/`0x4E`, RT5738） |
| 59, 60 | `SDA1` / `SCL1` | `FUNC1` (`I2C1`) | Open-Drain | I2C1 バス（Goodix GT9110 `0x5D`） |
| 61, 62 | `SDA2` / `SCL2` | `FUNC1` (`I2C2`) | Open-Drain | I2C2 バス（LTR-559 `0x23`, MC3416 `0x4C`） |
| 63, 64 | `SDA3` / `SCL3` | `FUNC1` (`I2C3`) | Open-Drain | I2C3 バス（カメラセンサ群） |
| 65 | `CMMCLK0` | `FUNC1` (`CMMCLK0`) | Clock Out (24 MHz) | リアカメラ MCLK (`camera-i2c-mux` state `rear`) |
| 66 | `CMMCLK1` | `FUNC1` (`CMMCLK1`) | Clock Out (24 MHz) | フロントカメラ MCLK (`camera-i2c-mux` state `front`) |
| 68 | `GPIO68` | `FUNC0` (GPIO) | Output Active-High | 外部スピーカーアンプ有効化 (`tab-spk-en`) |
| 69, 71 | `CMDAT1`, `CMDAT3` | `FUNC0` (GPIO) | Output Low / Low | 外部スピーカーアンプゲイン設定（Low/Low = 11 dB） |
| 75 | `GPIO75` | `FUNC0` (GPIO) | Output Active-High | 外部スピーカーアンプ 5 V 昇圧電源 (`spk-pa-5v-en`) |
| 76 | `GPIO76` | `FUNC0` (GPIO) | Output Active-High | 外部ヘッドホンアンプ SDN (`apa-sdn`) |
| 79 | `GPIO79` | `FUNC0` (GPIO) | Output Active-High | MT6370 バックライトイネーブル (`bl_en`) |
| 87〜92 | `MSDC1_*` | `FUNC1` (`MSDC1`) | 4/6 mA Pull-Up(CLK:PD) | microSD (`CMD=87, CLK=88, DAT0..3=89..92`) |
| 93〜104 | `MSDC0_*` | `FUNC1` (`MSDC0`) | 6 mA Pull-Up(CLK/DSL:PD) | eMMC 5.1 (`DAT7..4=93..96, RSTB=97, CMD=98, CLK=99, DAT3..0=100..103, DSL=104`) |
| 127 | `DMIC3_DAT0` | `FUNC0` (GPIO) | Output High | ヘッドセット MIC/GND スイッチ（High = CTIA） |
| 145 | `GPIO145` | `FUNC0` (GPIO) | Input / `mt-eint 145` | MT6357 PMIC 割り込み入力 (Level High) |

> **MediaTek Pinctrl の制約**: `pinctrl-mt8365` は GPIO チップ登録後にピンレンジを追加するため、DTS 内で `&pio` 配下に **`gpio-hog` を定義するとプローブが永久デファーされ eMMC/USB が起動不能になる**。初期出力固定ピン（GPIO 69/71/127 等）は必ず通常デバイスの pinctrl ステートで設定する。

---

## 8. ブートチェーン・ブートローダー・ストレージ・DRAM マップ

### 8.1 全体ブートフロー

```text
[Stage 0] BROM (SoC 内蔵マスク ROM, EL3/AArch32)
   │  eMMC boot0 (mmcblk0boot0) から Preloader を内部 SRAM へ読込・検証 (SBC=1)
   ▼
[Stage 1] Preloader (AArch32, eMMC boot0, ビルド 20230719-102615)
   │  PLL/MTCMOS → PWRAP/MT6357/RT5738 → RGU/RTC → LPDDR4 3段キャリブレーション (2 GiB)
   │  → DEVAPC → eMMC RPMB Anti-Rollback → LK (0x56000000) & tee1 (ATF 0x54601000 / MTEE 0xB87C0000)
   │  → SRAMROM/EMI MPU ロック → ATF へジャンプ
   ▼
[Stage 2] ARM Trusted Firmware (ATF, EL3 @ 0x54601000) + MTEE (S-EL1 @ 0xB87C0000)
   │  セキュア環境構築・PSCIv1.1 / SMCCCv1.1 常駐 → Non-Secure EL1/2 で LK へ遷移
   ▼
[Stage 3] Little Kernel (LK @ 0x56000000, + kaeru stage 1/2 パッチ)
   │  IDME 読出 (`board_id` → `pvt1_1` DTB選択, `lcd_id=0xd` → JD9365D 初期化)
   │  → OVL0 3面 ARGB8888 FB (0xB7850000) & MT6370 バックライト点灯
   │  → `boot` (通常) または `recovery` (Vol+押下) から Android Boot Image v1 をロード
   │  → `bootopt=64S3,32N2,64N2` に従い AArch64 へ切替え 0x40080000 へジャンプ (x0=DTB)
   ▼
[Stage 4] Mainline U-Boot (tramp.S 経由で 0x40080000 に展開・実行)
   │  LK の FB 3面をクリア → 2秒間 `onyxmenu` 表示 (Vol押下でブートメニュー)
   │  → `userdata` (eMMC) または `pmos_root` (microSD) の `/boot/extlinux/extlinux.conf` を読込
   ▼
[Stage 5] Linux 7.4 (AArch64 @ 0x40200000) → Alpine / postmarketOS + OpenRC + Phosh
```

### 8.2 各ブートステージ詳細仕様

#### Stage 0: BROM（Boot ROM）
- **識別子**: `hwcode = 0x8168`, `dacode = 0x8168`, Download Agent プロトコル: **XFLASH**
- **内部 SRAM アドレス仕様**（`mtkclient` 定義より）:
  - `brom_payload_addr = 0x00100A00`, `da_payload_addr = 0x00201000`, `pl_payload_addr = 0x40001000`
  - `ctrl_buffer = 0x0010637C`, `meid_addr = 0x00106438`, `socid_addr = 0x00106448`
  - `cmd_handler = 0x1436F`, `send_ptr = (0x103080, 0x13834)`, `brom_register_access = (0x13C18, 0x13D78)`
  - `watchdog = 0x10007000`, `uart = 0x11002000`, `efuse_addr = 0x10009000`, `sej_base = 0x1000A000`, `gcpu_base = 0x10241000`
- **セキュリティ状態（実機実測）**:
  - `sbc_enabled = 1` (Secure Boot Check 有効)、`daa_enabled = 0` (Download Agent Auth 無効)、`prod_dev = 1`、`rpmb_state = 2` (Production RPMB プロビジョニング済)
  - BROM は kamakiri に対してパッチ適用済。

#### Stage 1: Preloader（`mmcblk0boot0`）
- **バージョン**: Build `20230719-102615` (`PL Ver=9732319`)
- **アンチロールバック (RPMB)**: `antirback_pl_version = 0x10A`, `antirback_tee_version = 0x10C`, `antirback_lk_version = 0x0`
- **ログ保存 (`log_store`)**: SRAM ヘッダ `0x00111D00` (size `0x300`, sig `0xABCD1234`) → DRAM リングバッファ **`0xBFFC0000`** (256 KiB)
- **DEVAPC 設定**: `DEVAPC_AO_MM_DOM_RMP_0 = 0xFFFFFFFC`
- **イメージ検証・ロード**:
  - `lk` (`0x00B80200`〜584,400 B) → **`0x56000000`**
  - `tee1` パート 1 (ATF, `0x00C80200`〜123,392 B) → **`0x54601000`**（SHA-256 + RSA-2048 PSS + AES-128-CBC 復号）
  - `tee1` パート 2 (MTEE, `0x00C9E600`〜2,862,080 B) → **`0xB87C0000`**（同検証・復号）
- **セキュアメモリ保護 (EMI MPU ロック)**:
  - ATF 領域: **`0x54600000`〜`0x5462FFFF`** (192 KiB)
  - MTEE 領域: **`0xB87C0000`〜`0xBFFBFFFF`** (約 120 MiB)
  - ATF ログバッファ: `0xB87A0000` (128 KiB), ATF AEE バッファ: `0xB87BC000` (16 KiB)

#### Stage 3: Little Kernel (LK + kaeru)
- **常駐領域**: `0x56000000`〜`0x563FFFFF` (4 MiB)、スクラッチ／fastboot ダウンロードバッファ `0x56900000` (144 MiB)
- **ハードウェアボタン判定（電源投入時）**:
  - **Vol+ 長押し**: `recovery` パーティション起動（本プロジェクトではレスキュー用 U-Boot fastboot を配置）
  - **Vol- 長押し**: LK 自身の fastboot モード（eMMC 全パーティション書換可能）
  - **ソフトウェアからの LK fastboot 遷移**: `misc` パーティションの BCB `command` に `bootonce-bootloader` を書込（kaeru 付 LK 必須）、または MT6357 `RTC_PDN1 (0x05B4)` bit 13 (`RTC_PDN1_FAST_BOOT`) をセットして再起動。
- **Android Boot Image v1 仕様（`mkbootimg-onyx.py`）**:
  - Header v1 (`1648` bytes), Page size `2048` bytes, `os_version = 0x220001ac`
  - `kernel_addr = 0x40080000`, `ramdisk_addr = 0x55000000`, `tags_addr (DTB) = 0x54000000`
  - `kernel` フィールド構造: `gzip(Image)` + 連結 DTB（`version = "pvt1_1"` 一致必須）
  - `cmdline`: `bootopt=64S3,32N2,64N2` が必須（これがないと LK が 32-bit カーネルとして起動してしまう）
- **LK の小イメージ拒否回避（`wrap-lineage.py` + `tramp.S`）**:
  - ストック LK は小さいカーネルイメージ（単体の U-Boot バイナリ等）を起動しない制約がある。
  - 対策として LineageOS サイズのダミー `Image` 先頭 `code1`（オフセット `+4`）を無条件分岐命令 `b <tramp>` に書き換え、末尾 4 KiB 境界へ `tramp.S` + `u-boot.bin` を連結。LK が `0x40080000` へジャンプすると `tramp.S` が `x0`（LK の DTB ポインタ）を保持したまま `u-boot.bin` を `0x40080000` へ上書きコピーしキャッシュフラッシュ後に再ジャンプする。

#### Stage 4: Mainline U-Boot (`uboot/`)
- **ビルド設定 (`onyx_defconfig`)**: `CONFIG_TARGET_MT8365=y`, `TEXT_BASE=0x40080000`, `SYS_LOAD_ADDR=0x48000000`, `COUNTER_FREQUENCY=13000000`, `BAUDRATE=921600`, `WATCHDOG_TIMEOUT_MSECS=60000`, `MTK_MEM_MAP_DDR_SIZE=0x78600000`
- **メモリ配置 (`onyx.env`)**（LK の `0x50000000` ADSP、`0x54400000` pstore/ATF、`0x602C0000` mdump を回避）:
  - `kernel_addr_r = 0x40200000`, `fdt_addr_r = 0x47C00000`, `scriptaddr = 0x47E00000`, `pxefile_addr_r = 0x47F00000`, `ramdisk_addr_r = 0x48000000`, `kernel_comp_addr_r = 0x60400000` (64 MiB), `FASTBOOT_BUF_ADDR = 0x60400000` (256 MiB)
- **U-Boot Fastboot vs LK Fastboot**:
  - U-Boot Fastboot: USB VID/PID `0x18d1:0x4ee0`, `serial#=onyx`, `FASTBOOT_FLASH_MMC_DEV=1`（**microSD 側**が対象、`oem run` 対応、電源キー押下で Ctrl-C 中断）
  - LK Fastboot: **eMMC 側**の全パーティション書換が可能
- **`onyxmenu` UI**: `0xB7850000` (800×1280 ARGB8888) へ直接描画（起動時に 3 面 `3×800×1280×4` を透明黒でクリアし LK の重ね描き文字を消去）。キーは SoC Keypad `0x10010000+0x04` (`KPD_MEM1` bit 0 = Vol+) と MT6357 `0x0024` (`TOPSTATUS` bit 1 = Power, bit 3 = Vol-) を直接ポーリング。

### 8.3 eMMC パーティション構成（実機 32 GB GPT 完全表）

ハードウェアパーティション:
- **`mmcblk0boot0`** (4 MiB, 8,192 sectors, RO): MediaTek Preloader + ヘッダ
- **`mmcblk0boot1`** (4 MiB, 8,192 sectors, RO): バックアップ／IDME 領域
- **`mmcblk0rpmb`** (16 MiB): Enhanced RPMB（Amazon Anti-Rollback、プロダクションフラグ、temp-unlock カウンタ格納）
- **`mmcblk0` User Area** (61,071,360 sectors = `0x747C00000` bytes ≒ 29,820 MiB, 1 sector = 512 B):

| # | デバイス | パーティション名 | 開始セクタ (Hex) | セクタ数 | バイト範囲 | 容量 | 用途 |
| :-: | --- | --- | :---: | ---: | --- | ---: | --- |
| 1 | `mmcblk0p1` | `kb` | `0x00000400` | 2,048 | `0x00080000`–`0x0017FFFF` | 1 MiB | Keybox (DRM/Widevine) |
| 2 | `mmcblk0p2` | `dkb` | `0x00000C00` | 2,048 | `0x00180000`–`0x0027FFFF` | 1 MiB | Device Keybox |
| 3 | `mmcblk0p3` | `keys` | `0x00001400` | 16,384 | `0x00280000`–`0x00A7FFFF` | 8 MiB | 暗号鍵・証明書 |
| 4 | `mmcblk0p4` | `misc` | `0x00005400` | 2,048 | `0x00A80000`–`0x00B7FFFF` | 1 MiB | BCB (`bootonce-bootloader` 等) |
| 5 | `mmcblk0p5` | `lk` | `0x00005C00` | 2,048 | `0x00B80000`–`0x00C7FFFF` | 1 MiB | Little Kernel (+ kaeru) |
| 6 | `mmcblk0p6` | `tee1` | `0x00006400` | 10,240 | `0x00C80000`–`0x0117FFFF` | 5 MiB | ATF + MTEE プライマリ |
| 7 | `mmcblk0p7` | `tee2` | `0x00008C00` | 10,240 | `0x01180000`–`0x0167FFFF` | 5 MiB | ATF + MTEE バックアップ |
| 8 | `mmcblk0p8` | `metadata` | `0x0000B400` | 65,536 | `0x01680000`–`0x0367FFFF` | 32 MiB | Android メタデータ |
| 9 | `mmcblk0p9` | `boot_para` | `0x0001B400` | 2,048 | `0x03680000`–`0x0377FFFF` | 1 MiB | DRAMC キャリブレーション保存 |
| 10 | `mmcblk0p10` | `nvcfg` | `0x0001BC00` | 16,384 | `0x03780000`–`0x03F7FFFF` | 8 MiB | NVRAM 設定 |
| 11 | `mmcblk0p11` | `cam_vpu1` | `0x0001FC00` | 30,720 | `0x03F80000`–`0x04E7FFFF` | 15 MiB | カメラ VPU FW 1 |
| 12 | `mmcblk0p12` | `cam_vpu2` | `0x00027400` | 65,536 | `0x04E80000`–`0x06E7FFFF` | 32 MiB | カメラ VPU FW 2 |
| 13 | `mmcblk0p13` | `cam_vpu3` | `0x00037400` | 30,720 | `0x06E80000`–`0x07D7FFFF` | 15 MiB | カメラ VPU FW 3 |
| 14 | `mmcblk0p14` | `boot` | `0x0003EC00` | 65,536 | `0x07D80000`–`0x09D7FFFF` | 32 MiB | Android Boot Image（Mainline では通常 U-Boot） |
| 15 | `mmcblk0p15` | `recovery` | `0x0004EC00` | 81,920 | `0x09D80000`–`0x0C57FFFF` | 40 MiB | Recovery Image（Mainline ではレスキュー U-Boot） |
| 16 | `mmcblk0p16` | `cache` | `0x00062C00` | 1,024,000 | `0x0C580000`–`0x2B97FFFF` | 500 MiB | キャッシュ |
| 17 | `mmcblk0p17` | `system` | `0x0015CC00` | 6,291,456 | `0x2B980000`–`0xEB97FFFF` | 3,072 MiB | FireOS System |
| 18 | `mmcblk0p18` | `vendor` | `0x0075CC00` | 458,752 | `0xEB980000`–`0xF997FFFF` | 224 MiB | FireOS Vendor（MT6631 FW 格納元） |
| 19 | `mmcblk0p19` | `userdata` | `0x007CCC00` | 52,892,639 | `0xF9980000`–`0x747BFBDFF` | ~25.2 GiB | ユーザデータ（Mainline pmOS ルート FS 配置先） |

### 8.4 DRAM 2 GiB 物理メモリマップ（`0x40000000`〜`0xBFFFFFFF`）

実機 `memblock`・`/proc/iomem`・Preloader/LK `mblock_reserve` ログを統合した完全マップ。

| 物理アドレス範囲 | サイズ | 種別 / 属性 | 用途・備考 |
| --- | ---: | --- | --- |
| `0x40000000`–`0x543FFFFF` | 324 MiB | System RAM | Linux 利用可能領域（カーネルコード `0x40200000`〜、ブート時 U-Boot `0x40080000`）※ストックの `0x50000000` ADSP 24 MiB は Mainline で開放 |
| `0x54400000`–`0x54421FFF` | 136 KiB | Reserved | `ram_console`（Preloader/LK クラッシュログ、sig `0x43474244`） |
| `0x54422000`–`0x54470FFF` | 316 KiB | Reserved | `pstore-dump` |
| `0x54471000`–`0x544C1FFF` | 324 KiB | Reserved | `ramoops`（Linux `pstore-ram` コンソールログ） |
| `0x544C2000`–`0x54501FFF` | 256 KiB | Reserved | `pstore-tail` |
| `0x54502000`–`0x54511FFF` | 64 KiB | Reserved | `minirdump` |
| `0x54520000`–`0x5452FFFF` | 64 KiB | Reserved | `kedump` |
| `0x54600000`–`0x5462FFFF` | 192 KiB | **NOMAP / MPU Lock** | `secmon` (**ARM Trusted Firmware EL3** 常駐、`0x54601000` ロード) |
| `0x54630000`–`0x602BFFFF` | ~188.5 MiB | System RAM | Linux 利用可能領域（起動中のみ `0x55000000` ramdisk、`0x56000000` LK、`0x56900000` scratch） |
| `0x602C0000`–`0x602FFFFF` | 256 KiB | Reserved | `mdump` |
| `0x60300000`–`0xB2FFFFFF` | ~1,325 MiB | System RAM | Linux 利用可能領域（末尾に CMA 32 MiB 等） |
| `0xB3000000`–`0xB33FFFFF` | 4 MiB | **NOMAP** | `consys-reserve-memory` (MT6631 Connsys EMI) |
| `0xB3400000`–`0xB3FFFFFF` | 12 MiB | System RAM | Linux 利用可能領域（`memory@b3000000` 追加で回収した 30 MiB の一部） |
| `0xB4000000`–`0xB42FFFFF` | 3 MiB | **NOMAP** | `wifi-reserve-memory` (MT6631 Wi-Fi EMI) |
| `0xB4300000`–`0xB4DFFFFF` | 11 MiB | System RAM | Linux 利用可能領域（ここまでが Non-Secure 書込可能上限） |
| `0xB4E40000`–`0xB784FFFF` | ~42 MiB | **Protected (書込無視)** | TEE 保護領域（Linux からの書込が無視されるためメモリノードから除外） |
| `0xB7850000`–`0xB85FFFFF` | ~13.7 MiB | **NOMAP** (M4U 1:1) | LK フレームバッファ 3 面 (`0xB7850000`〜`0xB8407FFF` 12 MB = `0xBB8000`、LK 予約 `0xDB0000`) |
| `0xB8600000`–`0xB86FFFFF` | 1 MiB | Reserved (PL) | `PICACHU`（MediaTek キャリブレーションログ） |
| `0xB87A0000`–`0xB87BFFFF` | 128 KiB | Reserved (PL) | ATF ログバッファ（末尾 16 KiB `0xB87BC000` は ATF AEE） |
| `0xB87C0000`–`0xBFFBFFFF` | ~120 MiB | **NOMAP / MPU Lock** | **MTEE (TrustZone Secure OS)** 専用保護領域 |
| `0xBFFC0000`–`0xBFFFFFFF` | 256 KiB | Reserved (PL) | `log_store`（Preloader / LK ブートログ共有リングバッファ） |

> **実測利用可能 RAM**: チューニング済 Linux 7.4 では合計 **`MemTotal = 1,848,196 KiB` (約 1,805 MiB)**（未チューニング比 +80 MiB 増、カーネルコード等削減含め実効 +113 MiB 増）+ LZ4 `zram` スワップ 1,280 MiB を利用可能。

---

## 9. Linux カーネル・ドライバ設定仕様とハードウェア固有制約

### 9.1 本リポジトリの 2 つのポート構成比較

| 項目 | Mainline ポート (`mainline/` + `uboot/`) | ストックカーネルポート (`aports/` + `tools/`) |
| --- | --- | --- |
| カーネル | **Linux 7.4** (`7.4.0-onyx-tuned`, パッチ 68 本) | Amazon Android **Linux 4.14.87** |
| ブートローダ | Stock LK (+ kaeru) → **Mainline U-Boot** → `extlinux.conf` | Stock LK → Android Boot Image 直起動 |
| グラフィックス | **DRM/KMS** (`mediatek-drm`) + **Mali-G52 Panfrost** (OpenGL ES) | MediaTek 独自 `fbdev`/DDP のみ（`/dev/dri` なし・GPU なし） |
| デスクトップ | Wayland (**Phosh / phoc** + greetd + Alpine/OpenRC) | X11 (**jwm** + matchbox-keyboard) |
| 無線 (MT6631) | 7.4 移植版 `btif_drv`, `onyx_conn_plat`, `connadp`, `wmt_drv`, `bt_drv`, `wmt_chrdev_wifi`, `wlan_drv_gen4m` + `wmtboot`/`stpbt-bridge` | ベンダー 4.14.87 `.ko` バイナリモジュール + `wmtboot`/`stpbt-bridge` |
| カメラ / コーデック | ISP 3.0 (`mtk-seninf`, `mtk-camsv`, `gc2375h`) + V4L2 M2M (`mtk-vcu`, `mtk-vcodec-dec/enc` + `vpud`) | 未対応 |
| 省電力 / サスペンド | `deep` サスペンド稼働、CPUFreq 16段、Thermal スロットリング、Type-C 1.5 A 充電 | 基本動作のみ |

### 9.2 Mainline カーネルコンフィグ設計（`onyx-pmos.config` + `onyx-tuned.config`）

- **アーキテクチャ最適化**: `CONFIG_NR_CPUS=4`, `CONFIG_ARM64_VA_BITS_39=y`（ページテーブル 3 段化による TLB ミス削減）, `CONFIG_COMPAT=n`, `-mtune=cortex-a53`, `CONFIG_UNMAP_KERNEL_AT_EL0=n` / `CONFIG_MITIGATE_SPECTRE_BRANCH_HISTORY=n`（Cortex-A53 は対象外）, Cortex-A53 非実装拡張（SVE/MTE/BTI/PAC 等）および他社 SoC Errata を全無効化。
- **メモリ・スワップ最適化**: `CONFIG_LRU_GEN=y` (MGLRU), `CONFIG_TRANSPARENT_HUGEPAGE_MADVISE=y` + cmdline `thp_anon=64K:always`, `CONFIG_MEMCG=n` / `CONFIG_BLK_CGROUP=n`（fork 44% 短縮・新規メモリ確保 31% 短縮）, `CONFIG_ZRAM_DEF_COMP_LZ4=y`, `CONFIG_LOG_BUF_SHIFT=18` (256 KiB)。
- **必須ドライバ設定**:
  - 基盤: `PINCTRL_MT8365=y`, `COMMON_CLK_MT8365*=y`, `MTK_SCPSYS_PM_DOMAINS=y`, `MTK_PMIC_WRAP=y`, `MFD_MT6397=y`, `REGULATOR_MT6357=y`, `MEDIATEK_WATCHDOG=y`, `MMC_MTK=y`
  - 電源・充電・USB: `USB_MTU3=y`, **`USB_MTU3_DUAL_ROLE=y`**（TCPC ロールスイッチ必須）, `PHY_MTK_TPHY=y`, `MFD_MT6370=m`, `TYPEC_TCPCI_MT6370=m`, `CHARGER_MT6370=m`, `BACKLIGHT_MT6370=m`, `REGULATOR_MT6370=m`, `MEDIATEK_MT6370_ADC=m`, `MEDIATEK_MT6359_AUXADC=m`, `BATTERY_MT6357=m`
  - 表示・GPU・メディア: `DRM_MEDIATEK=m`, `DRM_PANFROST=m`, `DRM_PANEL_JADARD_JD9365DA_H3=m`, `PHY_MTK_MIPI_DSI=m`, `MTK_SENINF30=m`, `MTK_CAMSV=m`, `PHY_MTK_MIPI_CSI_0_5=m`, `VIDEO_GC2375H=m`, `VIDEO_MEDIATEK_VCU=m`, `VIDEO_MEDIATEK_VCODEC=m`
  - 入力・音・センサ: `TOUCHSCREEN_GOODIX=m`, `KEYBOARD_MTK_PMIC=y`, `KEYBOARD_MT6779=m`, `KEYBOARD_GPIO=y`, `INPUT_MT6357_ACCDET=m`, `MC3416=m`, `LTR501=m`, `MTK_THERMAL=m`, `MTK_SOC_THERMAL=m`
- **カーネルコマンドライン（実機 `extlinux.conf`）**:
  ```text
  console=tty0 root=PARTLABEL=userdata rootwait rw loglevel=7 thp_anon=64K:always net.ifnames=0 panic=10 oops=panic
  ```

### 9.3 運用・開発上のハードウェア固有注意点

1. **GPIO Hog 厳禁**: `&pio` に `gpio-hog` を記述するとピンコントローラ初期化がデッドロックしブート不能になる（7 節参照）。
2. **`regulator_summary` 読取禁止（Linux 7.4）**: `/sys/kernel/debug/regulator/regulator_summary` を読むとレギュレータコアがロックアップする。
3. **Deep Suspend 起床ソース**: `deep` スリープから起床可能なのは **電源ボタン (MT6357 PWRKEY)** と **RTC アラーム (`mt6397-rtc`)** のみ（および Wakeup 設定済のカバー Hall センサ）。SSH 経由でテストする際は必ず事前に RTC アラームを設定すること。
4. **ストック 4.14 固有の注意点**:
   - `CONFIG_ANDROID_PARANOID_NETWORK=y` のため非 root プロセスは GID `3003` (`inet`) / `3004` (`net_raw`) 所属が必須。
   - カーネル起動時バックライト初期値は `78/255`（肉眼ではほぼ消灯に見えるため初期化時に `255` へ上げる必要がある）。
   - ベンダー 4.14.87 モジュール読込には `arch/arm64/kernel/module.c` の ADRP リロケーション許可と `CONFIG_PINCTRL_MT8168` の有効化が必要。
5. **Mesa と MM21 タイル動画**: Mesa 26.3.2 以前の `libgallium` は VDEC 出力の MM21 タイルフォーマット表示時にメモリを枯渇させるため、`mainline/mesa/` のパッチ済 `libgallium` を `/usr/local/lib` に配置する前提で `onyx-vpud` が起動する。
