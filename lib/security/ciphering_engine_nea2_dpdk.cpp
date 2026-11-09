// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI
// Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.

#include "ciphering_engine_nea2_dpdk.h"
#include <rte_crypto.h>
#include <rte_crypto_sym.h>
#include <rte_cryptodev.h>
#include <rte_mempool.h>

using namespace ocudu;
using namespace security;

// IV stored in each crypto operation's private area.
// Offset is relative to the beginning of rte_crypto_op.
constexpr uint16_t IV_OFFSET = sizeof(rte_crypto_op) + sizeof(rte_crypto_sym_op);

constexpr uint16_t IV_LENGTH = 16;

ciphering_engine_nea2_ipsec_dpdk::ciphering_engine_nea2_ipsec_dpdk(sec_128_key        k_128_enc_,
                                                                   uint8_t            bearer_id_,
                                                                   security_direction direction_) :
  bearer_id(bearer_id_), direction(direction_), k_128_enc(k_128_enc_), logger(ocudulog::fetch_basic_logger("SEC"))
{
  rte_crypto_sym_xform xform{};
  xform.type              = RTE_CRYPTO_SYM_XFORM_CIPHER;
  xform.next              = nullptr;
  xform.cipher.algo       = RTE_CRYPTO_CIPHER_AES_CTR;
  xform.cipher.op         = encrypt ? RTE_CRYPTO_CIPHER_OP_ENCRYPT : RTE_CRYPTO_CIPHER_OP_DECRYPT;
  xform.cipher.key.data   = key;
  xform.cipher.key.length = 16;
  xform.cipher.iv.offset  = IV_OFFSET;
  xform.cipher.iv.length  = IV_LENGTH;

  void* session = rte_cryptodev_sym_session_create(dev_id, &xform, session_pool);

  if (!session) {
    throw std::runtime_error("Cannot create NEA2 session");
  }

  return session;
}

ciphering_engine_nea2_ipsec_dpdk::~ciphering_engine_nea2_ipsec_dpdk() {}

security_status ciphering_engine_nea2_ipsec_dpdk::apply_ciphering(byte_buffer& buf, size_t offset, uint32_t count)
{
  byte_buffer_view msg{buf.begin() + offset, buf.end()};

  return security_status::success;
}
