# UE specifications

The specification documents (3GPP/ETSI, GSMA, MBIM, SCF) are kept in the private repository `FregataOrg/ocudu-ue-specs`,
because their redistribution is restricted. This repository holds only the index
(`docs/ue/planning/spec_master_index/index.csv`). Access is granted to the maintainers and to the agent integrations.

## Getting the documents

Clone next to this repository; scripts and instructions assume `../ocudu-ue-specs`:

```sh
git clone --depth 1 https://github.com/FregataOrg/ocudu-ue-specs ../ocudu-ue-specs
```

The clone is about 300 MB. Do not clone it inside this repository.

## Searching

`text/` holds a text extraction of every document with the same path plus `.txt`:

```sh
grep -rn "RRCSetupRequest ::=" ../ocudu-ue-specs/text/01_3GPP/
awk -v RS='\f' '/RRCSetupRequest ::=/ {print "page " NR}' ../ocudu-ue-specs/text/01_3GPP/3G-20_TS38.331_v18.8.0.pdf.txt
```

See `README.md` and `AGENTS.md` in that repository for the layout and rules.

## Rules

- Cite clauses (`TS 38.331 §5.3.3`, `TS 24.501 §5.4.1.3`) in code comments, issues and pull requests. Quote at most a
  sentence; never copy documents, tables or ASN.1 beyond what the ASN.1 headers in `include/ocudu/asn1/` already hold.
- The versions in the index are the baseline (Rel-18; TS 38.331 v18.8.0 to match the ASN.1 code). A newer version is
  adopted only through an issue.
- If the specifications are not available (no access), say so in the pull request instead of citing from memory.
