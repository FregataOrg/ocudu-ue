#!/usr/bin/env python3
# SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
# SPDX-License-Identifier: BSD-3-Clause-Open-MPI
"""Reports upstream OCUDU changes that are not yet merged into this repository.

The script compares the upstream branch with the local main branch, maps every changed file to the open issues whose
bodies mention that path, and writes a Markdown report. With --post it adds the report as a comment to the tracking
issue (label `upstream-watch`), unless the upstream head was already reported.

Requires git and the GitHub CLI (`gh`) authenticated for the repository.
"""
import argparse
import collections
import fnmatch
import json
import os
import re
import subprocess
import sys

MARKER_RE = re.compile(r"<!-- upstream-watch head=([0-9a-f]{40}) base=([0-9a-f]{40}) -->")
PATH_RE = re.compile(r"`((?:include|lib|tests|apps|cmake|configs|docker|utils|external|scripts|\.gitlab|\.github)/[^`\s]+)`")
TRACKING_TITLE = "Upstream watch: ocudu/dev"
TRACKING_LABEL = "upstream-watch"
MAX_COMMENT = 60000


def run(*args, check=True):
    p = subprocess.run(args, capture_output=True, text=True)
    if check and p.returncode != 0:
        sys.exit(f"command failed: {' '.join(args)}\n{p.stderr}")
    return p.stdout


def gh_json(*args):
    out = run("gh", "api", *args)
    return json.loads(out) if out.strip() else None


def gh_paginate(path):
    out = run("gh", "api", "--paginate", "--slurp", path)
    pages = json.loads(out) if out.strip() else []
    return [item for page in pages for item in page]


def expand(pattern):
    """Expands `a.{h,cpp}` into concrete patterns and normalises globs."""
    pattern = pattern.rstrip(".,;:").replace("…", "*")
    m = re.match(r"^(.*)\.\{(.+)\}$", pattern)
    if m:
        return [f"{m.group(1)}.{ext}" for ext in m.group(2).split(",")]
    return [pattern]


def matches(path, pattern):
    pattern = pattern.rstrip("/")
    if "*" in pattern:
        return fnmatch.fnmatch(path, pattern) or fnmatch.fnmatch(path, pattern + "/*")
    return path == pattern or path.startswith(pattern + "/")


def area_of(path):
    parts = path.split("/")
    if parts[0] in ("lib", "apps") and len(parts) > 2:
        return "/".join(parts[:2])
    if parts[0] == "include" and len(parts) > 3:
        return "/".join(parts[:3])
    if parts[0] == "tests" and len(parts) > 3:
        return "/".join(parts[:3])
    return parts[0] if len(parts) > 1 else "(top level)"


def build_watch_map(repo):
    """Returns {pattern: set(issue numbers)} from the bodies of open issues."""
    watch = collections.defaultdict(set)
    titles = {}
    for issue in gh_paginate(f"repos/{repo}/issues?state=open&per_page=100"):
        if "pull_request" in issue:
            continue
        titles[issue["number"]] = issue["title"]
        for raw in PATH_RE.findall(issue.get("body") or ""):
            for pattern in expand(raw):
                watch[pattern].add(issue["number"])
    return watch, titles


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--repo", default=os.environ.get("GITHUB_REPOSITORY", "FregataOrg/ocudu-ue"))
    ap.add_argument("--local-ref", default="origin/main")
    ap.add_argument("--upstream-ref", default="upstream/dev")
    ap.add_argument("--upstream-web", default="https://github.com/ocudu/ocudu")
    ap.add_argument("--report", default="upstream_report.md")
    ap.add_argument("--json", default="upstream_report.json")
    ap.add_argument("--post", action="store_true")
    args = ap.parse_args()

    head = run("git", "rev-parse", args.upstream_ref).strip()
    base = run("git", "merge-base", args.local_ref, args.upstream_ref, check=False).strip()
    if not base:
        sys.exit("no merge base found; fetch more history")

    commits = []
    log = run("git", "log", "--format=%H%x09%ad%x09%an%x09%s", "--date=short", f"{base}..{head}")
    for line in log.splitlines():
        sha, date, author, subject = line.split("\t", 3)
        commits.append({"sha": sha, "date": date, "author": author, "subject": subject})

    changes = []
    for line in run("git", "diff", "--name-status", "-M", base, head).splitlines():
        cols = line.split("\t")
        status, path = cols[0][0], cols[-1]
        changes.append({"status": status, "path": path, "old_path": cols[1] if len(cols) == 3 else None})

    watch, titles = build_watch_map(args.repo)
    impacted = collections.defaultdict(list)
    for ch in changes:
        for p in {ch["path"], ch["old_path"]} - {None}:
            for pattern, issues in watch.items():
                if matches(p, pattern):
                    for n in issues:
                        if p not in impacted[n]:
                            impacted[n].append(p)

    areas = collections.Counter(area_of(ch["path"]) for ch in changes)
    status_count = collections.Counter(ch["status"] for ch in changes)

    marker = f"<!-- upstream-watch head={head} base={base} -->"
    lines = [marker, f"## Upstream changes not yet merged ({commits[-1]['date'] if commits else '-'} .. {commits[0]['date'] if commits else '-'})", ""]
    lines += [f"- Upstream head: [{head[:10]}]({args.upstream_web}/commit/{head}) (`{args.upstream_ref}`)",
              f"- Merge base with `{args.local_ref}`: [{base[:10]}]({args.upstream_web}/commit/{base})",
              f"- Commits: {len(commits)}; files: {len(changes)} "
              f"(added {status_count.get('A', 0)}, modified {status_count.get('M', 0)}, "
              f"deleted {status_count.get('D', 0)}, renamed {status_count.get('R', 0)})",
              f"- Compare: {args.upstream_web}/compare/{base}...{head}", ""]
    lines += ["### Issues whose referenced paths changed", ""]
    if impacted:
        lines += ["| Issue | Changed referenced files |", "|---|---|"]
        for n in sorted(impacted):
            files = impacted[n]
            shown = ", ".join(f"`{f}`" for f in files[:6]) + (f" (+{len(files) - 6} more)" if len(files) > 6 else "")
            lines.append(f"| #{n} | {shown} |")
    else:
        lines.append("None.")
    lines += ["", "<details><summary>Changed files by area</summary>", "", "| Area | Files |", "|---|---|"]
    lines += [f"| `{a}` | {c} |" for a, c in areas.most_common()]
    lines += ["", "</details>", "", "<details><summary>Commits</summary>", ""]
    lines += [f"- [{c['sha'][:10]}]({args.upstream_web}/commit/{c['sha']}) {c['date']} {c['subject']}" for c in commits[:400]]
    if len(commits) > 400:
        lines.append(f"- ... {len(commits) - 400} more")
    lines += ["", "</details>", "",
              "Generated by `.github/upstream-watch/upstream_watch.py`. Impact assessment is added separately."]
    report = "\n".join(lines)
    if len(report) > MAX_COMMENT:
        report = report[:MAX_COMMENT - 200] + "\n\n(truncated; see the workflow artifact for the full report)"

    with open(args.report, "w") as f:
        f.write(report)
    with open(args.json, "w") as f:
        json.dump({"head": head, "base": base, "commits": commits, "changes": changes,
                   "impacted": {str(k): v for k, v in sorted(impacted.items())},
                   "titles": {str(k): v for k, v in titles.items() if k in impacted}}, f, indent=1)
    print(report)

    if not args.post:
        return
    tracking = [i for i in gh_paginate(f"repos/{args.repo}/issues?state=open&labels={TRACKING_LABEL}&per_page=100")
                if "pull_request" not in i]
    if tracking:
        number = tracking[0]["number"]
        comments = gh_paginate(f"repos/{args.repo}/issues/{number}/comments?per_page=100")
        last = next((m for c in reversed(comments) if (m := MARKER_RE.search(c.get("body") or ""))), None)
        if last and last.group(1) == head and last.group(2) == base:
            print(f"upstream head {head[:10]} already reported in #{number}; nothing to post")
            return
        subprocess.run(["gh", "api", "-X", "POST", f"repos/{args.repo}/issues/{number}/comments", "--input", "-"],
                       input=json.dumps({"body": report}), text=True, check=True, capture_output=True)
        print(f"posted to #{number}")
    else:
        subprocess.run(["gh", "api", "-X", "POST", f"repos/{args.repo}/labels", "--input", "-"],
                       input=json.dumps({"name": TRACKING_LABEL, "color": "5319e7",
                                         "description": "Tracking of upstream OCUDU changes"}),
                       text=True, capture_output=True)
        intro = ("Tracks upstream OCUDU changes (`ocudu/ocudu` `dev`, GitHub mirror) that are not yet merged into "
                 "this repository. A daily workflow appends a report; the impact assessment comments on affected issues.")
        body = {"title": TRACKING_TITLE, "body": intro, "labels": [TRACKING_LABEL]}
        created = json.loads(subprocess.run(["gh", "api", "-X", "POST", f"repos/{args.repo}/issues", "--input", "-"],
                                            input=json.dumps(body), text=True, check=True,
                                            capture_output=True).stdout)
        subprocess.run(["gh", "api", "-X", "POST", f"repos/{args.repo}/issues/{created['number']}/comments",
                        "--input", "-"], input=json.dumps({"body": report}), text=True, check=True,
                       capture_output=True)
        print(f"created tracking issue #{created['number']}")


if __name__ == "__main__":
    main()
