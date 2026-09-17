# Container security reports

OCUDU scans every inventoried public stable container image with GitLab Container Scanning. The scans
provide two views of the same scheduled result:

- GitLab ingests the vulnerability findings into the project and group security views.
- Public artifacts and signed report packages provide the underlying reports to users who cannot access
  the GitLab security views.

Container vulnerabilities are informational. A vulnerability at any severity, including Critical, never
blocks an image build, promotion, or publication. A scan, coverage, authentication, signing, attestation,
or publication error fails the later security pipeline so that an incomplete report is visible without
affecting an already-published image.

## Dashboard access and cadence

The [OCUDU group security dashboard](https://gitlab.com/groups/ocudu/-/security/dashboard) and the
[project vulnerability report](https://gitlab.com/ocudu/ocudu/-/security/vulnerability_report) require
the GitLab Security Manager or Developer role or higher. Repository visibility does not make these views
anonymous. GitLab documents the current permissions in its
[security dashboard prerequisites](https://docs.gitlab.com/user/application_security/security_dashboard/#prerequisites)
and [vulnerability report prerequisites](https://docs.gitlab.com/user/application_security/vulnerability_report/#view-the-vulnerability-report).

The default-branch Nightly schedule discovers the newest matching stable tag, resolves it to an immutable
digest, and scans that digest. The existing Nightly schedule runs on weekdays. A maintainer can also start
a default-branch pipeline with the `scan-stable-images` input set to `true`. GitLab updates its security
views after the default-branch scan pipeline completes successfully.

## Anonymous downloads

The aggregate artifact and every per-image scan artifact have `access: all`. They expire after 30 days,
and GitLab preserves the latest successful artifact according to the project setting. To download the
current signed aggregate artifact without a GitLab account:

1. Open the latest successful Nightly pipeline in the public
   [pipeline list](https://gitlab.com/ocudu/ocudu/-/pipelines).
2. Open the `trigger stable image scans` child pipeline and find the
   `publish signed stable image reports` job.
3. Download its artifact archive from the job page, or copy its numeric job ID and use:

```bash
curl --fail --location --output stable-image-security-report-artifacts.zip \
  "https://gitlab.com/api/v4/projects/ocudu%2Focudu/jobs/<publish-job-id>/artifacts"
```

No token or authentication header is required. The pipeline itself makes an anonymous artifact request
and fails if it cannot download and verify the bundle.

Versioned bundles are retained in the public
[Generic Package Registry](https://gitlab.com/ocudu/ocudu/-/packages). Package versions use the UTC scan
timestamp followed by the child pipeline ID, for example `20260824T100600Z-1234`. Download all four files
for a version as follows:

```bash
VERSION=20260824T100600Z-1234
BASE_URL="https://gitlab.com/api/v4/projects/ocudu%2Focudu/packages/generic/stable-image-security-reports/${VERSION}"

curl --fail --location --remote-name "${BASE_URL}/stable-image-security-reports.tar.gz"
curl --fail --location --remote-name "${BASE_URL}/stable-image-security-reports.tar.gz.sha256"
curl --fail --location --remote-name "${BASE_URL}/stable-image-security-reports.tar.gz.sig"
curl --fail --location --remote-name "${BASE_URL}/cosign.pub"
```

These requests are anonymous. Each successful package is retained for 365 days. The cleanup job uses the
package `created_at` timestamp and deletes only packages named `stable-image-security-reports` that are
strictly older than 365 days. It does not delete container images, CI artifacts, other packages, or GitLab
vulnerability records.

## Bundle contents

The compressed bundle has this layout:

```text
stable-image-security-reports/
├── manifest.json
├── SHA256SUMS
└── <logical-image-id>/
    ├── gitlab-container-scanning.json
    ├── image.json
    └── sbom.cdx.json
```

`manifest.json` maps every logical image ID to its stable tag, immutable image digest, platform, analyzer
and Trivy scanner versions, scan timestamp, and report paths. `image.json` repeats this information beside
each image's reports. `SHA256SUMS` covers the manifest and every per-image file.

`gitlab-container-scanning.json` is a GitLab Secure report produced by GitLab's Trivy-backed container
scanning analyzer. Trivy performs the vulnerability detection, but the analyzer converts the findings to
GitLab's ingestion schema. The file is therefore not the native JSON produced by `trivy --format json` and
should be consumed with the [GitLab container scanning report schema](https://gitlab.com/gitlab-org/security-products/security-report-schemas/-/blob/master/dist/container-scanning-report-format.json).
No second vulnerability scan is run to create native Trivy JSON.

`sbom.cdx.json` is the corresponding CycloneDX SBOM. Scans include operating-system and language-package
vulnerabilities, fixed and unfixed findings at every severity, SPDX license information, and operating
system end-of-life detection. No vulnerability allowlist is applied.

## Verify a bundle and its attestations

Install [Cosign](https://docs.sigstore.dev/cosign/system_config/installation/) and verify the downloaded
bundle before extracting it:

```bash
sha256sum --check stable-image-security-reports.tar.gz.sha256
cosign verify-blob \
  --insecure-ignore-tlog \
  --key cosign.pub \
  --signature stable-image-security-reports.tar.gz.sig \
  stable-image-security-reports.tar.gz

tar --extract --gzip --file stable-image-security-reports.tar.gz
(cd stable-image-security-reports && sha256sum --check SHA256SUMS)
```

The same protected Cosign key attaches the GitLab vulnerability report and CycloneDX SBOM to every
immutable public image digest. Copy `immutable_image` from `manifest.json` and verify both attestations:

```bash
IMAGE="registry.gitlab.com/ocudu/ocudu/<repository>@sha256:<digest>"

cosign verify-attestation --insecure-ignore-tlog --key cosign.pub --type vuln "${IMAGE}"
cosign verify-attestation --insecure-ignore-tlog --key cosign.pub --type cyclonedx "${IMAGE}"
```

Verification by digest ensures the reports are associated with the exact scanned image rather than a
mutable tag. The signatures use the protected OCUDU key and deliberately omit transparency-log upload;
`--insecure-ignore-tlog` disables only the transparency-log check, while `--key cosign.pub` still verifies
the cryptographic signature.

## Vulnerability triage

Findings are reviewed manually; this workflow does not enforce security policies or automatically dismiss
or resolve vulnerabilities. Maintainers should:

1. Filter the vulnerability report by Container Scanning, severity, image, and scanner.
2. Confirm whether the affected operating-system or language package is present and reachable in the
   published image.
3. Create or link an issue for an actionable finding and document any dismissal reason for findings that
   are not applicable.
4. Update the base image, package, or application dependency, then publish a new stable image.
5. Confirm the next completed default-branch scan no longer detects the finding.

Users with the Developer role can view findings and create issues from them. Changing vulnerability state
or managing findings requires the Security Manager, Maintainer, Owner, or an appropriate custom role. A
finding remains informational throughout this process and never rejects image publication.

## Scope and inventory maintenance

The current inventory is `.gitlab/ci/security/stable-images.json`. It contains the 30 public stable
variants that exist today: six legacy repositories and AVX2, AVX512, and NEON variants across eight
component repositories. Discovery deliberately fails when a configured variant is missing, two entries
match the same image, or a new stable variant has no inventory entry.

To add a public image built or referenced by `ocudu`, `ocudu_helm`, or `ocudu_operator`:

1. Assign a stable logical ID and confirm the image and its vulnerability information may be public.
2. Add an inventory entry with its source, exact repository pattern, stable-tag pattern, platform,
   variant, and `report_visibility: public`.
3. Add or update discovery fixtures and the expected inventory count.
4. Generate the child pipeline and confirm it contains exactly one digest-based scan job for the entry.
5. Run a manual default-branch pipeline with `scan-stable-images: true` before relying on the schedule.

This process can cover future Grafana, Telegraf, InfluxDB, Helm, operator, or other supporting images. A
new registry type or externally authenticated registry also requires a discovery client and protected
credentials; it must not be represented as an existing GitLab registry source.

Private UBI and private Docker Hub images, their reports, and their attestations are explicitly excluded
from this public workflow. UBI images continue through the Red Hat ecosystem checks. Never change a private
entry to public merely to include it in the OCUDU dashboard or report package.
