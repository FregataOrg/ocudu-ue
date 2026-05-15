// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI
// Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.

/// \file
/// \brief ldpc_parameters declarations.

#pragma once

namespace ldpcrt {
struct ldpc_encoding_chain_config {
  // transport block size
  uint32_t numInputDataBits;
  // number of output bits after encoding
  uint32_t numOutputBits;
  // coding rate
  double rate;
  // redundancy version (0-3 allowed)
  uint8_t rvid;
  // Limited Buffer Rate Matching selected
  bool is_lbrm;
  // Reference Transport Block Size for LBRM (if LBRM is selected), used for calc. of Ncb
  uint32_t tbs_lbrm;
  // Number of transmission layers
  uint8_t n_layer;
  // Modulation order (bits per modulation symbol)
  uint8_t q_m;
};

struct ldpc_parameters {
  static constexpr uint32_t MAX_CB_BUFFER_SIZE     = 8448 + (4 * 384); // Max K + Max L
  static constexpr uint32_t MAX_ENC_CB_BUFFER_SIZE = 25344;            // Max N
  static constexpr uint32_t MAX_CB_SIZE_AFTER_RM =
      131072; // extreme case for RM output size of one CB. in theory, lowest code rate URLLC is 30/1024 = 0.0293, so
              // for 131072 bits output, input would be ~3840 bits (CB length BG 2)
  static constexpr uint32_t CB_CRC_LENGTH          = 24;
  static constexpr uint32_t PUNCTURED_BASE_BITS    = 2;
  static constexpr uint32_t BASE_CORE_PARITY_BITS  = 4;
  static constexpr uint32_t BASE_CORE_INFO_BITS[2] = {22, 10}; // indexed by (numBaseGraph - 1)
  static constexpr uint32_t BASE_CORE_N[2]         = {66, 50}; // indexed by (numBaseGraph - 1)
  static constexpr uint32_t NOT_VALID_LIFTING_SIZE = 1000;
  static constexpr uint32_t MAX_MODULATION_ORDER   = 10; // up to 1024-QAM supported in 38212, S.5.2.2

  uint32_t m_numBaseGraph{};    // Base graph number of the LDPC
  uint32_t m_tblk_crc_length{}; // CRC length for transport block (24 or 16)
  uint32_t m_C_numCodeBlocks{}; // Total number of code blocks in 38212, S.5.2.2
  uint32_t m_Kprime{};      // B'/C, number of (info + CRC) bits in each code block in 38212, S.5.2.2. m_K = m_Kprime +
                            // #FillerBits
  uint16_t m_Zc_liftSize{}; // Minimum value of Z in all sets of lifting sizes in Table 5.3.2-1 in 38212, S.5.2.2)
  uint32_t m_iLS{};         // Index of the set in 38212, S.5.2.2
  uint32_t
      m_K_lengthUncodedBits{}; // Length of vectors c[r] = Length of a uncoded code block in 38212, S.5.2.2 & S.5.3.2
  uint32_t m_N_lengthAfterCoding{}; // Length of each encoded bit sequence (i.e. length of each code block after
                                    // enconding) in Spec 38212, S.5.3.2
  uint32_t m_Kbase{};
  uint32_t m_Ncb{};                        // Length of the circular buffer
  uint32_t m_E_rateMatchOutputLength[2]{}; // Rate matching output sequence length (both configuration sets)
  uint32_t m_num_cb_config0{1};
  uint32_t m_k0{};                   // Starting position in the circular buffer
  uint32_t m_firstCodFillerBitIdx{}; // Position of the first filler bit in a codeblock
  uint32_t m_numFillerBits{}; // Amount of filler bits in a codeblock (if it is 0, the value of m_firstCodFillerBitIdx
                              // is meaningless)
  ldpc_encoding_chain_config m_ldpcEncodingChainConfig{};
};

// Minimal parameter set for LDPC rate matchers — per single code block
struct ldpc_rate_matcher_parameters {
  uint32_t m_E_rateMatchOutputLength{}; // rate matching output length for this CB
  uint8_t  m_q_m{};                     // modulation order
  uint32_t m_k0{};                      // starting position in circular buffer
  uint32_t m_Ncb{};                     // circular buffer length
  uint32_t m_firstCodFillerBitIdx{};
  uint32_t m_numFillerBits{};

  static ldpc_rate_matcher_parameters from(const ldpc_parameters& p, uint16_t codeBlockIdx)
  {
    uint32_t cfgIdx = (codeBlockIdx < p.m_num_cb_config0) ? 0u : 1u;
    return {p.m_E_rateMatchOutputLength[cfgIdx],
            p.m_ldpcEncodingChainConfig.q_m,
            p.m_k0,
            p.m_Ncb,
            p.m_firstCodFillerBitIdx,
            p.m_numFillerBits};
  }
};

// Minimal parameter set for LDPC encoders — only the fields actually needed
struct ldpc_encoder_parameters {
  uint16_t m_Zc_liftSize{};
  uint32_t m_numBaseGraph{};
  uint32_t m_iLS{};

  uint32_t Kbase() const { return ldpc_parameters::BASE_CORE_INFO_BITS[m_numBaseGraph - 1]; }
  uint32_t K_lengthUncodedBits() const { return Kbase() * m_Zc_liftSize; }

  static ldpc_encoder_parameters from(const ldpc_parameters& p) { return {p.m_Zc_liftSize, p.m_numBaseGraph, p.m_iLS}; }
};

} // namespace ldpcrt
