# Volume 5: ブートチェーン完全解析・ベアメタル／独自 OS 移植ハンドブック・エラッタ集

本書は Linux 以外の OS（FreeBSD / NetBSD / Haiku / Rust 独自カーネル / Zephyr / ベアメタルファームウェア等）を Amazon Fire HD 8 (2020, `onyx`) へ移植する開発者が、**最初の 1 文字の UART 出力・最初の 1 ピクセルのフレームバッファ描画から、SMP 起動・割り込み・ストレージ・USB まで迷わず到達するための完全ハンドブック**である。

---

## 5.1 エントリポイント時点のハードウェア引き継ぎ状態（LK / U-Boot → あなたのカーネル）

U-Boot の `booti`（または LK 直接起動）で AArch64 カーネルへ制御が渡された瞬間の正確な CPU / メモリ / 周辺機器状態:

| 項目 | U-Boot `booti` 遷移時（推奨） | ストック LK 直接遷移時 |
| --- | --- | --- |
| **例外レベル (EL)** | **Non-Secure EL1**（または EL2 なし・EL3 は ATF が専有） | **Non-Secure EL1**（`bootopt=64S3,32N2,64N2` 必須） |
| **レジスタ引数** | `x0 = DTB 物理アドレス` (`0x47C00000`), `x1=x2=x3=0` | `x0 = LK が加工した DTB 物理アドレス` (`0x54000000`) |
| **ロードアドレス** | `0x40200000` (ARM64 Image ヘッダ `text_offset` 準拠) | `0x40080000`（`wrap-lineage.py` + `tramp.S` 経由） |
| **MMU / キャッシュ** | MMU OFF、D-Cache 無効・フラッシュ済、I-Cache ON/OFF 不定 | MMU OFF、キャッシュクリーン済 |
| **CPU コア状態** | CPU0 のみ動作、**CPU1..3 は PSCI OFF**（`PSCI_CPU_ON` SMC で起動） | 同左 |
| **CPU 周波数 / 電圧** | **1400 MHz / VPROC 0.80 V**（`ARMPLL` 稼働済） | 同左 |
| **Generic Timer** | **`CNTFRQ_EL0 = 13,000,000` (13 MHz)** 稼働済 | 同左 |
| **Watchdog (TOPRGU)** | **60 秒タイムアウトで稼働中** (`0x10007000`) — 起動直後に停止またはキック必須！ | 稼働中 |
| **UART0 (`0x11002000`)** | **921,600 bps 8N1 初期化済・即送信可能** | 同左 |
| **ディスプレイ & FB** | **800×1280 ARGB8888, 物理 `0xB7850000`, stride `3200` がスキャンアウト中**（U-Boot が 3 面クリア済、バックライト点灯済） | 同左（ただし Layer 3 `0xB7C38000` に LK の文字が残存するためクリア要） |
| **PMIC Wrap (`0x1000D000`)** | **SI キャリブレーション済・WACS2 即利用可能** | 同左 |
| **M4U IOMMU (`0x10205000`)** | **無効（物理アドレスパススルー）** | 同左 |

---

## 5.2 独自カーネル／ベアメタル 最短ブリングアップ・レシピ

### Step 1: 最初に必ずやる 3 つのこと（アセンブリ〜C エントリ直後）

1. **Watchdog を止める**（60 秒後の強制リセット防止）:
   ```c
   *(volatile uint32_t *)0x10007000 = 0x22000000; // WDT_MODE_KEY | EN=0
   ```
2. **UART0 へ即デバッグ出力**（初期化不要、即座に動く）:
   ```c
   static void uart_putc(char c) {
       while (!(*(volatile uint32_t *)0x11002014 & 0x20)) {} // LSR.THRE
       *(volatile uint32_t *)0x11002000 = (uint32_t)c;
   }
   ```
3. **フレームバッファへ即描画**（初期化不要、800×1280 ARGB8888 リニア FB）:
   ```c
   volatile uint32_t *fb = (volatile uint32_t *)0xB7850000UL;
   fb[y * 800 + x] = 0xFF00FF00; // 緑（A=0xFF, R=0x00, G=0xFF, B=0x00）
   // MMU/D-Cache 有効時は dc cvac (キャッシュクリーン) を忘れないこと！
   ```

### Step 2: 安全に使える RAM 領域と「絶対に触ってはいけない」禁止領域

2 GiB モデル (`pvt1_1`) におけるページアロケータ初期設定:

- **安全に使える領域**:
  - `0x40000000` – `0x543FFFFF` (324 MiB) ※自カーネル配置域を除く
  - `0x54630000` – `0xB2FFFFFF` (~1,513 MiB) ※`0x602C0000..0x602FFFFF` (mdump) は上書きしても実用上無害だが予約推奨
  - `0xB3400000` – `0xB3FFFFFF` (12 MiB) & `0xB4300000` – `0xB4DFFFFF` (11 MiB) ※Connsys 不使用なら `0xB3000000..0xB4DFFFFF` 全 30 MiB 使用可
- **絶対にアクセス禁止（例外発生または書込無視・ハング）**:
  - **`0x54600000` – `0x5462FFFF`** (192 KiB): **ATF (EL3) EMI MPU ロック領域**
  - **`0xB4E40000` – `0xB784FFFF`** (~42 MiB): **TEE 保護領域（Linux/Non-Secure からの書込が黙って無視され、まれにシステム不安定化）**
  - **`0xB7850000` – `0xB8407FFF`** (12 MiB): **稼働中 OVL フレームバッファ**（OVL 停止前に上書きすると画面が乱れる）
  - **`0xB87C0000` – `0xBFFBFFFF`** (~120 MiB): **MTEE (TrustZone) EMI MPU ロック領域**

### Step 3: 割り込み（GICv3 + `MT_SYSIRQ`）の正しい立ち上げ方
1. GICv3 Distributor (`0x0C000000`) と各コアの Redistributor (`0x0C080000 + cpu * 0x20000`)、`ICC_SRE_EL1` / `ICC_IGRPEN1_EL1` を初期化。
2. **重要**: SPI 番号 `spi` (GIC INTID `32 + spi`) を有効化する前に、必ず `MT_SYSIRQ` (`0x10200A80`) で極性を設定する:
   ```c
   // Active-Low / Falling-Edge のペリフェラル (UART0=35, I2C0..3=28..31, MMC0/1=23/24, USB=16 等)
   volatile uint32_t *intpol = (volatile uint32_t *)(0x10200A80UL + (spi / 32) * 4);
   *intpol |= (1U << (spi % 32));  // 1 = 極性反転 (Low→High)
   // GICv3 側は常に Level-High (0b00) または Edge-Rising (0b10) に設定
   ```
3. `arch_timer` は PPI 30（`GICR` 内 `ISENABLER0` bit 30）なので `MT_SYSIRQ` は通らない。

### Step 4: セカンダリ CPU (CPU1..3) の起動（PSCI SMC）
```c
// x0 = 0xC4000003 (PSCI_CPU_ON_64), x1 = target_cpu (1, 2, or 3), x2 = entry_pa, x3 = ctx
register uint64_t x0 __asm__("x0") = 0xC4000003ULL;
register uint64_t x1 __asm__("x1") = cpu_id;
register uint64_t x2 __asm__("x2") = entry_phys_addr;
register uint64_t x3 __asm__("x3") = context_id;
__asm__ volatile("smc #0" : "+r"(x0) : "r"(x1), "r"(x2), "r"(x3) : "memory");
// 戻り値 x0 == 0 で成功
```

### Step 5: 物理ボタンのポーリング読取（割り込み不要・ベアメタルメニュー用）
- **Power ボタン**: `!(pmic_read16(0x0024) & (1 << 1))`
- **Volume Down ボタン**: `!(pmic_read16(0x0024) & (1 << 3))`
- **Volume Up ボタン**:
  ```c
  // 初回のみ Keypad 有効化
  *(volatile uint32_t *)0x10010018 = 0x400;          // KPD_DEBOUNCE = 32ms
  *(volatile uint32_t *)0x10010020 = (1<<10)|(1<<4); // KPD_SEL
  *(volatile uint32_t *)0x10010024 = 1;              // KPD_EN
  bool vol_up = !(*(volatile uint32_t *)0x10010004 & 1); // KPD_MEM1 bit 0
  ```

### Step 6: ソフトウェア再起動・電源 OFF・LK Fastboot 突入
- **電源 OFF**: `smc #0` with `x0 = 0x84000008` (`PSCI_SYSTEM_OFF`)
- **通常再起動**: `smc #0` with `x0 = 0x84000009` (`PSCI_SYSTEM_RESET`) または TOPRGU `WDT_SWRST` (`0x10007014 = 0x1209`)
- **次回起動時に LK Fastboot へ強制突入（文鎮回避の生命線）**:
  - 方法 A（PMIC RTC レジスタのみ・eMMC 書込不要）:
    ```c
    uint16_t pdn1 = pmic_read16(0x05B4);
    pmic_write16(0x05B4, pdn1 | (1 << 13));       // RTC_PDN1_FAST_BOOT
    pmic_write16(0x05C2, 1);                      // RTC_WRTGR
    while (pmic_read16(0x0588) & (1 << 6)) {}     // Wait RTC_BBPU.CBUSY == 0
    // その後 PSCI_SYSTEM_RESET
    ```
  - 方法 B（`misc` パーティション BCB）: `mmcblk0p4` 先頭に `"bootonce-bootloader\0"` を書き込んで再起動（kaeru 付 LK が消費してクリア）。

---

## 5.3 安全なテスト・イメージパッキング仕様

### 5.3.1 RAM からの無破壊テスト（U-Boot 導入済環境）
フラッシュを書き換えずに独自カーネル／ベアメタルバイナリをテストする最も安全な手順:
1. レスキュー U-Boot（`recovery` パーティション、Vol+ 起動または `reboot-pmos`）へ入る。
2. ホスト PC から `mainline/tools/rescue-boot` または `fastboot oem run` を使い、microSD または RAM (`0x40200000`) へロードして `booti` / `go` で実行する。
3. 失敗しても電源長押しリセットで即座に既定 OS へ戻る。

### 5.3.2 LK に直接ロードさせる Android Boot Image v1 仕様（`uboot/mkbootimg-onyx.py` & `wrap-lineage.py`）
- **ヘッダ**: `ANDROID!` マジック、Header Version `1` (1648 B)、Page Size `2048` B、`os_version = 0x220001ac`
- **必須アドレス**: `kernel_addr = 0x40080000`, `ramdisk_addr = 0x55000000`, `tags_addr = 0x54000000`
- **必須 cmdline**: `bootopt=64S3,32N2,64N2`（AArch64 起動指定）
- **必須連結 DTB**: `gzip(Image)` の直後に連結した DTB のルートノードに **`version = "pvt1_1";`** と `/chosen { bootargs = "..."; };` が存在すること（`bootargs` が空だと LK がアサート停止する）。
- **最小サイズ制約の回避**: ストック LK は小さいカーネルイメージを拒否する。小さい独自バイナリを起動するには `wrap-lineage.py` のように 10 MB 以上のパディング（または既存 ARM64 Image）末尾 4 KiB 境界へ `tramp.S` + 実ペイロードを配置し、オフセット `+4` の `code1` に `b <tramp>` (`0x14000000 | ((off - 4) >> 2)`) を書き込む。`tramp.S` は `x0` を破壊せずペイロードを `0x40080000` へコピーし `dsb sy; ic iallu; dsb sy; isb; br x4` で実行する。

---

## 5.4 ハードウェア固有の罠・シリコンエラッタ完全カタログ（ハマりどころ一覧）

本機のポーティング作業で実測・解明された「ドキュメントなしでは絶対に詰まる 14 の罠」をまとめる:

| # | 領域 | 症状 | 真の原因と回避策 |
| :-: | --- | --- | --- |
| 1 | **Pinctrl** | eMMC も USB も認識せずブート停止 | `pinctrl-mt8365` は GPIO 登録後にピンレンジを張るため、DTS に `gpio-hog` を置くと永久デファーする。通常デバイスの pinctrl state を使うこと。 |
| 2 | **IRQ** | ペリフェラル割り込みが嵐または不達 | `MT_SYSIRQ (0x10200A80)` の `INTPOL` に `1` を立てずに Active-Low 周辺機器を GICv3 で有効化しているため。 |
| 3 | **クロックゲート** | VDEC/VENC にアクセスするとハング | INFRACFG/MM/MFG/CAM は `CLR=1` で ON なのに、**VDEC と VENC だけは反転（`SET=1` で ON）**。 |
| 4 | **PMIC VSRAM** | CPUFreq で電圧変更するとクラッシュ | `MT6357_LDO_VSRAM_CON0 (0x19fa)` / `CON1 (0x19fc)` の書込マスクは `0x7f00` ではなく **`0x007f`**。 |
| 5 | **PMIC VCORE** | GPU 450 MHz 遷移でランダムフリーズ | `VCORE` は MM (457 MHz) / DRAM と共用。DVFS なしの OS では **`VCORE = 0.80 V` 固定**にする。 |
| 6 | **PMIC VAUX18/VIO28** | 起動 31 秒後にバッテリー -40 ℃・センサ応答不能 | 未使用レギュレータ自動停止で `VAUX18`（NTC プルアップ）と `VIO28`（MC3416/LTR-559）が落ちる。常時 ON または消費者指定必須。 |
| 7 | **Display OVL** | 起動 8 回に 1 回画面が真っ黒で固まる | LK スキャンアウト中に `OVL_EN=0` → クロック停止すると RDMA が永久ハング (`0x40000004`)。`OVL_SRC_CON=0` → `OVL_FME_CPL_INT` を 2 回待ってから停止。 |
| 8 | **Display GAMMA** | ガンマ LUT 有効化で画面四隅が黒く欠ける | `DISP_GAMMA_CORNER_MASK (0x14012034)` がデフォルト有効。`0` を書き込んで無効化すること。 |
| 9 | **Display DSI** | 映像がずれる／映らない | 両パネルとも 468 Mbps/lane の **Non-Continuous Clock (Sync-Event)** 動作。HFP 内にクロック LP↔HS 遷移を収める `DSI_HSTX_CKL_WC` 計算が必須。 |
| 10 | **IOMMU M4U** | DRM 起動直前に M4U Translation Fault 連発 | OVL0 が物理 `0xB7850000` を読み続けている間に M4U が ON になる。有効化前に `0xB7850000` (12 MiB) を 1:1 マップすること。 |
| 11 | **eFUSE Thermal** | 温度がデタラメになる | ストック DTB は `0x580` と書くが、実際のキャリブレーション値は **`0x11C50180` (12 バイト)**。 |
| 12 | **USB Suspend** | USB ケーブル接続時にサスペンド失敗 | ガジェットの soft-disconnect で D+ プルアップ解除後、MTU3 IPPC は `ip_sleep` にならない。システムサスペンド時はスリープ待機をスキップ。 |
| 13 | **Camera I2C** | 2 GiB 機でリア／フロントが衝突 | 2 台とも GC2375H (`0x17`) 固定。非使用側を `PWDN=1, RST=0` に保ち、必ず 1 台ずつ電源投入する。 |
| 14 | **MT6631 Connsys** | MCU が起動せず `0x18002600 != 0x1D1E` | ROM パッチの EMI オフセットを 0 で渡すと全パッチが重なる。ヘッダ `+0x18` から `MCU=0x0, BT=0x80000, WiFi=0x140000` を正しく渡すこと。 |
