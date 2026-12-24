# 各種 OS 移植検討メモ — Amazon Fire HD 8 (2020, `amazon-onyx` / MT8168)

本メモは、Amazon Fire HD 8 (2020 / 2 GiB, `pvt1_1`) へ Linux 以外の OS を移植する際の候補ごとの技術的相性・勝ち筋・ハードウェア上の壁・デバッグ手法を整理したものである。UniXNU (iOS / Darwin) については個別メモ [`unixnu-porting-memo.md`](unixnu-porting-memo.md) を参照。

---

## 0. 全 OS 共通の前提（`onyx` の強み・制約・殻割りなしデバッグ）

### 強み
- **起動済みリニアフレームバッファ**: LK / U-Boot が **`0xB7850000`** (`800×1280`, stride `3200`, `ARGB8888`) とバックライトを点灯したまま渡すため、GPU／DSI ドライバなしでも即座に画面出力できる。
- **標準化された中核 IP**: **GICv3** (`0x0C000000`/`0x0C080000`) + **ARMv8 Generic Timer (13 MHz)** + **PSCI v1.1** (`smc`) により、SMP とタイマ割り込みは汎用 ARM64 コードがそのまま動く。
- **標準 xHCI 1.0 ホスト**: USB Host **`0x11200000` (SPI 67)** は標準 xHCI。IPPC (`0x11203E00`) を Host モードに切り替えれば、MediaTek 専用ストレージ／NIC ドライバを書かずに USB メモリ起動や USB キーボード／マウス／Ethernet が使える。
- **無破壊 RAM テスト**: 導入済み U-Boot + `rescue-boot` により eMMC を一切書き換えずに RAM (`0x40200000`) テスト可能。

### 共通の制約・注意点
- **CPU**: 4 × Cortex-A53 r0p4 (**ARMv8.0-A**)。ARMv8.1+ (LSE / POPCNT / PAC / BTI) および 16 KiB ハードウェアページは非対応（4 KiB / 64 KiB のみ）。
- **RAM**: 2 GiB（実効約 1.8 GiB）。ATF (`0x54600000`–`0x5462FFFF`), TEE 保護 (`0xB4E40000`–`0xB784FFFF`), FB (`0xB7850000`–`0xB8407FFF`), MTEE (`0xB87C0000`–`0xBFFBFFFF`) を必ずメモリマップから除外すること。
- **割り込み極性**: Active-Low SPI は **`MT_SYSIRQ` (`0x10200A80`)** でビットを `1` にして反転必須。
- **Watchdog**: TOPRGU (`0x10007000`) が稼働中のまま遷移するため、初期段階で `0x22000000` を書いて停止すること。
- **UART0 なし（殻割りなし）でのデバッグ手法**:
  1. `0xB7850000` への直接フォント描画（fbconsole）
  2. DRAM `ramoops` (`0x54471000`) 領域へのログ書き出し → 再起動後に Linux / U-Boot から回収
  3. USB（xHCI / MTU3）経由のシリアル／ネットワーク

---

## 1. Windows 10 ARM64 (WoA) / Windows 10X

- **難易度**: 中〜高（デスクトップ到達までの勝ち筋が最も明確）
- **対応バージョン**: **Windows 10 ARM64 (1709〜22H2)** / **Windows 11 23H2 まで**（※Windows 11 24H2 以降は ARMv8.1 LSE/POPCNT 必須のため Cortex-A53 では起動不可）
- **ハードウェア相性**:
  - GICv3 + Generic Timer 13 MHz + PSCI v1.1 + ARMv8.0 が Windows ARM64 の標準 ACPI 要件に一致。
  - GPU ドライバがなくても **WARP（Microsoft Basic Display / ソフトウェア描画）** でデスクトップまで動作する。
- **ブート・移植ステップ**:
  1. U-Boot (`CONFIG_EFI_LOADER=y`) または EDK2 UEFI で **UEFI + GOP (`0xB7850000`) + 最小 ACPI テーブル**（`MADT` GICv3, `GTDT` 13 MHz, `FADT`, `SPCR`, `DSDT`）を提供。
  2. まず RAMDisk (VHD) または **IPPC Host 切替済の標準 xHCI (`0x11200000`, ACPI `PNP0D10`)** + 標準 `usbxhci.sys` で USB メモリから Windows 起動。
  3. 拡張ドライバ自作: KMDF で `i2c-mt65xx` + **Goodix GT9110 (`0x5D`) タッチドライバ**、Storport で **MSDC0/1 eMMC・microSD ドライバ**を作成すればスタンドアロン稼働。

---

## 2. LiberNT / ReactOS ARM64

- **難易度**: 中（オープンソースなので独自ハード対応を直書きできる）
- **特徴・勝ち筋**:
  - UEFI + GOP + GICv3 前提の構成は WoA と共通だが、カーネルおよびドライバのソースが手元にあるため、`MT_SYSIRQ` 極性反転・`TOPRGU` 停止・MediaTek I2C / GT9110 / MSDC0 を自由に実装・デバッグできる。
  - 2 GiB RAM でも余裕があり、実験・ドライバ開発の教材兼プラットフォームとして最適。

---

## 3. Windows RT (8.0 / 8.1) / Windows Phone 8.1 / Windows 10 Mobile

### 3.1 製品版 ARM32（Windows RT 8.x / WP 8.1 / Windows 10 Mobile 1511〜1709 Build 15254）
- **難易度**: 極高（絵面・2 GiB 軽快さは最強だが **GICv3 の壁** が大きい）
- **AArch32 起動経路**:
  - Cortex-A53 は AArch32 (ARMv7 Thumb-2) 実行に対応しており、実機 Preloader/LK ログに `64S3, 32N2, 64N2` が確認済。EL1 からは自力で 32-bit へ落ちられないため、**LK の `bootopt` で `32N2` を指定して 32-bit ARM 版 EDK2 UEFI を起動する**。
- **最大の壁（GICv2 前提 vs 実機 GICv3）と突破口**:
  - 製品版 ARM32 の HAL は GICv2 前提。本機は EL3 ATF が GICv3 で起動しているため、
    1. `GICC (0x0C400000)` の GICv2 互換モード（`ICC_SRE_EL1.SRE=0`）が EL3 から許可されているか実機検証する。
    2. 不可の場合、Windows 10 Mobile (ARM32) では **ACPI `CSRT`＋カスタム HAL Extension DLL (`halext*.dll`)** で **GICv3 (`0x0C000000`/`0x0C080000`)＋`MT_SYSIRQ (0x10200A80)`** 対応を自作実装する。

### 3.2 ARM64 版 Windows 10 Mobile / WCOS / CShell・MobileShell 構成
- **難易度**: 中〜高（AArch64 のまま **GICv3 標準対応** なので ARM32 よりはるかに素直）
- **ビルド選定のポイント**:
  - 製品版 W10M (`15254`) は ARM32 のみであり、ARM64 版の「Mobile」系は **OneCore / WCOS / AndromedaOS / MobileCore 系（16299〜18xxx 世代）** または **Windows 10 ARM64 (1709〜21H2)＋MobileShell** 構成になる。
  - Cortex-A53 は **ARMv8.0-A** なので、ARMv8.1+ (LSE/POPCNT) を要求する Windows 11 24H2 以降のカーネル世代は避け、**Build 16299〜19044 (1709〜21H2) 世代** を選ぶこと。
  - **2 GiB RAM 対策**: 1709 (16299) / 1803 (17134) / 1903 世代や軽量な WCOS/MobileCore 系の方がメモリ消費が少なく現実的。
- **失敗しない 2 段階ブリングアップ戦略**:
  1. **Phase 1（基盤検証）**: Microsoft 公式 ADK で作れる **Windows PE ARM64**（RAMDisk 300〜500 MB）で **EDK2/U-Boot UEFI + ACPI (`MADT` GICv3, `GTDT` 13 MHz, `FADT`, `DSDT` xHCI `PNP0D10`) + GOP (`0xB7850000`)** を起動し、USB (xHCI) と自作 ARM64 ドライバ（KMDF `i2c-mt65xx` + Goodix GT9110 タッチ、Storport MSDC）を完成させる。
  2. **Phase 2（本命載せ替え）**: 同じ UEFI / ACPI / 自作 ARM64 ドライバ群をそのまま流用して、本命の ARM64 Mobile / WCOS / Windows 10 ARM64 + MobileShell イメージへ差し替える。

---

## 4. Plan 9 / 9front (`arm64`)

- **難易度**: 低〜中（**「ゼロから全部自前」で最も楽しく・完成度高く仕上がる候補**）
- **ハードウェア相性**:
  - 9front は AArch64 (`7c`/`7a`/`7l`)・GICv3・Generic Timer・PSCI・`usbhxhci` を標準搭載しており、ボード固有実装（`sys/src/9/mt8168` 相当）は極小の C ファイル数本で完結する。
  - U-Boot `booti` で直接起動でき、UEFI/ACPI の構築が不要。
- **構成案と `onyx` 独自ギミック**:
  - **画面 (`screen.c`)**: `0xB7850000` (800×1280 ARGB32) を `memdraw` に直結して即 `rio` / `acme` 表示。
  - **割り込み (`gic.c`)**: 既存の GICv3 に `MT_SYSIRQ (0x10200A80)` 極性反転を数行追加。
  - **USB (`usbhxhci`)**: `0x11200000` (SPI 67) を接続し、USB キーボード・マウス・ストレージ・NIC を利用。
  - **ストレージ (`sdmtk.c`)**: Vol.3 の MSDC0/1 仕様で `SDio` ドライバを 1 本書けば microSD 上の `gefs` / `hjfs` から完全スタンドアロン起動。
  - **3 ボタンマウス再現ギミック**: Goodix GT9110 タッチ（左クリック）＋物理ボタン **Vol+ (`0x10010004`) ＝中クリック**、**Vol- (`MT6357 0x0024`) ＝右クリック** に割り当てれば、タブレット単体で `rio` のメニュー操作や `acme` の chording が完結する。

---

## 5. Haiku OS (`arm64`)

- **難易度**: 中〜高（ARM64 ポート自体が発展途上のため希少性が高い）
- **ハードウェア相性**:
  - U-Boot UEFI (`CONFIG_EFI_LOADER=y`) + GOP (`0xB7850000`) + DTB で `haiku_loader.efi` からブート可能。
  - GICv3 + Generic Timer + PSCI + 標準 xHCI (`0x11200000`) の組み合わせで起動・USB 入力まで狙える。

---

## 6. ChromeOS / ChromiumOS（`corsola` / `kukui` / `arm64-generic` 流用）

- **難易度**: 低〜中（**実用の完成度と移植コストのバランスが最強**）
- **ハードウェア相性**:
  - MediaTek ARM64 Chromebook（`corsola` = MT8186 / Mali-G52、`kukui` = MT8183）が Google 公式で存在するため、**既存の Linux 7.4 カーネル＋`mediatek-drm`＋Mali-G52 Panfrost をそのまま活かして GPU アクセラレーション付きで動かせる**。
  - 特に `corsola` (MT8186) の公式リカバリは同じ Mali-G52 + Mesa Panfrost (`panfrost_dri.so`) を搭載しているため、GPU ブロブの不整合が起きない。
  - タブレットモード（スワイプジェスチャ・ソフトキーボード・画面分割・PWA）が 800×1280 + Goodix GT9110 タッチと抜群に噛み合う。
- **実機（2 GiB `onyx`）での構築ポイント**:
  - **ブート**: 本家の Depthcharge / vboot は使わず、U-Boot (`extlinux.conf`) から Linux 7.4 カーネルで ChromeOS の `ROOT-A` パーティションを `rw`（dm-verity 無効）で直接起動する。
  - **カーネルコンフィグ**: `onyx-tuned.config` ではなく `onyx-pmos.config` をベースに、**`CONFIG_MEMCG=y`, `CONFIG_CGROUPS=y`, `CONFIG_NAMESPACES=y`, `CONFIG_SECCOMP=y`, `CONFIG_OVERLAY_FS=y`, `CONFIG_SQUASHFS=y`, `CONFIG_FUSE_FS=y`, `CONFIG_SECURITY=y`** を有効化。
  - **32-bit ユーザランド注意**: `kukui` 等の旧 ARM64 Chromebook イメージは 64-bit カーネル＋**32-bit ARM ユーザランド**のため、流用時は必ず **`CONFIG_COMPAT=y`** を有効にする（64-bit ユーザランドなら ChromiumOS `arm64-generic` 等）。
  - **2 GiB RAM 対策**: ARCVM / Crostini は無効前提とし、ChromeOS 標準の **LZ4 zram** を活用する（ブラウザ＋PWA＋タブレット UI なら 2 GiB で実用可能）。
  - **Wi-Fi (`MT6631`)**: ChromeOS の init (`Upstart`) に `/etc/init/mtk-wifi.conf` を追加し、`shill` 起動前にベンダーモジュール群を `insmod`＋`wmtboot init 0x23` すれば、`shill` が `wlan0` をそのまま管理できる。
  - **動画デコード**: 本機 VDEC は MM21 タイル＋`vpud` 前提のため、初期状態では Chrome 側 HW デコードを無効（SW デコード）にして安定動作を優先する。

---

## 7. Echo Show 8 OS（Fire OS 7 版 / Vega OS 版）

- **概要**: Amazon Echo Show 8 は世代によって **Fire OS 7（Android 9 ベース）** と **Vega OS（旧名 Kepler・素の Linux＋React Native ベース）** の 2 系統があり、`onyx`（Fire HD 8 2020）と非常に近いハードウェア基盤を持つ。
- **アプローチ A: Fire OS 7 版 Echo Show 8（第2世代など）の移植**
  - **ハードウェア相性**: Echo Show 8（第2世代）は MediaTek MT8183＋Fire OS 7（Android 9）＋**1280×800（8インチ）** で、`onyx`（MT8168＋Fire OS 7＋800×1280）と解像度・世代・ベンダー構造がほぼ共通。
  - **移植手法**: Android Treble 構造を活かし、`onyx` の `boot`（4.9 ベンダーカーネル）＋`vendor`（HAL / Mali / Wi-Fi / Touch）をそのまま維持したまま、`system` 側へ Echo Show 8 のシステムイメージ／Alexa SmartDisplay UI（`Knight` 関連 APK 群）を移植する。
  - **課題**:
    - **Amazon デバイス認証**: OOBE／Alexa 登録時に端末の `device_type`・DSN・工場証明書（`kb` / `dkb` / TEE Keymaster）を検証するため、本番クラウド登録をそのまま通すのは難しく、OOBE スキップやオフライン UI 起動・登録バイパスが焦点になる。
    - **マイク配列**: Echo Show 8 の遠距離 4 マイク＋専用 DSP を前提としているため、単一マイクの `onyx` ではウェイクワード周りに調整が必要。
- **アプローチ B: Vega OS 版 Echo Show（Echo Show 5 第3世代 / 新型 Echo Show 8・Echo Hub 等）の移植**
  - **ハードウェア相性**: Vega OS は Android を廃した **Yocto 系 Linux＋Wayland/DRM＋React Native** 構成のため、`onyx-linux` の **メインライン Linux カーネル＋`mediatek-drm`＋Mali-G52 Panfrost** の上に rootfs として丸ごと載せて動かせる可能性が高い。
  - **課題**: ファームウェアダンプ／OTA の入手性、およびクラウド認証時のデバイス証明書チェック。

---

## 8. その他（マイクロカーネル・BSD 系）

| OS | 特徴・向いている目的 |
| --- | --- |
| **FreeBSD / OpenBSD (`arm64`)** | U-Boot UEFI + 既存 Linux DTB 流用で最短ブート可能。クリーンなカーネル空間で `mtksd` / `mtki2c` / `gt9110` ドライバ開発の練習台として優秀。 |
| **Redox OS (Rust)** | Rust でマイクロカーネル＋ユーザ空間ドライバ（I2C / GT9110 / MSDC / MT6370）をゼロから書きたい場合の最良ターゲット。 |
| **Genode (Sculpt OS)** | コンポーネント指向 OS として ARM64 + GICv3 + SimpleFB + xHCI 上で実験可能。 |

---

## 9. 候補比較サマリ

| OS 候補 | 起動方式 | GPU 活用 | 最大の壁 | 面白さ・到達しやすさ |
| --- | --- | :---: | --- | --- |
| **ChromeOS / ChromiumOS** | U-Boot `extlinux.conf` + 既存 Linux 7.4 | **○ (Mali-G52 Panfrost)** | 2 GiB RAM 調整、`COMPAT` / Upstart Wi-Fi 設定 | ★★★★★（最短で GPU 付き実用タブレット化） |
| **UniXNU (iOS 16.x)** | U-Boot → EDK2 UEFI/GOP | **○ (`Dracen-W/Mali-G52`)** | EDK2 構築、4 KiB XNU 調整 | ★★★★★（GPU あり iOS 16 は圧巻） |
| **Echo Show 8 (Fire OS 7 / Vega OS)** | `onyx` vendor + Treble `system` / または Linux 7.4 + Vega rootfs | **○ (Vendor Mali / Panfrost)** | Amazon デバイス認証（DSN/証明書）、OTA 入手性 | ★★★★★（同じ 1280×800 8 インチで兄弟機レベル） |
| **Windows 10 ARM64 / LiberNT** | U-Boot EFI or EDK2 + ACPI | × (WARP SW描画) | ACPI 記述、eMMC/Touch ドライバ | ★★★★★（xHCI で即起動＆実用的） |
| **Plan 9 / 9front (`arm64`)** | U-Boot `booti` 直接 | × (FB `memdraw`) | なし（ほぼ全部自前で完結） | ★★★★★（最速でデスクトップ＆3ボタン再現） |
| **Windows RT / WP8.1** | 32-bit ARM UEFI + ACPI | × (WARP SW描画) | **GICv2 前提 vs 実機 GICv3** | ★★★★☆（ロマン最高だが高難度） |
| **Haiku / Redox / BSD** | U-Boot EFI + DTB | × (SimpleFB) | 各 OS の ARM64 成熟度・周辺ドライバ | ★★★★☆（希少性・ドライバ自作向き） |
