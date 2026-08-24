#!/usr/bin/env python3

import argparse
import json
import re
import sys


class PipelineError(RuntimeError):
    pass


def _load_json(path, context):
    try:
        with open(path, encoding="utf-8") as input_file:
            value = json.load(input_file)
    except (OSError, json.JSONDecodeError) as error:
        raise PipelineError(f"cannot load {context} {path}: {error}") from error
    if not isinstance(value, dict):
        raise PipelineError(f"{context} must be an object")
    return value


def _require_string(mapping, field, context):
    value = mapping.get(field)
    if not isinstance(value, str) or not value:
        raise PipelineError(f"{context}.{field} must be a non-empty string")
    return value


def validate_inputs(discovery, inventory):
    if discovery.get("schema_version") != 1 or inventory.get("schema_version") != 1:
        raise PipelineError("discovery and inventory schema_version must be 1")
    discovered_images = discovery.get("images")
    inventory_images = inventory.get("images")
    if not isinstance(discovered_images, list) or not isinstance(inventory_images, list):
        raise PipelineError("discovery and inventory images must be lists")

    expected_ids = {image["id"] for image in inventory_images if image.get("report_visibility") == "public"}
    discovered_ids = set()
    for index, image in enumerate(discovered_images):
        context = f"discovery.images[{index}]"
        if not isinstance(image, dict):
            raise PipelineError(f"{context} must be an object")
        image_id = _require_string(image, "id", context)
        if not re.fullmatch(r"[a-z0-9][a-z0-9-]{0,62}", image_id):
            raise PipelineError(f"invalid logical image id: {image_id}")
        if image_id in discovered_ids:
            raise PipelineError(f"duplicate discovered image id: {image_id}")
        discovered_ids.add(image_id)
        immutable_image = _require_string(image, "immutable_image", context)
        if not re.fullmatch(r"[^\s@]+@sha256:[0-9a-f]{64}", immutable_image):
            raise PipelineError(f"invalid immutable image reference for {image_id}")
        platform = _require_string(image, "platform", context)
        if not re.fullmatch(r"linux/(amd64|arm64)", platform):
            raise PipelineError(f"unsupported platform for {image_id}: {platform}")
        if image.get("report_visibility") != "public":
            raise PipelineError(f"private image cannot enter the public scan pipeline: {image_id}")

    missing = expected_ids - discovered_ids
    unexpected = discovered_ids - expected_ids
    if missing or unexpected:
        details = []
        if missing:
            details.append("missing " + ", ".join(sorted(missing)))
        if unexpected:
            details.append("unexpected " + ", ".join(sorted(unexpected)))
        raise PipelineError("scan coverage mismatch: " + "; ".join(details))


def build_pipeline(discovery, inventory):
    validate_inputs(discovery, inventory)
    jobs = []
    for image in sorted(discovery["images"], key=lambda entry: entry["id"]):
        jobs.append(
            {
                "name": f"container scan: {image['id']}",
                "image_id": image["id"],
                "immutable_image": image["immutable_image"],
                "platform": image["platform"],
            }
        )
    return jobs


def _quoted(value):
    return json.dumps(value)


def render_pipeline(jobs):
    lines = [
        "include:",
        "  - template: Jobs/Container-Scanning.gitlab-ci.yml",
        "",
        "stages:",
        "  - test",
        "",
        "container_scanning:",
        "  rules:",
        "    - when: never",
    ]
    for job in jobs:
        lines.extend(
            [
                "",
                f"{_quoted(job['name'])}:",
                "  extends: container_scanning",
                "  allow_failure: false",
                "  interruptible: true",
                "  tags:",
                '    - "${OCUDU_RUNNER_TAG}-amd64"',
                "  variables:",
                f"    SCAN_IMAGE_ID: {_quoted(job['image_id'])}",
                f"    CS_IMAGE: {_quoted(job['immutable_image'])}",
                f"    TRIVY_PLATFORM: {_quoted(job['platform'])}",
                '    CS_REGISTRY_USER: "$CI_REGISTRY_USER"',
                '    CS_REGISTRY_PASSWORD: "$CI_REGISTRY_PASSWORD"',
                '    CS_DISABLE_LANGUAGE_VULNERABILITY_SCAN: "false"',
                '    CS_INCLUDE_LICENSES: "true"',
                '    CS_REPORT_OS_EOL: "true"',
                '    CS_SEVERITY_THRESHOLD: "UNKNOWN"',
                '    CS_IGNORE_UNFIXED: "false"',
                '    CS_IGNORE_STATUSES: ""',
                "  script:",
                "    - gtcs scan",
                "    - test -s gl-container-scanning-report.json",
                "    - test -s gl-sbom-report.cdx.json",
                "  artifacts:",
                "    when: always",
                "    reports:",
                "      container_scanning: gl-container-scanning-report.json",
                "      cyclonedx: gl-sbom-report.cdx.json",
                "    paths:",
                "      - gl-container-scanning-report.json",
                "      - gl-sbom-report.cdx.json",
                "  dependencies: []",
                "  rules:",
                "    - when: on_success",
            ]
        )
    return "\n".join(lines) + "\n"


def main():
    parser = argparse.ArgumentParser(description="Generate stable image container scanning jobs")
    parser.add_argument("--discovery", required=True)
    parser.add_argument("--inventory", required=True)
    parser.add_argument("--output", required=True)
    arguments = parser.parse_args()

    try:
        discovery = _load_json(arguments.discovery, "discovery result")
        inventory = _load_json(arguments.inventory, "inventory")
        pipeline = render_pipeline(build_pipeline(discovery, inventory))
        with open(arguments.output, "w", encoding="utf-8") as output_file:
            output_file.write(pipeline)
    except (OSError, PipelineError) as error:
        print(f"scan pipeline generation failed: {error}", file=sys.stderr)
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main())
