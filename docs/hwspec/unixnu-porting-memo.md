# UniXNU (iOS / Darwin) 移植メモ — Amazon Fire HD 8 (2020, `amazon-onyx` / MT8168)

本メモは、MediaTek MT8168 搭載の Amazon Fire HD 8 (2020 / 2 GiB, `pvt1_1`) へ **[UniXNU](https://github.com/UniXNU/UniXNU)**（iOS 16.x / Darwin 22.x）を移植するための調査メモ・流用可能資産・`onyx` 実機パラメータ対応表をまとめたものである。

---

## 1. 流用できる既存 UniXNU / MediaTek / Mali-G52 資産

MT8168 専用の公式・コミュニティリポジトリは未作成だが、同世代 Bifrost GPU 搭載の **MT6768 (Helio G85)** 向け実績資産がそのままベースになる。

| リポジトリ / 資料 | 内容・流用ポイント |
| --- | --- |
| [UniXNU/UniXNU](https://github.com/UniXNU/UniXNU) / [Porting Guide](https://unixnu.com/porting/) | XNU ベース本体。4 KiB ページビルド (`CONFIG_XNU_ARM64_16K_PAGES=n`)、UEFI (`DarwinBoot`) |
| [UniXNU/GopFramebuffer](https://github.com/UniXNU/GopFramebuffer) | UEFI GOP フレームバッファドライバ |
| [Dracen-W/UniXNU-MT6768-common](https://github.com/Dracen-W/UniXNU-MT6768-common) | MT6768/MT6769Z 共通 SoC 定義（CPU トポロジ、GICv3、タイマ、Mali-G52 ノード、MediaTek クロック／電源／PWRAP）。これをベースに `UniXNU-MT8168-common` を起こせる |
| [Dracen-W/Mali-G52](https://github.com/Dracen-W/Mali-G52) | **MediaTek Mali-G52 (Bifrost v7 / Job Manager) ネイティブ XNU GPU ドライバ**。FW/GMU 不要、レジスタ初期化・`ARM_MALI_LPAE` ページテーブル・SW フェンス付ジョブ投入・Adreno740 互換 IOUserClient ABI を実装 |
| [Dracen-W/UniXNU-merlinx](https://github.com/Dracen-W/UniXNU-merlinx) | MT6768 実機（Redmi Note 9）で **iOS 16.7.16 (XNU 8796.141.3 / Darwin 22.6.0)** をターゲットにしたリファレンス実装 |

---

## 2. `amazon-onyx` (MT8168) 向けパラメータ対応表

実機ダンプ・詳細仕様書（[`01`〜`05`](01-soc-clock-power-irq.md)）から確定済みの値を UniXNU 要件へマッピングした一覧。

| 要素 | `amazon-onyx` (MT8168 / `pvt1_1`) 実機仕様 | UniXNU 側の対応方針 |
| --- | --- | --- |
| **CPU / ページ粒度** | 4 × Arm Cortex-A53 r0p4 (`MIDR 0x410fd034`, ARMv8.0-A, PAC/BTI/16K ページ非対応) | **`CONFIG_XNU_ARM64_16K_PAGES=n`** でビルド |
| **ターゲット iOS** | ARMv8.0-A のため iOS 26/27 系ユーザランドは非対応 | **`iOS 16.x`**（`arm64` / iPhone X `d221ap` ベース、`UniXNU-merlinx` と同様 iOS 16.7.16 等） |
| **ブートローダ / UEFI** | Stock LK (+ kaeru) → Mainline U-Boot (`0x40080000`) | U-Boot から **EDK2 UEFI** をチェインロード（または `booti`/`go` で起動）し、UEFI `DarwinBoot` + `GopFramebuffer` を立ち上げる |
| **フレームバッファ (GOP)** | 物理 **`0xB7850000`**, `800 × 1280`, stride `3200`, `ARGB8888`（LK が 3 面 `0xBB8000` 確保・点灯済） | EDK2 の SimpleFbDxe / GOP で `0xB7850000` をそのまま公開（OVL/DSI は再初期化不要） |
| **利用可能 DRAM (2 GiB)** | `0x40000000`–`0x545FFFFF` / `0x54630000`–`0xB4DFFFFF`（約 1.8 GiB） | **絶対除外領域**: ATF `0x54600000`–`0x5462FFFF`, TEE 保護 `0xB4E40000`–`0xB784FFFF`, FB `0xB7850000`–`0xB8407FFF`, MTEE `0xB87C0000`–`0xBFFBFFFF` |
| **割り込み (GICv3 + 極性)** | `GICD 0x0C000000` (`0x10000`), `GICR 0x0C080000` (`0x80000`, 4×128 KiB), **`MT_SYSIRQ 0x10200A80` (`0x20`)** | Active-Low SPI（GPU/I2C/USB/MSDC 等）は **`MT_SYSIRQ` の該当ビットに `1` を立てて反転** させること |
| **タイマ / SMP** | ARMv8 Generic Timer **13 MHz** (PPI 30), Systimer `0x10017000` (SPI 138), **PSCI v1.1** (`smc`, `CPU_ON=0xC4000003`) | 標準 ARM64 タイマ & PSCI で 4 コア起動可能 |
| **Watchdog** | TOPRGU `0x10007000`（U-Boot が 60 秒で有効化したまま遷移） | EDK2 / XNU 初期段階で **`writel(0x22000000, 0x10007000)`** により必ず停止 |
| **GPU (`Mali-G52`)** | Base **`0x13040000`** (`0x4000`), ID **`0x7402`** r1p0 (Bifrost v7 Job Manager), **`shader_present = 0x1` (MC1)**, `l2_present = 0x1` | `Dracen-W/Mali-G52` のベース・コアマスク (MC2→MC1)・IRQ (**Job=SPI 203, MMU=SPI 202, GPU=SPI 201**) を MT8168 向けに調整 |
| **GPU 電源・クロック** | `MFG_PWR_CON 0x10006338` (`PWR_STATUS 0x10006180/184`, `BIT(4)`), `MFG_CG 0x13000000` (`CLR +0x8`), `MFGPLL 0x1000C218/21C/224`, OPP 450/560/800 MHz | `PWRAP 0x1000D000` (MT6357) の **`VCORE` は 0.80 V 固定**（下げると MM/DRAM と競合してハングする） |
| **タッチ / 入力** | Goodix **GT9110** (I2C1 `0x11008000`, addr `0x5D`, INT GPIO 5 / EINT 5, RST GPIO 4)、電源/Vol- (`MT6357 0x0024`), Vol+ (`Keypad 0x10010004`) | 将来的に IOKit タッチドライバ／キー入力を接続 |
| **USB / ストレージ** | 標準 **xHCI 1.0 `0x11200000` (SPI 67)**（IPPC `0x11203E00` で Host 切替）、eMMC `0x11230000` (MSDC0, SPI 23), microSD `0x11240000` (MSDC1, SPI 24) | まず RAMDisk または xHCI 経由 USB ストレージでブート確認 → 後段で MSDC ドライバ検討 |

---

## 3. 作業ロードマップ（着手時の手順）

1. **Step 1: EDK2 UEFI + GOP の立ち上げ**
   - 既存 U-Boot（`uboot/`）から RAM 経由（`rescue-boot`）で無破壊ロードできる **MT8168 向け EDK2 UEFI** を作成。
   - `0xB7850000` (800×1280 ARGB8888) で UEFI Shell / GOP 出力、TOPRGU 停止、正しいメモリマップ（ATF/TEE 除外）を確認。
2. **Step 2: `UniXNU-MT8168-common` の作成と XNU 最小起動**
   - `Dracen-W/UniXNU-MT6768-common` をベースに、MT8168 のメモリマップ・GICv3 (+ `MT_SYSIRQ`)・13 MHz タイマ・PWRAP・SCPSYS・APMIXEDSYS を反映。
   - `CONFIG_XNU_ARM64_16K_PAGES=n` で XNU をビルドし、`DarwinBoot` + `GopFramebuffer` 経由で画面にカーネルログを出す。
3. **Step 3: `Dracen-W/Mali-G52` 統合と iOS 16.x ユーザランド**
   - `0x13040000` / MC1 (`shader_present=0x1`) / SPI 201–203 / `MFG` 電源・クロック定義で `Mali-G52` ドライバを統合。
   - `UniXNU-merlinx` (iOS 16.7.16) を参考にユーザランド＋タッチ／USB へ展開。
