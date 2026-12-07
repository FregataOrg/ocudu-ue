# Project story

Why the OCUDU UE exists, which problems it has to solve, how the project answers them, and how the milestones build on
each other. The lead session reads this page first, to work from the same reasoning as the maintainer.

The state of the work is not kept here. Read it from GitHub: milestones, issues, pull requests and commits.

## Motivation

There is no open-source 5G NR standalone UE that is both sound enough to build on and free to combine with other
software:

- OpenAirInterface has a 5G UE, but in the maintainer's experience its quality does not make it a base to build on.
- srsRAN 4G (srsUE) and UERANSIM are copyleft (AGPL/GPL), so their code cannot go into a permissively licensed product.
  UERANSIM also has no real physical layer; its radio link is simulated.

OCUDU is the opposite starting point: a gNB code base under BSD-3-Clause-Open-MPI, modular enough that a UE can share
its libraries. The code audit found that the ten core libraries a UE needs (support, PCAP, radio, ASN.1, security, PDCP,
RLC, SDAP, PHY primitives, FAPI) have no dependency on the gNB upper layers, and estimated that 70 to 80 % of the common
base can be reused unchanged or behind thin wrappers.

The goal follows from that: a 5G NR SA UE in the OCUDU tree and under OCUDU's license, which reuses what OCUDU already
does well, adds only what is specific to a UE (MAC, RRC, NAS, USIM, gateway, UE receiver), and is taken step by step
from an in-process simulation to real radio and conformance testing.

## Problems and answers

Each problem below shaped the plan. When a situation is not covered by an issue or an ADR, decide in the direction these
answers point.

### 1. The only complete references are copyleft

The projects that show how a UE works are the ones whose code must not be copied. One copied function would put the
license of the whole UE in doubt.

Answer: the specifications are the source, not other implementations. Copyleft projects are read only to settle how a
clause is interpreted, never copied or translated, and every pull request lists what was read. The specifications are
kept in a private repository with a searchable text extraction, so that reading the clause is easier than reading
someone else's code. Records: `AGENTS.md`, #2, [clean-room.md](clean-room.md), [specs.md](specs.md).

### 2. Reuse is the whole case for the project, and it is unproven in the UE direction

OCUDU's PDCP, RLC and security were written and tested for the gNB side. If they do not work with the directions
swapped, the estimate of the effort is wrong, and it is better to learn that in days than inside the MAC and RRC work.

Answer: prove the reuse first, in isolation (Phase 0), with UE-side and gNB-side entities facing each other in one
process. Keep UE code in its own paths and leave OCUDU code unchanged, so that upstream can be merged for as long as the
project runs. Records: [ADR 0001](adr/0001-ocudu-baseline.md), [ADR 0002](adr/0002-repo-layout.md).

### 3. The physical layer is the largest unknown, and nothing above it can wait for it

A UE receiver (synchronisation, blind decoding, channel estimation) is the hardest new part. If the protocol stack could
only be tested through it, there would be no end-to-end result for months, and every failure would have the whole radio
as a suspect.

Answer: take the radio away, then add it back one layer at a time. The stack first runs over a virtual L1 at the FAPI
boundary (Split 6), then over a UE upper PHY joined to the gNB in the frequency domain (Split 7.2x), then over a lower
PHY exchanging time-domain samples (Split 8, ZeroMQ), then over real RF. Each step adds one class of impairment, so a
new failure can only come from what was added last. One L1/L2 interface is the seam that makes these layers exchangeable
under an unchanged L2/L3 (#36).

### 4. The peer is also the yardstick

The in-tree gNB is the UE's counterpart in almost every test. A UE that only ever talks to it inherits its deviations
and shares its bugs: the gNB configures the default DRB without the uplink SDAP header that the specification requires
(#61), and a UE receiver built from the same PHY primitives as the gNB transmitter can be wrong in the same way on both
sides.

Answer: the specification decides, not the gNB. Clause references in issues are checked against the text. Where the gNB
deviates, the UE supports both behaviours and the issue says so. Checks that do not share code with the peer are added
on purpose: independently generated PHY vectors (#106), an independent core network (Open5GS, nightly), and conformance
test cases in Phase 3.

### 5. The implementers are agents, several at once, often small models

An agent works from what is written down. It does not know the history, cannot ask a colleague, and will follow a wrong
path name or clause number faithfully.

Answer: the issue is the unit of work and carries everything: plan with real paths, verified clauses, acceptance
criteria that are commands. One issue, one pull request, reviewed by the lead and by people, merged by the maintainer.
Tests are deterministic (no sleeps, manual clocks), labelled and tagged with the issue they verify, so that a result
means the same on every machine. Where an issue and the tree disagree, the tree wins and the pull request says so.
Everything an agent needs is in git: rules, guides, planning inputs, this page. Records: `AGENTS.md`,
[testing.md](testing.md), the `ue-issue` skill.

### 6. Upstream moves fast

The baseline was already 939 commits past the latest OCUDU release when the project started, and the virtual L1 rests on
code that upstream added weeks earlier.

Answer: pin the baseline, merge upstream deliberately through pull requests, and keep the fork's footprint in shared
files small and labelled. Watching upstream and judging its impact is done by automation outside the repository, so that
the repository does not depend on it. Record: [ADR 0001](adr/0001-ocudu-baseline.md).

### 7. Feedback has to be fast and mean something

With many small pull requests, a slow or unreliable check is skipped or distrusted.

Answer: every push builds the whole tree and runs every test in minutes; sanitizers run on the reused libraries and the
UE code; pull-request tests use an in-process fake AMF so that they are deterministic, and the real core network runs
nightly. Record: [ci.md](ci.md).

## Milestones and how they relate

Each milestone answers one question and leaves behind tests that keep running. The order is the order in which the
unknowns are removed.

| Milestone   | Question it answers                                                       | What it hands on                                                         |
| ----------- | ------------------------------------------------------------------------- | ------------------------------------------------------------------------ |
| Preparation | Can several agents work in this repository safely and in parallel?        | Rules, build skeleton, CI, baseline, specification versions              |
| Phase 0     | Do OCUDU's PDCP, RLC, security and RRC ASN.1 work in the UE direction?    | Confidence in the reuse, wrappers, the pairwise test pattern             |
| Phase 1a    | Can a UE MAC and RRC attach to the gNB when the radio is perfect?         | The L1/L2 interface, the virtual L1, a connected UE with SRB2 and a DRB  |
| Phase 1b    | Does the whole stack reach a core network and carry IP? (MVP: ping)       | A complete L2/L3 UE, and the end-to-end tests that guard it from then on |
| Phase 1c    | Does L2/L3 survive a change of cell?                                      | Handover (F1, then N2, then Xn) and re-establishment                     |
| Phase 2a    | Can a UE upper PHY decode and encode the channels when timing is perfect? | A verified upper PHY under the same L1/L2 interface                      |
| Phase 2b    | Can the UE find, synchronise to and keep up with a time-domain signal?    | A complete software UE over ZeroMQ within real-time deadlines            |
| Phase 3     | Does it work over real RF and against conformance tests?                  | A UE usable in the lab, with host interfaces and robustness              |

```mermaid
flowchart LR
  PREP[Preparation] --> P0[Phase 0]
  PREP --> P1A[Phase 1a]
  P0 -.-> P1A
  P1A --> P1B[Phase 1b: MVP]
  P1B --> P1C[Phase 1c]
  P1B --> P2A[Phase 2a]
  P2A --> P2B[Phase 2b]
  P1C --> P3[Phase 3]
  P2B --> P3
```

Solid arrows are dependencies between issues; the dashed arrow is a finding that must be carried over.

- **Preparation to everything.** It exists so that later work can run in parallel without colliding. A phase starts from
  the few Preparation issues it needs, not from all of them, so Phase 0 and Phase 1a can begin while the rest of
  Preparation is still open.
- **Phase 0 informs Phase 1a.** No Phase 1a issue is blocked by a Phase 0 issue, and the two can overlap. Phase 0 is the
  early warning for problem 2: a finding that changes how a library is wrapped or configured must be written into the
  Phase 1a issues that use that library.
- **Phase 1a to Phase 1b.** Phase 1a ends with a connected UE and a data bearer; Phase 1b puts NAS, authentication and
  the IP interface on top. Both use the virtual L1 only. The MVP at the end of Phase 1b is the first point where the
  whole stack has run against a real core network.
- **The L1/L2 interface is the seam.** It is decided at the start of Phase 1a (#36) and then holds the virtual L1 (Phase
  1), the upper PHY (Phase 2a) and the lower PHY (Phase 2b) under the same L2/L3. Changing it later touches every
  milestone, which is why it is a design decision of the maintainer and not an implementation detail.
- **After the MVP the work splits into two lines.** Phase 1c changes L2/L3 only and stays on the virtual L1. Phase 2a
  builds the PHY and does not change L2/L3. They share almost no code and can run at the same time. The end-to-end tests
  of Phase 1b guard L2/L3 while the PHY arrives underneath.
- **Phase 2a before Phase 2b.** Phase 2a verifies the channels in the frequency domain, without synchronisation or
  timing. Phase 2b adds synchronisation, OFDM and real-time deadlines below a PHY that is already known to work, so that
  a failure in Phase 2b is a time-domain problem.
- **Phase 3 joins the lines.** It needs the complete software UE (Phase 2b) and mobility (Phase 1c), and adds what only
  hardware shows: timing advance, power control, measurements, test loops, host interfaces, conformance.
- **Outside the milestones.** GPU/FPGA offload, 2-step random access, BWP switching, carrier aggregation, NTN, SDAP with
  several QoS flows and OFH/eCPRI interoperability are deferred until the maintainer opens issues for them. The symmetry
  between gNB and UE splits is a design topic of Phase 2 (#103).

Issue ranges, entry dependencies, design gates and the longest dependency chain of each milestone are in
`.claude/skills/ue-lead/references/milestones.md`.

## Keeping this page

Update this page, by pull request, when the reasoning changes:

- a problem turns out to be different from what is written here, or a new one of the same weight appears;
- an answer is replaced (a new ADR or a decision of the maintainer);
- a milestone's question or its relation to another milestone changes;
- a milestone closes and what it found changes the reasoning for a later one.

Do not record progress, pull requests or incidents here. They belong in the issues, and lessons belong in the guide
where people will look for them ([testing.md](testing.md), [ci.md](ci.md), an ADR).
