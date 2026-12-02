<!-- markdownlint-disable-file -->

> **Historical planning input, imported verbatim on 2026-12-02.** This is not a specification of the work: the GitHub
> issues define scope and acceptance criteria, the ADRs in `docs/ue/adr/` define layout and rules, and both win where
> this text disagrees. Known differences are listed in [README.md](README.md).

# UE専用 L1-L2 境界インターフェース設計ドラフト (`ue_l1_l2_interface`)

本ドキュメントは、[OCUDU](https://gitlab.com/ocudu/ocudu)（commit `ea1f0febff32`, BSD-3-Clause-Open-MPI）の実際の基本型・命名規約に準拠した、OSS 5G SA UE 向けの **UE専用 L1-L2 境界 C++ インターフェース設計ドラフト** です。 Phase 1（FAPI フック型仮想 L1 アダプタ）と Phase 2（実 UE PHY / ZeroMQ・USRP 接続）の双方で **同一の L1-L2 境界インターフェース** を差し替え可能とすることを目的とします。

## 1\. 準拠する OCUDU 実コード上の基本型

すべて `ocudu_ran` / `ocudu_support` 配下の既存ヘッダを無改造で流用します。

| OCUDU 型名 | ヘッダパス | 用途 |
| :---- | :---- | :---- |
| `ocudu::slot_point` | `include/ocudu/ran/slot_point.h` | SFN・スロット番号・SCS（15/30kHz）の厳密表現 |
| `ocudu::rnti_t` | `include/ocudu/ran/rnti.h` | SI-RNTI / RA-RNTI / TC-RNTI / C-RNTI 識別 |
| `ocudu::pci_t` | `include/ocudu/ran/pci.h` | 物理セルID（0..1007） |
| `ocudu::subcarrier_spacing` | `include/ocudu/ran/subcarrier_spacing.h` | `kHz15` / `kHz30` |
| `ocudu::byte_buffer` | `include/ocudu/adt/byte_buffer.h` | ゼロコピー指向の MAC PDU / TB バッファ |
| `ocudu::span<T>` | `include/ocudu/adt/span.h` | 非所有配列ビュー（DCI / HARQ / 測定結果） |
| `ocudu::lcid_t` | `include/ocudu/ran/logical_channel/lcid.h` | 論理チャネルID（UL/DL-SCH 論理チャネル識別） |
| `ocudu::task_executor` | `include/ocudu/support/executors/task_executor.h` | リアルタイム L1 / 非リアルタイム L2-L3 間の非同期ディスパッチ |

---

## 2\. アーキテクチャ上の境界設計原則

1. **gNB FAPI（SCF222）を UE 内部に直接持ち込まない**  
   - OCUDU の `fapi::p7_requests_gateway`（`include/ocudu/fapi/p7/p7_requests_gateway.h`）は gNB 視点（全セル・全 UE のスケジューリング送信）であり、UE 視点（自端末向けの受信復号・グラント実行）とは非対称です。  
   - Phase 1 では gNB 側の `phy_fapi_adaptor`（`include/ocudu/fapi_adaptor/phy/phy_fapi_adaptor.h`）を差し替える **Virtual L1 Bridge** 内で FAPI P5/P7 を本 UE L1-L2 IF へ翻訳します。  
2. **Slot Advance（先読みスロット）の吸収**  
   - OCUDU の `phy_dummy_fapi_adaptor_config`（`include/ocudu/fapi_adaptor/phy_dummy/phy_dummy_fapi_adaptor_config.h`）では `max_processing_delay_slots`（既定 6 スロット先読み）と `ul_indication_delay_slots`（既定 4 スロット遅延）でタイミング管理されています。  
   - UE L1-L2 境界では、L1 からの `on_slot_indication(slot_point)` に対し、UE MAC が `k0`/`k1`/`k2` に基づく絶対 `slot_point` を指定して UL 送信要求（PRACH / PUSCH / PUCCH）を投入する設計とします。  
3. **リアルタイム / 非リアルタイム Executor 分離**  
   - L1→MAC 通知（`ue_l1_mac_notifier`）は軽量なキュー投入（`task_executor::defer`）またはロックフリー SPSC リング経由で MAC スレッドへ受け渡し、L1 スロット処理のデッドラインを阻害しない構造とします。

---

## 3\. C++ インターフェース設計ドラフト (`include/ocudu_ue/l1_l2/ue_l1_l2_interface.h`)

```c
#pragma once

#include "ocudu/adt/byte_buffer.h"
#include "ocudu/adt/span.h"
#include "ocudu/ran/pci.h"
#include "ocudu/ran/rnti.h"
#include "ocudu/ran/slot_point.h"
#include "ocudu/ran/subcarrier_spacing.h"
#include <cstdint>
#include <optional>
#include <vector>

namespace ocudu_ue {

using ocudu::byte_buffer;
using ocudu::pci_t;
using ocudu::rnti_t;
using ocudu::slot_point;
using ocudu::span;
using ocudu::subcarrier_spacing;

// ============================================================================
// 1. Control Plane (UE RRC / MAC -> UE L1) : セルサーチ・同期・セル設定
// ============================================================================

struct ue_cell_search_request {
  uint32_t           ssb_arfcn;
  subcarrier_spacing ssb_scs = subcarrier_spacing::kHz30;
  std::optional<pci_t> target_pci; // 未指定時はブラインドセルサーチ
};

struct ue_cell_config_request {
  pci_t              pci;
  subcarrier_spacing scs_common = subcarrier_spacing::kHz30;
  uint16_t           dl_nof_prbs;
  uint16_t           ul_nof_prbs;
  rnti_t             c_rnti = rnti_t::INVALID_RNTI;
  // MVP: 単一セル・単一BWP（Initial BWP）・1x1 SISO
};

struct ue_rach_config_request {
  uint8_t  prach_config_index;
  uint16_t root_sequence_index;
  uint8_t  zero_correlation_zone;
  uint8_t  msg1_subcarrier_spacing_khz;
};

// ============================================================================
// 2. Data / Slot Plane (UE MAC -> UE L1) : スロット単位の送受信指示
// ============================================================================

struct ue_prach_tx_request {
  slot_point tx_slot;
  uint8_t    preamble_id; // 0..63
  uint8_t    occasion_id = 0;
  float      tx_power_dbm = 0.0f;
};

struct ue_pusch_tx_request {
  slot_point  tx_slot;
  rnti_t      rnti;          // TC-RNTI (Msg3) または C-RNTI
  uint8_t     harq_id;       // 0..15
  bool        ndi;           // New Data Indicator
  uint8_t     rv;            // Redundancy Version (0..3)
  uint8_t     mcs;           // MCS index
  uint16_t    rb_start;
  uint16_t    rb_size;
  uint8_t     start_sym;
  uint8_t     nof_syms;
  byte_buffer transport_block; // MAC PDU (UL-SCH)
};

struct ue_pucch_tx_request {
  slot_point           tx_slot;
  rnti_t               rnti;
  uint8_t              format;       // MVP: Format 0 / 1
  std::optional<bool>  harq_ack;     // true=ACK, false=NACK
  bool                 sr_flag = false;
};

struct ue_dl_rx_config_request {
  slot_point          rx_slot;
  std::vector<rnti_t> monitor_rntis; // SI-RNTI, RA-RNTI, TC-RNTI, C-RNTI
};

/// UE MAC/RRC -> UE L1 ゲートウェイ（Phase 1: VirtualL1 / Phase 2: RealUePhy が実装）
class ue_l1_gateway {
public:
  virtual ~ue_l1_gateway() = default;

  // Control Plane (非リアルタイム Executor から呼出し可能)
  virtual void start_cell_search(const ue_cell_search_request& req) = 0;
  virtual void configure_cell(const ue_cell_config_request& req)    = 0;
  virtual void configure_rach(const ue_rach_config_request& req)    = 0;
  virtual void set_timing_advance(int32_t ta_command_steps)         = 0;
  virtual void reset_l1()                                           = 0;

  // Slot / Data Plane (MAC スロット処理から絶対 slot_point 指定で投入)
  virtual void send_prach_tx(const ue_prach_tx_request& req)        = 0;
  virtual void send_pusch_tx(ue_pusch_tx_request&& req)             = 0;
  virtual void send_pucch_tx(const ue_pucch_tx_request& req)        = 0;
  virtual void configure_dl_rx(const ue_dl_rx_config_request& req)  = 0;
};

// ============================================================================
// 3. Indications (UE L1 -> UE MAC / RRC) : スロット通知・MIB/DCI/PDSCH受信結果
// ============================================================================

struct ue_mib_indication {
  slot_point slot;
  pci_t      pci;
  uint32_t   mib_payload_24bit; // BCCH-BCH-Message (3GPP TS 38.331)
  float      ss_rsrp_dbm;
  float      cfo_hz;
};

struct ue_ul_grant_info {
  slot_point tx_slot;   // k2 適用済みの絶対送信スロット
  rnti_t     rnti;
  uint8_t    harq_id;
  bool       ndi;
  uint8_t    rv;
  uint8_t    mcs;
  uint16_t   rb_start;
  uint16_t   rb_size;
  uint8_t    start_sym;
  uint8_t    nof_syms;
  uint32_t   tb_size_bytes;
};

struct ue_dl_pdsch_indication {
  slot_point  rx_slot;
  rnti_t      rnti;     // SI-RNTI / RA-RNTI / TC-RNTI / C-RNTI
  uint8_t     harq_id;
  bool        crc_ok;
  std::optional<slot_point> harq_feedback_slot; // k1 適用済み PUCCH 応答スロット
  byte_buffer transport_block; // crc_ok == true 時のみ有効
};

struct ue_rrm_measurement_indication {
  slot_point slot;
  pci_t      pci;
  float      ss_rsrp_dbm;
  float      ss_rsrq_db;
  float      ss_sinr_db;
};

/// UE L1 -> UE MAC/RRC 通知インターフェース
class ue_l1_notifier {
public:
  virtual ~ue_l1_notifier() = default;

  /// スロット境界通知（Phase 1: gNB FAPI SLOT.indication 同期 / Phase 2: UE PHY 同期後）
  virtual void on_slot_indication(slot_point current_slot) = 0;

  /// 初期同期完了および MIB 受信通知
  virtual void on_mib_indication(const ue_mib_indication& ind) = 0;

  /// PDCCH DCI 0_0 / 0_1 復号による UL グラント通知（MAC は指定 tx_slot 向けに PUSCH を構築）
  virtual void on_ul_grant(const ue_ul_grant_info& grant) = 0;

  /// PDSCH 復号結果（SIB1 / RAR / Msg4 / DL-SCH）
  virtual void on_dl_pdsch(ue_dl_pdsch_indication&& ind) = 0;

  /// RRM 測定値通知（Phase 3 拡張用、MVP ではログ出力のみ可）
  virtual void on_rrm_measurement(const ue_rrm_measurement_indication& meas) = 0;
};

} // namespace ocudu_ue
```

---

## 4\. Phase 1 仮想 L1 アダプタ（OCUDU FAPI フック）との対応関係

Phase 1 では OCUDU の `phy_fapi_adaptor`（`include/ocudu/fapi_adaptor/phy/phy_fapi_adaptor.h`）を実装する `virtual_l1_fapi_adaptor`（`lib/fapi_adaptor/phy_dummy/` の構造を拡張）を gNB DU-high に接続し、以下をインプロセスで相互翻訳します。

- `fapi::p7_requests_gateway::send_dl_tti_request` \+ `send_tx_data_request`  
  - SSB PDU → `ue_l1_notifier::on_mib_indication`  
  - PDSCH PDU \+ TX\_DATA payload → チャネル障害モデル（設定可能 BLER）適用後に `ue_l1_notifier::on_dl_pdsch`  
- `fapi::p7_requests_gateway::send_ul_dci_request`  
  - UL DCI PDU → `ue_l1_notifier::on_ul_grant`  
- `ue_l1_gateway::send_prach_tx` → `fapi::p7_indications_notifier::on_rach_indication`  
- `ue_l1_gateway::send_pusch_tx` → `fapi::p7_indications_notifier::on_rx_data_indication` \+ `on_crc_indication`  
- `ue_l1_gateway::send_pucch_tx` → `fapi::p7_indications_notifier::on_uci_indication`  
- スロット時計 → `fapi::p7_slot_indication_notifier::on_slot_indication`（gNB 側）と `ue_l1_notifier::on_slot_indication`（UE 側）を `max_processing_delay_slots` を考慮した共通スロット時計で駆動

---

## 5\. Split 7.2x 周波数領域リソースグリッド境界ドラフト（Phase 2a / GPU・FPGAオフロード・ThinLTO対応）

Phase 2a（Split 7.2x 直結）では、OCUDU の `include/ocudu/phy/support/resource_grid.h`、`shared_resource_grid.h`、`resource_grid_context.h`、`resource_grid_pool.h` を共有し、UE Upper PHY と Lower PHY（または仮想周波数領域チャネル）の間を以下の抽象インターフェースで接続します。

```c
#pragma once

#include "ocudu/phy/support/resource_grid_context.h"
#include "ocudu/phy/support/shared_resource_grid.h"
#include "ocudu/ran/slot_point.h"
#include <cstdint>

namespace ocudu_ue {

using ocudu::resource_grid_context;
using ocudu::shared_resource_grid;
using ocudu::slot_point;

/// Split 7.2x 境界におけるメモリ配置ヒント（GPU / FPGA オフロード対応）
enum class grid_memory_domain : uint8_t {
  host_cpu = 0,       ///< 通常のホストCPUメモリ
  host_pinned,        ///< DMA/PCIeゼロコピー用ページロックメモリ
  device_unified,     ///< CUDA Unified Memory / 共有アドレス空間
  device_dedicated    ///< GPU/FPGA専用デバイスメモリ（フュージョン実行用）
};

struct ue_split72_ul_grid_request {
  resource_grid_context context;        ///< slot_point と sector を保持
  shared_resource_grid  grid;           ///< PUSCH / PUCCH がマッピング済みの周波数領域グリッド
  grid_memory_domain    memory_domain = grid_memory_domain::host_cpu;
  bool                  is_prach_occasion = false;
};

struct ue_split72_dl_grid_indication {
  resource_grid_context context;        ///< 受信スロットの slot_point と sector
  shared_resource_grid  grid;           ///< SSB / PDCCH / PDSCH を含む周波数領域グリッド
  grid_memory_domain    memory_domain = grid_memory_domain::host_cpu;
  float                 noise_var_est = 0.0f; ///< チャネル推定・LLR算出用の雑音分散推定値
};

/// UE Upper PHY -> Lower PHY / 仮想Split 7.2xチャネル（具象クラスは final 付与を推奨）
class ue_split72_gateway {
public:
  virtual ~ue_split72_gateway() = default;

  /// UL 周波数領域リソースグリッドを送信（Phase 2a: 仮想チャネル直結 / Phase 2b: UE Lower PHY IFFTへ投入）
  virtual void send_ul_resource_grid(ue_split72_ul_grid_request&& req) = 0;
};

/// Lower PHY / 仮想Split 7.2xチャネル -> UE Upper PHY
class ue_split72_notifier {
public:
  virtual ~ue_split72_notifier() = default;

  /// DL 周波数領域リソースグリッド受信通知（1スロット＝14 OFDMシンボル単位）
  virtual void on_dl_resource_grid(ue_split72_dl_grid_indication&& ind) = 0;
};

} // namespace ocudu_ue
```

### GPU / FPGA オフロードおよび LLVM ThinLTO 結合時の設計指針

- **PCIe 往復の回避**: 論理境界は Split 6（`ue_l1_gateway`）と Split 7.2x（`ue_split72_gateway`）に分離しつつ、GPU/FPGA アクセラレータ環境では `grid_memory_domain::device_dedicated` を選択し、Upper PHY＋Lower PHY をデバイス上で一気通貫実行するフュージョンバックエンドを差し込めるようにする。  
- **LLVM ThinLTO Devirtualization**: 具象バックエンドクラス（例: `split72_virtual_channel_gateway final`、`zmq_lower_phy_gateway final`）へ必ず `final` を付与し、リリースビルドでは `-flto=thin -fuse-ld=lld -fvisibility=hidden -fwhole-program-vtables` と単一バックエンド選択 CMake フラグ（`-DUE_PHY_BACKEND=...`）を組み合わせて仮想関数呼び出しをインライン展開する。
