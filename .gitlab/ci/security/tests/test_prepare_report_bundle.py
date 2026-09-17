# SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
# SPDX-License-Identifier: BSD-3-Clause-Open-MPI

import hashlib
import json
import pathlib
import sys
import tarfile
import tempfile
import unittest


SECURITY_DIRECTORY = pathlib.Path(__file__).resolve().parents[1]
sys.path.insert(0, str(SECURITY_DIRECTORY))

from prepare_report_bundle import BundleError, create_bundle


class ReportBundleTest(unittest.TestCase):
    def setUp(self):
        self.temporary_directory = tempfile.TemporaryDirectory()
        self.root = pathlib.Path(self.temporary_directory.name)
        self.inventory = self.root / "inventory.json"
        self.scan_results = self.root / "scan-results"
        self.output = self.root / "stable-image-security-reports"
        self.bundle = self.root / "stable-image-security-reports.tar.gz"
        self.environment = self.root / "report-package.env"
        self.image_ids = ["image-avx2", "image-neon"]
        self.inventory.write_text(
            json.dumps(
                {
                    "schema_version": 1,
                    "images": [
                        {"id": image_id, "report_visibility": "public"}
                        for image_id in self.image_ids
                    ],
                }
            ),
            encoding="utf-8",
        )
        for index, image_id in enumerate(self.image_ids, start=1):
            image_directory = self.scan_results / image_id
            image_directory.mkdir(parents=True)
            digest = f"sha256:{index:064x}"
            (image_directory / "image.json").write_text(
                json.dumps(
                    {
                        "schema_version": 1,
                        "id": image_id,
                        "image": f"registry.gitlab.com/ocudu/ocudu/{image_id}:2026-08-24-stable",
                        "tag": "2026-08-24-stable",
                        "digest": digest,
                        "immutable_image": f"registry.gitlab.com/ocudu/ocudu/{image_id}@{digest}",
                        "platform": (
                            "linux/arm64"
                            if image_id.endswith("neon")
                            else "linux/amd64"
                        ),
                        "report_visibility": "public",
                    }
                ),
                encoding="utf-8",
            )
            (image_directory / "gitlab-container-scanning.json").write_text(
                json.dumps(
                    {
                        "version": "15.2.0",
                        "scan": {
                            "analyzer": {
                                "name": "GitLab Container Scanning Analyzer",
                                "version": "8.4.1",
                            },
                            "scanner": {"name": "Trivy", "version": "0.65.0"},
                            "end_time": "2026-08-24T10:05:00",
                        },
                        "vulnerabilities": [],
                    }
                ),
                encoding="utf-8",
            )
            (image_directory / "sbom.cdx.json").write_text(
                json.dumps(
                    {"bomFormat": "CycloneDX", "specVersion": "1.6", "components": []}
                ),
                encoding="utf-8",
            )

    def tearDown(self):
        self.temporary_directory.cleanup()

    def create(self):
        return create_bundle(
            self.inventory,
            self.scan_results,
            self.output,
            self.bundle,
            self.environment,
            "1234",
            "5678",
            generated_at="2026-08-24T10:06:00Z",
        )

    def test_creates_complete_bundle_manifest_checksums_and_environment(self):
        manifest = self.create()
        self.assertEqual("stable-image-security-reports", manifest["package"]["name"])
        self.assertEqual("20260824T100600Z-1234", manifest["package"]["version"])
        self.assertEqual(self.image_ids, [image["id"] for image in manifest["images"]])
        self.assertEqual("8.4.1", manifest["images"][0]["analyzer"]["version"])
        self.assertEqual("0.65.0", manifest["images"][0]["scanner"]["version"])
        self.assertEqual(
            "2026-08-24T10:05:00Z", manifest["images"][0]["scan_timestamp"]
        )
        self.assertTrue(self.bundle.is_file())
        with tarfile.open(self.bundle, "r:gz") as archive:
            members = set(archive.getnames())
        self.assertIn("stable-image-security-reports/manifest.json", members)
        self.assertIn("stable-image-security-reports/SHA256SUMS", members)
        for image_id in self.image_ids:
            self.assertIn(
                f"stable-image-security-reports/{image_id}/gitlab-container-scanning.json",
                members,
            )
            self.assertIn(
                f"stable-image-security-reports/{image_id}/sbom.cdx.json", members
            )
        checksum = hashlib.sha256(self.bundle.read_bytes()).hexdigest()
        self.assertEqual(
            f"{checksum}  stable-image-security-reports.tar.gz\n",
            pathlib.Path(f"{self.bundle}.sha256").read_text(encoding="utf-8"),
        )
        environment = self.environment.read_text(encoding="utf-8")
        self.assertIn("REPORT_PACKAGE_VERSION=20260824T100600Z-1234\n", environment)
        self.assertIn("REPORT_BUNDLE_JOB_ID=5678\n", environment)

    def test_fails_on_missing_image_results(self):
        for path in (self.scan_results / self.image_ids[-1]).iterdir():
            path.unlink()
        (self.scan_results / self.image_ids[-1]).rmdir()
        with self.assertRaisesRegex(BundleError, "report coverage mismatch"):
            self.create()
        self.assertFalse(self.output.exists())

    def test_rejects_private_image_metadata(self):
        metadata_path = self.scan_results / self.image_ids[0] / "image.json"
        metadata = json.loads(metadata_path.read_text(encoding="utf-8"))
        metadata["report_visibility"] = "private"
        metadata_path.write_text(json.dumps(metadata), encoding="utf-8")
        with self.assertRaisesRegex(BundleError, "private image"):
            self.create()

    def test_rejects_missing_analyzer_version(self):
        report_path = (
            self.scan_results / self.image_ids[0] / "gitlab-container-scanning.json"
        )
        report = json.loads(report_path.read_text(encoding="utf-8"))
        del report["scan"]["analyzer"]["version"]
        report_path.write_text(json.dumps(report), encoding="utf-8")
        with self.assertRaisesRegex(BundleError, "version must be a non-empty string"):
            self.create()

    def test_rejects_non_cyclonedx_sbom(self):
        sbom_path = self.scan_results / self.image_ids[0] / "sbom.cdx.json"
        sbom_path.write_text(
            json.dumps({"bomFormat": "SPDX", "specVersion": "2.3"}), encoding="utf-8"
        )
        with self.assertRaisesRegex(BundleError, "is not CycloneDX"):
            self.create()


if __name__ == "__main__":
    unittest.main()
