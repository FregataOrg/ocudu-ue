# UE specifications

The specification documents (3GPP/ETSI, GSMA, MBIM, SCF) are kept in the private repository `FregataOrg/ocudu-ue-specs`,
because their redistribution is restricted. This repository holds a download snapshot in the
[public index](planning/spec_master_index/index.csv), with the official download URL of each document. Access is granted
to the maintainers and to the agent integrations.

## Versions

The [specification baseline](spec-baseline.md) records the Release 18 versions and the TS 38.331 v18.8.0 pin that
matches OCUDU's generated RRC ASN.1. A different version is adopted only through an issue.

## Getting the documents

Clone next to this repository; scripts and instructions assume `../ocudu-ue-specs`:

```sh
git clone --depth 1 https://github.com/FregataOrg/ocudu-ue-specs ../ocudu-ue-specs
```

The clone is several hundred MB. Do not clone it inside this repository.

## Searching

The private repository commits text extracts under `text/`. PDF and DOCX extracts append `.txt` to the source path. XLSX
workbooks produce one `<sheet>.csv` per sheet under a directory named for the workbook without the `.xlsx` extension.
PDF extracts separate pages with form feeds and include clause bodies beyond the table of contents, including in TS
38.133, TS 38.331, TS 24.501, TS 23.502, TS 38.523-1 and TS 38.533.

```sh
grep -rn "RRCSetupRequest ::=" ../ocudu-ue-specs/text/01_3GPP/
awk -v RS='\f' '/RRCSetupRequest ::=/ {print "page " NR}' ../ocudu-ue-specs/text/01_3GPP/3G-20_TS38.331_v18.8.0.pdf.txt
```

Use the original PDF for equations, figures and complex tables. Use the original DOCX or XLSX when layout or workbook
context matters. See `README.md` in the private repository for its layout.

## Citing and quoting

These rules apply to everything in this public repository (code, comments, documents, tests) and to issues and pull
requests.

- Cite the document, and the clause or table: `TS 38.331 §5.3.3`, `TS 37.324 §5.2.1`, `TS 38.213 Table 4.1-1`. Add the
  version when it differs from the baseline (`TS 24.501 v18.13.0 §5.4.1.3`).
- Describe requirements in your own words. Identifiers are used verbatim: message, IE, field, timer and cause names, and
  constant values (`sdap-HeaderUL`, `T300`, `#3 Illegal UE`).
- Do not quote specification prose in code, comments or documents. In an issue or pull request discussion, quote at most
  one sentence, with its clause, when the exact wording decides an interpretation.
- Do not copy tables, figures, procedure text or ASN.1 modules. The ASN.1 code in `include/ocudu/asn1/` comes from
  upstream OCUDU; do not add ASN.1 text to it by hand.
- Test data published in a specification for that purpose (for example the test sets of TS 35.207 and TS 35.208) may be
  used as test vectors; cite the clause next to the data.
- If the specifications are not available to you, say so in the pull request instead of citing from memory.
