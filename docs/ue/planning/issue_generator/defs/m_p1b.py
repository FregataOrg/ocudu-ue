from .common import I

NAS_REF = ["UERANSIM `src/lib/nas/` (message and IE coding), `src/ue/nas/mm/`, `src/ue/nas/sm/` - AGPL",
           "srsRAN 4G `lib/src/asn1/nas_5g_msg.cc`, `nas_5g_ies.cc`, `srsue/src/stack/upper/nas_5g.cc`, `nas_5g_procedures.cc` - AGPL",
           "Open5GS `lib/nas/5gs/`, `src/amf/` (network side of the same procedures) - AGPL",
           "free5GC `nas`, `amf` repositories - Apache-2.0 (may be consulted; copying still needs maintainer approval and attribution)"]
AKA_REF = ["UERANSIM `src/ue/nas/mm/auth.cpp`, `src/ue/nas/keys.cpp`, `src/ue/nas/usim/`, `src/lib/crypt/` - AGPL",
           "srsRAN 4G `srsue/src/stack/upper/usim.cc`, `lib/src/common/security.cc` - AGPL",
           "Open5GS `lib/crypt/` (milenage, KDF) - AGPL"]

I("P1B-01", "NAS 5GS codec framework", "feature nas new M 24.501", "PREP-05",
  s="""Create the encoding/decoding foundation for 5GS NAS messages (not ASN.1; OCUDU has no NAS codec).""",
  plan=[
      "Library `ocudu_nas` (`lib/nas/`, headers `include/ocudu/nas/`, namespace `ocudu::nas`). It is a protocol area shared by the UE, the fake AMF (@P1B-17) and the fuzzers, so it must not depend on any UE library.",
      "Primitives: bounds-checked reader/writer over `span<const uint8_t>` / `byte_buffer`; IE formats V, LV, TV, TLV, LV-E, TLV-E and half-octet (type 1) IEs per TS 24.007 §11.2.1.1; BCD helpers for PLMN and digits (reuse `include/ocudu/ran/bcd_helper.h`, `plmn_identity.h`).",
      "Headers: extended protocol discriminator, security header type, message type; plain 5GMM header, 5GSM header (PDU session ID, PTI), security-protected NAS header (MAC 4 bytes + sequence number).",
      "API style: one struct per message with `optional` members for optional IEs, `expected<T, nas_decode_error> decode_<msg>(...)` and `bool encode(const T&, byte_buffer&)`; unknown optional IEs are skipped using their format rules (TS 24.501 §7.6, §7.7), comprehension-required unknown IEs are an error.",
      "Top-level `decode_nas_header` and a `nas_message` variant to be extended by @P1B-02 and @P1B-03.",
      "Tests: each primitive with boundary lengths; truncated input never reads out of bounds (ASan).",
  ],
  reuse=["`include/ocudu/adt/byte_buffer.h`, `expected.h`", "`include/ocudu/ran/plmn_identity.h`, `bcd_helper.h`, `s_nssai.h`"],
  spec=["TS 24.501 §9.1 to §9.7 (general message format)", "TS 24.007 §11.2.1.1 (format of standard information elements)", "TS 24.501 §7 (handling of unknown/erroneous data)"],
  ref=NAS_REF + ["Wireshark `epan/dissectors/packet-nas_5gs.c` - GPL (read-only, useful to confirm field layouts)"],
  acc=["`ctest -L ue_nas` passes under `ue-asan`."])

I("P1B-02", "NAS codec: 5GMM messages for the MVP", "feature nas new L 24.501", "P1B-01",
  s="""Encode and decode the 5GMM messages needed for registration, authentication, security mode, transport and deregistration, in both directions.""",
  plan=[
      "Messages: Registration Request / Accept / Complete / Reject; Authentication Request / Response / Result / Failure / Reject; Identity Request / Response; Security Mode Command / Complete / Reject; UL NAS Transport; DL NAS Transport; Deregistration Request (UE originating) / Accept; Configuration Update Command / Complete; 5GMM Status; Service Request / Accept / Reject (codec only).",
      "IEs (TS 24.501 §9.11.3): 5GS registration type, ngKSI, 5GS mobile identity (SUCI, 5G-GUTI, IMEI, IMEISV, 5G-S-TMSI), 5GMM capability, UE security capability, NSSAI and S-NSSAI, 5GS TAI list, 5GS registration result, 5GMM cause, ABBA, authentication parameter RAND / AUTN / response (RES*) / failure parameter (AUTS), NAS security algorithms, IMEISV request, additional 5G security information, payload container and type, PDU session ID, request type, DNN, GPRS timer 2/3, 5GS network feature support, NAS message container, PDU session status, UE status, 5GS update type.",
      "Both directions are implemented (the fake AMF encodes network messages and decodes UE messages with the same library).",
      "One source file per message group; table-driven optional IE parsing by IEI.",
      "Tests: round-trip for every message; known-answer vectors taken from the specification examples where they exist (TS 33.501 Annex C.4 for SUCI) and from captures produced by Open5GS in @PREP-19 (store only hex of individual messages you generated yourself, with a note on how they were obtained).",
  ],
  spec=["TS 24.501 §8.2 (5GMM message contents), §9.11.3 (5GMM IEs)", "TS 23.003 §2.2B (SUCI), §2.10 (5G-GUTI)"],
  ref=NAS_REF,
  out="Messages for features outside the MVP (NSSAA, eDRX, SOR, UE policy).",
  acc=["`ctest -L ue_nas` passes under `ue-asan`; every listed message has a round-trip test."])

I("P1B-03", "NAS codec: 5GSM messages", "feature nas new M 24.501", "P1B-01",
  s="""Encode and decode the 5GSM messages for PDU session establishment and release.""",
  plan=[
      "Messages: PDU Session Establishment Request / Accept / Reject; PDU Session Release Request / Command / Complete / Reject; 5GSM Status.",
      "IEs (TS 24.501 §9.11.4): integrity protection maximum data rate, PDU session type, SSC mode, 5GSM capability, PDU address, QoS rules, session-AMBR, QoS flow descriptions, 5GSM cause, DNN, S-NSSAI, extended protocol configuration options (opaque bytes with a DNS-server helper), always-on indication.",
      "QoS rules and QoS flow descriptions: full structural decode (rule id, operation code, packet filters, precedence, QFI); the UE only needs the default rule in the MVP but must not fail on others.",
      "Helper to wrap a 5GSM message into UL NAS Transport (payload container type 'N1 SM information') and to extract it from DL NAS Transport (uses @P1B-02 structures; if @P1B-02 is not merged yet, provide the helper in a follow-up commit).",
      "Tests: round-trip per message; decode of an Accept containing two QoS rules and an IPv4 PDU address.",
  ],
  spec=["TS 24.501 §8.3 (5GSM message contents), §9.11.4 (5GSM IEs)"],
  ref=NAS_REF,
  acc=["`ctest -L ue_nas` passes under `ue-asan`."])

I("P1B-04", "Milenage authentication functions", "feature security usim new S 35.206", "PREP-05",
  s="""Implement the Milenage f1, f1*, f2, f3, f4, f5, f5* functions and OPc derivation.""",
  plan=[
      "Library `ocudu_ue_usim` (`lib/ue/usim/`, headers `include/ocudu/ue/usim/`): `milenage.h` with `compute_opc(k, op)`, `f1`, `f1_star`, `f2345`, `f5_star` on fixed-size arrays.",
      "Use the AES-128 block primitive already wrapped in `include/ocudu/security/ssl.h` (mbedTLS backend); do not add a new crypto dependency. Default constants c1..c5, r1..r5 from TS 35.206 §4.1; allow overriding.",
      "Tests: all test sets of TS 35.207 (algorithm test data) and TS 35.208 (conformance test data) for OPc, f1, f1*, f2, f3, f4, f5, f5*. Encode the vectors in a header `milenage_test_sets.h` typed in from the specification.",
      "Keys are held in a type that zeroises on destruction.",
  ],
  reuse=["`include/ocudu/security/ssl.h` (`aes_context`, `aes_setkey_enc`, block encrypt)"],
  spec=["TS 35.206 §3, §4 (algorithm definition)", "TS 35.207, TS 35.208 (test data)"],
  ref=AKA_REF,
  acc=["`ctest -L ue_sec` passes under `ue-asan`; all specification test sets are covered."])

I("P1B-05", "Soft USIM: subscriber data and SQN handling", "feature usim new M 33.501 31.102", "P1B-04",
  s="""Provide the USIM abstraction and a software implementation that verifies network authentication and produces RES, CK, IK or AUTS.""",
  plan=[
      "Interface `ue_usim` (`include/ocudu/ue/usim/ue_usim.h`): `get_supi()`, `get_home_plmn()`, routing indicator, protection scheme and home network public key info (for SUCI), `authenticate(rand, autn) -> expected<{res, ck, ik, ak}, {mac_failure | sync_failure(auts)}>`.",
      "`soft_usim` implementation: configuration {IMSI, K, OP or OPc, AMF field, SQN initial value, IND bit length}; AUTN parsing (SQN xor AK, AMF, MAC); XMAC check with f1; SQN freshness check and update per TS 33.102 Annex C.2 (array scheme with index bits) with a simple documented default; AUTS generation with f1* and f5* on sync failure.",
      "Reject AUTN whose AMF separation bit is 0 (TS 33.501 §6.1.3.2).",
      "SQN persistence: in memory plus optional file path; never log K, OPc, CK, IK.",
      "Keep the interface suitable for a later PC/SC backend (not implemented here).",
      "Tests: success; MAC failure; replayed AUTN -> sync failure with AUTS that a network-side Milenage check accepts; AMF separation bit check.",
  ],
  spec=["TS 33.102 §6.3 (authentication and key agreement), Annex C (SQN management)", "TS 33.501 §6.1.3.2 (5G AKA, UE side)", "TS 31.102 §5.2 (USIM security related procedures), §7.1.1.1 (AUTHENTICATE: 3G/EPS/5G security context), for terminology"],
  ref=AKA_REF,
  acc=["`ctest -L ue_sec` passes under `ue-asan`."])

I("P1B-06", "5G key hierarchy: RES*, K_AUSF, K_SEAF, K_AMF, NAS keys, K_gNB, NH", "feature security new M 33.501", "P1B-04",
  s="""Implement the UE-side key derivation functions of TS 33.501 Annex A that OCUDU does not provide.""",
  ctx="""`include/ocudu/security/security.h` provides `generic_kdf` (TS 33.220 B.2, HMAC-SHA-256) but its `fc_value` enum only
contains 0x69 (algorithm keys) and 0x70 (K_NG-RAN*), and the algorithm distinguishers only cover RRC/UP keys.""",
  plan=[
      "Library `ocudu_ue_kdf` (`lib/ue/security/`, header `include/ocudu/ue/security/ue_key_derivation.h`; target not named `ocudu_ue_security` to avoid confusion with the CU-CP target `ocudu_ue_security_manager`).",
      "Functions: `derive_k_ausf(ck, ik, sn_name, sqn_xor_ak)` (A.2), `derive_res_star(ck, ik, sn_name, rand, res)` (A.4), `derive_k_seaf(k_ausf, sn_name)` (A.6), `derive_k_amf(k_seaf, supi, abba)` (A.7), `derive_k_nas_int/enc(k_amf, algo)` (A.8 with distinguishers N-NAS-enc-alg 0x01 and N-NAS-int-alg 0x02), `derive_k_gnb(k_amf, ul_nas_count, access_type)` (A.9), `derive_nh(k_amf, sync_input)` (A.10).",
      "Serving network name builder `5G:mnc<MNC>.mcc<MCC>.3gppnetwork.org` (TS 33.501 §6.1.1.4.1 defines it as the SNN-network-identifier of TS 24.501 §9.12.1 (serving network name); read the 3-digit MNC padding rule there; TS 23.003 §19.2 has the analogous padding for home network domains).",
      "Implement on top of the in-tree HMAC-SHA-256 used by `generic_kdf`. If `generic_kdf` cannot be called with other FC values because of the enum, add a UE-local KDF helper taking a raw FC byte; do not modify `lib/security` in this issue (open a `type:upstream` follow-up to extend the enum).",
      "Tests: TS 33.501 has no test vectors for these key derivations (its test data cover only SUCI in Annex C.4 and the NEA/NIA algorithms in Annex D.4), so cross-check end-to-end against the network side in @P1B-17 and against Open5GS in @P1B-23. Include at least one fixed vector computed independently (document how, e.g. with a short Python HMAC script committed under `tests/unittests/ue/security/tools/`).",
  ],
  reuse=["`include/ocudu/security/security.h` (`generic_kdf`, `sec_key` types, `generate_k_rrc`, `generate_k_up`)"],
  spec=["TS 33.501 Annex A.1 to A.10", "TS 33.220 Annex B.2", "TS 33.501 §6.1.1.4 (serving network name), §6.2 (key hierarchy)"],
  ref=AKA_REF,
  acc=["`ctest -L ue_sec` passes under `ue-asan`."])

I("P1B-07", "SUCI generation with the null scheme", "feature nas usim new S 33.501 23.003", "P1B-02",
  s="""Build the SUCI mobile identity for registration using protection scheme 0 (null scheme).""",
  plan=[
      "`make_suci(supi, routing_indicator, scheme, hn_public_key_id)` in `lib/ue/usim/` producing the structure encoded by the 5GS mobile identity IE: SUPI format IMSI, MCC/MNC, routing indicator (BCD, padded with 0xF), protection scheme id 0, home network public key id 0, scheme output = MSIN in BCD.",
      "Reject other schemes with a clear 'not implemented' error (Profile A/B are @P3-15).",
      "Tests: encode the SUCI for a known IMSI and compare with the expected bytes derived from TS 24.501 §9.11.3.4 figures; 2- and 3-digit MNC cases; odd/even MSIN lengths.",
  ],
  spec=["TS 33.501 §6.12.2, Annex C.2 (null scheme)", "TS 23.003 §2.2B", "TS 24.501 §9.11.3.4"],
  ref=AKA_REF,
  acc=["`ctest -L ue_nas` passes under `ue-asan`."])

I("P1B-08", "NAS security context", "feature nas security new M 24.501 33.501", "P1B-06 P1B-02",
  s="""Protect and verify NAS messages: integrity, ciphering, NAS COUNT handling.""",
  plan=[
      "`ue_nas_security_context` (`lib/ue/nas/`): holds ngKSI, K_AMF, K_NASint, K_NASenc, selected algorithms, UL and DL NAS COUNT (24-bit: overflow counter + 8-bit SQN), ABBA.",
      "`protect(plain, security_header_type) -> secured` and `unprotect(secured) -> expected<plain, error>`: MAC computed over sequence number plus NAS message with BEARER = access type identifier (0x01 for 3GPP access), DIRECTION, COUNT; ciphering of the plain NAS message. Use `ocudu_security` engines for NIA1/2/3 and NEA0/1/2/3 (check the engine API accepts arbitrary bearer/count/direction; it is used for PDCP today).",
      "DL COUNT estimation from the received 8-bit sequence number (TS 24.501 §4.4.3.1) and replay rejection (TS 24.501 §4.4.3.2).",
      "Rules for which messages are accepted without protection before the context exists (TS 24.501 §4.4.4.2) as a predicate used by the 5GMM layer.",
      "Security Mode Command special case: integrity verified with the new context before it is taken into use; Security Mode Complete is sent with 'integrity protected and ciphered with new 5G NAS security context'.",
      "Tests: protect on a network-side instance / unprotect on the UE instance for each algorithm pair; replayed message rejected; wrong MAC rejected; sequence number wrap increments the overflow counter.",
  ],
  reuse=["`include/ocudu/security/security_engine_factory.h`, `integrity.h`, `ciphering.h`"],
  spec=["TS 24.501 §4.4 (NAS security), §9.1.1 (NAS message format), §8.2.28 (security protected 5GS NAS message), §9.3 (security header type), §9.8 (message authentication code), §9.10 (sequence number)", "TS 33.501 §6.4 (NAS security mechanisms), Annex D"],
  ref=NAS_REF,
  acc=["`ctest -L ue_nas` passes under `ue-asan`."])

I("P1B-09", "5GMM: initial registration, authentication and security mode control", "feature nas new L 24.501 33.501", "P1B-02 P1B-05 P1B-08 P1B-13",
  s="""Implement the 5GMM state machine for initial registration including primary authentication (5G AKA), identification and NAS security mode control.""",
  plan=[
      "Library `ocudu_ue_nas` (`lib/ue/nas/`): `ue_nas_5gmm` with main states 5GMM-DEREGISTERED, 5GMM-REGISTERED-INITIATED, 5GMM-REGISTERED, 5GMM-DEREGISTERED-INITIATED and the substates needed for the MVP (NORMAL-SERVICE, ATTEMPTING-REGISTRATION, PLMN-SEARCH).",
      "Initial registration: build Registration Request (registration type initial, ngKSI 'no key', SUCI from @P1B-07 or 5G-GUTI if stored, UE security capability, 5GMM capability, requested NSSAI from configuration); request the RRC connection with establishment cause mo-Signalling; start T3510.",
      "Identity Request -> Identity Response (SUCI allowed before security; IMEISV only after).",
      "Authentication Request: check ngKSI and ABBA, call the USIM (@P1B-05); on success derive RES* and K_AUSF/K_SEAF/K_AMF (@P1B-06), send Authentication Response, start T3516; on MAC failure send Authentication Failure cause #20, on sync failure cause #21 with AUTS, start T3520; Authentication Reject -> invalidate USIM for this session and stop.",
      "Security Mode Command: verify replayed UE security capabilities, derive NAS keys, verify integrity with the new context (@P1B-08), send Security Mode Complete including IMEISV if requested and the full Registration Request in the NAS message container when requested; otherwise Security Mode Reject.",
      "Registration Accept: store 5G-GUTI, TAI list, allowed NSSAI, T3512; send Registration Complete when a 5G-GUTI was assigned; enter 5GMM-REGISTERED. Configuration Update Command: store parameters and answer Complete when acknowledgement is requested.",
      "Provide K_gNB (derived with the UL NAS COUNT of the message that triggered AS security, TS 33.501 §6.2.3.2, §6.8.1.2.2 / A.9) to RRC through the interface from @P1A-19.",
      "Tests with the NAS harness (@P1B-13): full success flow; sync-failure resynchronisation; MAC failure; SMC with capability mismatch -> reject; unexpected plain message after security is discarded.",
  ],
  spec=["TS 24.501 §5.1.3 (5GMM states), §5.4.1.3 (5G AKA), §5.4.2 (security mode control), §5.4.3 (identification), §5.4.4 (generic UE configuration update), §5.5.1.2 (initial registration)", "TS 33.501 §6.1.3.2, §6.7.2", "TS 38.508-1 §4.5.2.2 (generic procedures from RRC_IDLE: reference registration sequence, as a cross-check)"],
  ref=NAS_REF + AKA_REF[:1],
  out="Periodic and mobility registration (@P1C-10), service request procedure, non-3GPP access, emergency services.",
  acc=["`ctest -L ue_nas` passes under `ue-asan`; each scenario is a separate test."])

I("P1B-10", "5GMM: deregistration, timers and reject handling", "feature nas new M 24.501", "P1B-09",
  s="""Complete the MVP 5GMM behaviour for leaving the network and for abnormal cases.""",
  plan=[
      "UE-initiated deregistration (normal and switch-off): Deregistration Request, T3521, Deregistration Accept, local release.",
      "Network-initiated deregistration: accept and act on re-registration required.",
      "Registration attempt counter with T3510 expiry, T3511 (retry) and T3502 (after 5 attempts) per TS 24.501 §5.5.1.2.7.",
      "Registration Reject causes: #3, #6, #7 (5GS services not allowed), #11, #12, #13, #15, #22 (congestion with T3346), #27 (N1 mode not allowed), #73; implement the state/USIM-validity/backoff effect of each; unknown causes follow the 'other values' rule.",
      "Lower layer failure and RRC connection release during a procedure (abnormal cases list of the relevant subclauses).",
      "Tests with virtual time: T3510 expiry -> retry after T3511; fifth failure -> T3502; each listed reject cause leads to the specified state and no immediate retry where forbidden; switch-off deregistration sends the request and does not wait.",
  ],
  spec=["TS 24.501 §5.5.1.2.5 (registration not accepted), §5.5.1.2.7 (abnormal cases), §5.5.2 (deregistration), §10.2 (timers)"],
  ref=NAS_REF,
  out="GSMA TS.34 specific backoff policies (@P3-13).",
  acc=["`ctest -L ue_nas` passes under `ue-asan`."])

I("P1B-11", "5GSM: PDU session establishment (IPv4)", "feature nas new M 24.501", "P1B-03 P1B-09",
  s="""Implement UE-requested PDU session establishment for one IPv4 session.""",
  plan=[
      "`ue_nas_5gsm` with per-session state (INACTIVE, ACTIVE-PENDING, ACTIVE, INACTIVE-PENDING) and PTI allocation.",
      "Send PDU Session Establishment Request (PDU session type IPv4, SSC mode 1, integrity protection maximum data rate full) inside UL NAS Transport with request type 'initial request', PDU session ID, DNN and S-NSSAI from configuration; start T3580 with retransmission up to four times.",
      "On Accept: store PDU address, session-AMBR, QoS rules (identify the default rule and its QFI), notify the session manager which will bind TUN (@P1B-15) and SDAP (@P1A-26). On Reject: report cause; implement back-off for cause #26 with the provided timer.",
      "PDU Session Release (UE-requested and network-requested Release Command -> Release Complete).",
      "5GMM returns 'not forwarded' (DL NAS Transport with 5GMM cause): handle as establishment failure.",
      "Tests with the NAS harness: success; reject; T3580 retransmissions then abort; network-initiated release.",
  ],
  spec=["TS 24.501 §6.1.3 (5GSM states), §6.4.1 (UE-requested PDU session establishment), §6.4.3, §6.3.3 (release), §5.4.5 (NAS transport)"],
  ref=NAS_REF,
  out="IPv6/IPv4v6, multiple sessions, QoS flow modification.",
  acc=["`ctest -L ue_nas` passes under `ue-asan`."])

I("P1B-12", "NAS-RRC integration: connection establishment and NAS transport", "feature nas rrc new M 24.501 38.331", "P1B-09 P1A-21 P1A-24",
  s="""Connect the real NAS to the real RRC: initial NAS message in RRCSetupComplete, UL/DL information transfer, key delivery and release indications.""",
  plan=[
      "Implement the adapter between `ue_nas` and `ue_rrc` interfaces from @P1A-19 (replace the stub NAS used in @P1A-30).",
      "Connection establishment: NAS requests a connection with establishment cause and the initial NAS PDU; RRC places it in `RRCSetupComplete.dedicatedNAS-Message` together with the selected PLMN and, if available, 5G-S-TMSI / registered AMF.",
      "`ULInformationTransfer` for subsequent UL NAS PDUs; `DLInformationTransfer` and `dedicatedNAS-MessageList` in RRCReconfiguration deliver DL NAS PDUs in order.",
      "K_gNB delivery to RRC before SecurityModeCommand is processed; RRC connection release, establishment failure and barring indications delivered to 5GMM.",
      "Tests (virtual-slot fixture with `fake_ue_l1` and scripted network messages): Registration Request appears in RRCSetupComplete; a DL NAS message inside DLInformationTransfer reaches 5GMM; UL response is sent in ULInformationTransfer; RRC release during registration triggers the 5GMM abnormal-case handling.",
  ],
  reuse=["`lib/rrc/ue/procedures/rrc_ue_information_procedure.*` and `rrc_ue_message_handlers.cpp` (network side of NAS transport)"],
  spec=["TS 38.331 §5.7.1 (DL information transfer), §5.7.2 (UL information transfer), §5.3.3.4", "TS 24.501 §5.3.1 (N1 NAS signalling connection)"],
  acc=["`ctest -L 'ue_nas|ue_rrc'` passes under `ue-asan`."])

I("P1B-13", "Clean-room NAS test harness, `fake_usim` and `fake_nas_rrc_bridge`", "test nas new M 24.501", "P1B-02",
  s="""Provide the deterministic harness for driving 5GMM/5GSM from a single test thread with virtual time.""",
  ctx="""The idea of a single-threaded NAS harness with a fake clock and capture at the RRC boundary is taken as a concept only.
UERANSIM's harness is AGPL: do not open its test sources while implementing this issue; design from the description
in this issue and from the interfaces of this repository.""",
  plan=[
      "`tests/test_doubles/ue/ue_nas_test_harness.h` deriving from `ue_deterministic_test` (@PREP-11): owns the NAS under test, `fake_nas_rrc_bridge` and `fake_usim`.",
      "`fake_nas_rrc_bridge`: implements the RRC-facing interface used by NAS; records connection requests and UL NAS PDUs (`take_uplink_nas()` returns the decoded message); `deliver_downlink_nas(msg)`; `simulate_connection_established()`, `simulate_release(cause)`, `simulate_establishment_failure()`.",
      "`fake_usim`: scripted results for `authenticate()` (success with fixed RES/CK/IK, MAC failure, sync failure) plus a mode that delegates to the real `soft_usim` when available.",
      "Network-side helpers: builders for Authentication Request, Security Mode Command (protected with a network-side `ue_nas_security_context` once @P1B-08 exists), Registration Accept, PDU Session Establishment Accept.",
      "Self-tests for the harness helpers (capture, delivery, timer advance).",
  ],
  spec=["TS 24.501 §5.5.1.2 (to shape the helper builders)"],
  acc=["`ctest -L ue_nas` passes under `ue-asan`; the harness contains no code or identifiers taken from UERANSIM (state this in the PR)."])

I("P1B-14", "Fuzzer: NAS 5GS decoder", "test nas new S 24.501", "P1B-02 P1B-03",
  s="""Fuzz the NAS decoder with network-originated bytes.""",
  plan=[
      "Add `tests/fuzz/ue/nas/ue_nas_5g_decoder_fuzzer.cpp`: input is a NAS PDU passed to the top-level decoder for plain messages; a second mode (first byte) wraps the input as the payload of a security-protected message with a fixed context so the inner decoder is reached.",
      "Seed corpus: every message encoded by the round-trip tests of @P1B-02 and @P1B-03 (generate with a `seeds.py`).",
      "Invariant check inside the harness: if decode succeeds, re-encode and decode again must succeed.",
      "PR CI 30 s; nightly long run.",
  ],
  reuse=["`tests/fuzz/README.md`, `tests/fuzz/gen_corpus.py` conventions"],
  acc=["30 s under `ue-fuzz` finds no crash, leak or UBSan report."])

I("P1B-15", "User plane gateway: TUN interface and in-memory variant", "feature os-if new M", "P1B-11 P1A-26",
  s="""Connect the PDU session to the host IP stack through a Linux TUN device, with an in-memory implementation for tests that need no privileges.""",
  plan=[
      "Interface `ue_gw` (`include/ocudu/ue/gw/ue_gw.h`): `open_session(pdu_session_id, ipv4_addr, mtu)`, `close_session`, DL `write_ip_packet(byte_buffer)`, UL packets delivered to a notifier connected to SDAP (@P1A-26).",
      "`tun_ue_gw` (`lib/ue/gw/`): open `/dev/net/tun` with `IFF_TUN | IFF_NO_PI`, name from configuration (default `ue0`), set address/netmask/MTU and bring the link up via ioctl or netlink, optional default route; non-blocking fd read on the `io` executor (use the in-tree `io_broker` as the gateways do); write on the DL data executor. Requires `CAP_NET_ADMIN`; fail with a clear message otherwise.",
      "`memory_ue_gw` test double: queue-based, with a helper that generates ICMP echo requests and validates echo replies (IPv4 header checksum and ICMP checksum computed).",
      "Drop non-IPv4 packets; basic sanity check of the source address on UL.",
      "Tests: `memory_ue_gw` unit tests always run; `tun_ue_gw` test creates the device, writes a packet from the stack side and reads it from a raw socket, and is skipped with an explicit message when the process lacks `CAP_NET_ADMIN`.",
  ],
  reuse=["`include/ocudu/support/io/io_broker.h` and its use in `lib/gateways/`"],
  ref=["UERANSIM `src/ue/tun/` - AGPL", "srsRAN 4G `srsue/src/stack/upper/gw.cc` - AGPL", "Linux kernel documentation `networking/tuntap` (primary source)"],
  acc=["`ctest -L ue_app` passes under `ue-asan` without privileges (TUN test skipped) and with privileges (TUN test executed; show both in the PR)."])

I("P1B-16", "UE application layer: configuration, logging, stack assembly, metrics", "feature build new M", "P1B-15 P1B-12",
  s="""Assemble all UE layers behind one `ue_stack` object configured from YAML, and expose it in the `oue` application.""",
  plan=[
      "`ocudu_ue_stack` (`lib/ue/stack/`): `ue_stack_config` and `create_ue_stack(config, dependencies)` that builds MAC, RLC/PDCP bearers manager, SDAP, RRC, NAS, USIM and GW and wires them to a given `ue_l1_gateway` using the executor mapper (@P1A-02).",
      "Configuration schema (YAML through the same CLI11/YAML mechanism as the other apps in `apps/services` and `apps/helpers`): `usim` (imsi, k, op/opc, amf, sqn), `nas` (dnn, s-nssai, plmn), `rf`/`cell` selection parameters (arfcn, band, scs), `rrc` capabilities, `gw` (tun name), `log` levels per layer, `pcap`.",
      "`apps/ue/`: `oue` parses configuration, sets up logging and worker threads, builds the stack and runs until SIGINT; periodic metrics line (RRC state, 5GMM state, IP address, DL/UL bytes, HARQ retransmissions, RLC retransmissions).",
      "Until a PHY exists (Phase 2) `oue` has no standalone radio: provide the stack as a library so that test fixtures and the combined gNB+UE process (@P1B-23) can instantiate it. `oue --check-config <file>` validates a configuration and exits.",
      "Example `configs/ue.yml` matching the test subscriber from @PREP-19.",
      "Tests: configuration parsing (valid, missing mandatory field, bad key length); stack creation with `fake_ue_l1`.",
  ],
  reuse=["`apps/services/*`, `apps/helpers/logger`, `apps/helpers/metrics` (same patterns as `apps/gnb`)"],
  acc=["`ctest -L ue_app` passes; `oue --check-config configs/ue.yml` exits 0."])

I("P1B-17", "In-process fake AMF for PR CI (NGAP + network-side NAS)", "test nas new L 24.501 33.501", "P1B-09 PREP-14",
  s="""Provide a deterministic core-network stand-in so the full registration and PDU session flow runs in one process in PR CI.""",
  ctx="""Decision: PR CI uses an in-process fake AMF; real Open5GS runs in the nightly cron job (@P1B-23).
`tests/unittests/cu_cp/test_doubles/mock_amf.*` already lets a test pop NGAP PDUs sent by the CU-CP and push PDUs to it.""",
  plan=[
      "`tests/test_doubles/ue/fake_amf.{h,cpp}` built on `mock_amf`: an event loop step `process()` that pops CU-CP PDUs and reacts.",
      "NGAP handling: NG Setup Response; Initial UE Message; UL NAS Transport; Initial Context Setup Request/Response (with K_gNB derived from K_AMF and the UL NAS COUNT, UE security capabilities, allowed NSSAI, and the Registration Accept); UE Radio Capability Info Indication; PDU Session Resource Setup Request/Response; UE Context Release. Reuse the NGAP message builders in `tests/unittests/ngap/ngap_test_messages.*` and `tests/unittests/cu_cp/cu_cp_test_messages.*`.",
      "Network-side NAS using the UE codec library (@P1B-02, @P1B-03) and security context (@P1B-08): subscriber table {SUPI, K, OPc, SQN}; generate RAND/AUTN and the expected RES*/K_AUSF/K_SEAF/K_AMF with the Milenage and KDF functions (@P1B-04, @P1B-06); Authentication Request -> check RES*; Security Mode Command; Registration Accept with a 5G-GUTI; handle Registration Complete; PDU Session Establishment Request -> Accept with a fixed IPv4 address, default QoS rule and QFI.",
      "Scriptable faults: reject with a chosen 5GMM cause, wrong AUTN MAC, stale SQN, no response.",
      "Note: the fake AMF shares codec and KDF code with the UE, so it cannot catch errors common to both; that is what @P1B-23 (Open5GS) is for. State this in the header comment.",
      "Tests: fake AMF against the NAS harness (@P1B-13) without any RAN: registration succeeds; scripted faults produce the scripted messages.",
  ],
  reuse=["`tests/unittests/cu_cp/test_doubles/mock_amf.*`", "`tests/unittests/ngap/ngap_test_messages.*`", "`tests/unittests/cu_cp/cu_cp_test_environment.*` (how tests drive the CU-CP)"],
  spec=["TS 24.501 §5.5.1.2, §5.4.1.3, §5.4.2 (network side)", "TS 33.501 §6.1.3.2 (network side of 5G AKA), Annex A", "TS 38.413 §8.7.1 (NG Setup), §8.6.1 (Initial UE Message), §8.6.2 (Downlink NAS Transport), §8.6.3 (Uplink NAS Transport: confirm number), §8.3.1 (Initial Context Setup), §8.2.1 (PDU Session Resource Setup)"],
  ref=["Open5GS `src/amf/` - AGPL", "free5GC `amf` - Apache-2.0"],
  acc=["`ctest -L ue_nas` passes under `ue-asan`."])

I("P1B-18", "In-process user-plane peer: CU-UP with fake UPF", "test os-if new L", "P1B-17",
  s="""Complete the in-process network side for user data: real CU-UP plus a stand-in UPF that answers ICMP echo.""",
  plan=[
      "Research step (write findings in the PR): how existing tests instantiate the CU-UP and its gateways (`tests/unittests/cu_up/cu_up_test_helpers.h`, `tests/unittests/cu_cp/test_doubles/mock_cu_up.*`, E1AP between CU-CP and CU-UP, F1-U between DU-high and CU-UP in `tests/integrationtests/du_high_cu/`) and which pieces are real versus mocked there.",
      "Extend the @P1A-30 fixture with a real CU-UP connected to the CU-CP over an in-memory E1AP link and to DU-high over an in-memory F1-U link, all on manual workers.",
      "`fake_upf` test double on the NG-U side: receives GTP-U G-PDUs from the CU-UP's NG-U gateway through an in-memory gateway (no sockets), strips GTP-U with the in-tree `lib/gtpu` helpers, answers ICMP echo requests addressed to its gateway address by sending the echo reply back in the DL tunnel with the right TEID and QFI extension header; counts packets.",
      "Coordinate TEIDs and addresses with the fake AMF's PDU Session Resource Setup Request.",
      "Tests: inject a GTP-U echo-request packet at the fake UPF directly and check the reply; CU-UP bearer setup driven by scripted E1AP messages forwards a DL packet to F1-U.",
  ],
  reuse=["`tests/unittests/cu_up/*`", "`include/ocudu/gtpu/*`", "`tests/integrationtests/du_high_cu/*`", "`include/ocudu/f1u/`, `include/ocudu/e1ap/`"],
  spec=["TS 29.281 §5 (GTP-U header), §5.2.2.7 (PDU Session Container)", "TS 38.415 (PDU session user plane protocol)"],
  acc=["`ctest -L ue_e2e_vl1` (new tests) passes under `ue-asan`."])

I("P1B-19", "E2E fixture: full UE stack + virtual L1 + gNB + fake core", "test virtual-l1 nas rrc mac new M", "P1A-30 P1B-12 P1B-18 P1B-16",
  s="""Combine everything into one deterministic fixture for end-to-end tests.""",
  plan=[
      "`tests/integrationtests/ue/ue_e2e_vl1_fixture.{h,cpp}`: `ue_stack` (@P1B-16) with `soft_usim` and `memory_ue_gw`; virtual L1 in manual clock mode; DU-high, CU-CP, CU-UP; fake AMF (@P1B-17) and fake UPF (@P1B-18) with a matching subscriber.",
      "Single stepping function `run_slots(n)` / `run_until(pred, max_slots)` draining all manual workers on both sides each slot and stepping the fake AMF.",
      "Helpers: `power_on()`, `wait_registered()`, `wait_pdu_session()`, `ping(count)`, accessors for UE state and counters; optional PCAP capture per test.",
      "Smoke test: fixture builds and the UE reaches RRC CONNECTED and sends Registration Request to the fake AMF.",
  ],
  acc=["`ctest -L ue_e2e_vl1` passes under `ue-asan` and `ue-tsan`."])

I("P1B-20", "E2E: registration, PDU session and 100 pings with zero loss (PR gate)", "test nas rrc mac os-if S", "P1B-19 P1B-15",
  s="""The MVP acceptance test on the deterministic in-process setup, added as a required PR check.""",
  plan=[
      "Test `ue_e2e_vl1_ping_test`: power on -> cell search -> RRC setup -> registration with 5G AKA -> NAS and AS security -> PDU session establishment -> DRB setup; assert UE states (RRC CONNECTED, 5GMM-REGISTERED, session ACTIVE with the IPv4 address assigned by the fake AMF).",
      "Send 100 ICMP echo requests from `memory_ue_gw` at 10 ms virtual spacing with varying payload sizes (0, 56, 1400 bytes); assert 100 replies with matching id/sequence/payload.",
      "Assert no HARQ or RLC retransmission happened with BLER 0 and no error-level log line was emitted.",
      "Tag with `OCUDU_TEST_REQUIREMENTS(\"UE-P1B-20\")`. Add `ctest -L ue_e2e_vl1` as a required job in `ue_pr.yml`; report wall time (target under 30 s under ASan).",
  ],
  spec=["TS 38.508-1 §4.5.2.2 (procedures from RRC_IDLE), §4.5.4.2 (procedures in RRC_CONNECTED), §4.5A.2 (UE-requested PDU session establishment), as the reference sequence"],
  acc=["The test passes under `ue-asan` in PR CI and is listed as a required check."])

I("P1B-21", "E2E: 10% BLER, recovery through HARQ and RLC AM", "test mac rlc S 38.321 38.322", "P1B-20",
  s="""Show that the stack stays connected and loses no user data when the virtual channel drops transport blocks.""",
  plan=[
      "Run the @P1B-20 scenario with DL and UL BLER 0.10 (seeded, @P1A-08) from power-on.",
      "Assert: registration and session establishment complete; 100 pings all answered (allow increased latency); HARQ retransmission counters and RLC retransmission counters are greater than zero; no RLF.",
      "Stress variant with BLER 0.30 for 2000 slots of bidirectional traffic: no crash, no stuck window, all SDUs delivered in order on the AM DRB.",
      "Scripted cases: drop Msg2 once; drop Msg4 once; drop one RLC status PDU.",
  ],
  acc=["`ctest -L ue_e2e_vl1` passes under `ue-asan`; seeds are fixed and printed."])

I("P1B-22", "PCAP validation with tshark in CI", "test ci mac nas S", "P1B-20 P1A-31",
  s="""Verify automatically that captures written by the UE decode cleanly in Wireshark.""",
  plan=[
      "During the @P1B-20 test write MAC PCAP (and NAS PCAP if implemented in @P1A-31).",
      "Script `scripts/ue/check_pcap.sh`: run `tshark` with the MAC-NR/RLC-NR/PDCP-NR/RRC/NAS-5GS dissector preferences needed for decoding (document them), fail on any `_ws.malformed` or expert error, and check expected message counts (one RRCSetupRequest, one Registration Request, one PDU Session Establishment Accept).",
      "CI: install `tshark` in the PR workflow and run the script after the E2E test; upload the capture as an artifact.",
  ],
  acc=["PR CI runs the check; a deliberately corrupted subheader makes it fail (show in the PR, then remove)."])

I("P1B-23", "Nightly: combined gNB+UE process against containerized Open5GS", "test ci nas os-if new L open5gs", "P1B-20 PREP-09 PREP-19",
  s="""Validate against an independent core network: real SCTP/NGAP/GTP-U to Open5GS and real `ping -I ue0`.""",
  ctx="""The virtual L1 is an in-process bridge, so for this test the gNB and the UE run in one executable. This is the check
that catches mistakes shared by the UE and the fake AMF (same codec and KDF code). May be delivered as two PRs
(application first, CI job second).""",
  plan=[
      "Split helper for the gNB application units: add a FAPI option next to `apps/units/flexible_o_du/split_helpers/fapi_dummy/` that creates `virtual_l1_fapi_adaptor` instead of the dummy PHY and exposes its UE endpoint.",
      "Application `apps/ue_vl1/` (`oue_vl1`): starts the gNB units (CU-CP, CU-UP, DU-high) from a gNB YAML with the virtual L1 in `realtime` clock mode and one `ue_stack` (@P1B-16) with `tun_ue_gw`, from a UE YAML.",
      "Compose setup under `docker/ue/` reusing `docker/open5gs/` (subscriber from @PREP-19 added with the provided scripts); the combined process runs in its own container/netns with `NET_ADMIN`.",
      "Data network: a separate `dn` container on its own network behind the UPF N6 side (UPF route for the UE subnet, `dn` route back to the UPF), so that the ping crosses N3, the UPF and N6 instead of ending at the UPF's own tunnel interface.",
      "Test script: wait for registration and the `ue0` address; run `ping -I ue0 -c 100 <dn address>`, require 0% loss, and check with a capture on the `dn` side that the requests arrive with the UE's source address; also ping the UPF tunnel gateway as a first diagnostic step. Repeat the DN ping with 10% BLER configured in the virtual L1. Collect gNB/UE logs, PCAP, Open5GS logs and the DN capture as artifacts.",
      "Enable the `e2e-open5gs` job in `ue_nightly.yml`.",
  ],
  reuse=["`apps/units/flexible_o_du/split_helpers/fapi_dummy/*`", "`apps/gnb/`", "`docker/open5gs/*`, `docker/docker-compose.yml`"],
  acc=["Manual dispatch of the nightly workflow passes the job; artifacts contain the DN ping summary with 0% loss and the DN-side capture showing the UE source address."])

I("P1B-24", "Phase 1 (MVP) exit review", "docs test S", "P1B-20 P1B-21 P1B-22 P1B-23",
  s="""Confirm the MVP definition: ping end-to-end over the virtual L1, and record the state of the project.""",
  plan=[
      "Checklist against the agreed MVP: registration + 5G AKA + PDU session against Open5GS; `ping -I ue0` 100 packets 0% loss to a host in the data network behind the UPF; connectivity under 10% BLER; PCAP decodes without errors; unit tests free of real-time waits; RTSan clean; fuzzers clean.",
      "Write `docs/ue/reports/phase1.md`: results with links to CI runs, test runtime per label versus targets, coverage of L2/L3/NAS code (target 80%), list of deviations from the L1/L2 interface v1 discovered during implementation (input for Phase 2), open defects.",
      "Tag the repository (`ue-mvp-0.1`) after maintainer approval.",
  ],
  acc=["Report merged; maintainer closes the Phase 1b milestone."])
