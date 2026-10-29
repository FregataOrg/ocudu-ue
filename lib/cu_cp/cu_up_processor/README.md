# CU-UP Processor

The CU-UP Processor owns the E1AP entity of one connected CU-UP. The CU-CP Controller creates one `cu_up_processor_impl`
for each E1 TNL connection through `cu_up_processor_repository::add_cu_up()`. It removes the processor when the
connection closes. The processor answers the GNB-CU-UP E1 Setup Request of the CU-UP with a GNB-CU-UP E1 Setup Response
and stores the gNB-CU-UP ID and name. The CU-CP routines use the E1AP bearer context interfaces of the processor to set
up, modify and release the bearer contexts of a UE. When the CU-CP loses transaction information for UEs, it sends an E1
Reset through the processor.

When a UE needs its first bearer context, `cu_up_processor_repository::select_cu_up()` selects the CU-UP with the fewest
E1AP UEs.

The public contract is expressed through `include/ocudu/e1ap/cu_cp/e1ap_cu_cp.h` and the `cu_up_processor` interface
(`cu_up_processor.h`). For the procedure diagrams see [E1AP (CU-CP)](../../e1ap/cu_cp/README.md).
