"""Issue definition DSL for the OCUDU UE project plan."""
import re

ISSUES = []
_IDS = set()

TYPES = {"feature", "test", "infra", "docs", "research", "upstream"}
LAYERS = {"phy", "rf", "mac", "rlc", "pdcp", "sdap", "rrc", "nas", "security", "usim", "os-if",
          "l1-l2-if", "virtual-l1", "test-mode", "build", "ci"}
REUSE = {"as-is", "adapt", "new"}
SIZES = {"S", "M", "L"}
REFS = {"ueransim", "srsue", "open5gs"}

MILESTONE_OF = {
    "PREP": "Preparation",
    "P0": "Phase 0 - Reverse Loopback",
    "P1A": "Phase 1a - Virtual L1 + MAC/RRC",
    "P1B": "Phase 1b - NAS/AKA/TUN (MVP: ping)",
    "P1C": "Phase 1c - Mobility on Virtual L1",
    "P2A": "Phase 2a - Upper PHY (Split 7.2x)",
    "P2B": "Phase 2b - Lower PHY (Split 8 / ZMQ)",
    "P3": "Phase 3 - Real RF & Conformance",
}
PHASE_LABEL = {"PREP": "phase:prep", "P0": "phase:0", "P1A": "phase:1a", "P1B": "phase:1b",
               "P1C": "phase:1c", "P2A": "phase:2a", "P2B": "phase:2b", "P3": "phase:3"}


def I(id, title, tags, deps, s, plan, acc, spec=(), ref=(), reuse=(), out="", ctx="", design=False):
    assert id not in _IDS, id
    _IDS.add(id)
    prefix = id.rsplit("-", 1)[0]
    labels = [PHASE_LABEL[prefix]]
    for t in tags.split():
        if t in TYPES:
            labels.append("type:" + t)
        elif t in LAYERS:
            labels.append("layer:" + t)
        elif t in REUSE:
            labels.append("reuse:" + t)
        elif t in SIZES:
            labels.append("size:" + t)
        elif t in REFS:
            labels.append("ref:" + t)
        elif re.match(r"^(\d|gsma|scf|mbim)", t):
            labels.append("spec:" + t)
        else:
            raise ValueError(f"{id}: unknown tag {t}")
    labels.append("needs-design" if design else "agent-ready")
    deps = [d for d in deps.replace(",", " ").split() if d]
    ISSUES.append(dict(id=id, title=title, milestone=MILESTONE_OF[prefix], labels=labels, deps=deps,
                       summary=s.strip(), context=ctx.strip(), out=out.strip(), plan=list(plan),
                       acc=list(acc), spec=list(spec), ref=list(ref), reuse=list(reuse), design=design))
