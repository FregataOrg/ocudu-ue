// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI
// Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.

/// \file
/// \brief ACC100 shared PUSCH decoder backend.

#pragma once

#include "ocudu/adt/mpmc_queue.h"
#include "ocudu/hal/dpdk/bbdev/bbdev_acc.h"
#include "ocudu/hal/dpdk/bbdev/bbdev_op_pool.h"
#include "ocudu/hal/dpdk/bbdev/ldpc/bbdev_ldpc_decoder.h"
#include "ocudu/hal/dpdk/mbuf_pool.h"
#include "ocudu/hal/phy/upper/channel_processors/pusch/ext_harq_buffer_context_repository.h"
#include "ocudu/hal/phy/upper/channel_processors/pusch/hw_accelerator_pusch_dec_backend.h"
#include <atomic>
#include <memory>
#include <vector>

namespace ocudu {
namespace hal {

/// \brief ACC100 shared PUSCH decoder backend.
///
/// Owns all the LDPC decoder queues of a bbdev device. Only the polling task, which runs on a single executor task at a
/// time, accesses the hardware queues, the operation slots and the HARQ context repository.
class hw_accelerator_pusch_dec_acc100_backend : public hw_accelerator_pusch_dec_backend
{
public:
  /// \brief Creates the backend and reserves all the free LDPC decoder queues of the device.
  /// \param[in] bbdev_accelerator_   bbdev-based hardware accelerator.
  /// \param[in] harq_buffer_context_ External HARQ buffer context repository.
  /// \param[in] force_local_harq_    Forces using the host memory to implement the soft-buffer.
  /// \param[in] max_nof_pending_cbs  Maximum number of code blocks waiting for a hardware queue.
  /// \param[in] zero_copy_input_     Reads the code block soft bits from DPDK memory without copying them.
  /// \param[in] executor_            Executor of the polling task.
  hw_accelerator_pusch_dec_acc100_backend(std::shared_ptr<dpdk::bbdev_acc>                    bbdev_accelerator_,
                                          std::shared_ptr<ext_harq_buffer_context_repository> harq_buffer_context_,
                                          bool                                                force_local_harq_,
                                          unsigned                                            max_nof_pending_cbs,
                                          bool                                                zero_copy_input_,
                                          task_executor&                                      executor_);

  /// Waits for the polling task to finish and frees the hardware queues.
  ~hw_accelerator_pusch_dec_acc100_backend() override;

  // See interface for documentation.
  bool submit(hw_pusch_decoder_cb_request&& request) override;

  // See interface for documentation.
  bool is_harq_external() const override { return has_harq_memory && !force_local_harq; }

  // See interface for documentation.
  void free_harq_context_entry(unsigned absolute_cb_id) override { harq_buffer_context->free(absolute_cb_id); }

  // See interface for documentation.
  std::unique_ptr<hw_pusch_decoder_softbits_buffer> create_softbits_buffer(unsigned nof_bytes) override;

private:
  /// Hardware queue state.
  struct queue_state {
    /// Queue identifier within the device.
    uint16_t id;
    /// Number of operations enqueued and not yet dequeued.
    unsigned nof_in_flight;
  };

  /// Resources of one in-flight decoding operation.
  struct op_slot {
    /// bbdev operation and its HARQ memory settings.
    dpdk::bbdev_pusch_decoder_configuration op_cfg;
    /// Input soft bits buffer.
    ::rte_mbuf* in_mbuf;
    /// Input HARQ soft bits buffer.
    ::rte_mbuf* harq_in_mbuf;
    /// Decoded message buffer.
    ::rte_mbuf* out_mbuf;
    /// Output HARQ soft bits buffer.
    ::rte_mbuf* harq_out_mbuf;
    /// Code block request served by the slot.
    hw_pusch_decoder_cb_request request;
    /// HARQ context entry of the code block.
    ext_harq_buffer_context_entry* harq_entry;
    /// Shared information of the external buffer attached to the input mbuf.
    ::rte_mbuf_ext_shared_info input_shinfo;
    /// Indicates whether the input mbuf holds the code block soft bits in an external buffer.
    bool input_attached;
  };

  /// Runs polling passes until there is no work left, deferring each pass to the executor.
  void poll();

  /// \brief Runs one polling pass.
  /// \return \c true if there are code blocks in flight or pending.
  bool poll_once();

  /// Dequeues the completed operations of all queues and notifies them.
  void dequeue_completions();

  /// Moves pending code blocks to the hardware queues while there are free slots and queue room.
  void enqueue_pending();

  /// Enqueues the request held by \c slot on \c queue.
  void enqueue(op_slot& slot, queue_state& queue);

  /// Notifies the completion of the request held by \c slot and returns the slot to the free list.
  void complete(op_slot& slot, const hw_pusch_decoder_outputs& outputs);

  /// Logger.
  ocudulog::basic_logger& logger;
  /// bbdev-based hardware accelerator.
  std::shared_ptr<dpdk::bbdev_acc> bbdev_accelerator;
  /// External HARQ buffer context repository.
  std::shared_ptr<ext_harq_buffer_context_repository> harq_buffer_context;
  /// Indicates whether the accelerator embeds HARQ memory.
  bool has_harq_memory;
  /// Forces using the host memory to implement the soft-buffer.
  bool force_local_harq;
  /// Reads the code block soft bits from DPDK memory without copying them.
  bool zero_copy_input;
  /// Device identifier.
  uint16_t device_id;
  /// Executor of the polling task.
  task_executor& executor;
  /// Maximum number of in-flight operations per queue.
  unsigned max_ops_per_queue;
  /// Reserved hardware queues.
  std::vector<queue_state> queues;
  /// Operation pool.
  std::unique_ptr<dpdk::bbdev_op_pool> op_pool;
  /// Input soft bits mbuf pool.
  std::unique_ptr<dpdk::mbuf_pool> in_mbuf_pool;
  /// Input HARQ soft bits mbuf pool.
  std::unique_ptr<dpdk::mbuf_pool> harq_in_mbuf_pool;
  /// Decoded message mbuf pool.
  std::unique_ptr<dpdk::mbuf_pool> out_mbuf_pool;
  /// Output HARQ soft bits mbuf pool.
  std::unique_ptr<dpdk::mbuf_pool> harq_out_mbuf_pool;
  /// Operation slots.
  std::vector<op_slot> slots;
  /// Indices of the free operation slots.
  std::vector<unsigned> free_slots;
  /// Total number of in-flight operations.
  unsigned nof_in_flight = 0;
  /// Code blocks waiting for a hardware queue.
  concurrent_queue<hw_pusch_decoder_cb_request,
                   concurrent_queue_policy::lockfree_mpmc,
                   concurrent_queue_wait_policy::non_blocking>
      pending;
  /// Indicates whether a polling task is scheduled or running.
  std::atomic<bool> polling = {false};
  /// Number of code blocks read without copying their soft bits.
  uint64_t nof_zero_copy_cbs = 0;
  /// Number of code blocks whose soft bits were copied.
  uint64_t nof_copied_cbs = 0;
};

} // namespace hal
} // namespace ocudu
