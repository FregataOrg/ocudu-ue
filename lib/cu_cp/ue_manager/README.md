# UE Manager

The UE Manager owns every `cu_cp_ue` of the CU-CP. It is the only place that creates and removes them. Each UE has a
unique `cu_cp_ue_index_t`. The UE Manager also owns the per-UE task schedulers, which run the procedures of one UE one
after the other. Each `cu_cp_ue` holds the per-UE parts of the CU-CP components: the UP resource manager, the security
manager, the location manager, the measurement context and the adapters that connect RRC, NGAP and the CU-CP to the UE.

- `add_ue()` allocates the next free UE index in round-robin order and creates the task scheduler and the `cu_cp_ue`. It
  does no admission check. The DU Processor checks `ue_admission_limit_reached()` against `max_nof_ues` after it.
- `update_ue_context()` stores the gNB-DU ID, PCI, C-RNTI and PCell of the UE. The UE Manager then finds the UE by PCI
  and C-RNTI, for example for RRC Reestablishment.
- `set_inactive()` allocates a Full-I-RNTI and a Short-I-RNTI for an RRC_INACTIVE UE. The UE Manager then finds the UE
  by I-RNTI for RRC Resume. `set_active()` and `remove_ue()` free the I-RNTIs.
- `set_plmn()` refuses a PLMN that is blocked. The CU-CP blocks the PLMNs that no connected AMF serves after an AMF
  connection loss, and unblocks them after the reconnection.
- `find_ues()` returns the UEs of an AMF or the UEs of a cell. The CU-CP uses it to release UEs after an AMF loss or a
  cell removal.

The public contract is expressed through `ue_manager_impl.h` and the `ue_manager` class. It has no separate public
header under `include/ocudu/cu_cp/`.

The UE Manager has no procedures of its own. The [DU Processor](../du_processor/README.md) README shows how a UE is
created. The [CU-CP](../README.md) main README shows the UE removal and RRC_INACTIVE flows.
