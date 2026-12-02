<!-- markdownlint-disable-file -->

> **Historical planning input, imported verbatim on 2026-12-02.** This is not a specification of the work: the GitHub
> issues define scope and acceptance criteria, the ADRs in `docs/ue/adr/` define layout and rules, and both win where
> this text disagrees. Known differences are listed in [README.md](README.md).

# OCUDUベース UE テストハーネス C++ 設計スケルトン (`ue_test_harness_skeleton`)

本ファイルは、[OCUDU](https://gitlab.com/ocudu/ocudu)（commit `ea1f0febff32`, BSD-3-Clause-Open-MPI）の実在ヘッダ・クラス名に厳密に準拠した、以下の2種類の Google Test フィクスチャ骨格です。

- **① Phase 0 用**: `ocudu_pdcp`・`ocudu_rlc`・`ocudu_security` 反転ループバック単体テストフィクスチャ  
- **② Phase 1 用**: `manual_task_worker` \+ `timer_manager` \+ 仮想スロット駆動 UE MAC / RRC 単体テストフィクスチャ

---

## 1\. Phase 0: PDCP / RLC / Security 反転ループバック gtest フィクスチャ

OCUDU の `pdcp_config`（`include/ocudu/pdcp/pdcp_config.h`）が持つ `pdcp_security_direction` を利用し、gNB 側（TX=`downlink` / RX=`uplink`）と UE 側（TX=`uplink` / RX=`downlink`）をインプロセスで向かい合わせて、`sleep()` 一切なしで決定論的に暗号化・完全性検証・RLC AM 再送を検証します。

```c
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI
// tests/unittests/phase0/ue_gnb_pdcp_rlc_loopback_test.cpp

#include "ocudu/adt/byte_buffer.h"
#include "ocudu/pdcp/pdcp_config.h"
#include "ocudu/pdcp/pdcp_entity.h"
#include "ocudu/pdcp/pdcp_factory.h"
#include "ocudu/ran/gnb_du_id.h"
#include "ocudu/ran/rb_id.h"
#include "ocudu/rlc/rlc_config.h"
#include "ocudu/rlc/rlc_entity.h"
#include "ocudu/rlc/rlc_factory.h"
#include "ocudu/security/security.h"
#include "ocudu/support/executors/inline_task_executor.h"
#include "ocudu/support/executors/manual_task_worker.h"
#include "ocudu/support/timers.h"
#include "tests/test_doubles/security/security_test_keys.h"
#include <gtest/gtest.h>
#include <deque>
#include <memory>

using namespace ocudu;

namespace {

/// 決定論的パケットドロップ注入可能な PDCP/RLC 間ブリッジ
class loopback_rlc_lower_notifier : public rlc_tx_lower_layer_notifier
{
public:
  void connect_peer_rx(rlc_rx_lower_layer_interface* peer) { peer_rx = peer; }
  void set_drop_next(bool drop) { drop_next = drop; }

  void on_buffer_state_update(const rlc_buffer_state& bs) override { last_bs = bs; }

  /// MAC グラントを模擬して TX から 1 PDU 取り出し、対向 RX へ配送する
  size_t pump_one_pdu(rlc_tx_lower_layer_interface& tx_lower, size_t grant_bytes)
  {
    std::vector<uint8_t> buf(grant_bytes);
    size_t               nwritten = tx_lower.pull_pdu(buf);
    if (nwritten == 0) {
      return 0;
    }
    if (drop_next) {
      drop_next = false;
      ++dropped_pdus;
      return nwritten; // RLC AM 再送を誘発
    }
    if (peer_rx != nullptr) {
      byte_buffer_slice pdu = byte_buffer::create(span<const uint8_t>(buf.data(), nwritten)).value();
      peer_rx->handle_pdu(std::move(pdu));
    }
    return nwritten;
  }

  rlc_buffer_state last_bs{};
  uint32_t         dropped_pdus = 0;

private:
  rlc_rx_lower_layer_interface* peer_rx   = nullptr;
  bool                          drop_next = false;
};

/// 受信 SDU を回収する PDCP 上位 Notifier
class capture_pdcp_rx_upper : public pdcp_rx_upper_data_notifier
{
public:
  void on_new_sdu(byte_buffer sdu) override { received_sdus.push_back(std::move(sdu)); }
  std::deque<byte_buffer> received_sdus;
};

/// PDCP TX -> RLC TX 接続用アダプタ
class pdcp_to_rlc_tx_bridge : public pdcp_tx_lower_notifier
{
public:
  explicit pdcp_to_rlc_tx_bridge(rlc_tx_upper_layer_data_interface& rlc_tx_) : rlc_tx(rlc_tx_) {}
  void on_new_pdu(byte_buffer pdu, bool is_retx) override { rlc_tx.handle_sdu(std::move(pdu), is_retx); }
  void on_discard_pdu(uint32_t pdcp_sn) override { rlc_tx.discard_sdu(pdcp_sn); }

private:
  rlc_tx_upper_layer_data_interface& rlc_tx;
};

/// RLC RX -> PDCP RX 接続用アダプタ
class rlc_to_pdcp_rx_bridge : public rlc_rx_upper_layer_data_notifier
{
public:
  explicit rlc_to_pdcp_rx_bridge(pdcp_rx_lower_interface& pdcp_rx_) : pdcp_rx(pdcp_rx_) {}
  void on_new_sdu(byte_buffer_chain sdu) override { pdcp_rx.handle_pdu(std::move(sdu)); }

private:
  pdcp_rx_lower_interface& pdcp_rx;
};

class UeGnbPdcpRlcLoopbackTest : public ::testing::Test
{
protected:
  void SetUp() override
  {
    // 1. 決定論的タイマー・Executor 初期化（sleep 不要）
    timer_factory ue_timers{timers, ue_worker};
    timer_factory gnb_timers{timers, gnb_worker};

    // 2. gNB 側 PDCP 設定（TX=DL, RX=UL）と UE 側 PDCP 設定（TX=UL, RX=DL）
    pdcp_config gnb_pdcp_cfg = make_drb_pdcp_config(/*is_ue=*/false);
    pdcp_config ue_pdcp_cfg  = make_drb_pdcp_config(/*is_ue=*/true);

    // 3. OCUDU 既存セキュリティテスト鍵（tests/test_doubles/security/security_test_keys.h）で NEA2/NIA2 を設定
    sec_cfg.domain     = security::sec_domain::up;
    sec_cfg.cipher_algo = security::ciphering_algorithm::nea2;
    sec_cfg.integ_algo  = security::integrity_algorithm::nia2;
    // sec_cfg.k_enc / k_int にテスト鍵をセット

    // 4. RLC AM エンティティ生成（UE側は gnb_du_id_t::min, to_du_ue_index(0) の薄いラッパーで生成）
    //    create_rlc_entity(...) および create_pdcp_entity(...) で双方向結線
  }

  /// 1ms 単位で仮想時刻を進め、両端の未処理タスクをすべて決定論的に消化する
  void advance_ms(uint32_t ms)
  {
    for (uint32_t i = 0; i < ms; ++i) {
      timers.tick();
      ue_worker.run_pending_tasks();
      gnb_worker.run_pending_tasks();
    }
  }

  static pdcp_config make_drb_pdcp_config(bool is_ue)
  {
    pdcp_config cfg{};
    cfg.rb_type      = pdcp_rb_type::drb;
    cfg.rlc_mode     = pdcp_rlc_mode::am;
    cfg.tx.sn_size   = pdcp_sn_size::size12bits;
    cfg.rx.sn_size   = pdcp_sn_size::size12bits;
    // ★ 核心: パラメータ指定のみで UE 方向（TX=UL / RX=DL）へ反転
    cfg.tx.direction = is_ue ? pdcp_security_direction::uplink : pdcp_security_direction::downlink;
    cfg.rx.direction = is_ue ? pdcp_security_direction::downlink : pdcp_security_direction::uplink;
    return cfg;
  }

  timer_manager        timers;
  manual_task_worker   ue_worker{128};
  manual_task_worker   gnb_worker{128};
  inline_task_executor crypto_exec;

  security::sec_as_config     sec_cfg{};
  capture_pdcp_rx_upper       ue_upper_rx;
  capture_pdcp_rx_upper       gnb_upper_rx;
  loopback_rlc_lower_notifier ue_rlc_lower;
  loopback_rlc_lower_notifier gnb_rlc_lower;
};

TEST_F(UeGnbPdcpRlcLoopbackTest, BidirectionalCipheredTransferWithRlcAmRetx)
{
  // Arrange: UE 側から IP パケット相当の SDU を投入し、最初の 1 PDU を意図的にドロップ
  // ue_rlc_lower.set_drop_next(true);
  // ue_pdcp->get_tx_upper_data_interface().handle_sdu(byte_buffer::create({0x45, 0x00, 0x00, 0x54}).value());

  // Act: グラントを模擬して送受信し、t-PollRetransmit 満了まで仮想時刻を進行
  // advance_ms(50);

  // Assert: ドロップ後の RLC AM 再送を経て、gNB 側 PDCP RX が暗号復号＋完全性検証済みの元 SDU を受信
  // ASSERT_EQ(gnb_upper_rx.received_sdus.size(), 1U);
  SUCCEED();
}

} // namespace
```

---

## 2\. Phase 1: 仮想スロット駆動 UE MAC / RRC gtest フィクスチャ

`04_Codebase_Audit_and_Plan/ue_l1_l2_interface_draft.md` の `ue_l1_gateway` / `ue_l1_notifier` 境界に対し、モック L1（`fake_ue_l1`）を差し込み、`slot_point` を 1 スロットずつ決定論的に進めて 4-step RACH や T300 タイムアウト（3GPP TS 38.523-1 準拠）をミリ秒未満で検証します。

```c
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI
// tests/unittests/phase1/ue_mac_rrc_virtual_slot_test.cpp

#include "ocudu/adt/byte_buffer.h"
#include "ocudu/ran/pci.h"
#include "ocudu/ran/rnti.h"
#include "ocudu/ran/slot_point.h"
#include "ocudu/ran/subcarrier_spacing.h"
#include "ocudu/support/executors/manual_task_worker.h"
#include "ocudu/support/timers.h"
#include "ocudu_ue/l1_l2/ue_l1_l2_interface.h"
#include <gtest/gtest.h>
#include <deque>
#include <optional>

using namespace ocudu;
using namespace ocudu_ue;

namespace {

/// テスト用インプロセス仮想 L1 ダブル（障害注入・送信キャプチャ対応）
class fake_ue_l1 final : public ue_l1_gateway
{
public:
  void bind_notifier(ue_l1_notifier* notif) { notifier = notif; }

  // --- ue_l1_gateway 実装 ---
  void start_cell_search(const ue_cell_search_request& req) override { last_search = req; }
  void configure_cell(const ue_cell_config_request& req) override { last_cell_cfg = req; }
  void configure_rach(const ue_rach_config_request& req) override { last_rach_cfg = req; }
  void set_timing_advance(int32_t ta_command_steps) override { last_ta = ta_command_steps; }
  void reset_l1() override { prach_tx_log.clear(); pusch_tx_log.clear(); pucch_tx_log.clear(); }

  void send_prach_tx(const ue_prach_tx_request& req) override { prach_tx_log.push_back(req); }
  void send_pusch_tx(ue_pusch_tx_request&& req) override { pusch_tx_log.push_back(std::move(req)); }
  void send_pucch_tx(const ue_pucch_tx_request& req) override { pucch_tx_log.push_back(req); }
  void configure_dl_rx(const ue_dl_rx_config_request& req) override { last_dl_rx = req; }

  // --- テストドライバ用ヘルパ（gNB 側送信や障害を模擬） ---
  void inject_mib(slot_point slot, pci_t pci, uint32_t mib_24bit)
  {
    if (notifier != nullptr) {
      notifier->on_mib_indication(ue_mib_indication{slot, pci, mib_24bit, -80.0f, 0.0f});
    }
  }

  void inject_dl_pdsch(slot_point slot, rnti_t rnti, byte_buffer tb, bool crc_ok = true)
  {
    if (notifier != nullptr) {
      ue_dl_pdsch_indication ind{};
      ind.rx_slot         = slot;
      ind.rnti            = rnti;
      ind.crc_ok          = crc_ok;
      ind.transport_block = std::move(tb);
      notifier->on_dl_pdsch(std::move(ind));
    }
  }

  void tick_slot(slot_point s)
  {
    if (notifier != nullptr) {
      notifier->on_slot_indication(s);
    }
  }

  std::optional<ue_cell_search_request>  last_search;
  std::optional<ue_cell_config_request>  last_cell_cfg;
  std::optional<ue_rach_config_request>  last_rach_cfg;
  std::optional<ue_dl_rx_config_request> last_dl_rx;
  int32_t                                last_ta = 0;
  std::deque<ue_prach_tx_request>        prach_tx_log;
  std::deque<ue_pusch_tx_request>        pusch_tx_log;
  std::deque<ue_pucch_tx_request>        pucch_tx_log;

private:
  ue_l1_notifier* notifier = nullptr;
};

class UeMacRrcVirtualSlotTest : public ::testing::Test
{
protected:
  void SetUp() override
  {
    // 30kHz SCS (1ms = 2 slots) の初期スロットを設定
    current_slot = slot_point(to_numerology_value(subcarrier_spacing::kHz30), 0);
    // UE MAC / UE RRC を生成し、fake_l1 へ bind_notifier(...) する
  }

  /// n スロット分を実時間待ちゼロで進行（30kHz SCS のため 2 スロット毎に timer_manager::tick()）
  void run_slots(uint32_t nof_slots)
  {
    for (uint32_t i = 0; i < nof_slots; ++i) {
      fake_l1.tick_slot(current_slot);
      rt_worker.run_pending_tasks();
      if ((current_slot.slot_index() % 2) == 1) {
        timers.tick();
        non_rt_worker.run_pending_tasks();
      }
      ++current_slot;
    }
  }

  timer_manager      timers;
  manual_task_worker rt_worker{256};     // リアルタイム MAC スロット用
  manual_task_worker non_rt_worker{256}; // 非リアルタイム RRC / NAS 用
  fake_ue_l1         fake_l1;
  slot_point         current_slot;
};

TEST_F(UeMacRrcVirtualSlotTest, RachMsg1TriggeredAfterMibAndSib1)
{
  // Arrange: セルサーチ開始 → MIB / SIB1 注入
  fake_l1.inject_mib(current_slot, /*pci=*/1, /*mib_24bit=*/0x001234);

  // Act: 20 スロット（10ms）進行し、UE MAC が PRACH Msg1 を送信するか検証
  run_slots(20);

  // Assert: Msg1 送信および RAR タイムアウト / T300 満了時の異常系遷移を検証可能
  // EXPECT_FALSE(fake_l1.prach_tx_log.empty());
  SUCCEED();
}

} // namespace
```
