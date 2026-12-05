# Issue generator (archive)

The scripts and definitions that created the 154 issues of the eight milestones on 2026-12-02 and patched them during
the clause verification and the review of that day. They are kept as a record of the original plans.

**Do not use them to change issues.** Since 2026-12-04 the GitHub issues are the only source of truth: they are edited
on GitHub, also by agents, and `update_issues.py` would overwrite those edits. To write or revise an issue, follow the
`ue-issue` skill (`.claude/skills/ue-issue/SKILL.md`), which carries the same body format.

| File                | Content                                                                                         |
| ------------------- | ----------------------------------------------------------------------------------------------- |
| `defs/common.py`    | `I(...)`: one call per issue (plan ID, title, tags, dependencies, plan, acceptance, references) |
| `defs/m_*.py`       | Definitions per milestone (`m_prep.py`, `m_p0.py` … `m_p3.py`)                                  |
| `build.py`          | Renders the issue bodies and checks dependencies (unknown IDs, cycles)                          |
| `import_issues.py`  | Created the labels, milestones and issues                                                       |
| `update_issues.py`  | Patched changed bodies, titles and labels                                                       |
| `import_state.json` | Plan ID to issue number (`PREP-01` is #1 … `P3-17` is #154) and milestone numbers               |

The scripts contain absolute paths of the workspace in which they ran.
