# UE clean-room policy

These rules apply to all UE contributors, including AI agents, when consulting reference implementations. See
[licensing.md](licensing.md) for the UE license and dependency rules.

## Rules

1. The 3GPP specification is the source of truth for protocol behaviour. Follow [specs.md](specs.md) when citing it.
2. Read AGPL projects such as UERANSIM, srsRAN 4G and Open5GS only to resolve how a specific clause is interpreted.
3. Never copy or translate AGPL code, comments, identifiers, table layouts or file structure into this repository.
4. Before coding, record the intended behaviour in your own words as spec interpretation notes. Cite the relevant
   clauses and explain how you resolved any ambiguity. Write the implementation from the specification and those notes.
5. Never paste AGPL code into issues, pull requests, commits or prompts stored in this repository.
6. Reuse in-tree OCUDU code freely under the repository's license.
7. You may consult permissively licensed projects such as free5GC (Apache-2.0). Copying from such a project requires
   attribution and maintainer approval.

## Pull request requirements

Every UE pull request must include these sections by name. Use `None.` when a section has no entries.

### References consulted

List every external implementation file you read, including files you consulted without using them. Give the project,
revision and file path so reviewers can locate the source.

### Spec interpretation notes

Include the notes written before coding, with the relevant specification clauses and the chosen interpretation in your
own words.

## Reviewer checklist

- [ ] Check `References consulted` and compare any suspicious passages in the pull request against the listed files.
      Look for copied or translated code, comments, identifiers, table layouts and file structure.

## External test binaries

Run AGPL binaries such as srsUE and Open5GS only as external test processes. Never link them into OCUDU UE or vendor
them in this repository.
