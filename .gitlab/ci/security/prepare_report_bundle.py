#!/usr/bin/env python3

# SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
# SPDX-License-Identifier: BSD-3-Clause-Open-MPI

import argparse
import datetime
import hashlib
import json
import pathlib
import re
import shutil
import sys
import tarfile


PACKAGE_NAME = "stable-image-security-reports"
REPORT_FILES = {
    "gitlab_container_scanning": "gitlab-container-scanning.json",
    "cyclonedx": "sbom.cdx.json",
}


class BundleError(RuntimeError):
    pass


def _load_json(path, context):
    try:
        with path.open(encoding="utf-8") as input_file:
            value = json.load(input_file)
    except (OSError, json.JSONDecodeError) as error:
        raise BundleError(f"cannot load {context} {path}: {error}") from error
    if not isinstance(value, dict):
        raise BundleError(f"{context} must be an object: {path}")
    return value


def _require_string(mapping, field, context):
    value = mapping.get(field)
    if not isinstance(value, str) or not value:
        raise BundleError(f"{context}.{field} must be a non-empty string")
    return value


def _parse_timestamp(value, context, assume_utc=False):
    if not isinstance(value, str):
        raise BundleError(f"{context} must be a timestamp string")
    try:
        timestamp = datetime.datetime.fromisoformat(value.replace("Z", "+00:00"))
    except ValueError as error:
        raise BundleError(f"{context} is not a valid timestamp: {value}") from error
    if timestamp.tzinfo is None:
        if not assume_utc:
            raise BundleError(f"{context} must include a timezone")
        timestamp = timestamp.replace(tzinfo=datetime.timezone.utc)
    return timestamp.astimezone(datetime.timezone.utc)


def _expected_image_ids(inventory):
    if inventory.get("schema_version") != 1 or not isinstance(
        inventory.get("images"), list
    ):
        raise BundleError(
            "inventory schema_version must be 1 and images must be a list"
        )
    image_ids = []
    for index, image in enumerate(inventory["images"]):
        if not isinstance(image, dict):
            raise BundleError(f"inventory.images[{index}] must be an object")
        image_id = _require_string(image, "id", f"inventory.images[{index}]")
        if image.get("report_visibility") == "public":
            image_ids.append(image_id)
    if len(image_ids) != len(set(image_ids)):
        raise BundleError("inventory contains duplicate public image ids")
    if not image_ids:
        raise BundleError("inventory contains no public images")
    return set(image_ids)


def _validate_metadata(metadata, image_id):
    context = f"metadata for {image_id}"
    if metadata.get("schema_version") != 1:
        raise BundleError(f"{context} schema_version must be 1")
    if _require_string(metadata, "id", context) != image_id:
        raise BundleError(f"{context} id does not match its directory")
    if metadata.get("report_visibility") != "public":
        raise BundleError(
            f"private image cannot enter the public report bundle: {image_id}"
        )
    image = _require_string(metadata, "image", context)
    tag = _require_string(metadata, "tag", context)
    digest = _require_string(metadata, "digest", context)
    immutable_image = _require_string(metadata, "immutable_image", context)
    platform = _require_string(metadata, "platform", context)
    if not re.fullmatch(r"sha256:[0-9a-f]{64}", digest):
        raise BundleError(f"invalid image digest for {image_id}")
    if not re.fullmatch(r"[^\s@]+@sha256:[0-9a-f]{64}", immutable_image):
        raise BundleError(f"invalid immutable image reference for {image_id}")
    if not immutable_image.endswith(f"@{digest}"):
        raise BundleError(f"immutable image digest mismatch for {image_id}")
    if ":" not in image or image.rsplit(":", 1)[1] != tag:
        raise BundleError(f"mutable image tag mismatch for {image_id}")
    if not re.fullmatch(r"linux/(amd64|arm64)", platform):
        raise BundleError(f"unsupported platform for {image_id}: {platform}")


def _scan_details(report, image_id):
    scan = report.get("scan")
    if not isinstance(scan, dict):
        raise BundleError(f"GitLab report for {image_id} has no scan object")
    analyzer = scan.get("analyzer")
    if not isinstance(analyzer, dict):
        raise BundleError(f"GitLab report for {image_id} has no analyzer object")
    scanner = scan.get("scanner")
    if not isinstance(scanner, dict):
        raise BundleError(f"GitLab report for {image_id} has no scanner object")
    analyzer_name = _require_string(analyzer, "name", f"GitLab analyzer for {image_id}")
    analyzer_version = _require_string(
        analyzer, "version", f"GitLab analyzer for {image_id}"
    )
    scanner_name = _require_string(scanner, "name", f"GitLab scanner for {image_id}")
    scanner_version = _require_string(
        scanner, "version", f"GitLab scanner for {image_id}"
    )
    scan_timestamp = _require_string(scan, "end_time", f"GitLab scan for {image_id}")
    normalized_timestamp = (
        _parse_timestamp(
            scan_timestamp, f"GitLab scan end_time for {image_id}", assume_utc=True
        )
        .isoformat()
        .replace("+00:00", "Z")
    )
    return (
        analyzer_name,
        analyzer_version,
        scanner_name,
        scanner_version,
        normalized_timestamp,
    )


def _validate_cyclonedx(sbom, image_id):
    if sbom.get("bomFormat") != "CycloneDX":
        raise BundleError(f"SBOM for {image_id} is not CycloneDX")
    _require_string(sbom, "specVersion", f"CycloneDX SBOM for {image_id}")


def collect_reports(inventory, scan_results):
    expected_ids = _expected_image_ids(inventory)
    if not scan_results.is_dir():
        raise BundleError(f"scan results directory does not exist: {scan_results}")
    actual_ids = {path.name for path in scan_results.iterdir() if path.is_dir()}
    missing = expected_ids - actual_ids
    unexpected = actual_ids - expected_ids
    if missing or unexpected:
        details = []
        if missing:
            details.append("missing " + ", ".join(sorted(missing)))
        if unexpected:
            details.append("unexpected " + ", ".join(sorted(unexpected)))
        raise BundleError("report coverage mismatch: " + "; ".join(details))

    reports = []
    for image_id in sorted(expected_ids):
        source = scan_results / image_id
        metadata_path = source / "image.json"
        vulnerability_path = source / REPORT_FILES["gitlab_container_scanning"]
        sbom_path = source / REPORT_FILES["cyclonedx"]
        metadata = _load_json(metadata_path, "image metadata")
        vulnerability_report = _load_json(
            vulnerability_path, "GitLab container scanning report"
        )
        sbom = _load_json(sbom_path, "CycloneDX SBOM")
        _validate_metadata(metadata, image_id)
        (
            analyzer_name,
            analyzer_version,
            scanner_name,
            scanner_version,
            scan_timestamp,
        ) = _scan_details(vulnerability_report, image_id)
        _validate_cyclonedx(sbom, image_id)
        reports.append(
            {
                "id": image_id,
                "metadata": metadata,
                "source": source,
                "analyzer_name": analyzer_name,
                "analyzer_version": analyzer_version,
                "scanner_name": scanner_name,
                "scanner_version": scanner_version,
                "scan_timestamp": scan_timestamp,
            }
        )
    return reports


def _sha256(path):
    digest = hashlib.sha256()
    with path.open("rb") as input_file:
        for chunk in iter(lambda: input_file.read(1024 * 1024), b""):
            digest.update(chunk)
    return digest.hexdigest()


def _utc_now():
    return datetime.datetime.now(datetime.timezone.utc).replace(microsecond=0)


def create_bundle(
    inventory_path,
    scan_results,
    output_directory,
    bundle_path,
    environment_path,
    pipeline_id,
    bundle_job_id,
    generated_at=None,
):
    if not re.fullmatch(r"[1-9][0-9]*", str(pipeline_id)):
        raise BundleError("pipeline id must be a positive integer")
    if not re.fullmatch(r"[1-9][0-9]*", str(bundle_job_id)):
        raise BundleError("bundle job id must be a positive integer")
    timestamp = (
        _utc_now()
        if generated_at is None
        else _parse_timestamp(generated_at, "bundle timestamp")
    )
    version = f"{timestamp.strftime('%Y%m%dT%H%M%SZ')}-{pipeline_id}"
    inventory = _load_json(inventory_path, "inventory")
    reports = collect_reports(inventory, scan_results)
    if output_directory.exists() or bundle_path.exists():
        raise BundleError("bundle output already exists")

    output_directory.mkdir(parents=True)
    manifest_images = []
    for report in reports:
        image_id = report["id"]
        destination = output_directory / image_id
        destination.mkdir()
        for filename in REPORT_FILES.values():
            shutil.copyfile(report["source"] / filename, destination / filename)
        metadata = dict(report["metadata"])
        metadata["analyzer"] = {
            "name": report["analyzer_name"],
            "version": report["analyzer_version"],
        }
        metadata["scanner"] = {
            "name": report["scanner_name"],
            "version": report["scanner_version"],
        }
        metadata["scan_timestamp"] = report["scan_timestamp"]
        with (destination / "image.json").open("w", encoding="utf-8") as metadata_file:
            json.dump(metadata, metadata_file, indent=2, sort_keys=True)
            metadata_file.write("\n")
        manifest_images.append(
            {
                "id": image_id,
                "image": metadata["image"],
                "tag": metadata["tag"],
                "digest": metadata["digest"],
                "immutable_image": metadata["immutable_image"],
                "platform": metadata["platform"],
                "analyzer": metadata["analyzer"],
                "scanner": metadata["scanner"],
                "scan_timestamp": metadata["scan_timestamp"],
                "reports": {
                    report_type: f"{image_id}/{filename}"
                    for report_type, filename in REPORT_FILES.items()
                },
            }
        )

    manifest = {
        "schema_version": 1,
        "package": {"name": PACKAGE_NAME, "version": version},
        "generated_at": timestamp.isoformat().replace("+00:00", "Z"),
        "pipeline_id": str(pipeline_id),
        "images": manifest_images,
    }
    manifest_path = output_directory / "manifest.json"
    with manifest_path.open("w", encoding="utf-8") as manifest_file:
        json.dump(manifest, manifest_file, indent=2, sort_keys=True)
        manifest_file.write("\n")

    checksum_path = output_directory / "SHA256SUMS"
    files_to_hash = sorted(
        path for path in output_directory.rglob("*") if path.is_file()
    )
    with checksum_path.open("w", encoding="utf-8") as checksum_file:
        for path in files_to_hash:
            checksum_file.write(
                f"{_sha256(path)}  {path.relative_to(output_directory).as_posix()}\n"
            )

    with tarfile.open(bundle_path, "w:gz") as archive:
        archive.add(output_directory, arcname=output_directory.name)
    bundle_checksum_path = pathlib.Path(f"{bundle_path}.sha256")
    bundle_checksum_path.write_text(
        f"{_sha256(bundle_path)}  {bundle_path.name}\n", encoding="utf-8"
    )
    environment_path.write_text(
        "\n".join(
            [
                f"REPORT_PACKAGE_NAME={PACKAGE_NAME}",
                f"REPORT_PACKAGE_VERSION={version}",
                f"REPORT_BUNDLE_FILENAME={bundle_path.name}",
                f"REPORT_BUNDLE_JOB_ID={bundle_job_id}",
            ]
        )
        + "\n",
        encoding="utf-8",
    )
    return manifest


def main():
    parser = argparse.ArgumentParser(
        description="Prepare a complete stable-image security report bundle"
    )
    parser.add_argument("--inventory", type=pathlib.Path, required=True)
    parser.add_argument("--scan-results", type=pathlib.Path, required=True)
    parser.add_argument("--output-directory", type=pathlib.Path, required=True)
    parser.add_argument("--bundle", type=pathlib.Path, required=True)
    parser.add_argument("--environment", type=pathlib.Path, required=True)
    parser.add_argument("--pipeline-id", required=True)
    parser.add_argument("--bundle-job-id", required=True)
    arguments = parser.parse_args()
    try:
        create_bundle(
            arguments.inventory,
            arguments.scan_results,
            arguments.output_directory,
            arguments.bundle,
            arguments.environment,
            arguments.pipeline_id,
            arguments.bundle_job_id,
        )
    except (BundleError, OSError, tarfile.TarError) as error:
        print(f"report bundle preparation failed: {error}", file=sys.stderr)
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main())
