# MR Bisect Tools

Scripts for performing a binary search across a set of merge-request tip commits to identify which MR introduced a regression. Commits that fall between MR tips are skipped automatically.

---

## Step 1 — Update MR refs

The scripts rely on `refs/remotes/mr/*` being present locally. Run `reset-mr-refs.sh` to wipe any stale local state and rebuild everything from scratch (takes ~20–30 s):

```
$ .githooks/reset-mr-refs.sh
Deleting all refs/remotes/mr/* refs...
Removing cached fixup-rebased-mrs.sh state...
Removing the MR fetch refspec...
Re-adding the fetch refspec and re-fetching...
Backfilling MR fixups from scratch (this can take ~20-30s)...
Done.
```

---

## Step 2 — Extract the commit range

Use `find_mr_commits.sh` to list all MR-tagged commits reachable from a given range. Output is oldest-first, one entry per line.

```
Usage: find_mr_commits.sh <ref1> [<ref2>]
```

`ref2` defaults to `HEAD` when omitted.

**Example** — commits between `banner` and the current branch tip:

```
$ ./find_mr_commits.sh banner
d57ad4e0d11d20f736d1e94768ecea175dd4f4b4 refs/remotes/mr/292
6c1588cbb1a3df0ad0c0945cdf3775cc0ccd2c1f refs/remotes/mr/494
9044ff4d3866920b1a11f93c5450bab7705e9d39 refs/remotes/mr/495
...
2ba671f59602293bb9155bf6b78f6b49bb4637b3 refs/remotes/mr/1268
07367f6c7b9fccd79409991002932f1d981c4c3f refs/remotes/mr/1080
```

Save to a file if you want to review or trim the range before bisecting:

```
$ ./find_mr_commits.sh banner > commit-range.txt
```

You can edit `commit-range.txt` to restrict the range — delete lines outside the window you want to search.

---

## Step 3 — Bisect

Use `bisect_mr_commits.sh` to binary-search through the list. It checks out each candidate commit and waits for your verdict. At each stop, build/test manually then respond:

| Input | Meaning |
|-------|---------|
| `good` or `g` | This commit does not exhibit the bug |
| `bad` or `b`  | This commit exhibits the bug |
| `skip` or `s` | Cannot evaluate this commit; try the next one |
| `quit` or `q` | Abort and return to the original branch |

The script assumes the **oldest** commit is good and the **newest** is bad.

**Invocation — from file:**

```
$ ./bisect_mr_commits.sh commit-range.txt
```

**Invocation — piped directly:**

```
$ ./find_mr_commits.sh banner | ./bisect_mr_commits.sh
```

**Example session:**

```
Loaded 90 commits.
  Oldest: refs/remotes/mr/292  (d57ad4e0d11d20f736d1e94768ecea175dd4f4b4)
  Newest: refs/remotes/mr/1080 (07367f6c7b9fccd79409991002932f1d981c4c3f)

Assumption: oldest commit is GOOD, newest is BAD.
Commands during bisect: good (g) | bad (b) | skip (s) | quit (q)

--- 90 commits remaining ---
Checking out [46/90]: refs/remotes/mr/1052  (ebb277855e82158d8fe0988d71c73a54a8c1d700)
HEAD: ebb277855e rlc: add RLC bearer metrics

Result [good/bad/skip/quit]: g

--- 45 commits remaining ---
Checking out [68/90]: refs/remotes/mr/1035  (2faf9aef08c4fe724a7f3474224b61b6329dbf8c)
HEAD: 2faf9aef08 scheduler: refactor grant allocation

Result [good/bad/skip/quit]: b

--- 22 commits remaining ---
Checking out [57/90]: refs/remotes/mr/1099  (e94dd49d9358ed497ef12de1d4f5e45b4f07001a)
HEAD: e94dd49d93 mac: fix HARQ process leak

Result [good/bad/skip/quit]: g

...

=== Bisect complete ===
  Last good: refs/remotes/mr/1099  (e94dd49d9358ed497ef12de1d4f5e45b4f07001a)
  First bad: refs/remotes/mr/1035  (2faf9aef08c4fe724a7f3474224b61b6329dbf8c)
```

The search takes at most **log₂(N)** steps — 90 commits requires at most 7 evaluations.
