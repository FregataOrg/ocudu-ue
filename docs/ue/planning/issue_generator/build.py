#!/usr/bin/env python3
"""Validates issue definitions and renders issues.json + ISSUES_PREVIEW.md."""
import json, os, re, sys, collections
sys.path.insert(0, os.path.dirname(__file__))
from defs.common import ISSUES, MILESTONE_OF
from defs import m_prep, m_p0, m_p1a, m_p1b, m_p1c, m_p2a, m_p2b, m_p3  # noqa

REPO = "/home/claude/ocudu-ue"
ids = [i["id"] for i in ISSUES]
pos = {x: n for n, x in enumerate(ids)}
REF_RE = re.compile(r"@((?:PREP|P0|P1A|P1B|P1C|P2A|P2B|P3)-\d\d)")
errors = []
for i in ISSUES:
    for d in i["deps"]:
        if d not in pos:
            errors.append(f"{i['id']}: unknown dep {d}")
    text = json.dumps(i)
    for r in REF_RE.findall(text):
        if r not in pos:
            errors.append(f"{i['id']}: unknown ref @{r}")

MILESTONES = [
 ("Preparation", "Repository rules, build skeleton, CI, re-audits and specification baseline. Everything needed before feature work starts."),
 ("Phase 0 - Reverse Loopback", "Prove that OCUDU PDCP, RLC, security and RRC ASN.1 work in UE direction (TX uplink / RX downlink) with a UE-vs-gNB in-process loopback."),
 ("Phase 1a - Virtual L1 + MAC/RRC", "UE L1/L2 interface, virtual L1 at the FAPI boundary (Split 6), UE MAC and UE RRC up to SRB2/DRB setup. Exit: RRC setup against OCUDU DU-high/CU-CP in one process."),
 ("Phase 1b - NAS/AKA/TUN (MVP: ping)", "5GMM/5GSM, 5G AKA, soft USIM, TUN, fake AMF for PR CI, Open5GS nightly. Exit = MVP: registration, PDU session and ping end-to-end over the virtual L1."),
 ("Phase 1c - Mobility on Virtual L1", "Handover at L2/L3 on the virtual L1 in the order F1 (inter-DU) -> N2 -> Xn. Can run in parallel with Phase 2a."),
 ("Phase 2a - Upper PHY (Split 7.2x)", "UE Upper PHY connected to the gNB Upper PHY in the frequency domain; test vectors and BLER; gNB/UE split symmetry design."),
 ("Phase 2b - Lower PHY (Split 8 / ZMQ)", "Initial synchronisation, CFO/SFO, OFDM, PRACH waveform, ZeroMQ end-to-end, real-time deadline with ThinLTO."),
 ("Phase 3 - Real RF & Conformance", "Continuing phase: USRP, timing advance, power control, RRM, TS 38.509 test loops, AT/MBIM, abnormal cases, stress."),
]

def sub_refs(text, fmt):
    return REF_RE.sub(lambda m: fmt(m.group(1)), text)

def render(i, fmt):
    L = []
    def para(t): L.append(sub_refs(t, fmt)); L.append("")
    L.append("## Summary"); para(i["summary"])
    if i["context"]:
        L.append("## Context"); para(i["context"])
    L.append("## Design questions to settle" if i["design"] else "## Implementation plan")
    for n, p in enumerate(i["plan"], 1):
        L.append(f"{n}. {sub_refs(p, fmt)}")
    L.append("")
    if i["reuse"]:
        L.append("## In-tree code to reuse or mirror (same license, free to reuse)")
        L += [f"- {sub_refs(r, fmt)}" for r in i["reuse"]]; L.append("")
    if i["spec"]:
        L.append("## Spec references")
        L += [f"- {s}" for s in i["spec"]]
        L.append(""); L.append("Versions are pinned in `docs/ue/spec-baseline.md`. If a clause number does not match the pinned version, find the clause by title and note it in the PR."); L.append("")
    if i["ref"]:
        L.append("## Reference implementations (read-only)")
        L += [f"- {r}" for r in i["ref"]]
        L.append("")
        L.append("Read these only to confirm how the specification is interpreted, after reading the spec clauses. "
                 "Do not copy or translate code, comments, identifiers, tables or file structure from AGPL/GPL projects. "
                 "Write your understanding as 'Spec interpretation notes' in the PR and list every external file you opened under 'References consulted'. "
                 "Paths are as of the audited commits (UERANSIM `4f45e18f`, srsRAN 4G `cc8f48a7`); locate the equivalent if they moved. See `docs/ue/clean-room.md`.")
        L.append("")
    if i["out"]:
        L.append("## Out of scope"); para(i["out"])
    L.append("## Acceptance criteria")
    L += [f"- [ ] {sub_refs(a, fmt)}" for a in i["acc"]]; L.append("")
    L.append("## Dependencies")
    if i["deps"]:
        L.append("Blocked by (all must be closed before starting):")
        L += [f"- {fmt(d)}" for d in i["deps"]]
    else:
        L.append("None.")
    L.append("")
    L.append("## Definition of Done")
    if i["design"]:
        L += ["- [ ] Decision recorded in the named document and approved by the maintainer",
              "- [ ] Issues affected by the decision are updated",
              "- [ ] Label `needs-design` removed from follow-up issues that become implementable"]
    else:
        L += ["- [ ] All acceptance criteria met; PR CI green",
              "- [ ] Only files in scope changed (changes outside UE paths are justified in the PR)",
              "- [ ] New files carry the SPDX header from `docs/ue/licensing.md`; `clang-format` applied",
              "- [ ] Tests are deterministic (no sleeps) and contain real assertions",
              "- [ ] PR uses the template: `Closes` this issue, spec clauses implemented, references consulted (or `none`)"]
    L.append("")
    L.append("---")
    L.append(f"Plan ID: `{i['id']}` · Paths follow the default layout of the repository-layout ADR ({fmt('PREP-04')}); "
             "if a path, class name or signature mentioned above does not match the tree, trust the tree and say so in the PR. "
             "Stop and ask in this issue when the spec is ambiguous or the acceptance criteria cannot be met.")
    return "\n".join(L)

# cycle check
deps = {i["id"]: i["deps"] for i in ISSUES}
state = {}
def visit(n, stack):
    if state.get(n) == 2: return
    if state.get(n) == 1: errors.append("cycle: " + " -> ".join(stack + [n])); return
    state[n] = 1
    for d in deps[n]: visit(d, stack + [n])
    state[n] = 2
for n in ids: visit(n, [])

# path existence check for 'reuse' entries
missing = []
for i in ISSUES:
    for r in i["reuse"]:
        for p in re.findall(r"`([^`]+)`", r):
            if not re.match(r"^(include|lib|tests|apps|cmake|configs|docker|docs|scripts)/", p):
                continue
            q = p.replace("…", "*")
            cands = [q]
            m = re.match(r"^(.*)\.\{(.+)\}$", q)
            if m: cands = [m.group(1) + "." + e for e in m.group(2).split(",")]
            for c in cands:
                c = c.rstrip("/")
                import glob
                pat = os.path.join(REPO, c)
                if c.endswith(".*") or "*" in c:
                    ok = bool(glob.glob(pat, recursive=True))
                else:
                    ok = os.path.exists(pat)
                if not ok:
                    missing.append((i["id"], p))

for i in ISSUES:
    t = " ".join(i["ref"])
    for key, lab in (("srsRAN 4G", "ref:srsue"), ("UERANSIM", "ref:ueransim"), ("Open5GS", "ref:open5gs")):
        if key in t and lab not in i["labels"]:
            i["labels"].insert(-1, lab)
title_of = {i["id"]: i["title"] for i in ISSUES}
out = dict(milestones=[dict(title=t, description=d) for t, d in MILESTONES], issues=[])
for i in ISSUES:
    out["issues"].append(dict(id=i["id"], title=f"[{i['id']}] {i['title']}", milestone=i["milestone"],
                              labels=i["labels"], deps=i["deps"], body_template=render(i, lambda x: "{{#" + x + "}}")))
json.dump(out, open("issues.json", "w"), indent=1, ensure_ascii=False)

with open("ISSUES_PREVIEW.md", "w") as f:
    f.write("# OCUDU UE - Issues (preview before registration)\n\n")
    for mt, md in MILESTONES:
        sel = [i for i in ISSUES if i["milestone"] == mt]
        f.write(f"\n# Milestone: {mt} ({len(sel)} issues)\n\n{md}\n\n")
        for i in sel:
            f.write(f"\n---\n\n### [{i['id']}] {i['title']}\n\nLabels: {', '.join('`'+l+'`' for l in i['labels'])}\n\n")
            f.write(render(i, lambda x: x) + "\n")

cnt = collections.Counter(i["milestone"] for i in ISSUES)
print("total", len(ISSUES)); [print(f"  {k}: {v}") for k, v in cnt.items()]
print("design:", sum(i["design"] for i in ISSUES))
labels = sorted({l for i in ISSUES for l in i["labels"]})
print("labels:", len(labels))
sizes = [len(x["body_template"]) for x in out["issues"]]
print("body chars min/avg/max:", min(sizes), sum(sizes)//len(sizes), max(sizes))
if errors: print("ERRORS:"); [print("  ", e) for e in errors]
if missing: print("MISSING PATHS:"); [print("  ", m) for m in missing]
