#!/usr/bin/env bash

# SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
# SPDX-License-Identifier: BSD-3-Clause-Open-MPI

set -euo pipefail

require_variable() {
  local name=$1
  if [ -z "${!name:-}" ]; then
    echo "Required variable is not set: ${name}" >&2
    exit 1
  fi
}

for variable in CI_API_V4_URL CI_PROJECT_ID CI_JOB_TOKEN CI_REGISTRY CI_REGISTRY_USER CI_REGISTRY_PASSWORD \
  CI_COMMIT_REF_PROTECTED COSIGN_PRIVATE_KEY_B64 COSIGN_PASSWORD REPORT_PACKAGE_NAME REPORT_PACKAGE_VERSION \
  REPORT_BUNDLE_FILENAME; do
  require_variable "${variable}"
done

if [ "${CI_COMMIT_REF_PROTECTED}" != "true" ]; then
  echo "Signed security reports may only be published from a protected ref" >&2
  exit 1
fi

bundle=${REPORT_BUNDLE_FILENAME}
bundle_checksum="${bundle}.sha256"
bundle_signature="${bundle}.sig"
report_directory=stable-image-security-reports
manifest="${report_directory}/manifest.json"
private_key=$(mktemp)
attestation_plan=$(mktemp)
public_key=cosign.pub
trap 'rm -f "${private_key}" "${attestation_plan}"' EXIT

for file in "${bundle}" "${bundle_checksum}" "${manifest}"; do
  if [ ! -s "${file}" ]; then
    echo "Required report bundle file is missing or empty: ${file}" >&2
    exit 1
  fi
done

sha256sum --check "${bundle_checksum}"

install -m 600 /dev/null "${private_key}"
printf '%s' "${COSIGN_PRIVATE_KEY_B64}" | base64 --decode > "${private_key}"
cosign public-key --key "${private_key}" > "${public_key}"
cosign sign-blob --key "${private_key}" --tlog-upload=false --output-signature "${bundle_signature}" "${bundle}"
cosign verify-blob --insecure-ignore-tlog --key "${public_key}" --signature "${bundle_signature}" "${bundle}"

printf '%s' "${CI_REGISTRY_PASSWORD}" | docker login "${CI_REGISTRY}" \
  --username "${CI_REGISTRY_USER}" --password-stdin

expected_attestations=$(jq --exit-status --raw-output '.images | length | select(. > 0)' "${manifest}")
jq --exit-status --raw-output \
  '.images[] | [.id, .immutable_image, .reports.gitlab_container_scanning, .reports.cyclonedx] | @tsv' \
  "${manifest}" > "${attestation_plan}"
actual_attestations=$(wc -l < "${attestation_plan}")
if [ "${actual_attestations}" -ne "${expected_attestations}" ]; then
  echo "Manifest attestation coverage is incomplete" >&2
  exit 1
fi

while IFS=$'\t' read -r image_id immutable_image vulnerability_report sbom; do
  if [ -z "${image_id}" ] || [ -z "${immutable_image}" ] || [ -z "${vulnerability_report}" ] || [ -z "${sbom}" ]; then
    echo "Manifest contains incomplete image report metadata" >&2
    exit 1
  fi
  for report in "${report_directory}/${vulnerability_report}" "${report_directory}/${sbom}"; do
    if [ ! -s "${report}" ]; then
      echo "Manifest report is missing or empty: ${report}" >&2
      exit 1
    fi
  done

  echo "Attesting GitLab vulnerability report for ${image_id} at ${immutable_image}"
  cosign attest --key "${private_key}" --tlog-upload=false --type vuln \
    --predicate "${report_directory}/${vulnerability_report}" "${immutable_image}"
  echo "Attesting CycloneDX SBOM for ${image_id} at ${immutable_image}"
  cosign attest --key "${private_key}" --tlog-upload=false --type cyclonedx \
    --predicate "${report_directory}/${sbom}" "${immutable_image}"
  cosign verify-attestation --insecure-ignore-tlog --key "${public_key}" --type vuln "${immutable_image}" >/dev/null
  cosign verify-attestation --insecure-ignore-tlog --key "${public_key}" --type cyclonedx \
    "${immutable_image}" >/dev/null
done < "${attestation_plan}"

package_url="${CI_API_V4_URL}/projects/${CI_PROJECT_ID}/packages/generic/${REPORT_PACKAGE_NAME}/${REPORT_PACKAGE_VERSION}"
for file in "${bundle}" "${bundle_checksum}" "${bundle_signature}" "${public_key}"; do
  echo "Publishing ${file} to ${REPORT_PACKAGE_NAME} ${REPORT_PACKAGE_VERSION}"
  curl --fail --silent --show-error --location --header "JOB-TOKEN: ${CI_JOB_TOKEN}" \
    --upload-file "${file}" "${package_url}/${file}"
done
