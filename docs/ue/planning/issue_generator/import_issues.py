#!/usr/bin/env python3
"""Registers labels, milestones and issues from issues.json on GitHub using the `gh` CLI.

Usage: python3 import_issues.py [--repo OWNER/REPO] [--dry-run]
Idempotent: progress is kept in import_state.json; existing labels/milestones/issues are reused.
"""
import argparse, json, os, re, subprocess, sys, time

HERE = os.path.dirname(os.path.abspath(__file__))
ap = argparse.ArgumentParser()
ap.add_argument("--repo", default="FregataOrg/ocudu-ue")
ap.add_argument("--dry-run", action="store_true")
ap.add_argument("--state", default=os.path.join(HERE, "import_state.json"))
args = ap.parse_args()
DATA = json.load(open(os.path.join(HERE, "issues.json")))
STATE = json.load(open(args.state)) if os.path.exists(args.state) else {"milestones": {}, "issues": {}, "patched": [], "deps": []}
REF_RE = re.compile(r"\{\{#([A-Z0-9]+-\d\d)\}\}")


def save():
    json.dump(STATE, open(args.state, "w"), indent=1)


def gh(method, path, payload=None, ok_codes=()):
    cmd = ["gh", "api", "-X", method, f"repos/{args.repo}/{path}"]
    if payload is not None:
        cmd += ["--input", "-"]
    for attempt in range(5):
        p = subprocess.run(cmd, input=json.dumps(payload) if payload is not None else None, capture_output=True, text=True)
        if p.returncode == 0:
            return json.loads(p.stdout) if p.stdout.strip() else {}
        out = p.stdout + p.stderr
        m = re.search(r"HTTP (\d+)", out)
        code = int(m.group(1)) if m else 0
        if code in ok_codes:
            return {"_code": code}
        if code in (403, 429) and ("rate limit" in out.lower() or "abuse" in out.lower()):
            time.sleep(60 * (attempt + 1)); continue
        if code >= 500:
            time.sleep(5 * (attempt + 1)); continue
        raise RuntimeError(f"{method} {path} failed: {out[:400]}")
    raise RuntimeError(f"{method} {path} failed after retries")


COLORS = {"type": "1d76db", "phase": "5319e7", "layer": "0e8a16", "reuse": "fbca04", "spec": "c5def5", "ref": "d93f0b", "size": "ededed"}
DESC = {
    "agent-ready": "Fully specified; an AI agent can implement it once its dependencies are closed",
    "needs-design": "Needs a human design decision before implementation can start",
    "blocked": "Cannot proceed; see the issue comments for the reason",
    "type:feature": "Product code", "type:test": "Tests, harnesses, test doubles", "type:infra": "Build, CI, tooling",
    "type:docs": "Documentation, ADRs, design notes", "type:research": "Investigation with a written result",
    "type:upstream": "Change or report intended for upstream OCUDU",
    "reuse:as-is": "Uses an OCUDU component unmodified", "reuse:adapt": "Wraps or adapts an OCUDU component",
    "reuse:new": "New UE-specific implementation",
    "ref:ueransim": "UERANSIM consulted for spec interpretation. AGPL: read-only, never copy code",
    "ref:srsue": "srsRAN 4G (srsUE) consulted for spec interpretation. AGPL: read-only, never copy code",
    "ref:open5gs": "Open5GS used as external peer or read-only reference. AGPL: never copy code",
    "size:S": "Less than one day", "size:M": "One to three days", "size:L": "More than three days; may be split into several PRs",
    "phase:prep": "Preparation", "phase:0": "Phase 0 - reverse loopback", "phase:1a": "Phase 1a - virtual L1 + MAC/RRC",
    "phase:1b": "Phase 1b - NAS/AKA/TUN (MVP: ping)", "phase:1c": "Phase 1c - mobility on virtual L1",
    "phase:2a": "Phase 2a - Upper PHY (Split 7.2x)", "phase:2b": "Phase 2b - Lower PHY (Split 8 / ZMQ)",
    "phase:3": "Phase 3 - real RF and conformance",
}
SPEC_TITLES = {
    "23.003": "Numbering, addressing and identification", "23.502": "Procedures for the 5G System", "24.501": "NAS protocol for 5GS",
    "27.007": "AT command set for UE", "31.102": "USIM application", "33.501": "5G security architecture and procedures",
    "35.206": "Milenage algorithm set", "37.324": "SDAP", "38.101-1": "UE radio transmission and reception, FR1 standalone",
    "38.101-4": "UE performance requirements", "38.133": "Requirements for support of RRM", "38.211": "NR physical channels and modulation",
    "38.212": "NR multiplexing and channel coding", "38.213": "NR physical layer procedures for control",
    "38.214": "NR physical layer procedures for data", "38.215": "NR physical layer measurements", "38.300": "NR overall description",
    "38.304": "UE procedures in idle mode and RRC inactive", "38.306": "UE radio access capabilities", "38.321": "NR MAC", "38.322": "NR RLC",
    "38.323": "NR PDCP", "38.331": "NR RRC", "38.401": "NG-RAN architecture description", "38.508-1": "UE conformance: common test environment",
    "38.509": "Special conformance testing functions for UE", "38.521-4": "UE conformance: performance", "38.523-1": "UE conformance: protocol",
    "38.533": "UE conformance: RRM", "gsma-ts.11": "GSMA TS.11 device field and lab test guidelines",
    "gsma-ts.34": "GSMA TS.34 IoT device connection efficiency guidelines", "mbim": "USB-IF MBIM and extensions",
    "scf-fapi": "SCF 222 5G FAPI (reference model for the L1/L2 boundary)",
}


def label_meta(name):
    if name in ("agent-ready",): return "0e8a16", DESC[name]
    if name in ("needs-design",): return "b60205", DESC[name]
    if name == "blocked": return "000000", DESC[name]
    pre, _, rest = name.partition(":")
    desc = DESC.get(name)
    if desc is None and pre == "layer": desc = f"UE area: {rest}"
    if desc is None and pre == "spec":
        t = SPEC_TITLES.get(rest, "")
        desc = (f"3GPP TS {rest}: {t}" if rest[0].isdigit() else t) or rest
    return COLORS.get(pre, "ededed"), (desc or "")[:100]


labels = sorted({l for i in DATA["issues"] for l in i["labels"]} | {"blocked"})
print(f"labels: {len(labels)}, milestones: {len(DATA['milestones'])}, issues: {len(DATA['issues'])}")
if args.dry_run:
    sys.exit(0)

for name in labels:
    color, desc = label_meta(name)
    r = gh("POST", "labels", {"name": name, "color": color, "description": desc}, ok_codes=(422,))
    if r.get("_code") == 422:
        gh("PATCH", f"labels/{name}", {"color": color, "description": desc})
print("labels done")

existing = {m["title"]: m["number"] for m in gh("GET", "milestones?state=all&per_page=100")}
for m in DATA["milestones"]:
    if m["title"] in existing:
        STATE["milestones"][m["title"]] = existing[m["title"]]
    elif m["title"] not in STATE["milestones"]:
        STATE["milestones"][m["title"]] = gh("POST", "milestones", m)["number"]
    save()
print("milestones done", STATE["milestones"])


def resolve(text, final):
    def f(m):
        key = m.group(1)
        if final:
            return f"#{STATE['issues'][key]['number']}"
        return key
    return REF_RE.sub(f, text)


# Pass 1: create issues in plan order (references shown as plan IDs for now).
for it in DATA["issues"]:
    if it["id"] in STATE["issues"]:
        continue
    r = gh("POST", "issues", {"title": it["title"], "body": resolve(it["body_template"], False),
                              "labels": it["labels"], "milestone": STATE["milestones"][it["milestone"]]})
    STATE["issues"][it["id"]] = {"number": r["number"], "id": r["id"]}
    save()
    print("created", it["id"], "->", r["number"], flush=True)
    time.sleep(1.2)

# Pass 2: replace plan IDs by issue numbers.
for it in DATA["issues"]:
    if it["id"] in STATE["patched"]:
        continue
    n = STATE["issues"][it["id"]]["number"]
    gh("PATCH", f"issues/{n}", {"body": resolve(it["body_template"], True)})
    STATE["patched"].append(it["id"]); save()
    time.sleep(0.4)
print("bodies patched")

# Pass 3 (best effort): native 'blocked by' relationships.
native_ok = True
for it in DATA["issues"]:
    for d in it["deps"]:
        key = f"{it['id']}<-{d}"
        if key in STATE["deps"] or not native_ok:
            continue
        try:
            gh("POST", f"issues/{STATE['issues'][it['id']]['number']}/dependencies/blocked_by",
               {"issue_id": STATE["issues"][d]["id"]}, ok_codes=(422,))
            STATE["deps"].append(key); save()
            time.sleep(0.3)
        except RuntimeError as e:
            print("native dependencies not available, skipping:", str(e)[:200])
            native_ok = False
print("done. native deps:", len(STATE["deps"]))
