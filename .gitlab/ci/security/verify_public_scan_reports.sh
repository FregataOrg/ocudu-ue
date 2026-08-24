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

for variable in CI_API_V4_URL CI_PROJECT_ID REPORT_PACKAGE_NAME REPORT_PACKAGE_VERSION REPORT_BUNDLE_FILENAME \
  REPORT_BUNDLE_JOB_ID; do
  require_variable "${variable}"
done

bundle=${REPORT_BUNDLE_FILENAME}
bundle_checksum="${bundle}.sha256"
bundle_signature="${bundle}.sig"
package_url="${CI_API_V4_URL}/projects/${CI_PROJECT_ID}/packages/generic/${REPORT_PACKAGE_NAME}/${REPORT_PACKAGE_VERSION}"
artifact_url="${CI_API_V4_URL}/projects/${CI_PROJECT_ID}/jobs/${REPORT_BUNDLE_JOB_ID}/artifacts/${bundle}"

mkdir anonymous-package anonymous-artifact
for file in "${bundle}" "${bundle_checksum}" "${bundle_signature}" cosign.pub; do
  curl --fail --silent --show-error --location --output "anonymous-package/${file}" "${package_url}/${file}"
done
(
  cd anonymous-package
  sha256sum --check "${bundle_checksum}"
  cosign verify-blob --insecure-ignore-tlog --key cosign.pub --signature "${bundle_signature}" "${bundle}"
)

cp "anonymous-package/${bundle_checksum}" "anonymous-package/${bundle_signature}" \
  "anonymous-package/cosign.pub" anonymous-artifact/
curl --fail --silent --show-error --location --output "anonymous-artifact/${bundle}" "${artifact_url}"
(
  cd anonymous-artifact
  sha256sum --check "${bundle_checksum}"
  cosign verify-blob --insecure-ignore-tlog --key cosign.pub --signature "${bundle_signature}" "${bundle}"
)

echo "Anonymous package and artifact downloads verified"
