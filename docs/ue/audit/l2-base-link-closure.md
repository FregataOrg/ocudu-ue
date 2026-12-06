# UE L2 base link closure

`ocudu_ue_l2_base` exposes the OCUDU libraries reused by the UE stack. CMake checks the closure at configure time and
fails when a reachable target name starts with `ocudu_du`, `ocudu_cu`, `ocudu_sched`, `ocudu_mac`, `ocudu_f1ap`,
`ocudu_e1ap`, or `ocudu_ngap`. The check follows direct, private, and interface link dependencies and inspects
explicitly named targets in all branches of link generator expressions.

Run `cmake --preset ue-asan` and read `build-ue-asan/ue-l2-base-link-closure.txt` to reproduce the target list. These
are the targets reported with the default options in `ocudu-ue-dev:local`. System libraries passed as linker flags or
paths are outside the CMake target list.

| Direct targets   | Transitive targets from those libraries |
| ---------------- | --------------------------------------- |
| `asn1_utils`     | `fmt`                                   |
| `ocudu_pcap`     | `ocudu_instrumentation`                 |
| `ocudu_pdcp`     | `ocudu_rohc`                            |
| `ocudu_rlc`      | `ocudu_support_math`                    |
| `ocudu_security` | `ocuduvec`                              |
| `ocudu_support`  |                                         |
| `ocudulog`       |                                         |
| `rrc_nr_asn1`    |                                         |
