# Volume 4: Display (DDP/DSI/Panel)・GPU・Audio (AFE/MT6357)・Camera (ISP 3.0)・VCODEC・MT6631 Connsys 実装仕様

本書はディスプレイパイプライン（パネル初期化コマンド全列含む）、Mali-G52 GPU、オーディオ AFE/ACCDET、カメラ ISP 3.0 / GC2375H、動画コーデック VCU/MM21、および MT6631 Wi-Fi/BT Connsys のハードウェア制御詳細を収録する。

---

## 4.1 ディスプレイ DDP パイプライン＆MIPI DSI プログラミング仕様

### 4.1.1 MMSYS パイプラインルーティング（`0x14000000`）

ディスプレイパス `OVL0 → RDMA0 → COLOR0 → CCORR0 → AAL0 → GAMMA0 → DITHER0 → DSI0` を接続するには、以下のレジスタ（各 4-bit マスク `0xF`）を設定する:

| オフセット | 名称 | 設定値 | 接続内容 |
| :---: | --- | :---: | --- |
| `+0xF3C` | `DISP_OVL0_MOUT_EN` | `0x1` (`BIT(0)`) | OVL0 → RDMA0 パス有効化 |
| `+0xF54` | `DISP_RDMA0_SEL_IN` | `0x0` | RDMA0 入力 = OVL0 |
| `+0xF4C` | `DISP_RDMA0_SOUT_SEL` | `0x1` | RDMA0 出力 → COLOR0 |
| `+0xF60` | `DISP_RDMA0_RSZ0_SEL_IN` | `0x0` | RDMA0 バイパス RSZ0 |
| `+0xF64` | `DISP_COLOR0_SEL_IN` | `0x0` | COLOR0 入力 = COLOR0 |
| `+0xF50` | `DISP_DITHER0_MOUT_EN` | `0x1` (`BIT(0)`) | DITHER0 → DSI0 出力有効 |
| `+0xF68` | `DISP_DSI0_SEL_IN` | `0x1` | DSI0 入力 = DITHER0 |

### 4.1.2 DISP Mutex（`0x14001000`, SPI 154）

フレーム境界同期コントローラ。Mutex チャネル 0 (`n = 0`) に DDP モジュール群を登録して `DSI0` SOF/EOF に同期させる:
- `MUTEX_EN(0)` = `+0x20` (`1` で有効)
- `MUTEX_MOD0(0)` = `+0x30`: 各ビットを立てて登録:
  - `OVL0 = bit 7`, `RDMA0 = bit 9`, `COLOR0 = bit 12`, `CCORR = bit 13`, `AAL = bit 14`, `GAMMA = bit 15`, `DITHER = bit 16`, `DSI0 = bit 17`
  - 合計マスク: `(1<<7)|(1<<9)|(1<<12)|(1<<13)|(1<<14)|(1<<15)|(1<<16)|(1<<17) = 0x0003F280`
- `MUTEX_SOF(0)` = `+0x2C`: `MUTEX_SOF_DSI0 | MT8183_MUTEX_EOF_DSI0` (`0x41` 実測 `v-disp.txt: 1400102c = 0x41`)

### 4.1.3 OVL0（`0x1400B000`, SPI 161）レイヤ設定とブートローダ引継ぎ

4 レイヤ（`n = 0..3`）合成エンジン。MT8365/MT8168 のフレームバッファアドレスベースは **`0x0F40`** (`MT8173` 型)。

| オフセット | 名称 | 内容 |
| :---: | --- | --- |
| `+0x0004` / `+0x0008` | `OVL_INTEN` / `INTSTA` | `bit 1` = `OVL_FME_CPL_INT` (フレーム完了) |
| `+0x000C` / `+0x0014` | `OVL_EN` / `OVL_RST` | エンジン有効化 / リセット |
| `+0x0020` / `+0x0028` | `OVL_ROI_SIZE` / `ROI_BGCLR` | `(height << 16) | width` (`(1280<<16)|800`) / 背景色 ARGB (`0xFF000000`) |
| `+0x002C` | `OVL_SRC_CON` | `bits[3:0]` = Layer 0..3 有効化（**次フレーム VSYNC で反映**） |
| `+0x0030 + 0x20*n` | `OVL_CON(n)` | 色フォーマット（ARGB8888 等）・アルファブレンド設定 |
| `+0x0038 + 0x20*n` | `OVL_SRC_SIZE(n)` | `(h << 16) | w` |
| `+0x003C + 0x20*n` | `OVL_OFFSET(n)` | `(y << 16) | x` |
| `+0x0044 + 0x20*n` | `OVL_PITCH(n)` | ストライド（800×4 = `3200`） |
| **`+0x0F40 + 0x20*n`** | **`OVL_ADDR(n)`** | **レイヤ `n` のフレームバッファ DMA アドレス**（LK は Layer 0 = `0xB7850000`, Layer 3 = `0xB7C38000` で起動） |

> **絶対に守るべき停止シーケンス（ハードウェアハング回避）**:
> `OVL_EN = 0` を書いても進行中フレームの DMA 読出は即座に止まらず、そのままクロックを切ると約 1/8 の確率で `RDMAn_DBG = 0x40000004` の永久デッドロックに陥る（`OVL_RST` でも回復不可）。必ず:
> 1. `writel(0, ovl + 0x002C)` (`OVL_SRC_CON = 0`)
> 2. `OVL_INTSTA` をクリアし、`OVL_FME_CPL_INT (BIT(1))` を **2 回** ポーリング待機（各最大 50 ms）
> 3. `writel(0, ovl + 0x000C)` (`OVL_EN = 0`) 後にクロック停止。

### 4.1.4 RDMA0（`0x1400D000`）・GAMMA0（`0x14012000`）の注意点
- **RDMA0**: Direct-Link モード（OVL0 からの入力）では `GLOBAL_CON (+0x10) = 0x1`, `SIZE_CON_0 (+0x14) = width`, `SIZE_CON_1 (+0x18) = height`。
- **COLOR / CCORR / AAL / DITHER**: 最小構成では各ブロックの `CFG` レジスタで **Relay / Bypass モード** にして通過させるだけで表示可能。
- **GAMMA0 (`0x14012000`) 角丸マスク罠**: `DISP_GAMMA_CORNER_MASK (+0x0034)` がリセット時非ゼロ（ランダム幅の角丸黒抜き有効）になっている。GAMMA を Relay 解除する場合は必ず **`writel(0, 0x14012034)`** を実行すること。

### 4.1.5 MIPI-TX0 D-PHY（`0x11C00000`）PLL 算出式と起動シーケンス

`phy-mtk-mipi-dsi-mt8183.c` 準拠。ターゲットデータレート `data_rate` = **468,000,000 bps**（468 Mbps/lane）。

- `txdiv` 選択: `250M < 468M < 500M` なので **`txdiv = 8`, `txdiv0 = 3`**。
- PCW 算出式:
  $$\text{PCW} = \left\lfloor \frac{\text{data\_rate} \times \text{txdiv} \times 2^{24}}{26{,}000{,}000} \right\rfloor = \left\lfloor \frac{468{,}000{,}000 \times 8 \times 16{,}777{,}216}{26{,}000{,}000} \right\rfloor = \texttt{0x90000000}$$
- **起動手順**:
  1. `MIPITX_LANE_CON (+0x0C) = BIT(8)|BIT(7)` → 30–100 µs → `BIT(7)|BIT(6)`
  2. 各レーン SW 制御解除: `+0x144 (D2)`, `+0x244 (D0)`, `+0x344 (CK)`, `+0x444 (D1)`, `+0x544 (D3)` の `bit 0` を 0 クリア
  3. `MIPITX_CK_CKMODE_EN (+0x328) |= BIT(0)`
  4. `MIPITX_PLL_PWR (+0x28) |= BIT(0)` (`SDM_PWR_ON`) → `PLL_CON1 (+0x30) &= ~BIT(4)` → 1 µs → `PLL_PWR &= ~BIT(1)` (`ISO_EN`解除)
  5. `PLL_CON0 (+0x2C) = pcw` (`0x90000000`)
  6. `PLL_CON1 (+0x30)` の `bits[10:8] = txdiv0 (3)`、`bit 4 (RG_DSI_PLL_EN) = 1`

### 4.1.6 DSI0 ホスト（`0x14014000`, SPI 169）レジスタと Non-Continuous Clock 補正

| オフセット | 名称 | 用途 |
| :---: | --- | --- |
| `+0x00` / `+0x10` | `DSI_START` / `DSI_CON_CTRL` | 送信開始 / リセット |
| `+0x14` | `DSI_MODE_CTRL` | `0`=Command, `1`=Sync-Pulse, **`2`=Sync-Event**（本機使用）, `3`=Burst |
| `+0x18` / `+0x1C` | `DSI_TXRX_CTRL` / `DSI_PSCTRL` | レーン数 (4) / パケット形式 RGB888 (24bpp) & 水平バイト長 (`800*3 = 2400`) |
| `+0x20..0x2C` | `VSA_NL` / `VBP_NL` / `VFP_NL` / `VACT_NL` | 垂直タイミング（JD9365D: `4 / 22 / 30 / 1280`、ILI9881C: `4 / 18 / 18 / 1280`） |
| `+0x50..0x58`, `+0x64` | `HSA_WC` / `HBP_WC` / `HFP_WC` / `HSTX_CKL_WC` | 水平ワードカウント＆HS クロック長 |
| `+0x110..0x11C` | `DSI_PHY_TIMECON0..3` | D-PHY タイミング（JD9365D 468 Mbps 実測: `da_hs_prep=4, zero=5, trail=5, exit=10, ta_go=8, get=10, clk_hs_prep=3, zero=16, trail=6, post=8, exit=6`） |

- **Non-Continuous Clock 補正（両パネル必須）**:
  - `start = (clk_hs_exit + lpx + clk_hs_prepare + clk_hs_zero) * 4`
  - `end   = (clk_hs_post + clk_hs_trail) * 4`
  - `HSA_WC = ALIGN(hsync_len * 3 - 4, 4)`、`HBP_WC = ALIGN((hbp + hsync_len) * 3 - 10, 4)`、`HFP_WC = start + end + 16`
  - `HSTX_CKL_WC = HBP_WC + HFP_WC + 800 * 3 + 26 - start`

### 4.1.7 パネル初期化シーケンス完全ダンプ（実機検証済）

> **注意（ベアメタル最短ルート）**: LK は起動時に既にパネルを初期化して 800×1280 Video Mode でスキャンアウトしているため、独自 OS で **再初期化せずに** `0xB7850000` (ARGB8888, stride `3200`) へ書き込んでキャッシュフラッシュするだけで即座に画面出力できる。以下はスリープ復帰やゼロからの完全再初期化を行うための DCS コマンド全列である。

#### (A) Jadard JD9365D (TAH/TG/BOE, 2 GiB 実機 `lcd_id=0xd`) 初期化シーケンス

```c
static int onyx_tah_tg_boe_init_cmds(struct jadard *jadard)
{
	struct mipi_dsi_multi_context dsi_ctx = { .dsi = jadard->dsi };

	jd9365da_switch_page(&dsi_ctx, 0x00);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0xe1, 0x93);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0xe2, 0x65);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0xe3, 0xf8);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0x80, 0x03);
	jd9365da_switch_page(&dsi_ctx, 0x01);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0x00, 0x00);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0x01, 0x80);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0x03, 0x00);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0x04, 0x80);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0x17, 0x00);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0x18, 0xaf);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0x19, 0x00);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0x1a, 0x00);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0x1b, 0xaf);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0x1c, 0x00);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0x24, 0xfe);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0x37, 0x19);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0x38, 0x05);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0x39, 0x00);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0x3a, 0x01);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0x3b, 0x01);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0x3c, 0x70);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0x3d, 0xff);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0x3e, 0xff);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0x3f, 0xff);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0x40, 0x06);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0x41, 0xa0);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0x43, 0x1e);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0x44, 0x13);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0x45, 0x28);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0x4b, 0x04);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0x55, 0x0f);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0x56, 0x01);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0x57, 0xa9);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0x58, 0x0a);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0x59, 0x0a);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0x5a, 0x37);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0x5b, 0x1a);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0x5d, 0x7f);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0x5e, 0x6a);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0x5f, 0x5b);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0x60, 0x50);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0x61, 0x4d);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0x62, 0x3f);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0x63, 0x44);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0x64, 0x2e);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0x65, 0x49);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0x66, 0x48);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0x67, 0x48);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0x68, 0x66);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0x69, 0x54);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0x6a, 0x5a);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0x6b, 0x4c);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0x6c, 0x44);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0x6d, 0x37);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0x6e, 0x23);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0x6f, 0x10);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0x70, 0x7f);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0x71, 0x6a);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0x72, 0x5b);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0x73, 0x50);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0x74, 0x4d);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0x75, 0x3f);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0x76, 0x44);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0x77, 0x2e);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0x78, 0x49);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0x79, 0x48);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0x7a, 0x48);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0x7b, 0x66);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0x7c, 0x54);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0x7d, 0x5a);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0x7e, 0x4c);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0x7f, 0x44);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0x80, 0x37);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0x81, 0x23);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0x82, 0x10);
	jd9365da_switch_page(&dsi_ctx, 0x02);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0x00, 0x4b);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0x01, 0x4b);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0x02, 0x49);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0x03, 0x49);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0x04, 0x47);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0x05, 0x47);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0x06, 0x45);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0x07, 0x45);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0x08, 0x41);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0x09, 0x1f);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0x0a, 0x1f);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0x0b, 0x1f);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0x0c, 0x1f);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0x0d, 0x1f);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0x0e, 0x1f);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0x0f, 0x5f);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0x10, 0x5f);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0x11, 0x57);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0x12, 0x77);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0x13, 0x35);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0x14, 0x1f);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0x15, 0x1f);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0x16, 0x4a);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0x17, 0x4a);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0x18, 0x48);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0x19, 0x48);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0x1a, 0x46);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0x1b, 0x46);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0x1c, 0x44);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0x1d, 0x44);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0x1e, 0x40);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0x1f, 0x1f);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0x20, 0x1f);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0x21, 0x1f);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0x22, 0x1f);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0x23, 0x1f);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0x24, 0x1f);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0x25, 0x5f);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0x26, 0x5f);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0x27, 0x57);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0x28, 0x77);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0x29, 0x35);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0x2a, 0x1f);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0x2b, 0x1f);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0x58, 0x40);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0x59, 0x00);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0x5a, 0x00);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0x5b, 0x10);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0x5c, 0x06);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0x5d, 0x40);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0x5e, 0x01);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0x5f, 0x02);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0x60, 0x30);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0x61, 0x01);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0x62, 0x02);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0x63, 0x03);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0x64, 0x6b);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0x65, 0x05);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0x66, 0x0c);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0x67, 0x73);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0x68, 0x09);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0x69, 0x03);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0x6a, 0x56);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0x6b, 0x08);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0x6c, 0x00);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0x6d, 0x04);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0x6e, 0x04);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0x6f, 0x88);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0x70, 0x00);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0x71, 0x00);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0x72, 0x06);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0x73, 0x7b);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0x74, 0x00);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0x75, 0xf8);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0x76, 0x00);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0x77, 0xd5);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0x78, 0x2e);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0x79, 0x12);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0x7a, 0x03);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0x7b, 0x00);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0x7c, 0x00);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0x7d, 0x03);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0x7e, 0x7b);
	jd9365da_switch_page(&dsi_ctx, 0x03);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0x9b, 0x0e);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0xa0, 0x66);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0xaf, 0x01);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0xb0, 0x40);
	jd9365da_switch_page(&dsi_ctx, 0x04);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0x00, 0x0e);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0x02, 0xb3);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0x09, 0x60);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0x0e, 0x2a);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0x36, 0x59);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0xa9, 0x01);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0xaa, 0x68);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0x35, 0x1a);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0x29, 0x35);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0x2a, 0x24);
	jd9365da_switch_page(&dsi_ctx, 0x05);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0x15, 0x18);
	jd9365da_switch_page(&dsi_ctx, 0x00);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0x51, 0xff);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0x53, 0x2c);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0x55, 0x00);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0x11, 0x00);
	mipi_dsi_msleep(&dsi_ctx, 120);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0x29, 0x00);
	mipi_dsi_msleep(&dsi_ctx, 5);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0x35, 0x00);

	return dsi_ctx.accum_err;
}

/*
 * Amazon Fire HD 8 (10th generation, onyx), FITI JD9365D with the TAH/TG/BOE
 * glass (jd9365d_wxga_dsi_vdo_fiti_tah_tg_boe_onyx, LCM_VENDOR_ID=0xd). The
 * vendor drives the DSI at 468 Mbps per lane in sync event mode, with the
 * clock lane in LP between lines; mtk_dsi derives the rate from the clock
 * (78 MHz * 24 / 4).
 */
```

#### (B) Ilitek ILI9881C (KD/HSD, 3 GiB モデル `vendor_id=7`) 初期化シーケンス

```c
static const struct ili9881c_instr onyx_kd_hsd_init[] = {
	ILI9881C_SWITCH_PAGE_INSTR(3),
	ILI9881C_COMMAND_INSTR(0x01, 0x00),
	ILI9881C_COMMAND_INSTR(0x02, 0x00),
	ILI9881C_COMMAND_INSTR(0x03, 0x53),
	ILI9881C_COMMAND_INSTR(0x04, 0x13),
	ILI9881C_COMMAND_INSTR(0x05, 0x00),
	ILI9881C_COMMAND_INSTR(0x06, 0x04),
	ILI9881C_COMMAND_INSTR(0x07, 0x00),
	ILI9881C_COMMAND_INSTR(0x08, 0x00),
	ILI9881C_COMMAND_INSTR(0x09, 0x20),
	ILI9881C_COMMAND_INSTR(0x0A, 0x20),
	ILI9881C_COMMAND_INSTR(0x0B, 0x00),
	ILI9881C_COMMAND_INSTR(0x0C, 0x00),
	ILI9881C_COMMAND_INSTR(0x0D, 0x00),
	ILI9881C_COMMAND_INSTR(0x0E, 0x00),
	ILI9881C_COMMAND_INSTR(0x0F, 0x1E),
	ILI9881C_COMMAND_INSTR(0x10, 0x1E),
	ILI9881C_COMMAND_INSTR(0x11, 0x00),
	ILI9881C_COMMAND_INSTR(0x12, 0x00),
	ILI9881C_COMMAND_INSTR(0x13, 0x00),
	ILI9881C_COMMAND_INSTR(0x14, 0x00),
	ILI9881C_COMMAND_INSTR(0x15, 0x10),
	ILI9881C_COMMAND_INSTR(0x16, 0x10),
	ILI9881C_COMMAND_INSTR(0x17, 0x03),
	ILI9881C_COMMAND_INSTR(0x18, 0x03),
	ILI9881C_COMMAND_INSTR(0x19, 0x00),
	ILI9881C_COMMAND_INSTR(0x1A, 0x00),
	ILI9881C_COMMAND_INSTR(0x1B, 0x00),
	ILI9881C_COMMAND_INSTR(0x1C, 0x00),
	ILI9881C_COMMAND_INSTR(0x1D, 0x00),
	ILI9881C_COMMAND_INSTR(0x1E, 0x44),
	ILI9881C_COMMAND_INSTR(0x1F, 0x80),
	ILI9881C_COMMAND_INSTR(0x20, 0x02),
	ILI9881C_COMMAND_INSTR(0x21, 0x03),
	ILI9881C_COMMAND_INSTR(0x22, 0x00),
	ILI9881C_COMMAND_INSTR(0x23, 0x00),
	ILI9881C_COMMAND_INSTR(0x24, 0x00),
	ILI9881C_COMMAND_INSTR(0x25, 0x00),
	ILI9881C_COMMAND_INSTR(0x26, 0x00),
	ILI9881C_COMMAND_INSTR(0x27, 0x00),
	ILI9881C_COMMAND_INSTR(0x28, 0x33),
	ILI9881C_COMMAND_INSTR(0x29, 0x03),
	ILI9881C_COMMAND_INSTR(0x2A, 0x00),
	ILI9881C_COMMAND_INSTR(0x2B, 0x00),
	ILI9881C_COMMAND_INSTR(0x2C, 0x00),
	ILI9881C_COMMAND_INSTR(0x2D, 0x00),
	ILI9881C_COMMAND_INSTR(0x2E, 0x00),
	ILI9881C_COMMAND_INSTR(0x2F, 0x00),
	ILI9881C_COMMAND_INSTR(0x30, 0x00),
	ILI9881C_COMMAND_INSTR(0x31, 0x00),
	ILI9881C_COMMAND_INSTR(0x32, 0x00),
	ILI9881C_COMMAND_INSTR(0x33, 0x00),
	ILI9881C_COMMAND_INSTR(0x34, 0x04),
	ILI9881C_COMMAND_INSTR(0x35, 0x00),
	ILI9881C_COMMAND_INSTR(0x36, 0x00),
	ILI9881C_COMMAND_INSTR(0x37, 0x00),
	ILI9881C_COMMAND_INSTR(0x38, 0x3C),
	ILI9881C_COMMAND_INSTR(0x39, 0x00),
	ILI9881C_COMMAND_INSTR(0x3A, 0x00),
	ILI9881C_COMMAND_INSTR(0x3B, 0x00),
	ILI9881C_COMMAND_INSTR(0x3C, 0x00),
	ILI9881C_COMMAND_INSTR(0x3D, 0x00),
	ILI9881C_COMMAND_INSTR(0x3E, 0x00),
	ILI9881C_COMMAND_INSTR(0x3F, 0x00),
	ILI9881C_COMMAND_INSTR(0x40, 0x00),
	ILI9881C_COMMAND_INSTR(0x41, 0x00),
	ILI9881C_COMMAND_INSTR(0x42, 0x00),
	ILI9881C_COMMAND_INSTR(0x43, 0x00),
	ILI9881C_COMMAND_INSTR(0x44, 0x00),
	ILI9881C_COMMAND_INSTR(0x50, 0x01),
	ILI9881C_COMMAND_INSTR(0x51, 0x23),
	ILI9881C_COMMAND_INSTR(0x52, 0x45),
	ILI9881C_COMMAND_INSTR(0x53, 0x67),
	ILI9881C_COMMAND_INSTR(0x54, 0x89),
	ILI9881C_COMMAND_INSTR(0x55, 0xAB),
	ILI9881C_COMMAND_INSTR(0x56, 0x01),
	ILI9881C_COMMAND_INSTR(0x57, 0x23),
	ILI9881C_COMMAND_INSTR(0x58, 0x45),
	ILI9881C_COMMAND_INSTR(0x59, 0x67),
	ILI9881C_COMMAND_INSTR(0x5A, 0x89),
	ILI9881C_COMMAND_INSTR(0x5B, 0xAB),
	ILI9881C_COMMAND_INSTR(0x5C, 0xCD),
	ILI9881C_COMMAND_INSTR(0x5D, 0xEF),
	ILI9881C_COMMAND_INSTR(0x5E, 0x11),
	ILI9881C_COMMAND_INSTR(0x5F, 0x01),
	ILI9881C_COMMAND_INSTR(0x60, 0x00),
	ILI9881C_COMMAND_INSTR(0x61, 0x15),
	ILI9881C_COMMAND_INSTR(0x62, 0x14),
	ILI9881C_COMMAND_INSTR(0x63, 0x0C),
	ILI9881C_COMMAND_INSTR(0x64, 0x0D),
	ILI9881C_COMMAND_INSTR(0x65, 0x0E),
	ILI9881C_COMMAND_INSTR(0x66, 0x0F),
	ILI9881C_COMMAND_INSTR(0x67, 0x06),
	ILI9881C_COMMAND_INSTR(0x68, 0x02),
	ILI9881C_COMMAND_INSTR(0x69, 0x02),
	ILI9881C_COMMAND_INSTR(0x6A, 0x02),
	ILI9881C_COMMAND_INSTR(0x6B, 0x02),
	ILI9881C_COMMAND_INSTR(0x6C, 0x02),
	ILI9881C_COMMAND_INSTR(0x6D, 0x02),
	ILI9881C_COMMAND_INSTR(0x6E, 0x08),
	ILI9881C_COMMAND_INSTR(0x6F, 0x02),
	ILI9881C_COMMAND_INSTR(0x70, 0x02),
	ILI9881C_COMMAND_INSTR(0x71, 0x02),
	ILI9881C_COMMAND_INSTR(0x72, 0x02),
	ILI9881C_COMMAND_INSTR(0x73, 0x02),
	ILI9881C_COMMAND_INSTR(0x74, 0x02),
	ILI9881C_COMMAND_INSTR(0x75, 0x01),
	ILI9881C_COMMAND_INSTR(0x76, 0x00),
	ILI9881C_COMMAND_INSTR(0x77, 0x14),
	ILI9881C_COMMAND_INSTR(0x78, 0x15),
	ILI9881C_COMMAND_INSTR(0x79, 0x0C),
	ILI9881C_COMMAND_INSTR(0x7A, 0x0D),
	ILI9881C_COMMAND_INSTR(0x7B, 0x0E),
	ILI9881C_COMMAND_INSTR(0x7C, 0x0F),
	ILI9881C_COMMAND_INSTR(0x7D, 0x08),
	ILI9881C_COMMAND_INSTR(0x7E, 0x02),
	ILI9881C_COMMAND_INSTR(0x7F, 0x02),
	ILI9881C_COMMAND_INSTR(0x80, 0x02),
	ILI9881C_COMMAND_INSTR(0x81, 0x02),
	ILI9881C_COMMAND_INSTR(0x82, 0x02),
	ILI9881C_COMMAND_INSTR(0x83, 0x02),
	ILI9881C_COMMAND_INSTR(0x84, 0x06),
	ILI9881C_COMMAND_INSTR(0x85, 0x02),
	ILI9881C_COMMAND_INSTR(0x86, 0x02),
	ILI9881C_COMMAND_INSTR(0x87, 0x02),
	ILI9881C_COMMAND_INSTR(0x88, 0x02),
	ILI9881C_COMMAND_INSTR(0x89, 0x02),
	ILI9881C_COMMAND_INSTR(0x8A, 0x02),
	ILI9881C_SWITCH_PAGE_INSTR(4),
	ILI9881C_COMMAND_INSTR(0x6C, 0x15),
	ILI9881C_COMMAND_INSTR(0x6E, 0x2A),
	ILI9881C_COMMAND_INSTR(0x6F, 0x33),
	ILI9881C_COMMAND_INSTR(0x3A, 0x24),
	ILI9881C_COMMAND_INSTR(0x8D, 0x14),
	ILI9881C_COMMAND_INSTR(0x87, 0xBA),
	ILI9881C_COMMAND_INSTR(0x26, 0x76),
	ILI9881C_COMMAND_INSTR(0xB2, 0xD1),
	ILI9881C_COMMAND_INSTR(0xB5, 0x27),
	ILI9881C_COMMAND_INSTR(0x31, 0x75),
	ILI9881C_COMMAND_INSTR(0x30, 0x03),
	ILI9881C_COMMAND_INSTR(0x3B, 0x98),
	ILI9881C_COMMAND_INSTR(0x35, 0x1F),
	ILI9881C_COMMAND_INSTR(0x33, 0x14),
	ILI9881C_COMMAND_INSTR(0x7A, 0x0F),
	ILI9881C_COMMAND_INSTR(0x38, 0x02),
	ILI9881C_COMMAND_INSTR(0x39, 0x00),
	ILI9881C_SWITCH_PAGE_INSTR(1),
	ILI9881C_COMMAND_INSTR(0x22, 0x0A),
	ILI9881C_COMMAND_INSTR(0x31, 0x00),
	ILI9881C_COMMAND_INSTR(0x53, 0x3E),
	ILI9881C_COMMAND_INSTR(0x50, 0xE9),
	ILI9881C_COMMAND_INSTR(0x51, 0xE5),
	ILI9881C_COMMAND_INSTR(0x60, 0x19),
	ILI9881C_COMMAND_INSTR(0x63, 0x00),
	ILI9881C_COMMAND_INSTR(0xA0, 0x08),
	ILI9881C_COMMAND_INSTR(0xA1, 0x10),
	ILI9881C_COMMAND_INSTR(0xA2, 0x26),
	ILI9881C_COMMAND_INSTR(0xA3, 0x03),
	ILI9881C_COMMAND_INSTR(0xA4, 0x25),
	ILI9881C_COMMAND_INSTR(0xA5, 0x1B),
	ILI9881C_COMMAND_INSTR(0xA6, 0x13),
	ILI9881C_COMMAND_INSTR(0xA7, 0x1C),
	ILI9881C_COMMAND_INSTR(0xA8, 0x83),
	ILI9881C_COMMAND_INSTR(0xA9, 0x19),
	ILI9881C_COMMAND_INSTR(0xAA, 0x24),
	ILI9881C_COMMAND_INSTR(0xAB, 0x79),
	ILI9881C_COMMAND_INSTR(0xAC, 0x23),
	ILI9881C_COMMAND_INSTR(0xAD, 0x1E),
	ILI9881C_COMMAND_INSTR(0xAE, 0x5C),
	ILI9881C_COMMAND_INSTR(0xAF, 0x28),
	ILI9881C_COMMAND_INSTR(0xB0, 0x29),
	ILI9881C_COMMAND_INSTR(0xB1, 0x56),
	ILI9881C_COMMAND_INSTR(0xB2, 0x63),
	ILI9881C_COMMAND_INSTR(0xB3, 0x39),
	ILI9881C_COMMAND_INSTR(0xC0, 0x08),
	ILI9881C_COMMAND_INSTR(0xC1, 0x20),
	ILI9881C_COMMAND_INSTR(0xC2, 0x26),
	ILI9881C_COMMAND_INSTR(0xC3, 0x20),
	ILI9881C_COMMAND_INSTR(0xC4, 0x06),
	ILI9881C_COMMAND_INSTR(0xC5, 0x35),
	ILI9881C_COMMAND_INSTR(0xC6, 0x27),
	ILI9881C_COMMAND_INSTR(0xC7, 0x22),
	ILI9881C_COMMAND_INSTR(0xC8, 0x92),
	ILI9881C_COMMAND_INSTR(0xC9, 0x20),
	ILI9881C_COMMAND_INSTR(0xCA, 0x2B),
	ILI9881C_COMMAND_INSTR(0xCB, 0x81),
	ILI9881C_COMMAND_INSTR(0xCC, 0x1A),
	ILI9881C_COMMAND_INSTR(0xCD, 0x22),
	ILI9881C_COMMAND_INSTR(0xCE, 0x4E),
	ILI9881C_COMMAND_INSTR(0xCF, 0x26),
	ILI9881C_COMMAND_INSTR(0xD0, 0x2D),
	ILI9881C_COMMAND_INSTR(0xD1, 0x56),
	ILI9881C_COMMAND_INSTR(0xD2, 0x63),
	ILI9881C_COMMAND_INSTR(0xD3, 0x39),
	ILI9881C_SWITCH_PAGE_INSTR(2),
	ILI9881C_COMMAND_INSTR(0x06, 0x40),
	ILI9881C_COMMAND_INSTR(0x07, 0x0B),
};
```

---

## 4.2 Arm Mali-G52 GPU（`0x13040000`, MFG `0x13000000`）

- **標準 Arm Mali Bifrost (Job Manager) レジスタマップ**:
  - `0x13040000 + 0x0000`: `GPU_ID` (`0x74021000` → Mali-G52 r1p0)
  - `0x13040000 + 0x1000`: Job Control (`JS0..2`, SPI 203)
  - `0x13040000 + 0x2000`: MMU / AS0..7 (SPI 202)
  - GPU 割り込み: SPI 201
- **電源・クロック起動手順**:
  1. `VCORE` = 800 mV を維持（**絶対 650 mV へ落とさないこと**）
  2. SCPSYS `mfg` ドメイン (`0x10006338`) をパワーオン
  3. `MFGPLL` (`0x1000C218`) を 450 / 560 / 800 MHz に設定し、`mfg_sel` → `MFGPLL` 選択
  4. `MFG_CG` (`0x13000000`, `CLR = +0x8`) で `bg3d` ゲート解除

---

## 4.3 オーディオサブシステム（AFE `0x11220000` + MT6357 Codec + 外部アンプ）

### 4.3.1 AFE (`0x11220000`, SPI 97 Level Low) 主要レジスタ

| オフセット | 名称 | 役割 |
| :---: | --- | --- |
| `+0x0000` / `+0x0004` | `AUDIO_TOP_CON0` / `CON1` | AFE 内部クロックゲート（`0` で有効） |
| `+0x0010` / `+0x0014` | `AFE_DAC_CON0` / `CON1` | MemIF 有効化 (`AFE_ON`, `DL1_ON`, `DL2_ON`, `VUL_ON`, `AWB_ON`) とサンプルレート設定 |
| `+0x0020`〜`+0x005C` | `AFE_CONN0..5` | インターコネクトクロスバー（DL1 `I05/I06` → INT ADDA `O03/O04` 等） |
| `+0x0040` / `+0x0044` / `+0x0048` | `AFE_DL1_BASE` / `CUR` / `END` | 再生リングバッファ物理アドレス（4 バイトアライン） |
| `+0x0050` / `+0x0054` / `+0x0058` | `AFE_DL2_BASE` / `CUR` / `END` | 再生チャネル 2 リングバッファ |
| `+0x0070..0x008C` | `AFE_AWB_*` / `AFE_VUL_*` | 録音リングバッファ物理アドレス |
| `+0x00CC` | `AFE_MEMIF_MSB` | 32-bit 超アドレス MSB（2 GiB 機では 0） |

### 4.3.2 外部アンプ＆ジャック検出の完全制御手順

- **内蔵スピーカー再生開始**:
  1. `GPIO 69` = Low, `GPIO 71` = Low（ゲイン 11 dB 固定）
  2. `MT6357 VAUD28` = 2.8 V ON、AUD MOSI ピン（GPIO 49〜52）を `FUNC1` へ切替
  3. **`GPIO 75` (`spk-pa-5v-en`) = High** → **1 ms 待機**
  4. **`GPIO 68` (`tab-spk-en`) = High** → **55 ms ウォームアップ待機**
- **ヘッドホン再生開始**:
  1. `GPIO 127` (`DMIC3_DAT0`) = High（CTIA 配列）
  2. **`GPIO 76` (`apa-sdn`) = High**（ヘッドホンアンプ解除）
- **ACCDET（MT6357 PMIC 空間 `0x208C`〜`0x2338`, `mt6358-irq 134`）**:
  - クロック有効: `0x208C` bit 0 クリア、リセット解除: `0x209A` bit 1 クリア
  - 高速放電設定: `0x2194 |= BIT(7)|BIT(5)`, `0x219C = 0x0C07`
  - EINT0 検出有効: `0x2326` (Debounce In `0xE<<3` / Out `0x1<<3`, PWM `(6<<8)|(2<<12)`), `0x2338 |= BIT(2)|BIT(4)`, `0x230C |= BIT(3)|BIT(11)`, `0x230A |= BIT(2)`
  - 割り込み確認・クリア: `0x2320` の `bit 2` (`EINT0_IRQ`) 確認 → `bit 10` (`CLR`) でクリア、極性反転は `bit 14` (`POL`)。

---

## 4.4 カメラ ISP 3.0（MIPI-CSI0 / SENINF / CAMSV / GC2375H）

### 4.4.1 センサ制御（GalaxyCore GC2375H, I2C3 `0x17`, 8-bit レジスタ）
- **排他電源シーケンス（2 GiB 機はリア／フロント同一 I2C アドレス `0x17` 共有のため必須）**:
  - 非使用側センサを必ず `PWDN=High, RST=Low` に保持した状態で、使用側のみ:
    1. `VCAMIO (1.8V)` → `VCAMD (1.8V)` → `VCAMA (2.8V)` ON
    2. 対象側 MCLK ピン（Rear: GPIO 65 `CMMCLK0` / Front: GPIO 66 `CMMCLK1`）に 24 MHz 供給
    3. `PWDN = Low` → `RST = High`（Rear: GPIO 3/2, Front: GPIO 1/0）
- **主要レジスタ**: `0xFE` (ページ切替), `0xF0/0xF1` (Chip ID = **`0x2375`**), `0x03/0x04` (露光), `0x07/0x08` (VBlank, `VTS = 1224 + VB`), `0x8C` (`0x11`=テストパターン ON, `0x10`=OFF), `0xB6` (Analog Gain), `0xEF` (`0x90`=MIPI ストリーム ON, `0x00`=OFF)。出力: `1600×1200 SBGGR10`, 1-lane 390 MHz, 30 fps。

### 4.4.2 SENINF (`0x15040000`) & CAMSV (`0x15050000` / `0x15050800`)
- **CAMSV 3 領域マップ**:
  - CAMSV0 (Rear): Base `0x15050000`, IMGO DMA `0x15050208`, TG `0x15050400` (SPI 186, LARB2 port 5)
  - CAMSV1 (Front): Base `0x15050800`, IMGO DMA `0x15050228`, TG `0x15050C00` (SPI 187, LARB2 port 6)
- **CAMSV キャプチャ設定**: `CAMSV_CLK_EN (+0x20) = BIT(0)|BIT(2)|BIT(15)`, `CAMSV_FMT_SEL (+0x04)` (`0x1`=RAW10), `CAMSV_PAK (+0x3C)` (`0x2`=RAW10, `0x3`=RAW8 出力変換), `IMGO_SV_BASE_ADDR (+0x00)` に出力バッファアドレス、`XSIZE (+0x08)` / `YSIZE (+0x0C)` / `STRIDE (+0x10)` を設定し、`CAMSV_IMGO_FBC (+0x1C)` でフレームバッファカウンタ (`EN|LOCK_EN|RCNT_INC`) を初期化後、`TG_VF_CON (+0x14) = 1` で取込開始。完了割り込みは `CAMSV_INT_STATUS (+0x0C) & BIT(10)` (`PASS1_DON`)。

---

## 4.5 動画コーデック（VDEC `0x16025000` / VENC `0x17020000` / VCU `0x16000000`）

- ハードウェアレジスタの直接制御仕様は非公開であり、ユーザ空間デーモン `vpud` が `/dev/vcu` 経由で `0x16000000` (256 KiB, VDEC) および `0x17020000` (64 KiB, VENC) のレジスタを mmap して制御し、カーネルとは 2 MiB 共有メモリ (`VCU_SHMEM_SIZE`) と ioctl (`VCU_GET_OBJECT=0xC...`, `VCU_MVA_MAP_CACHE`, `VCU_SET_MMAP_TYPE`) で IPI メッセージ（最大 48 バイト）を交換する。
- デコーダ出力は MediaTek タイル形式 **`MM21`**（16×32 ブロックタイル Y + UV 2 プレーン）。ソフトウェア表示する場合はデタイル変換またはパッチ済 Mesa Panfrost が必要。

---

## 4.6 MT6631 Connsys（Wi-Fi / Bluetooth / BTIF / WMT プロトコル）

独自 OS で Wi-Fi/BT を使う場合、MT6631 は **SDIO ではなく SoC 内部 AXI バス (`0x18000000`) + BTIF (`0x1100C000`) + 予約 DRAM (EMI)** で動作する点に注意。

- **電源・リセット投入**:
  1. MT6357 レギュレータ ON: `VCN18 (1.8V)`, `VCN28 (2.8V)`, `VCN33_WIFI (3.3V)`, `VCN33_BT (3.3V)`
  2. SCPSYS `conn` ドメイン (`0x1000632C`) ON
  3. TOPRGU `WDT_SWSYSRST (0x10007018)` bit 12（キー `0x88000000`）で CONNSYS MCU をリセット → 解除
- **予約 EMI メモリレイアウト**:
  - Connsys EMI (`0xB3000000`, 4 MiB):
    - `EMI + 0x000000`: `soc1_0_ram_mcu_1a_1_hdr.bin` (MCU RAM)
    - `EMI + 0x080000`: `soc1_0_ram_bt_1a_1_hdr.bin` (BT RAM)
    - `EMI + 0x140000`: `soc1_0_ram_wifi_1a_1_hdr.bin` (Wi-Fi ROM パッチ)
    - 各ファイルのヘッダオフセット `+0x18` の 32-bit リトルエンディアン値から `(val & 0xFFFFFF00)` が配置オフセットを示す。
  - MCU 正常起動確認: `0x18002600` から ROM シグネチャ **`0x1D1E`** が読み出せれば成功。
- **Bluetooth H:4 通信**: BTIF (`0x1100C000`) 上の STP (Serial Transport Protocol) チャネル経由で標準 HCI H:4 パケットを送受信する。BD_ADDR 設定は MediaTek ベンダー HCI コマンド OGF `0x3F` / OCF `0x001A`（Opcode **`0xFC1A`**, 6 バイト Little-Endian MAC）を送信する。
