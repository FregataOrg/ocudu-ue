# SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
# SPDX-License-Identifier: BSD-3-Clause-Open-MPI

import copy
import pathlib
import sys
import unittest


SECURITY_DIRECTORY = pathlib.Path(__file__).resolve().parents[1]
sys.path.insert(0, str(SECURITY_DIRECTORY))

from discover_stable_images import load_inventory
from generate_scan_pipeline import PipelineError, build_pipeline, render_pipeline


class ScanPipelineGenerationTest(unittest.TestCase):
    def setUp(self):
        self.inventory = load_inventory(SECURITY_DIRECTORY / "stable-images.json")
        self.discovery = {
            "schema_version": 1,
            "generated_at": "2026-08-24T00:00:00+00:00",
            "images": [
                {
                    "id": image["id"],
                    "image": f"registry.gitlab.com/ocudu/ocudu/{image['id']}:2026-08-24-stable",
                    "tag": "2026-08-24-stable",
                    "digest": f"sha256:{index + 1:064x}",
                    "immutable_image": (
                        f"registry.gitlab.com/ocudu/ocudu/{image['id']}@sha256:{index + 1:064x}"
                    ),
                    "platform": image["platform"],
                    "report_visibility": image["report_visibility"],
                }
                for index, image in enumerate(self.inventory["images"])
            ],
        }

    def test_generates_one_scan_job_for_every_public_image(self):
        jobs = build_pipeline(self.discovery, self.inventory)
        pipeline = render_pipeline(jobs)
        self.assertEqual(30, len(jobs))
        self.assertEqual(30, pipeline.count("  extends: container_scanning\n"))
        for image in self.discovery["images"]:
            self.assertIn(f'"container scan: {image["id"]}":', pipeline)
            self.assertIn(image["immutable_image"], pipeline)

    def test_declares_gitlab_and_cyclonedx_reports(self):
        pipeline = render_pipeline(build_pipeline(self.discovery, self.inventory))
        self.assertEqual(
            30, pipeline.count("container_scanning: gl-container-scanning-report.json")
        )
        self.assertEqual(30, pipeline.count("cyclonedx: gl-sbom-report.cdx.json"))
        self.assertEqual(
            30, pipeline.count("    - test -s gl-container-scanning-report.json")
        )
        self.assertEqual(30, pipeline.count("    - test -s gl-sbom-report.cdx.json"))
        self.assertEqual(32, pipeline.count("    access: all"))
        self.assertEqual(32, pipeline.count("    expire_in: 30 days"))

    def test_reports_all_findings_without_a_vulnerability_gate(self):
        pipeline = render_pipeline(build_pipeline(self.discovery, self.inventory))
        self.assertIn('CS_SEVERITY_THRESHOLD: "UNKNOWN"', pipeline)
        self.assertIn('CS_IGNORE_UNFIXED: "false"', pipeline)
        self.assertIn('CS_IGNORE_STATUSES: ""', pipeline)
        self.assertNotIn("--exit-code", pipeline)
        self.assertNotIn("allow_failure: true", pipeline)

    def test_enables_language_licenses_and_os_eol(self):
        pipeline = render_pipeline(build_pipeline(self.discovery, self.inventory))
        self.assertIn('CS_DISABLE_LANGUAGE_VULNERABILITY_SCAN: "false"', pipeline)
        self.assertIn('CS_INCLUDE_LICENSES: "true"', pipeline)
        self.assertIn('CS_REPORT_OS_EOL: "true"', pipeline)
        self.assertIn('TRIVY_PLATFORM: "linux/arm64"', pipeline)

    def test_aggregates_signs_attests_and_verifies_public_downloads(self):
        pipeline = render_pipeline(build_pipeline(self.discovery, self.inventory))
        self.assertIn('"prepare stable image report bundle":', pipeline)
        self.assertIn('"publish signed stable image reports":', pipeline)
        self.assertIn('"verify public stable image reports":', pipeline)
        self.assertIn("prepare_report_bundle.py", pipeline)
        self.assertIn("publish_scan_reports.sh", pipeline)
        self.assertIn("verify_public_scan_reports.sh", pipeline)
        self.assertEqual(30, pipeline.count("      artifacts: true\n") - 3)
        self.assertIn("dotenv: report-package.env", pipeline)

        publication_script = (SECURITY_DIRECTORY / "publish_scan_reports.sh").read_text(
            encoding="utf-8"
        )
        public_verification_script = (
            SECURITY_DIRECTORY / "verify_public_scan_reports.sh"
        ).read_text(encoding="utf-8")
        self.assertIn("cosign sign-blob", publication_script)
        self.assertEqual(3, publication_script.count("--insecure-ignore-tlog"))
        self.assertEqual(2, public_verification_script.count("--insecure-ignore-tlog"))

    def test_fails_on_incomplete_coverage(self):
        discovery = copy.deepcopy(self.discovery)
        discovery["images"].pop()
        with self.assertRaisesRegex(PipelineError, "scan coverage mismatch"):
            build_pipeline(discovery, self.inventory)

    def test_rejects_private_images(self):
        discovery = copy.deepcopy(self.discovery)
        discovery["images"][0]["report_visibility"] = "private"
        with self.assertRaisesRegex(PipelineError, "private image"):
            build_pipeline(discovery, self.inventory)

    def test_rejects_mutable_image_reference(self):
        discovery = copy.deepcopy(self.discovery)
        discovery["images"][0][
            "immutable_image"
        ] = "registry.gitlab.com/ocudu/ocudu/image:stable"
        with self.assertRaisesRegex(PipelineError, "invalid immutable image reference"):
            build_pipeline(discovery, self.inventory)


if __name__ == "__main__":
    unittest.main()
