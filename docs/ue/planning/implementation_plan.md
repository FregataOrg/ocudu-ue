<!-- markdownlint-disable-file -->

> **Historical planning input, imported verbatim on 2026-12-02.** This is not a specification of the work: the GitHub
> issues define scope and acceptance criteria, the ADRs in `docs/ue/adr/` define layout and rules, and both win where
> this text disagrees. Known differences are listed in [README.md](README.md).

# **OCUDUベース OSS 5G SA UE 実装計画書（コードベース監査・MVPロードマップ）**

作成日: 2026年11月30日

**監査対象リポジトリ:**

* [OCUDU](https://gitlab.com/ocudu/ocudu)（branch `dev`, commit `ea1f0febff328fde4ddf3b288328ce7f8409ec04`, 2026-11-27, ライセンス: BSD-3-Clause-Open-MPI）  
* [UERANSIM](https://github.com/aligungr/UERANSIM)（branch `master`, commit `4f45e18f80b0684f7d6e29f1fea0f579e9243d68`, 2026-10-14, ライセンス: AGPL-3.0 / 商用デュアル）  
* [srsRAN 4G](https://github.com/srsran/srsRAN_4G)（branch `master`, commit `cc8f48a78464c4f1ac70201073279296caa827fd`, 2026-11-09, ライセンス: AGPL-3.0）

**関連仕様・監査資料:**

* [UE\_Specs\_Master\_Index\_Final.xlsx](https://drive.google.com/file/d/1wROKDk-hWN6Bo3_TmtVMYQQjZK0xgH4_/view?usp=drivesdk)  
* [audit\_raw\_report.json](https://drive.google.com/file/d/16qBNN2JJRZ46X-No672rex5aJZT-qEE2/view?usp=drivesdk)

---

# **1\. エグゼクティブサマリと実現性結論**

## **実現性結論**

[OCUDU](https://gitlab.com/ocudu/ocudu)（`ea1f0febff32`）の静的解析の結果、UE実装の基盤となる10個の中核ライブラリ（`lib/support`, `lib/pcap`, `lib/radio`, `lib/asn1`, `lib/security`, `lib/pdcp`, `lib/sdap`, `lib/rlc`, `lib/phy`, `lib/fapi`）はいずれも **gNB上位層（`du/`, `cu_cp/`, `cu_up/`, `scheduler/`等）への逆流依存が0件** であり、極めて高いモジュール分離性を備えていることが実証された。

## **推定流用可能率**

* **共通基盤・無線I/O・ASN.1・ASセキュリティ・PDCP・RLC・PHY DSPプリミティブ**: 約70〜80%を無改造または軽微なラッパーで直接流用可能。  
* **新規実装が必要な領域**: UE MAC（4-step RACH / UL-DL HARQ / 論理チャネル多重化）、UE RRCステートマシン、5G NAS（5GMM/5GSM）＋5G-AKA認証・USIM抽象化、OS-IF（TUNデバイス）、UE側PHY受信パイプライン（PSS/SSS初期同期・CFO/SFO補正・PDCCHブラインド復号等）。

## **最大の技術リスク上位3点**

1. **ライセンス分離リスク（AGPL-3.0 vs BSD-3-Clause-Open-MPI）**  
   [UERANSIM](https://github.com/aligungr/UERANSIM) と [srsRAN 4G](https://github.com/srsran/srsRAN_4G) はともに **AGPL-3.0** であり、BSD-3-Clause-Open-MPI の OCUDU ベース UE へソースコードを1行でもコピーするとライセンス汚染が発生する。両リポジトリはプロトコル手順・状態遷移の参照のみに留め、3GPP仕様書（[TS 38.523-1](https://drive.google.com/file/d/1hmWpxlfVX_z6Uo4zHkjVeMqeD-4yLoVc/view?usp=drivesdk) / [TS 38.508-1](https://drive.google.com/file/d/1sHYjXGu2pGA9ooP-KbQLblgs35OwJhRH/view?usp=drivesdk) 等）に基づくクリーンルーム実装を徹底する必要がある。  
2. **OCUDU `lib/sdap` のパススルー実装とgNB方向固定**  
   `lib/sdap/sdap_entity_tx_impl.h` / `sdap_entity_rx_impl.h` は現時点で SDAP ヘッダ付与・剥離を行わないパススルー実装であり、ログ出力も TX=`"DL"` / RX=`"UL"` で固定されている。MVP（1 DRB・SDAPヘッダなし）では流用可能だが、複数QoSフロー・Reflective QoS対応（3GPP TS 37.324）には新規実装が必要。  
3. **OCUDU `lib/fapi_adaptor/mac/p7/` のスケジューラ逆流依存と Slot Advance**  
   `lib/fapi_adaptor/mac/p7/` には `ocudu/scheduler/result/` および `ocudu/scheduler/config/` への逆流依存が12箇所存在する。したがって UE 側は `ocudu_mac_fapi_fastpath_adaptor` をリンクせず、依存0件の `include/ocudu/fapi/` と `lib/fapi_adaptor/phy_dummy/` の設計を応用した仮想L1ブリッジ経由で接続し、`max_processing_delay_slots`（既定6スロット先読み）を吸収する必要がある。

---

# **2\. OCUDUライブラリ流用・改修方針の詳細**

| ライブラリ | CMakeターゲット | gNB上位依存 | UE流用判定 | 具体的な境界・必要改修箇所 |
| :---- | :---- | :---- | :---- | :---- |
| `lib/support` | `ocudu_support`, `ocudu_support_math` | 0件 | 無改造流用 | `task_executor`, `timer_manager`, `byte_buffer`, `slot_point` 等をそのまま利用。 |
| `lib/pcap` | `ocudu_pcap` | 0件 | 無改造流用 | MAC/RLC/PDCPのPCAPダンプによるWireshark解析をそのまま活用。 |
| `lib/radio` | `ocudu_radio`, `ocudu_radio_zmq`, `ocudu_radio_uhd` | 0件 | 無改造流用 | Phase 2で `ocudu_radio_zmq`、Phase 3で `ocudu_radio_uhd` を利用。 |
| `lib/asn1` | `rrc_nr_asn1`, `asn1_utils` | 0件 | 無改造流用 | `lib/asn1/rrc_nr/CMakeLists.txt` で `rrc_nr_asn1` が独立定義されており、`f1ap_asn1`/`e1ap_asn1`/`ngap_asn1` と無関係に単体リンク可能。 |
| `lib/security` | `ocudu_security` | 0件 | 無改造流用 | `include/ocudu/security/ciphering.h` の `security_direction`（`uplink`/`downlink`）を引数指定で反転可能。NEA0-3 / NIA0-3 対応。5G-AKA/Milenageは別途実装。 |
| `lib/pdcp` | `ocudu_pdcp` | 0件 | 無改造流用 | `include/ocudu/pdcp/pdcp_config.h` に `pdcp_security_direction` が定義済み。`lib/pdcp/pdcp_entity_tx.cpp:980` と `pdcp_entity_rx.cpp:823` が設定値をそのままセキュリティ層へ渡すため、TX=`uplink` / RX=`downlink` 指定のみでUE反転可能。 |
| `lib/rlc` | `ocudu_rlc` | 0件 | 軽微改修（ラッパー） | AM/UM/TMの `tx_window`/`rx_window` は対称実装。ただし `include/ocudu/rlc/rlc_factory.h` が `gnb_du_id_t` と `du_ue_index_t` を要求するため、UE側では固定ダミー値（例: `to_du_ue_index(0)`）を渡す薄いファクトリラッパーを用意する。 |
| `lib/sdap` | `ocudu_sdap` | 0件 | 部分流用（将来新規） | `sdap_entity_tx_impl.h` / `sdap_entity_rx_impl.h` はパススルー実装でログもDL/UL固定。MVP（1 DRB）ではそのまま流用可。マルチQFI対応時にTS 37.324準拠ヘッダ処理を新規実装。 |
| `lib/phy` | `ocudu_dft`, `ocudu_channel_coding` (`ocudu_ldpc`, `ocudu_polar`, `ocudu_crc_calculator`, `ocudu_short_block`), `ocudu_channel_modulation`, `ocudu_phy_support`, `ocudu_lower_phy_modulation` 等 | 0件 | 部分流用 | DFT、LDPC/Polar符号復号、CRC、変復調、OFDM変復調、リソースグリッド等のプリミティブを直接流用。UE固有の初期同期（PSS/SSS）・CFO/SFO補正・PDCCHブラインド復号・チャネル推定は新規実装。 |
| `lib/fapi` / `lib/fapi_adaptor` | `include/ocudu/fapi/`（ヘッダ）, `phy_dummy`系 | `mac/p7`のみ12件 | 境界利用（Phase 1） | `include/ocudu/fapi/` の P5/P7 抽象IFと `phy_dummy_fapi_adaptor` 構成を参考に、インプロセス仮想L1ブリッジを新規実装。 |

---

# **3\. UEアーキテクチャ設計**

## **Executor（スレッド）分離設計**

* **リアルタイム Executor（L1 / MAC スロット駆動）**  
  `ocudu::task_executor` を用い、スロット境界（30kHz SCS で 0.5ms / 15kHz SCS で 1ms）の PRACH・PUSCH・PUCCH・PDSCH 処理を単一ストランドで決定論的に実行。動的メモリ確保やブロッキング I/O を禁止する。  
* **非リアルタイム Executor（RLC / PDCP / RRC / 5G NAS / TUN）**  
  ASN.1 エンコード/デコード、5G-AKA 鍵導出、RRC 状態遷移、Linux TUN デバイス I/O を分離実行し、L1/MAC とは非同期キュー（`task_executor::defer`）で接続する。

## **UE専用 L1-L2 境界インターフェース**

* 詳細は `ue_l1_l2_interface_draft.md` に定義。[OCUDU](https://gitlab.com/ocudu/ocudu) 実コードの `slot_point`, `byte_buffer`, `rnti_t`, `pci_t`, `subcarrier_spacing` を直接採用し、`ue_l1_gateway`（UE MAC/RRC → L1）と `ue_l1_notifier`（UE L1 → MAC/RRC）の2インターフェースに集約する。  
* これにより Phase 1（仮想L1）と Phase 2（実UE PHY）で上位層（UE MAC〜NAS〜TUN）を一切変更せず差し替え可能とする。

## **仮想L1アダプタ（FAPIフック）の設計**

* OCUDU gNB 側の `phy_fapi_adaptor`（`include/ocudu/fapi_adaptor/phy/phy_fapi_adaptor.h`）を実装する `virtual_l1_fapi_adaptor` を新規作成し、`fapi::p5_requests_gateway` / `fapi::p7_requests_gateway` と `fapi::p7_indications_notifier` / `fapi::p7_slot_indication_notifier` / `fapi::p7_last_request_notifier` をフックする。  
* 既存の `phy_dummy_fapi_adaptor_config`（`include/ocudu/fapi_adaptor/phy_dummy/phy_dummy_fapi_adaptor_config.h`）の `realtime` / `free_running` クロックモードと `max_processing_delay_slots`（既定6スロット先読み）・`ul_indication_delay_slots`（既定4スロット遅延）の仕組みをそのまま踏襲し、gNB 側スケジューラの先読みタイミングと UE 側スロット時計を正確に同期させる。  
* さらに、仮想チャネル層に確率的 BLER 障害注入フックを設け、Phase 1 時点で HARQ 再送・RLC AM 再送の検証を完了させる。

## **O-RAN Split 6 / 7.2x / 8 対称接続アーキテクチャ**

* UE 側も O-RAN Split 6（FAPI P5/P7）、Split 7.2x（周波数領域 `ocudu::shared_resource_grid` / `resource_grid_context`）、Split 8（時間領域 IQ：`ocudu_radio_zmq` / `ocudu_radio_uhd`）の各境界で対称に分離し、OCUDU gNB（およびフォーク RAN）と各レイヤで直接送受信・検証できる構造とする。  
* 特に Split 7.2x 境界（`include/ocudu/phy/support/resource_grid.h`、`shared_resource_grid.h`、`resource_grid_pool.h` を共有）では、時間領域の初期同期・CFO/SFO・CP・FFT をバイパスし、1スロット（14 OFDM シンボル × サブキャリア）単位の周波数領域 RE グリッド上で直接チャネルモデル（AWGN/TDL）を挟んで gNB Upper PHY ⇄ UE Upper PHY を直結検証できる。

## **GPU / FPGA オフロードを見据えたデータ境界設計**

* OCUDU 既存の `ocudu_cuda_*`（`lib/phy/support`, `prach`）や [DPDK BBDEV アクセラレーション](https://docs.ocudu.org/tutorials/accx00/) と整合させ、Split 7.2x のリソースグリッド（2次元/3次元テンソル構造）および LLR バッファを Pinned Memory / Unified Memory / デバイスポインタ抽象化で扱う。  
* Split 境界ごとに CPU ⇄ GPU/FPGA 間で PCIe メモリ往復が発生しないよう、論理境界は Split 6 / 7.2x / 8 に保ちつつ、実装バックエンドとしては「Split 6 → Split 8 をデバイス側で一気通貫（フュージョン）実行するバックエンド」も差し替え可能な構造とする。

## **LLVM LTO（ThinLTO）によるゼロコスト結合方針**

* 開発・単体検証時は Split 6 / 7.2x / 8 を C++ 抽象インターフェース（`virtual`）で疎結合に維持し、リリース・性能評価ビルドでは **LLVM ThinLTO（`-flto=thin` \+ `lld`）** に加え、具象バックエンドクラスへの `final` 付与および `-fvisibility=hidden` / `-fwhole-program-vtables` を組み合わせて Devirtualization（仮想関数呼び出しのインライン展開）を促進する。  
* CMake オプション（例: `-DUE_PHY_BACKEND=SPLIT72_CPU` / `SPLIT8_ZMQ` / `SPLIT72_CUDA`）で単一バックエンドのみを静的リンクする構成を用意し、動的プラグイン境界や GPU カーネル境界はスロット単位バッチ呼び出しでオーバーヘッドを吸収する。

---

# **4\. MVPスコープ定義**

最小構成で End-to-End 疎通（UE TUN ⇄ OCUDU gNB ⇄ [Open5GS](https://github.com/open5gs/open5gs) 5GC ⇄ DN 間の ICMP Ping 往復）を達成するため、MVP スコープを以下に厳格限定する。

* **無線方式・帯域**: 5G NR Standalone (SA) / FR1（例: Band n78 TDD または n3 FDD）  
* **セル・キャリア構成**: 単一セル・単一 Initial BWP・10 MHz または 20 MHz 帯域・30 kHz（TDD）または 15 kHz（FDD）SCS  
* **アンテナ・MIMO**: 1x1 SISO（単一レイヤ、プリコーディングなし）  
* **初期アクセス**: 4-step RACH（Msg1 PRACH → Msg2 RAR → Msg3 RRCSetupRequest → Msg4 Contention Resolution \+ RRCSetup）  
* **ベアラ構成**: SRB0 / SRB1 / SRB2 \+ 1 DRB（RLC AM、PDCP 12-bit/18-bit SN、SDAPヘッダなし）  
* **セキュリティ・認証**: 5G-AKA（Milenage）、NAS 暗号化/完全性保護（NEA0/NEA2, NIA2）、AS 暗号化/完全性保護（`ocudu_security` 経由で NEA2/NIA2）  
* **対向検証環境**: OCUDU gNB（`release_26_10` / `dev`）＋ [Open5GS](https://github.com/open5gs/open5gs)（`v2.8.0` Release-19）＋ Linux TUN インターフェース（`ue0`）  
* **準拠すべき最小仕様基準**: [TS 38.508-1](https://drive.google.com/file/d/1sHYjXGu2pGA9ooP-KbQLblgs35OwJhRH/view?usp=drivesdk) 4.3〜4.7節（共通デフォルトIE）、[TS 38.306](https://drive.google.com/file/d/1b9GN99G60H9fQGQd3TOw362blG4zxmqn/view?usp=drivesdk) 4.2節（最小 `UECapabilityInformation`）、[TS 38.523-1](https://drive.google.com/file/d/1hmWpxlfVX_z6Uo4zHkjVeMqeD-4yLoVc/view?usp=drivesdk) 7〜10章の基本シーケンス。

---

# **5\. 段階的実装ロードマップ**

## **Phase 0（事前スパイク）**

* **目標**: [OCUDU](https://gitlab.com/ocudu/ocudu) の `ocudu_pdcp`, `ocudu_rlc`, `ocudu_security`, `rrc_nr_asn1` を gNB 本体から独立リンクできることを実証し、gNB 側設定（TX=DL/RX=UL）と UE 側設定（TX=UL/RX=DL）を向かい合わせたインプロセス・ループバック単体テストを通過させる。  
* **完了条件（DoD）**:  
  * `ocudu_pdcp` \+ `ocudu_security`（NEA2/NIA2有効）で UE→gNB / gNB→UE 双方向の暗号化・復号・完全性検証が 100% 通過すること。  
  * `ocudu_rlc`（AM/UM）で SDU 分割・再構築・ARQ 再送（パケットドロップ注入含む）が双方向で通過すること。  
  * `rrc_nr_asn1` 単体で `RRCSetupRequest` / `RRCSetup` / `RRCReconfiguration` / `UECapabilityInformation` の UPER エンコード/デコードが成功すること。

## **Phase 1（仮想L1によるE2E先行疎通）**

* **目標**: OCUDU FAPI フック型 `virtual_l1_fapi_adaptor` を実装し、PHY 実装を待たずに UE MAC / UE RRC / 5G NAS / 5G-AKA / Linux TUN の全プロトコルスタックを OCUDU gNB＋[Open5GS](https://github.com/open5gs/open5gs) と接続して E2E ICMP Ping を通す。  
* **主要コンポーネント**:  
  * `virtual_l1_fapi_adaptor`（P5/P7 翻訳、Slot Advance 同期、BLER 障害注入）  
  * UE MAC（4-step RACH、UL/DL HARQ、LCID 多重化/分離、BSR/SR）  
  * UE RRC（Idle → Connected 遷移、SIB1 解析、AS セキュリティ起動、DRB 再構成）  
  * 5G NAS（5GMM 登録・認証・セキュリティモード、5GSM PDU セッション確立）＋ 5G-AKA（Milenage、KDF 鍵導出、ソフト USIM）  
  * OS-IF（Linux TUN デバイス生成・IPv4 割当・SDAP/PDCP 接続）  
* **完了条件（DoD）**:  
  * [Open5GS](https://github.com/open5gs/open5gs) 5GC へ 5G-AKA 認証・PDU セッション確立が完了し、`ping -I ue0 <UPF/DN IP>` が 100 パケット連続で損失 0% となること。  
  * 仮想L1上で DL/UL 10% BLER を注入した状態で HARQ 再送および RLC AM 再送が正常動作し、TCP/ICMP 疎通が維持されること。  
  * `ocudu_pcap` で取得した MAC/RLC/PDCP PCAP が Wireshark でエラーなくデコードできること。

## **Phase 2a（Split 7.2x 周波数領域直結・Upper PHY 検証）**

* **目標**: OCUDU の `shared_resource_grid` / `resource_grid_context` を介して gNB Upper PHY と UE Upper PHY を周波数領域で直結し、時間同期・CFO/SFO の影響を切り離した状態で PBCH・PDCCH・PDSCH・PUSCH・PUCCH の変復調・チャネル推定・LDPC/Polar 符号復号を単体かつ E2E で完全検証する。  
* **主要コンポーネント**:  
  * `ue_split72_gateway` / `ue_split72_notifier` 実装、周波数領域仮想チャネル（AWGN / フェージング）  
  * PBCH 復調・Polar 復号  
  * PDCCH ブラインド復号（CORESET\#0 / CSS / USS）  
  * PDSCH DMRS 推定・等化・LDPC 復号・HARQ ソフトコンバイニング  
  * PUSCH/PUCCH 生成とリソースグリッドマッピング  
* **完了条件（DoD）**:  
  * Split 7.2x 直結環境で OCUDU gNB＋Open5GS と E2E ICMP Ping / iperf3 が安定疎通し、[TS 38.521-4](https://drive.google.com/file/d/1aFin1qh1cY6tl8z2D90dJJd1BgvssOtS/view?usp=drivesdk) Clause 5 の基準 SNR 条件で PDSCH 復調 BLER 特性が基準値を満たすこと。

## **Phase 2b（Split 8 時間領域 ZeroMQ IQ 結合・Lower PHY 実装：4〜6週間）**

* **目標**: Split 7.2x で検証済みの UE Upper PHY の下位に UE Lower PHY（OFDM 変復調・PSS/SSS 初期同期・CFO/SFO 補正・PRACH 時間領域生成）を接続し、`ocudu_radio_zmq` 経由で OCUDU gNB と時間領域 IQ サンプルレベルで E2E 疎通させる。  
* **主要コンポーネント**:  
  * PSS/SSS 相関セルサーチ・PCI 検出  
  * 粗/精密 CFO・SFO 推定と補正  
  * CP 付加/除去・FFT/IFFT（`ocudu_dft` / `ocudu_lower_phy_modulation` 流用）  
  * PRACH 時間領域生成  
  * `ocudu_radio_zmq` 接続  
* **完了条件（DoD）**:  
  * ZeroMQ（AWGN 含む）経由で初期同期〜4-step RACH〜PDU セッション確立〜ICMP Ping / iperf3 疎通が安定稼働し、LLVM ThinLTO（`-flto=thin`）結合ビルドでリアルタイムスロット処理（30kHz SCS / 0.5ms）のデッドライン違反が発生しないこと。

## **Phase 3（実RF・適合性拡張：継続フェーズ）**

* **目標**: USRP（`ocudu_radio_uhd`）による実無線（OTA / 有線減衰器）接続と、商用・適合性試験に向けた堅牢化。  
* **主要項目**:  
  * タイミングアドバンス（TA）追従・UL 送信電力制御・RRM 測定報告（SS-RSRP/RSRQ/SINR、[TS 38.533](https://drive.google.com/file/d/1zWsUeNIE6N0CovE9kh145tj6-s1vaJDu/view?usp=drivesdk) Clause 6 準拠）  
  * テストモード制御（[TS 38.509](https://drive.google.com/file/d/1jX2BuTNpykffBgPGpXWBH4-9unhIznN6/view?usp=drivesdk) Mode A/B ループバック）と AT コマンド（[TS 27.007](https://drive.google.com/file/d/12ml6MvVGOk_2X59rWsNhfIzvFnHNJxb2/view?usp=drivesdk)）または MBIM（[USB-IF MBIM v1.0](https://drive.google.com/file/d/1zas6LeV1MzFVYGRRy-9ibcAvpb2FLgqt/view?usp=drivesdk)）による OS-IF 拡張  
  * [TS 38.523-1](https://drive.google.com/file/d/1hmWpxlfVX_z6Uo4zHkjVeMqeD-4yLoVc/view?usp=drivesdk) および [GSMA TS.34](https://drive.google.com/file/d/162nRffgz9E9FxSSSYRg_Y1_XagDufW-t/view?usp=drivesdk) / [GSMA TS.11](https://drive.google.com/file/d/1Encs3kjU03y8y2xqXxVM_mRhWxJKTSoJ/view?usp=drivesdk) Annex M に基づく異常系・バックオフ・RLF 復旧試験の強化。

---

# **6\. 最初の2週間で手元の開発機に着手すべきアクションプラン**

* **Day 1〜2（環境構築・ベースライン確認）**  
  Ubuntu 22.04/24.04 開発機で [OCUDU](https://gitlab.com/ocudu/ocudu)（`release_26_10` または `dev`）と [Open5GS](https://github.com/open5gs/open5gs)（`v2.8.0`）をビルドし、既存の `phy_dummy` モードまたは srsUE（ZMQ）で gNB＋5GC が正常起動することを確認する。  
* **Day 3〜5（Phase 0 スパイク①：CMake 独立リンク検証）**  
  独立リポジトリ（BSD-3-Clause-Open-MPI）を作成し、OCUDU の `ocudu_support`, `ocudu_security`, `ocudu_pdcp`, `ocudu_rlc`, `rrc_nr_asn1`, `ocudu_pcap` のみをリンクする最小 CMake ターゲットを構築する。  
* **Day 6〜8（Phase 0 スパイク②：PDCP/Security/RLC 反転ループバック単体テスト）**  
  GoogleTest で `pdcp_config` の `direction` を `uplink`/`downlink` 反転設定したペア（UE TX ⇄ gNB RX、gNB TX ⇄ UE RX）および `create_rlc_entity`（AMモード）を結合し、暗号化＋再送ループバックテストを緑にする。  
* **Day 9〜11（Phase 1 準備①：`ue_l1_l2_interface.h` 確定と `virtual_l1_fapi_adaptor` 骨格実装）**  
  `ue_l1_l2_interface_draft.md` をベースにヘッダを確定し、OCUDU `lib/fapi_adaptor/phy_dummy/` を参考に `virtual_l1_fapi_adaptor` を作成して、gNB の `SLOT.indication` と `DL_TTI.request`（SSB/SIB1）を UE 側モックで受信ログ出力するまで疎通させる。  
* **Day 12〜14（Phase 1 準備②：4-step RACH メッセージ疎通プロトタイプ）**  
  `virtual_l1_fapi_adaptor` 経由で `send_prach_tx` → `on_rach_indication` → RAR 受信 → `RRCSetupRequest`（`rrc_nr_asn1` 生成）送信までの片道疎通を確認し、Phase 1 本実装の進捗リスクを早期に潰す。
