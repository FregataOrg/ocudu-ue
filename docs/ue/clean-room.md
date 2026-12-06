# UE clean-room policy

These rules apply to all UE contributors, including AI agents, when consulting reference implementations or using
external test tools. See [licensing.md](licensing.md) for the UE license and dependency rules.

A project is restricted unless you have confirmed that it uses a compatible permissive license. Rules 2, 3 and 5, along
with the external test binary rules, apply to every restricted project. This includes projects under GPL, AGPL, LGPL or
the OAI Public License, and code with no stated license. Examples include UERANSIM, srsRAN 4G, srsRAN Project, Open5GS,
Wireshark, pycrate and OAI. If you are unsure, treat the project as restricted and ask the maintainer.

## Rules

1. The 3GPP specification is the source of truth for protocol behaviour. Follow [specs.md](specs.md) when citing it.
2. Read restricted implementations only to resolve how a specific clause is interpreted. Treat srsRAN Project (AGPL-3.0)
   as restricted even where its Software Radio Systems copyright headers match those in OCUDU.
3. Never copy or translate code, comments, identifiers, table layouts or file structure from a restricted project into
   this repository. Do not write code from memory of a restricted implementation.
4. Before coding, record the intended behaviour in your own words as spec interpretation notes. Cite the relevant
   clauses and explain how you resolved any ambiguity. Record the notes in an issue comment or draft pull request, or
   carry them from a research session into a clean implementation session. Write the implementation from the
   specification and those notes.
5. Never paste code from restricted projects into issues, pull requests, commits or prompts stored in this repository.
6. Reuse OCUDU code in this tree or from upstream OCUDU freely under its license.
7. You may consult projects with a confirmed compatible permissive license such as MIT, BSD or Apache-2.0. Verify the
   license for the revision you use. [Issue #15](https://github.com/FregataOrg/ocudu-ue/issues/15) tracks the audit and
   the planned `docs/ue/third-party.md` inventory. Copying from such a project, including translating code (for example,
   from Go to C++), requires attribution and maintainer approval recorded on the pull request. Preserve the original
   copyright notices and SPDX license identifier. Include the original license text, for example
   `LICENSES/Apache-2.0.txt`, and carry forward any required notices, including applicable `NOTICE` content. Use
   `BSD-3-Clause-Open-MPI` only for material already under that license. See [licensing.md](licensing.md) for the
   repository's licensing and annotation rules.

## Pull request requirements

Every UE pull request must include both sections below by name, even if you consulted no external references. Use
`None.` when a section has no entries.

### References consulted

List every external implementation file and related web page you read, including pages opened with web tools and
references you did not use. This includes documentation you read to operate external test tools. Give the project,
revision and file path for source files, and the URL for web pages, so reviewers can locate each reference.

### Spec interpretation notes

Include the notes written before coding, with the relevant specification clauses and the chosen interpretation in your
own words.

## Reviewer checklist

- [ ] Check `References consulted` and compare the pull request against every restricted reference listed. Look for
      copied or translated code, comments, identifiers, table layouts and file structure. Look for unattributed copies
      even if the author reports `None.` under `References consulted`. If you find a match to restricted material,
      escalate it to the maintainer and require a rewrite from the specification in a clean session that has not read
      the reference.

## External test binaries

Run binaries from restricted projects, such as srsUE and Open5GS, only as external test processes. Never link them into
OCUDU UE or vendor them in this repository. Never commit patched builds of restricted tools or publish container images
that bundle their binaries.

You may read a test tool's documentation and CLI options solely to build and run it. Prefer the in-tree
[`docker/open5gs/`](../../docker/open5gs/) setup for Open5GS. Never copy a restricted test tool's configuration files,
documentation or test data, such as hex PDUs and PCAPs, into this repository. You may commit captures you record
yourself with the REUSE annotations described in [licensing.md](licensing.md#new-files-without-inline-headers).
