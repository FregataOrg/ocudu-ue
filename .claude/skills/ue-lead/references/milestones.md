# Milestones

Eight milestones; the order of work is Preparation → Phase 0 → Phase 1a → Phase 1b (MVP) → Phase 1c and Phase 2a in
parallel → Phase 2b → Phase 3 (continuing). Phase goals are in `docs/ue/README.md`; this page gives what the lead needs
to schedule them. Issue numbers are stable; plan IDs are in the issue titles.

| Milestone                       | Issues        | Entry: external dependencies              | Design gates (`needs-design`) | Exit issue |
| ------------------------------- | ------------- | ----------------------------------------- | ----------------------------- | ---------- |
| Preparation                     | #1–#20        | none                                      | none                          | –          |
| Phase 0 - Reverse Loopback      | #21–#35, #178 | #5, #9, #11                               | none                          | #35        |
| Phase 1a - Virtual L1 + MAC/RRC | #36–#66       | #4, #7, #11                               | #36, #37                      | –          |
| Phase 1b - NAS/AKA/TUN (MVP)    | #67–#90       | #5, #9, #14, #19, #56, #59, #61, #65, #66 | none                          | #90 (MVP)  |
| Phase 1c - Mobility             | #91–#101      | #90                                       | none                          | #101       |
| Phase 2a - Upper PHY (7.2x)     | #102–#122     | #12, #90                                  | #102, #103                    | #122       |
| Phase 2b - Lower PHY (8/ZMQ)    | #123–#137     | #5, #9, #102, #108, #122                  | none                          | #137       |
| Phase 3 - Real RF & Conformance | #138–#154     | #73, #76, #82, #101, #137                 | #146, #148                    | #154       |

## Longest dependency chains

The chain decides when a milestone can finish; keep an implementer on it at all times.

| Milestone   | Chain                                                                  |
| ----------- | ---------------------------------------------------------------------- |
| Preparation | #3 → #5 → #6 → #8 → #9                                                 |
| Phase 0     | #21 → #22 → #24 → #25 → #26 → #30 → #35                                |
| Phase 1a    | #36 → #46 → #47 → #49 → #56 → #57 → #59 → #61                          |
| Phase 1b    | #70 → #72 → #74 → #75 → #77 → #81 → #82 → #85 → #86 → #87 → #90        |
| Phase 1c    | #91 → #92 → #93 → #94 → #95 → #98 → #99 → #100                         |
| Phase 2a    | #102 → #105 → #109 → #110 → #117 → #120 → #122                         |
| Phase 2b    | #123 → #124 → #127 → #134 → #135 → #137                                |
| Phase 3     | #138 → #142 → #143 (most Phase 3 issues are independent of each other) |

## Scheduling notes

- Design issues (`needs-design`) need the maintainer's decision; prepare a proposal (options, recommendation, affected
  issues) well before the milestone starts. #36 and #37 gate the whole of Phase 1a.
- Phase 0 and Phase 1a can overlap: Phase 1a needs only #4, #7, #11 and its design gates.
- #9 gates the Phase 0 nightly stress tests (#33).
- Phase 1a has no dedicated exit review issue. #66 delivers PCAP output. Bearer setup and virtual L1 integration
  provide the maintainer's evidence for closing the milestone.
- Phase 1c and Phase 2a both start from the MVP (#90) and can run in parallel.
- An exit issue is a review: it collects results into `docs/ue/reports/<phase>.md` and the maintainer closes the
  milestone.
- New issues get the next free plan ID of their milestone (see the `ue-issue` skill) and must be added to this page if
  they change an entry dependency, a design gate or a chain.
