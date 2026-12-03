<!-- markdownlint-disable-file -->

> **Historical planning input, imported verbatim on 2026-12-02.** This is not a specification of the work: the GitHub
> issues define scope and acceptance criteria, the ADRs in `docs/ue/adr/` define layout and rules, and both win where
> this text disagrees. Known differences are listed in [README.md](README.md).

# **OCUDUベース OSS 5G SA UE テスト戦略・テストハーネス設計書**

監査対象リポジトリ:

* [OCUDU](https://gitlab.com/ocudu/ocudu)（branch `dev`, commit `ea1f0febff328fde4ddf3b288328ce7f8409ec04`, BSD-3-Clause-Open-MPI）  
* [UERANSIM](https://github.com/aligungr/UERANSIM)（branch `master`, commit `4f45e18f80b0684f7d6e29f1fea0f579e9243d68`, AGPL-3.0 / 商用デュアル）

整合対象ドキュメント:

* [OCUDU\_OSS\_UE\_Implementation\_Plan](https://docs.google.com/document/d/1-G6OrVrQMQtpJP58s06uKMzoxepblvqiCE0hB8lGq0M/edit)（Phase 0 / 1 / 2a Split 7.2x / 2b Split 8 / 3 ロードマップ）  
* [OCUDU\_UE\_Module\_Audit](https://docs.google.com/spreadsheets/d/1vPW5lbaHTmJwx9gRGK_adCwHQLbR7iQpu0JpCsvoAss/edit)  
* [test\_audit\_raw\_report.json](https://drive.google.com/file/d/1I5VwVOlzGto4hwV6_VQv7xhBIEwm6EhY/view?usp=drivesdk)

# **1\. テスト戦略の基本方針（高速リトライループの設計原則）**

本テスト戦略は、開発サイクルにおけるイテレーション速度を極大化し、リグレッショントラブルを即座に検出できる「高速リトライループ」の確立を最重要目的とします。

* **Sociable Unit Tests（協調型ユニットテスト）の採用**  
  内部実装の細かいプライベート関数を過度にモック化する手法は避け、モジュール公開境界（PDCP/RLC/MAC/RRC/NAS のゲートウェイ・ノティファイア）単位で結合してテストを実施します。OCUDUの実コードの `tests/unittests/pdcp/`（15ファイル、うち14件が `TEST_P` パラメタライズド試験）や `tests/unittests/rlc/`（11ファイル）でも、実エンティティと軽量 Notifier ダブルを組み合わせる手法が徹底されています。  
* **決定論的 Executor（`manual_task_worker`＋仮想タイマー）によるゼロスリープ実行**  
  実時間への依存（`std::this_thread::sleep_for` など）を原則禁止します。OCUDU の `manual_task_worker`（`include/ocudu/support/executors/manual_task_worker.h`：`run_pending_tasks()`）と `timer_manager`（`include/ocudu/support/timers.h`：`tick()`）を組み合わせることで、T300/T310/t-PollRetransmit/t-Reordering 等のプロトコルタイマー満了と非同期タスクハンドラをミリ秒未満で決定論的に再現します。  
* **下方シフト原則（Shift-Left）と O-RAN Split 6 / 7.2x / 8 段階検証**  
  バグの検出箇所を可能な限り下位の高速テスト階層へ押し下げます。Phase 1（Split 6 仮想L1）で L2/L3/NAS/5G-AKA の挙動を完全検証し、Phase 2a（Split 7.2x `shared_resource_grid` 直結）で Upper PHY 復調・復号を時間同期の揺らぎから切り離して検証します。その後、Phase 2b（Split 8 ZeroMQ）で初期同期・CFO/SFO・OFDM 変復調のリアルタイム検証へと段階的にシフトします。  
* **テストピラミッドと目標実行時間（高速リトライ基準）**  
  * **目標実行時間は目安であり、段階的な達成を前提とする。初期から達成する必要はない。**

| テスト階層 | 対象範囲 | 目標実行時間 | 実行タイミング |
| :---- | :---- | :---- | :---- |
| L1: 単体テスト（Unit） | PDCP / RLC / Security / NAS / RRC / MAC 個別機能 | **3秒以内**（変更レイヤのみ） | ローカル毎保存・毎コミット |
| L2: ペアワイズ・インプロセス結合 | Phase 0 反転ループバック、Split 6 / 7.2x 直結 | **15〜30秒以内** | コミット前・PR 必須 |
| L3: 仮想L1 E2E（Open5GS連携） | 4-step RACH〜5G-AKA〜PDUセッション〜ICMP Ping・BLER注入 | **30〜60秒以内** | PR 必須 |
| L4: PHY ゴールデンベクタ & Fuzzing | `file_vector<T>` 波形検証、libFuzzer（NAS/RRC/MAC） | **1〜5分**（短時間Fuzz）/ 夜間長期 | PR（短時間）・夜間 CI |
| L5: Split 8 ZeroMQ / USRP 実機 | 初期同期・OTA/有線減衰器・[TS 38.523-1](https://drive.google.com/file/d/1hmWpxlfVX_z6Uo4zHkjVeMqeD-4yLoVc/view?usp=drivesdk) 適合性 | **5〜15分** | マージ後・夜間 CI |

# **2\. OCUDUテスト基盤・テストダブルの具体的な流用計画**

## **2.1 そのまま流用する OCUDU 既存資産（`tests/test_doubles/` 配下）**

既存の検証済み基盤クラス群を直接再利用することで、UE 側テストハーネスの構築工数を最小化します。

* `tests/test_doubles/security/security_test_keys.h`: AS 暗号化・完全性保護（NEA0-3 / NIA0-3）検証用の定義済みテスト鍵セット。Phase 0 反転ループバックに即座に流用します。  
* `tests/test_doubles/pdcp/pdcp_pdu_generator.h`: PDCP データ PDU および制御 PDU（Status Report等）の生成ヘルパ。異常系・順序逆転・データ改ざんテストに活用します。  
* `tests/test_doubles/rrc/rrc_test_messages.h` / `rrc_packed_test_messages.h` / `rrc_test_message_validators.h`: `rrc_nr_asn1` 準拠の標準 RRC メッセージ構造体およびエンコード済みバイナリ。  
* `tests/test_doubles/utils/test_rng.h` / `task_executor_test_doubles.h` / `compare_sequences.h`: 再現可能な乱数シード管理（失敗時のシード再構成用）および Executor 用ダブル。  
* `tests/test_doubles/mac/dummy_mac_result_notifier.h` / `dummy_phy_cell_operation_controller.h`: Phase 1 において OCUDU gNB DU-high をインプロセスで起動する際の配線用インターフェース。

## **2.2 UE 向けに新規作成するテストダブル**

* `fake_ue_l1`（`ue_l1_gateway` 実装）  
  仮想スロット駆動を行う核となるモジュール。MIB/SIB1/PDSCH/UL Grant の注入、PRACH/PUSCH/PUCCH キャプチャ機能、および擬似的な BLER 障害注入機能を備えます。  
* `virtual_l1_fapi_adaptor`（`phy_fapi_adaptor` 実装）  
  `lib/fapi_adaptor/phy_dummy/` の構造を応用し、gNB DU-high の FAPI P5/P7 インターフェースと UE MAC を同一プロセス内で相互に接続する軽量ブリッジとして機能させます。  
* `fake_usim` / `fake_nas_rrc_bridge`  
  5G-AKA（Milenage アルゴリズム）における K / OPc / RAND / AUTN からの Res\* 導出、および 5GMM / 5GSM モジュールの単体駆動を実現するテストインターフェース。

## **2.3 CTest ラベル体系と差分高速リトライ手順**

OCUDU リポジトリでは、ディレクトリ単位の `set_directory_properties(PROPERTIES LABELS "phy")` や `tsan` / `pdcp` / `fapi` / `asn1` といったプロパティ付与、ならびに `.gitlab/ci/builders/changed_tests.py` によるスマートな差分テスト抽出メカニズムが運用されています。

UE 開発領域においても以下の通り専用 CTest ラベル体系を整備します。

* `ue_pdcp`  
* `ue_rlc`  
* `ue_mac`  
* `ue_rrc`  
* `ue_nas`  
* `ue_phy_split72`  
* `ue_phy_split8`  
* `ue_e2e_vl1`  
* `ue_rtsan`

開発現場では `ctest -L ue_mac --output-on-failure -j$(nproc)` を実行することにより、変更を加えたモジュールに対応するテストのみを数秒で再実行できるワークフローを標準化します。

# **3\. レイヤ別テストハーネス設計**

## **3.1 Phase 0（PDCP / RLC / Security 反転ループバック）**

### **設計概要**

`tests/unittests/pdcp/pdcp_rx_test_helpers.h` および `tests/unittests/rlc/rlc_rx_am_test.cpp` の実装流儀を踏襲します。gNB 側設定（TX=`downlink`, RX=`uplink`）と UE 側設定（TX=`uplink`, RX=`downlink`）を持つ2組の `ocudu_pdcp` および `ocudu_rlc` インスタンスを構成し、インメモリで相互接続します。

### **決定論的駆動**

`manual_task_worker`（`ue_worker`, `gnb_worker`）および共有 `timer_manager` を使用し、`advance_ms()` ループ内で `timers.tick()` と `run_pending_tasks()` を順次呼び出します。

### **検証項目**

NEA0/NEA2 および NIA2 による双方向暗号化・復号処理、`discard_timer` のタイマー満了動作、`t-Reordering` の並び替え処理、意図的な PDU パケットドロップに起因する RLC AM `t-PollRetransmit` 再送制御およびステータスレポート応答の正常動作を確認します。

## **3.2 Phase 1（UE MAC / RRC / 5G NAS / 仮想L1）**

### **インプロセス結合の雛形**

OCUDU 既存の `tests/integrationtests/du_high_cu/du_high_cu_test_simulator.h`（`du_high_cu_cp_worker_manager` が `manual_task_worker` と `phy_test_dummy` を用いて DU-high と CU-CP をインプロセス結合する構造）および `tests/integrationtests/du_high/du_high_connectivity_test.cpp` の構成を応用します。

OCUDU gNB DU-high ⇄ `virtual_l1_fapi_adaptor` ⇄ UE MAC/RLC/PDCP/RRC/NAS の全スタックを単一プロセス内に構築し、決定論的に駆動します。

```
[ gNB Stack (DU-High / CU-CP) ]
               │ (FAPI P5/P7)
    [ virtual_l1_fapi_adaptor ]
               │ (Direct Interface)
  [ UE MAC / RLC / PDCP / RRC / NAS ]
```

### **障害注入テスト**

`fake_ue_l1` および `virtual_l1_fapi_adaptor` の制御層において、以下のシナリオを擬似的に注入・検証します。

1. **DL/UL 確率的 BLER**  
   意図的なフレーム破棄により HARQ 再送処理および RLC AM 再送処理を誘発。  
2. **ランダムアクセス障害**  
   Msg2 RAR の応答欠落、および Msg4 衝突パケットの注入による RACH 再試行シーケンスの検証。  
3. **プロトコルタイマー満了（RLF と復旧）**  
   T300, T310, T311 タイマー満了に伴う Radio Link Failure (RLF) 検知および再接続動作の検証（[TS 38.523-1](https://drive.google.com/file/d/1hmWpxlfVX_z6Uo4zHkjVeMqeD-4yLoVc/view?usp=drivesdk) Section 8.1 準拠）。  
4. **NAS バックオフ動作**  
   5GMM Cause \#7 ("GPRS services not allowed") や Cause \#27 ("N1 Mode not allowed") 受信時におけるバックオフタイマーおよび再試行禁止状態の制御検証（[GSMA TS.34](https://drive.google.com/file/d/162nRffgz9E9FxSSSYRg_Y1_XagDufW-t/view?usp=drivesdk) Section 5/9 準拠）。

### **UERANSIM `UeNasHarness` パターンのクリーンルーム応用**

[UERANSIM](https://github.com/aligungr/UERANSIM) の `test/support/ue_nas_harness.hpp` は、`FakeClock` を用いて仮想時刻を `advance(ms)` で進めつつ、`selectCell()` / `connectionSetup()` / `receive(NasMessage)` によって RRC・ネットワーク側をテストスレッドから同期駆動し、`takeUplinkNas()` で送信 NAS メッセージの正当性を検証する、優れた単体テスト設計を備えています。

ただし、UERANSIM のライセンスは **AGPL-3.0** であるため、ソースコードの直接的な複写は厳格に禁止されます。本設計書では、「単一テストスレッドによる駆動制御」「仮想クロック」「RRC 境界におけるキャプチャ」という概念パターンのみを抽出し、BSD-3-Clause-Open-MPI ライセンス下で完全クリーンルーム再実装を行います。

## **3.3 Phase 2a / 2b（UE PHY ゴールデンテストベクタ戦略：非MATLAB構成）**

### **OCUDU 実コードのベクタ読み込み実態**

OCUDU の `include/ocudu/support/file_vector.h` は、`template <typename T> class file_vector` によるシンプルな型付きフラットバイナリ I/O 構造を採用しています。主に `cf_t`（`std::complex<float>`）、`log_likelihood_ratio`（`int8_t`）、`uint8_t` 等の型が使われており、商用ツールの特殊フォーマットに依存しません。また、`tests/integrationtests/phy/pxsch_bler_test.cpp` および `pxsch_bler_test_channel_emulator.h` には、インプロセスで伝送チャネルを模倣して BLER を計測する既存実装が存在します。

### **有償 MATLAB に依存しない2系統のゴールデンベクタ生成パイプライン**

```
[ 系統①: gNB PHY ダンプ ]
  gNB Grid/IQ  ──>  file_vector<cf_t>  ──> [ UE PHY 復調 ] ──> 判定
                                                     ▲
[ 系統②: Sionna / Python ]                           │
  3GPP AWGN/TDL ──> np.complex64.tofile() ───────────┘
```

1. **系統①（OCUDU gNB PHY ループバック生成 — 主軸）**  
   OCUDU gNB Upper/Lower PHY の実送信出力（SSB / PDCCH / PDSCH の `shared_resource_grid` または時間領域 `cf_t` IQ 波形データ）を `file_vector<cf_t>(..., openmode::write_only)` を使ってダンプし、Phase 2a（Split 7.2x RE グリッド）および Phase 2b（Split 8 IQ 波形）の入力ベクタとして自動生成します。gNB 側の実コードと完全に整合するため、実装変更に伴う回帰テストとして高い検出能力を発揮します。  
2. **系統②（Python / NumPy / NVIDIA Sionna クロスチェック — 独立検証）**  
   OCUDU 自体の潜在的実装バグによる共倒れを防ぐため、Python 環境（NumPy / NVIDIA Sionna）を用いて 3GPP [TS 38.521-4](https://drive.google.com/file/d/1aFin1qh1cY6tl8z2D90dJJd1BgvssOtS/view?usp=drivesdk) Clause 5 準拠の AWGN / TDL チャネルモデル波形を生成します。これを `arr.astype(np.complex64).tofile()` でバイナリ出力し、`file_vector<cf_t>` 経由で読み込んで復調 BLER 特性および LLR 計算精度を独立検証します。

# **4\. 品質ガードレール（Sanitizer・RT安全性・Fuzzing）**

## **4.1 Sanitizer 常時有効化（OCUDU `CMakeLists.txt` 準拠）**

ローカル開発環境および CI / PR パイプラインにおける必須条件として、以下のフラグを常時有効化します。

* **AddressSanitizer / UndefinedBehaviorSanitizer**  
  `-DENABLE_ASAN=ON -DENABLE_UBSAN=ON`（`CMakeLists.txt:58–59, 231–259`、Clang 使用時は `cmake/ubsan_ignorelist.txt` を適用）を設定し、メモリ不正参照・未定義動作の発生を即座に検出・即死（Fail-Fast）させます。  
* **ThreadSanitizer**  
  TSan は ASan と同一ビルド内で併用できない（`CMakeLists.txt:146`）ため、独立した CI ビルドターゲットとして `-DENABLE_TSAN=ON` を構成し、CTest ラベル `tsan` の付いたテストセットをナイトリー実行します。  
* **Ubuntu 24.04 環境における実行留意事項**  
  Ubuntu 24.04 上で GCC/Clang の ASan を有効化して実行する場合、UERANSIM の CI 設定（`.github/workflows/test.yml`）でも対策されているように、 Linux カーネルの ASLR セキュリティ制約との競合を回避するため、あらかじめ `sysctl -w vm.mmap_rnd_bits=28` の設定を適用する必要があります。

## **4.2 リアルタイム安全性（動的確保・ロック禁止）の自動検知 — `ENABLE_RTSAN`**

OCUDU リポジトリのビルドシステムは、`CMakeLists.txt:61, 272–282` において **Clang Real-Time Sanitizer（`-DENABLE_RTSAN=ON` → `-fsanitize=realtime`）** をネイティブサポートしています。

UE 開発においても、スロット同期等のリアルタイム Executor 上で動作するホットパス関数に対し、積極的に `[[clang::nonblocking]]` 属性を付与します。

* 対象関数: `ue_l1_notifier::on_slot_indication`  
* 対象関数: `ue_split72_gateway::send_ul_resource_grid`  
* 対象領域: MAC レイヤのスロット処理関数  
* 対象領域: PHY 変復調処理パイプライン

これらを指定したうえで RTSan 有効化テストを実行することで、`malloc` / `new` による動的メモリ確保や `std::mutex::lock` などの非リアルタイム操作の混入を CI 上で 100% 自動検知・遮断します。

## **4.3 5G NAS / RRC / MAC パーサ向け libFuzzer の初日導入**

OCUDU 既存のファジング基盤（CMakeLists.txt:84, 243–246 に定義された ENABLE\_FUZZTESTS=ON / \-fsanitize=fuzzer-no-link、および `tests/fuzz/rrc/rrc_ue_fuzzer.cpp`・`tests/fuzz/mac/mac_ul_processor_fuzzer.cpp`・`tests/fuzz/run_fuzzers.sh`）のアーキテクチャを踏襲します。

UE プロジェクトの着手初日から以下の3つのファジングターゲットを構築します。

1. `ue_nas_5g_decoder_fuzzer`: 外部から受信した 5GMM / 5GSM メッセージ解釈の堅牢性検証  
2. `ue_rrc_dl_decoder_fuzzer`: `rrc_nr_asn1` による DL-DCCH / DL-CCCH / SIB1 パケットデコードの安全性検証  
3. `ue_mac_dl_demux_fuzzer`: ネットワークから到達する MAC サブヘッダおよび RAR パケット分解処理の境界チェック検証

これらを CI に組み込み、PR 提出時に各 30 秒間の短時間ファジング、夜間定期実行時に連続長時間ファジングを自動回帰させます。

# **5\. Phase 0〜1着手に向けたテスト基盤立ち上げ手順（最初のチェックリスト）**

開発着手時に順次実施すべきタスクのチェックリストを以下に示します。

- [ ] **1\. CMake テスト基盤の初期構築**  
  - [ ] `GTest::gtest` および `GTest::gtest_main` の依存関係を構成する。  
  - [ ] OCUDU ルート `CMakeLists.txt` と同一のフラグ名（`ENABLE_ASAN`, `ENABLE_UBSAN`, `ENABLE_RTSAN`, `ENABLE_FUZZTESTS`, `ENABLE_GCOV`）を定義する。  
  - [ ] 各テストに CTest ラベル（`ue_pdcp`, `ue_rlc`, `ue_mac`, `ue_rrc`, `ue_nas`, `ue_e2e_vl1`）を付与する。  
- [ ] **2\. Phase 0 反転ループバック試験の緑化**  
  - [ ] インプロセスループバックテスト `UeGnbPdcpRlcLoopbackTest` を実装する。  
  - [ ] ASan ＋ UBSan 有効化環境において、NEA2 / NIA2 暗号化復号および RLC AM 再送制御のテストが 1 秒以内に成功することを確認する。  
- [ ] **3\. Phase 1 仮想スロットハーネスと `fake_ue_l1` の導入**  
  - [ ] 仮想スロット駆動環境 `UeMacRrcVirtualSlotTest` を構築する。  
  - [ ] 実時間のウェイト（スリープ）を排除した状態で、4-step RACH 正常系シーケンスおよび T300 タイムアウトの異常系シーケンスが再現・検証できることを確認する。  
- [ ] **4\. クリーンルーム `UeNasTestHarness` の構築**  
  - [ ] `manual_task_worker` と `timer_manager` の組み合わせにより、5GMM / 5GSM 状態遷移と 5G-AKA 認証手順を決定論的に単体駆動するハーネスを作成する。  
  - [ ] 同時に `ue_nas_5g_decoder_fuzzer` をビルドラインに追加・有効化する。  
- [ ] **5\. RTSan ガードレールの CI 組み込み**  
  - [ ] UE MAC / PHY レイヤの主要なスロット処理関数群に対し `[[clang::nonblocking]]` 属性を付与する。  
  - [ ] Clang の `-DENABLE_RTSAN=ON` ビルドオプションを用いた自動検査パイプラインを起動し、リアルタイムコンテキスト内での動的メモリ確保およびロック取得動作を自動検知・ブロックする体制を完了させる。
