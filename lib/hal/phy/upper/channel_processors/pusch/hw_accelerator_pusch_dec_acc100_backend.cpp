// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI
// Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.

#include "hw_accelerator_pusch_dec_acc100_backend.h"
#include "ocudu/hal/dpdk/bbdev/bbdev_op_pool_factory.h"
#include "ocudu/hal/dpdk/mbuf_pool_factory.h"
#include "ocudu/support/error_handling.h"
#include "ocudu/support/executors/task_executor.h"
#include "fmt/format.h"
#include <array>
#include <rte_bbdev.h>
#include <rte_malloc.h>
#include <rte_mbuf.h>
#include <rte_memory.h>
#include <thread>
#include <vector>

using namespace ocudu;
using namespace hal;

// Maximum per-core cache size of the operation pool. DPDK limits it to the smaller of RTE_MEMPOOL_CACHE_MAX_SIZE and
// the number of elements divided by 1.5.
static constexpr unsigned max_op_pool_cache_size = 256;

// Releases nothing, since the decoder owns the external buffers attached to the input mbufs.
static void external_buffer_free_cb(void* /**/, void* /**/) {}

namespace {

/// Soft bit buffer in DPDK memory, which the accelerator reads without copying.
class dpdk_softbits_buffer : public hw_pusch_decoder_softbits_buffer
{
public:
  explicit dpdk_softbits_buffer(span<int8_t> buffer_) : buffer(buffer_) {}

  ~dpdk_softbits_buffer() override { ::rte_free(buffer.data()); }

  span<int8_t> get() override { return buffer; }

private:
  span<int8_t> buffer;
};

/// Soft bit buffer in host memory, which the accelerator reads through a copy.
class host_softbits_buffer : public hw_pusch_decoder_softbits_buffer
{
public:
  explicit host_softbits_buffer(unsigned nof_bytes) : buffer(nof_bytes) {}

  span<int8_t> get() override { return buffer; }

private:
  std::vector<int8_t> buffer;
};

} // namespace

// Gives each backend unique DPDK pool names.
static std::atomic<unsigned> backend_instance_count = {0};

hw_accelerator_pusch_dec_acc100_backend::hw_accelerator_pusch_dec_acc100_backend(
    std::shared_ptr<dpdk::bbdev_acc>                    bbdev_accelerator_,
    std::shared_ptr<ext_harq_buffer_context_repository> harq_buffer_context_,
    bool                                                force_local_harq_,
    unsigned                                            max_nof_pending_cbs,
    bool                                                zero_copy_input_,
    task_executor&                                      executor_) :
  logger(bbdev_accelerator_->get_logger()),
  bbdev_accelerator(std::move(bbdev_accelerator_)),
  harq_buffer_context(std::move(harq_buffer_context_)),
  has_harq_memory(bbdev_accelerator->get_harq_buff_size_bytes() != 0),
  force_local_harq(force_local_harq_),
  zero_copy_input(zero_copy_input_),
  device_id(static_cast<uint16_t>(bbdev_accelerator->get_device_id())),
  executor(executor_),
  pending(max_nof_pending_cbs)
{
  // The HARQ memory loopback operations of the forced host soft-buffer dequeue the next operation of the queue. A
  // single in-flight operation per queue keeps them from dequeuing another code block.
  max_ops_per_queue = (has_harq_memory && force_local_harq) ? 1 : dpdk::MAX_NOF_OP_IN_QUEUE;

  // Reserve all the free LDPC decoder queues.
  for (int queue_id = bbdev_accelerator->reserve_queue(RTE_BBDEV_OP_LDPC_DEC); queue_id >= 0;
       queue_id     = bbdev_accelerator->reserve_queue(RTE_BBDEV_OP_LDPC_DEC)) {
    queues.push_back({static_cast<uint16_t>(queue_id), 0});
  }
  report_fatal_error_if_not(!queues.empty(), "[acc100] No LDPC decoder queue available for the shared backend.");

  unsigned nof_slots = queues.size() * max_ops_per_queue;
  int      socket_id = bbdev_accelerator->get_socket_id();
  unsigned instance  = backend_instance_count.fetch_add(1);

  // Operation pool.
  std::string pool_name = fmt::format("dec_be_op_pool_{}_{}", device_id, instance);
  op_pool               = dpdk::create_bbdev_op_pool(
      pool_name.c_str(), RTE_BBDEV_OP_LDPC_DEC, std::min(nof_slots, max_op_pool_cache_size), socket_id, logger);
  report_fatal_error_if_not(op_pool, "[acc100] Failed to create the decoder operation pool.");

  // mbuf pools. Code blocks only use CB mode, so each mbuf holds one code block. The pools are bulk-allocated once,
  // so they need no per-core cache.
  dpdk::mempool_config rm_mpool_cfg;
  rm_mpool_cfg.n_mbuf                = nof_slots;
  rm_mpool_cfg.mempool_cache_size    = 0;
  rm_mpool_cfg.mbuf_data_size        = bbdev_accelerator->get_rm_mbuf_size().value();
  dpdk::mempool_config msg_mpool_cfg = rm_mpool_cfg;
  msg_mpool_cfg.mbuf_data_size       = bbdev_accelerator->get_msg_mbuf_size().value();

  auto create_pool = [&](const char* prefix, const dpdk::mempool_config& cfg) {
    std::string name = fmt::format("{}_{}_{}", prefix, device_id, instance);
    auto        pool = dpdk::create_mbuf_pool(name.c_str(), socket_id, cfg, logger);
    report_fatal_error_if_not(pool, "[acc100] Failed to create mbuf pool {}.", name);
    return pool;
  };
  in_mbuf_pool       = create_pool("dec_be_in", rm_mpool_cfg);
  harq_in_mbuf_pool  = create_pool("dec_be_harq_in", rm_mpool_cfg);
  out_mbuf_pool      = create_pool("dec_be_out", msg_mpool_cfg);
  harq_out_mbuf_pool = create_pool("dec_be_harq_out", rm_mpool_cfg);

  // Allocate the slot resources.
  std::vector<::rte_bbdev_dec_op*> ops(nof_slots);
  std::vector<::rte_mbuf*>         in_mbufs(nof_slots);
  std::vector<::rte_mbuf*>         harq_in_mbufs(nof_slots);
  std::vector<::rte_mbuf*>         out_mbufs(nof_slots);
  std::vector<::rte_mbuf*>         harq_out_mbufs(nof_slots);
  report_fatal_error_if_not(::rte_bbdev_dec_op_alloc_bulk(op_pool->get_pool(), ops.data(), nof_slots) == 0,
                            "[acc100] Failed to allocate {} decoder operations.",
                            nof_slots);
  report_fatal_error_if_not(
      ::rte_pktmbuf_alloc_bulk(in_mbuf_pool->get_pool(), in_mbufs.data(), nof_slots) == 0 &&
          ::rte_pktmbuf_alloc_bulk(harq_in_mbuf_pool->get_pool(), harq_in_mbufs.data(), nof_slots) == 0 &&
          ::rte_pktmbuf_alloc_bulk(out_mbuf_pool->get_pool(), out_mbufs.data(), nof_slots) == 0 &&
          ::rte_pktmbuf_alloc_bulk(harq_out_mbuf_pool->get_pool(), harq_out_mbufs.data(), nof_slots) == 0,
      "[acc100] Failed to allocate {} decoder mbufs.",
      nof_slots);

  slots.resize(nof_slots);
  free_slots.reserve(nof_slots);
  for (unsigned i_slot = 0; i_slot != nof_slots; ++i_slot) {
    op_slot& slot                = slots[i_slot];
    slot.op_cfg.op               = ops[i_slot];
    slot.op_cfg.has_harq_memory  = has_harq_memory;
    slot.op_cfg.force_local_harq = force_local_harq;
    slot.op_cfg.bbdev_id         = device_id;
    slot.in_mbuf                 = in_mbufs[i_slot];
    slot.harq_in_mbuf            = harq_in_mbufs[i_slot];
    slot.out_mbuf                = out_mbufs[i_slot];
    slot.harq_out_mbuf           = harq_out_mbufs[i_slot];
    slot.harq_entry              = nullptr;
    slot.input_attached          = false;
    slot.input_shinfo.free_cb    = external_buffer_free_cb;
    slot.input_shinfo.fcb_opaque = nullptr;
    free_slots.push_back(nof_slots - 1 - i_slot);
  }

  logger.info("[acc100] shared decoder backend: {} queues, {} operation slots, {} pending code blocks.",
              queues.size(),
              nof_slots,
              max_nof_pending_cbs);
}

hw_accelerator_pusch_dec_acc100_backend::~hw_accelerator_pusch_dec_acc100_backend()
{
  // The polling task accesses this object until it goes idle.
  while (polling.load(std::memory_order_acquire)) {
    std::this_thread::yield();
  }

  for (const queue_state& queue : queues) {
    bbdev_accelerator->free_queue(RTE_BBDEV_OP_LDPC_DEC, queue.id);
  }

  logger.info("[acc100] shared decoder backend: {} code blocks read without copy, {} copied.",
              nof_zero_copy_cbs,
              nof_copied_cbs);
}

std::unique_ptr<hw_pusch_decoder_softbits_buffer>
hw_accelerator_pusch_dec_acc100_backend::create_softbits_buffer(unsigned nof_bytes)
{
  if (zero_copy_input) {
    // DPDK heap memory is mapped for the device DMA.
    void* buffer =
        ::rte_malloc_socket("pusch_softbits", nof_bytes, RTE_CACHE_LINE_SIZE, bbdev_accelerator->get_socket_id());
    if (buffer != nullptr) {
      return std::make_unique<dpdk_softbits_buffer>(span<int8_t>(static_cast<int8_t*>(buffer), nof_bytes));
    }
    logger.warning("[acc100] shared decoder backend: failed to allocate {} bytes of DPDK memory, the soft bits are "
                   "copied instead.",
                   nof_bytes);
  }
  return std::make_unique<host_softbits_buffer>(nof_bytes);
}

bool hw_accelerator_pusch_dec_acc100_backend::submit(hw_pusch_decoder_cb_request&& request)
{
  if (!pending.try_push(std::move(request))) {
    logger.warning("[acc100] shared decoder backend: pending code block list is full.");
    return false;
  }

  // Start a polling task unless one is already scheduled or running.
  if (!polling.exchange(true, std::memory_order_acq_rel)) {
    if (!executor.defer([this]() { poll(); })) {
      poll();
    }
  }
  return true;
}

void hw_accelerator_pusch_dec_acc100_backend::poll()
{
  // Without room in the executor, the polling continues in the current thread.
  do {
    if (!poll_once()) {
      polling.store(false, std::memory_order_release);

      // A submission that found the polling flag set before it was cleared did not start a polling task.
      if (pending.empty() || polling.exchange(true, std::memory_order_acq_rel)) {
        return;
      }
    }
  } while (!executor.defer([this]() { poll(); }));
}

bool hw_accelerator_pusch_dec_acc100_backend::poll_once()
{
  dequeue_completions();
  enqueue_pending();
  return (nof_in_flight > 0) || !pending.empty();
}

void hw_accelerator_pusch_dec_acc100_backend::dequeue_completions()
{
  std::array<::rte_bbdev_dec_op*, dpdk::MAX_NOF_OP_IN_QUEUE> ops;

  for (queue_state& queue : queues) {
    if (queue.nof_in_flight == 0) {
      continue;
    }

    // The queue returns the completed operations in enqueue order.
    uint16_t nof_dequeued =
        ::rte_bbdev_dequeue_ldpc_dec_ops(device_id, queue.id, ops.data(), static_cast<uint16_t>(queue.nof_in_flight));
    queue.nof_in_flight -= nof_dequeued;
    nof_in_flight -= nof_dequeued;

    for (unsigned i_op = 0; i_op != nof_dequeued; ++i_op) {
      op_slot& slot = *static_cast<op_slot*>(ops[i_op]->opaque_data);

      // Read the decoded message and the soft bits, and update the HARQ context.
      slot.harq_entry->soft_data_len =
          dpdk::read_ldpc_dec_bbdev_data(slot.request.message, slot.request.soft_bits, slot.op_cfg);

      hw_pusch_decoder_outputs outputs;
      outputs.CRC_pass            = !(slot.op_cfg.op->status & (1 << RTE_BBDEV_CRC_ERROR));
      outputs.nof_ldpc_iterations = slot.op_cfg.op->ldpc_dec.iter_count;

      logger.info("[acc100] shared decoder dequeued: harq [new_data={}, soft_len={}, id={}], LDPC [crc_pass={}, "
                  "ldpc_iter={}], acc [queue={}]",
                  slot.request.config.new_data,
                  slot.harq_entry->soft_data_len,
                  slot.request.config.absolute_cb_id,
                  outputs.CRC_pass,
                  outputs.nof_ldpc_iterations,
                  queue.id);

      complete(slot, outputs);
    }
  }
}

void hw_accelerator_pusch_dec_acc100_backend::enqueue_pending()
{
  while (!free_slots.empty()) {
    // Select the queue with the fewest in-flight operations.
    queue_state* queue = &queues.front();
    for (queue_state& candidate : queues) {
      if (candidate.nof_in_flight < queue->nof_in_flight) {
        queue = &candidate;
      }
    }
    if (queue->nof_in_flight >= max_ops_per_queue) {
      return;
    }

    op_slot& slot = slots[free_slots.back()];
    if (!pending.try_pop(slot.request)) {
      return;
    }
    free_slots.pop_back();

    enqueue(slot, *queue);
  }
}

void hw_accelerator_pusch_dec_acc100_backend::enqueue(op_slot& slot, queue_state& queue)
{
  const hw_pusch_decoder_configuration& config = slot.request.config;

  // Get the HARQ buffer context entry of the code block or create a new one.
  slot.harq_entry = harq_buffer_context->get(config.absolute_cb_id, config.new_data);

  slot.op_cfg.queue_id = queue.id;
  dpdk::set_ldpc_dec_bbdev_config(slot.op_cfg, config);

  // A retransmission needs the soft bits of the previous transmissions.
  unsigned soft_data_len = slot.harq_entry->soft_data_len;
  if (!config.new_data && (soft_data_len == 0)) {
    logger.info("[acc100] shared decoder skipped: harq [new_data={}, soft_len={}, id={}]",
                config.new_data,
                soft_data_len,
                config.absolute_cb_id);
    complete(slot, {.CRC_pass = false, .nof_ldpc_iterations = config.max_nof_ldpc_iterations});
    return;
  }

  // For rv > 0, the ACC100 expects a non-zero input HARQ length.
  if (config.new_data && (config.rv > 0) && (soft_data_len == 0)) {
    soft_data_len = dpdk::compute_softdata_len(slot.op_cfg.op->ldpc_dec);
  }

  // The host soft-buffer input length is the HARQ output length of the previous decoding of the code block, which this
  // slot did not necessarily run.
  slot.op_cfg.op->ldpc_dec.harq_combined_output.length = soft_data_len;

  // Soft bits in DPDK memory go to the accelerator through an external buffer, without a copy.
  void* llrs_addr = const_cast<int8_t*>(slot.request.llrs.data());
  if (zero_copy_input && (::rte_mem_virt2memseg(llrs_addr, nullptr) != nullptr)) {
    uint16_t llrs_len = static_cast<uint16_t>(slot.request.llrs.size());
    ::rte_mbuf_ext_refcnt_set(&slot.input_shinfo, 1);
    ::rte_pktmbuf_attach_extbuf(slot.in_mbuf, llrs_addr, ::rte_mem_virt2iova(llrs_addr), llrs_len, &slot.input_shinfo);
    slot.in_mbuf->data_len = llrs_len;
    slot.in_mbuf->pkt_len  = llrs_len;
    slot.input_attached    = true;
    ++nof_zero_copy_cbs;
  } else {
    ++nof_copied_cbs;
  }

  bool data_ok = dpdk::set_ldpc_dec_bbdev_data(slot.op_cfg,
                                               *slot.in_mbuf,
                                               *slot.harq_in_mbuf,
                                               *slot.out_mbuf,
                                               *slot.harq_out_mbuf,
                                               slot.request.llrs,
                                               slot.request.soft_bits,
                                               config.new_data,
                                               soft_data_len,
                                               0,
                                               config.absolute_cb_id,
                                               logger,
                                               slot.input_attached);

  slot.op_cfg.op->opaque_data = &slot;
  if (!data_ok || (::rte_bbdev_enqueue_ldpc_dec_ops(device_id, queue.id, &slot.op_cfg.op, 1) != 1)) {
    logger.error(
        "[acc100] shared decoder: couldn't enqueue the code block, it is dropped: harq [id={}], acc [queue={}]",
        config.absolute_cb_id,
        queue.id);
    complete(slot, {.CRC_pass = false, .nof_ldpc_iterations = config.max_nof_ldpc_iterations});
    return;
  }

  ++queue.nof_in_flight;
  ++nof_in_flight;

  logger.info("[acc100] shared decoder enqueued: harq [new_data={}, soft_len={}, id={}], LDPC [bg={}, mod={}, rv={}, "
              "cw={}, lifting={}, filler={}, crc_len={}], acc [queue={}]",
              config.new_data,
              soft_data_len,
              config.absolute_cb_id,
              fmt::underlying(config.base_graph_index),
              fmt::underlying(config.modulation),
              config.rv,
              config.cw_length,
              config.lifting_size,
              config.nof_filler_bits,
              config.cb_crc_len,
              queue.id);
}

void hw_accelerator_pusch_dec_acc100_backend::complete(op_slot& slot, const hw_pusch_decoder_outputs& outputs)
{
  // Return the slot before notifying, so the callback can release the request resources.
  hw_pusch_decoder_cb_callback callback = std::move(slot.request.on_complete);
  slot.request                          = {};
  slot.harq_entry                       = nullptr;

  // Restore the input mbuf buffer.
  if (slot.input_attached) {
    ::rte_pktmbuf_detach_extbuf(slot.in_mbuf);
    slot.input_attached = false;
  }
  free_slots.push_back(&slot - slots.data());

  callback(outputs);
}
