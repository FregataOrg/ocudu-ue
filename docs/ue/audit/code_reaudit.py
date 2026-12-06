# SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
# SPDX-License-Identifier: BSD-3-Clause-Open-MPI

"""Reproduce the PREP-14 path map and LOC table, or verify the checked-in report."""

import argparse
from collections import Counter, defaultdict
import html
import json
import os
from pathlib import Path
import posixpath
import re
import shlex
import subprocess

BASE = "690d1c25fc32053fec330b2c382571a95b66524f"
HISTORICAL = "ea1f0febff328fde4ddf3b288328ce7f8409ec04"
AUDITED = "511be3ed626711d0c7f8f660a1558d53828e4486"
PLANNING = "docs/ue/planning/"
REPORT = "docs/ue/audit/code-reaudit.md"
AUDIT_FILES = {REPORT, "docs/ue/audit/code_reaudit.py"}
AREAS = (
    "lib/mac", "lib/scheduler/support", "lib/rrc/ue", "lib/ngap",
    "lib/gtpu", "lib/rohc", "lib/ran", "include/ocudu/ran",
)
LIBRARIES = (
    "adt", "asn1", "cu_cp", "cu_up", "cuda", "du", "e1ap", "f1ap", "f1u",
    "fapi", "fapi_adaptor", "gateways", "gtpu", "hal", "instrumentation", "mac",
    "ngap", "nru", "ntn", "ocudulog", "ocuduvec", "ofh", "pcap", "pdcp", "phy",
    "psup", "radio", "ran", "rlc", "rohc", "rrc", "ru", "scheduler/support",
    "sdap", "security", "support", "xnap",
)
EXTENSIONS = {
    ".h", ".hh", ".hpp", ".hxx", ".c", ".cc", ".cpp", ".cxx", ".inl", ".ipp",
    ".tpp", ".cu", ".cuh", ".S", ".s", ".asm",
}
PATH_TOKEN = re.compile(
    r"(?<![\w./*+-])(?:\.{1,2}/|/)?"
    r"(?:(?:[A-Za-z0-9_.@*+\-]|<[A-Za-z0-9_.-]+>)+/)*"
    r"(?:[A-Za-z0-9_.@*+\-]|<[A-Za-z0-9_.-]+>)+"
    r"(?:(?<=\.)\{(?P<extensions>[a-z]+(?:,[a-z]+)+)\})?/?"
)
FILE_ENDING = re.compile(
    r"(?:\.(?:h|hh|hpp|c|cc|cpp|cxx|cu|cuh|cmake|py|sh|yaml|yml|json|jsonc|xml|md|"
    r"toml|csv|conf|ini|txt|bin|dat|patch|pcap|pcapng|service|png|license)(?:\.example)?|\.\*)$"
)
URL = re.compile(r'(?:https?|ssh|git|file)://[^\s)>\x60"\]]+')
# The roots of this checkout and the include spelling used in C++.
ROOTS = {
    "apps", "cmake", "configs", "docker", "docs", "include", "lib", "scripts",
    "tests", "external", "utils", ".github", ".gitlab", ".gitlab-ci", ".claude",
}
EXTERNAL_PREFIXES = (
    "src/", "lib/src/", "lib/crypt/", "lib/nas/5gs/", "srsue/", "test/", "configs/open5gs/",
    "misc/db/", "epan/", "util/suci", "networking/tuntap", "gtest/",
    "/dev/", "/usr/", "/opt/", "/packages/", "/projects/",
)
EXTERNAL_BASENAMES = set("""
    .github/workflows/test.yml cell_search.cc cc_worker.cc config.cpp connection.cpp
    dci_nr.c demux_nr.cc dl_harq_nr.cc dmrs_pdcch.c dmrs_pucch.c dmrs_sch.c failures.cpp fake_clock.hpp fftw3.h idle.cpp mac_nr.cc
    mac_rar_pdu_nr.cc mkl.h mux_nr.cc nas_5g_ies.cc nas_5g_procedures.cc pbch_nr.c
    pdcch_nr.c pdsch_nr.c proc_bsr_nr.cc proc_ra_nr.cc proc_sr_nr.cc pucch_nr.c
    pusch_nr.c ra_nr.c rrc_nr.cc rrc_nr_procedures.cc sch_nr.c sf_worker.cc
    sfn_sync.cc slot_sync.cc sss_nr.c sync_sa.cc sysinfo.cpp tun.cpp uci_nr.c
    ue_dl_nr.c ue_ul_nr.c ul_harq_nr.cc
""".split())
NON_REPOSITORY = set("""
    .. . ... / /* s/ issues/ repos/ labels/ /issues/ /dependencies/blocked_by
    /include /include/fftw /lib/intel64 /llvm-cov-gcov /home/claude/ue_issues
    /home/claude/ue_issues/issues.json /home/claude/ue_issues/import_state.json
    ISSUES_PREVIEW.md issues.json coverage_html/Summary.txt xunit.xml *coverage*.xml
    _unittest.cpp *.md .gcno/.gcda /test/ *.xml .* **DL/UL RES*/K_AUSF/K_SEAF/K_AMF
    ocudu/ocudu f1/f1* include/<other>/
    ue/<issue-id-lowercase>-<short-slug> .github/ISSUE_TEMPLATE/ue_task.yml.example
""".split())
# Match by meaning where the historic citation is an abbreviation or a stale spelling.
CORRECTIONS = {
    ".github/ISSUE_TEMPLATE/ue_design.yml": ".github/ISSUE_TEMPLATE/ue_design.md",
    ".github/ISSUE_TEMPLATE/ue_task.yml": ".github/ISSUE_TEMPLATE/ue_task.md",
    "04_Codebase_Audit_and_Plan/ue_l1_l2_interface_draft.md": PLANNING + "ue_l1_l2_interface_draft.md",
    "lib/fapi": "include/ocudu/fapi",
    "cmake/ue_presets": "CMakePresets.json",
    "lib/asn1/e2sm_ccc/e2sm_ccc.cpp": "lib/asn1/e2sm/e2sm_ccc.cpp",
    "lib/asn1/e2sm_ccc/e2sm_ccc_lists.cpp": "lib/asn1/e2sm/e2sm_ccc.cpp",
    "lib/asn1/e2sm_ccc/e2sm_ccc_openapi.cpp": "lib/asn1/e2sm/e2sm_ccc.cpp",
    "tests/integrationtests/phy/pxsch_bler_test.cpp":
        "tests/integrationtests/phy/upper/channel_processors/pxsch_bler_test.cpp",
}
SHORTHAND = {
    "config/bwp_configuration.h": "include/ocudu/scheduler/config/bwp_configuration.h",
    "bwp_configuration.h": "include/ocudu/ran/bwp/bwp_configuration.h",
    "mac_ul_processor_fuzzer.cpp": "tests/fuzz/mac/mac_ul_processor_fuzzer.cpp",
    "Dockerfile": "tests/fuzz/Dockerfile",  # The bare citation is in the fuzzing notes.
    "README.md": ("README.md", PLANNING + "README.md"),  # Root index and links from planning documents.
    "include/ocudu/<product>": ("include/ocudu/cu_cp", "include/ocudu/cu_up", "include/ocudu/du"),
    "lib/<product>": ("lib/cu_cp", "lib/cu_up", "lib/du"),
    "prach": ("include/ocudu/cuda/prach", "lib/cuda/prach"),
    "du/": "lib/du",
    "cu_cp/": "lib/cu_cp",
    "cu_up/": "lib/cu_up",
    "scheduler/": "lib/scheduler",
    "f1ap/": "tests/test_doubles/f1ap",
    "ngap/": "tests/test_doubles/ngap",
    "nrppa/": "tests/test_doubles/nrppa",
    "xnap/": "tests/test_doubles/xnap",
    "prach/*": "include/ocudu/ran/prach/*",
    "logical_channel/*": "include/ocudu/ran/logical_channel/*",
    "messages/dl_ssb_pdu.h": "include/ocudu/fapi/p7/messages/dl_ssb_pdu.h",
    "messages/rach_indication.h": "include/ocudu/fapi/p7/messages/rach_indication.h",
    "rx_impl.h": "lib/sdap/sdap_entity_rx_impl.h",
    "tx/rx.cpp": ("lib/pdcp/pdcp_entity_tx.cpp", "lib/pdcp/pdcp_entity_rx.cpp"),
}
UE_LAYOUT = {
    "include/ocudu_ue": "include/ocudu/ue",
    "include/ocudu_ue/l1_l2/ue_l1_l2_interface.h": "include/ocudu/ue/l1_l2/ue_l1_l2_interface.h",
    "ocudu_ue/l1_l2/ue_l1_l2_interface.h": "include/ocudu/ue/l1_l2/ue_l1_l2_interface.h",
    "apps/ue_vl1": "apps/ue",
    "tests/unittests/phase1/ue_mac_rrc_virtual_slot_test.cpp": "tests/unittests/ue/mac",
}
UE_LAYOUT_DECISIONS = {
    "lib/ue/at": 147,
    "lib/ue/virtual_ru": 104,
    "tests/unittests/phase0/ue_gnb_pdcp_rlc_loopback_test.cpp": 24,
    "tests/unittests/ue/loopback": 24,
}
PLANNED_SHORTHAND = {
    "ue_l1_l2_interface.h": "include/ocudu/ue/l1_l2/ue_l1_l2_interface.h",
    "milenage.h": "include/ocudu/ue/security/milenage.h",
    "milenage_test_sets.h": "tests/unittests/ue/security/milenage_test_sets.h",
    "requirements.txt": "tests/utils/ue/pyvec/requirements.txt",
    "ue_rt.yml": ".github/workflows/ue_rt.yml",
    "ue_lab.yml": ".github/workflows/ue_lab.yml",
}


def git(*args):
    return subprocess.check_output(["git", *args])


def tree(revision):
    files = set(git("ls-tree", "-rz", "--name-only", revision).decode().rstrip("\0").split("\0"))
    dirs = {str(parent) for file in files for parent in Path(file).parents}
    return files, dirs


def json_strings(value, location=()):
    if isinstance(value, dict):
        for key, child in value.items():
            yield location, key
            yield from json_strings(child, (*location, key))
    elif isinstance(value, list):
        for child in value:
            yield from json_strings(child, location)
    elif isinstance(value, str):
        yield location, value


def path_tokens(value):
    value = URL.sub(" ", value).replace("\\_", "_")
    value = re.sub(r"\bUPF/DN\b|/home/claude/ocudu-ue(?=/)", "", value)
    value = re.sub(r"#include\s+<([^>]+)>", r'#include "\1"', value)
    for match in PATH_TOKEN.finditer(value):
        extensions = match["extensions"]
        if extensions:
            stem = match[0].split("{", 1)[0]
            yield from (stem + extension for extension in extensions.split(","))
        else:
            yield match[0].rstrip(".")


def planning_paths(current, historical):
    known_files = current[0] | historical[0]
    known = known_files | current[1] | historical[1]
    known_names = {Path(path).name for path in known}
    sources = defaultdict(set)
    contexts = defaultdict(set)
    inputs = sorted(path for path in current[0] if path.startswith(PLANNING))
    for source in inputs:
        contents = git("show", f"{AUDITED}:{source}").decode()
        parts = json_strings(json.loads(contents)) if source.endswith(".json") else [((), contents)]
        for location, value in parts:
            if location and location[0] in {"section_2_5_oss_reference_map", "section_2_7_ueransim", "repos"}:
                continue
            if location and location[:2] == ("section_2_4_phy_primitives", "directory_tree"):
                # These JSON keys encode a tree of directory components.
                prefix = "lib/phy/" + "/".join(location[2:])
                for token in path_tokens(value):
                    path = posixpath.join(prefix, token)
                    if path in known:
                        sources[path].add(source)
            if location and location[0] in {"section_2_1_unittests", "section_2_3_test_doubles",
                                            "section_2_4_integrationtests"}:
                for prefix in ("tests/unittests/", "tests/test_doubles/", "tests/integrationtests/"):
                    path = prefix + value
                    if path in known:
                        sources[path].add(source)
            for line in value.splitlines():
                candidates = list(path_tokens(line))
                line_paths = [path for path in candidates if "/" in path and path.rstrip("/") in known]
                for spelling in candidates:
                    token = spelling.rstrip("/")
                    if not token or spelling in NON_REPOSITORY or token in NON_REPOSITORY:
                        continue
                    if spelling.startswith(EXTERNAL_PREFIXES) or token in EXTERNAL_BASENAMES:
                        continue
                    if token.startswith("/home/"):
                        continue
                    if not (spelling in SHORTHAND or FILE_ENDING.search(token) or token in (known_names & {
                            "AGENTS.md", "CHANGELOG", "Dockerfile", "LICENSE", "REUSE.toml", "CODEOWNERS",
                        }) or ("/" in spelling and (token in known or
                        token.lstrip("/").split("/")[0] in ROOTS | {"ocudu", "ocudu_ue"} or
                        spelling in SHORTHAND or token.startswith(("data/", "../", "defs/")) or
                        "*" in spelling ))):
                        continue
                    if token.startswith(("../", "./")) and not FILE_ENDING.search(token) and spelling in {"../", "./"}:
                        continue
                    if token.startswith("/") and token[1:] not in known:
                        continue
                    # Avoid counting source-code comment and glob fragments as citations.
                    if token.lstrip("*") in {">", "", "/"} or spelling.startswith("*/"):
                        continue
                    if spelling == "prach" and "ocudu_cuda" not in line:
                        continue
                    sources[spelling].add(source)
                    contexts[spelling].update(str(Path(part).parent) for part in line_paths if part != spelling)
                    contexts[spelling].update(str(Path(key).parent) for key in location if key in known_files)
                    if source.endswith("audit_raw_report.json") and "asn1_rrc_nr_cmake" in location:
                        contexts[spelling].add("lib/asn1/rrc_nr")
                    if source.endswith("audit_raw_report.json") and "asn1_root_cmake" in location:
                        contexts[spelling].add("lib/asn1")
    return inputs, sources, contexts


def markdown_path(path, exists):
    return f"`{path}`" if exists else f"<code>{html.escape(path)}</code>"


def issue_link(number):
    return f"[#{number}](https://github.com/FregataOrg/ocudu-ue/issues/{number})"


def path_map():
    cur, hist = tree(AUDITED), tree(HISTORICAL)
    existing = cur[0] | cur[1] | {REPORT}
    historic = hist[0] | hist[1]
    baseline = set.union(*tree(BASE))
    moves = dict(CORRECTIONS)
    for line in git("diff", "--name-status", "--diff-filter=R", "-M", HISTORICAL, AUDITED).decode().splitlines():
        _, old, new = line.split("\t")
        moves[old] = new

    inputs, sources, contexts = planning_paths(cur, hist)
    counts = Counter()
    rows = []
    for spelling, citations in sorted(sources.items()):
        path = spelling.rstrip("/")
        normalized = path.removeprefix("/")
        options = set()
        destination_note = ""
        historical_options = set()
        base = "yes" if normalized in historic else "—"
        layout_issue = 24 if normalized.startswith("ue_gnb_loopback_") else next(
            (issue for prefix, issue in UE_LAYOUT_DECISIONS.items()
             if normalized == prefix or normalized.startswith(prefix + "/")), None
        )
        ue = normalized.startswith((
            "include/ocudu/ue", "include/ocudu/nas", "lib/ue", "lib/nas", "apps/ue",
            "tests/unittests/ue", "tests/test_doubles/ue", "tests/integrationtests/ue",
            "tests/fuzz/ue", "docker/ue", "docs/ue", "scripts/ue", ".github/workflows/ue_", "tests/utils/ue",
        )) or normalized in {"configs/ue.yml", "configs/ue_zmq.yml", "cmake/ue_presets"}
        if normalized in existing and spelling not in SHORTHAND:
            options.add(normalized)
            status = ("already created" if ue else "exact") if path == normalized else "resolved shorthand"
        elif normalized in moves:
            options.add(moves[normalized])
            status = "moved / renamed"
        elif normalized in UE_LAYOUT:
            options.add(UE_LAYOUT[normalized])
            status = "superseded by ADR 0002"
        elif layout_issue:
            destination_note = f"Placement to be decided in {issue_link(layout_issue)}"
            status = "outside ADR 0002"
        elif normalized == "docs/agents/ue_development.md":
            options.add(normalized)
            destination_note = issue_link(18)
            status = "planned"
        elif normalized in PLANNED_SHORTHAND:
            options.add(PLANNED_SHORTHAND[normalized])
            status = "planned (ADR 0002)"
        elif ue:
            options.add(normalized)
            status = "planned (ADR 0002)"
        else:
            shorthand = SHORTHAND.get(spelling, SHORTHAND.get(normalized, normalized))
            choices = (shorthand,) if isinstance(shorthand, str) else shorthand
            for choice in choices:
                if choice.startswith("ocudu/"):
                    choice = "include/" + choice
                if choice in existing | historic:
                    options.add(choice)
                    continue
                if "*" in choice:
                    matched = glob_paths(choice, existing, citations)
                    if matched:
                        options.update(matched)
                        continue
                local = {posixpath.normpath(posixpath.join(parent, choice))
                         for parent in contexts[spelling] | {str(Path(source).parent) for source in citations}}
                resolved = local & (existing | historic)
                if not resolved and normalized.split("/")[0] not in ROOTS:
                    suffix = "/" + choice.removeprefix("./")
                    resolved = {file for file in existing | historic if file.endswith(suffix)}
                if not resolved and choice.startswith("../"):
                    suffix = "/" + re.sub(r"^(?:\.\./)+", "", choice)
                    resolved = {file for file in existing | historic if file.endswith(suffix)}
                options.update(resolved)
            if options & historic:
                base = "via mapping" if base == "—" else base
            if not options & (existing | moves.keys()):
                status = "missing"
                historical_options = options & historic
            elif options & moves.keys():
                historical_options = (options & historic) - {normalized}
                options = {moves.get(option, option) for option in options}
                status = "moved / renamed"
            elif "*" in normalized:
                if glob_paths(normalized, historic, citations):
                    base = "match"
                status = "resolved pattern"
            else:
                status = "resolved shorthand"
        counts[status] += 1
        if base == "—" and options & historic and status not in {"moved / renamed", "superseded by ADR 0002"}:
            base = "via mapping"
        baseline_match = "yes" if normalized in baseline else "via mapping" if options & baseline else "—"
        if "*" in normalized and glob_paths(normalized, baseline, citations):
            baseline_match = "match"
        current_options = options if status != "missing" else set()
        destinations = [markdown_path(option, option in existing) for option in sorted(current_options)]
        if destination_note:
            destinations.append(destination_note)
        rendered = "<br>".join(destinations) or "—"
        if historical_options:
            names = "<br>".join(markdown_path(option, False) for option in sorted(historical_options))
            base = f"{base}<br>{names}"
        refs = ", ".join(str(inputs.index(source) + 1) for source in sorted(citations))
        rows.append(f"| {markdown_path(spelling, False)} | {rendered} | {status} | {baseline_match} | {base} | {refs} |")
    return inputs, counts, rows


def glob_paths(pattern, candidates, citations):
    # Preserve directory boundaries in globs. A literal prefix with an unbounded file set
    # gets an anchor directory, with the same match check applied to the full pattern.
    parents = {str(Path(source).parent) for source in citations} | {"."}
    patterns = {posixpath.normpath(posixpath.join(parent, pattern)) for parent in parents}
    if "/" not in pattern:
        patterns.add("**/" + pattern)
    matches = set()
    for full_pattern in patterns:
        fragments = re.split(r"(\*\*/|\*\*|\*)", full_pattern)
        wildcards = {"**/": "(?:.*/)?", "**": ".*", "*": "[^/]*"}
        matcher = re.compile("".join(wildcards.get(fragment, re.escape(fragment)) for fragment in fragments))
        matched = {path for path in candidates if matcher.fullmatch(path)}
        if len(matched) > 8:
            prefix = full_pattern.split("*", 1)[0]
            anchor = prefix.rstrip("/") if prefix.endswith("/") else posixpath.dirname(prefix)
            if anchor in candidates:
                matched = {anchor}
            elif not prefix or full_pattern.startswith("**/"):
                matched = {path.split("/", 1)[0] for path in matched if "/" in path}
        matches.update(matched)
    return matches


def loc_table():
    files, directories = tree(AUDITED)
    totals = [0, 0]
    rows = []
    source_files = sorted(path for path in files if Path(path).suffix in EXTENSIONS)
    objects = "\n".join(f"{AUDITED}:{path}" for path in source_files) + "\n"
    blobs = subprocess.check_output(["git", "cat-file", "--batch"], input=objects.encode())
    position = 0
    line_counts = {}
    for path in source_files:
        header_end = blobs.index(b"\n", position)
        size = int(blobs[position:header_end].split()[-1])
        position = header_end + 1 + size
        line_counts[path] = blobs.count(b"\n", header_end + 1, position)
        position += 1
    for name in LIBRARIES:
        header = f"include/ocudu/{name}"
        source = f"lib/{name}"
        roots = [header, source]
        if name == "scheduler/support":
            roots[0] = None  # Scheduler support uses private headers.
        counts = []
        for root in roots:
            counts.append(sum(lines for path, lines in line_counts.items()
                              if root and path.startswith(root + "/")))
        totals = [left + right for left, right in zip(totals, counts)]
        columns = [markdown_path(root, True) if root in directories else "—" for root in roots]
        rows.append(f"| {name} | {columns[0]} | {counts[0]:,} | {columns[1]} | {counts[1]:,} | {sum(counts):,} |")
    rows.append(f"| **Total** | | **{totals[0]:,}** | | **{totals[1]:,}** | **{sum(totals):,}** |")
    return rows


def verify(report, map_rows, loc_rows):
    document = Path(report).read_text()
    for section, rows in (("path map", map_rows), ("LOC", loc_rows)):
        start = f"<!-- {section} rows -->\n"
        end = f"\n<!-- end {section} rows -->"
        actual = document.split(start, 1)[1].split(end, 1)[0].splitlines()
        assert actual == rows, f"{section} rows differ from the generated result"

    body = re.sub(r"^```.*?^```$", "", document, flags=re.M | re.S)
    inline = set()
    for span in re.findall(r"`([^`\n]+)`", body):
        words = shlex.split(span) if span.startswith("python3 ") else [span]
        inline.update(word for word in words if "/" in word or FILE_ENDING.search(word)
                      or word in {"CMakeLists.txt", "Dockerfile", "LICENSE"})
    files, directories = tree(AUDITED)
    existing = files | directories | AUDIT_FILES
    absent = {path for path in inline if path.rstrip("/") not in existing}
    assert not absent, f"Missing backticked paths: {sorted(absent)}"
    inventory = re.findall(r"^- `([^`]+)`$", body.split("## Test peers", 1)[0], re.M)
    expected = {file for file in files if any(file.startswith(area + "/") for area in AREAS)}
    assert Counter(inventory) == Counter(expected), "Eight-area inventory has omissions or duplicates"
    existing_cells = {path for row in map_rows for path in re.findall(r"`([^`]+)`", row.split("|")[2])}
    assert existing_cells <= existing
    print(f"Verified {len(inventory)} inventory files, {len(existing_cells)} existing map destinations, "
          f"{len(inline)} distinct backticked paths, and the generated tables.")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("mode", choices=("paths", "loc", "verify"))
    args = parser.parse_args()
    root = git("rev-parse", "--show-toplevel").decode().strip()
    os.chdir(root)
    if args.mode == "loc":
        print(*loc_table(), sep="\n")
        return
    inputs, counts, rows = path_map()
    print(f"{sum(counts.values())} spellings from {len(inputs)} files")
    for status, count in sorted(counts.items()):
        print(f"{status}: {count}")
    if args.mode == "verify":
        verify(REPORT, rows, loc_table())
    else:
        print(*(f"{number}. `{source}`" for number, source in enumerate(inputs, 1)), sep="\n")
        print(*rows, sep="\n")


if __name__ == "__main__":
    main()
