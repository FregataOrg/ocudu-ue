#!/usr/bin/env python3

# SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
# SPDX-License-Identifier: BSD-3-Clause-Open-MPI

import argparse
import datetime
import json
import os
import re
import sys
import urllib.error
import urllib.parse
import urllib.request


PACKAGE_NAME = "stable-image-security-reports"
RETENTION_DAYS = 365


class CleanupError(RuntimeError):
    pass


def _parse_timestamp(value, context):
    if not isinstance(value, str):
        raise CleanupError(f"{context} must be a timestamp string")
    try:
        timestamp = datetime.datetime.fromisoformat(value.replace("Z", "+00:00"))
    except ValueError as error:
        raise CleanupError(f"invalid {context}: {value}") from error
    if timestamp.tzinfo is None:
        raise CleanupError(f"{context} must include a timezone")
    return timestamp.astimezone(datetime.timezone.utc)


def _default_request(url, headers):
    request = urllib.request.Request(url, headers=headers)
    try:
        with urllib.request.urlopen(request) as response:
            return json.load(response), dict(response.headers.items())
    except (
        OSError,
        urllib.error.HTTPError,
        urllib.error.URLError,
        json.JSONDecodeError,
    ) as error:
        raise CleanupError(
            f"GitLab package listing failed for {url}: {error}"
        ) from error


def _default_delete(url, headers):
    request = urllib.request.Request(url, headers=headers, method="DELETE")
    try:
        with urllib.request.urlopen(request) as response:
            if response.status != 204:
                raise CleanupError(
                    f"GitLab package deletion returned HTTP {response.status} for {url}"
                )
    except CleanupError:
        raise
    except (OSError, urllib.error.HTTPError, urllib.error.URLError) as error:
        raise CleanupError(
            f"GitLab package deletion failed for {url}: {error}"
        ) from error


class GitLabPackageClient:
    def __init__(self, api_url, project_id, token, requester=None, deleter=None):
        if not api_url or not project_id or not token:
            raise CleanupError("GitLab API URL, project ID, and job token are required")
        self.api_url = api_url.rstrip("/")
        self.project_id = urllib.parse.quote(str(project_id), safe="")
        self.headers = {"JOB-TOKEN": token, "User-Agent": "ocudu-scan-report-retention"}
        self.requester = _default_request if requester is None else requester
        self.deleter = _default_delete if deleter is None else deleter

    def _list_url(self, page):
        query = urllib.parse.urlencode(
            {
                "package_type": "generic",
                "package_name": PACKAGE_NAME,
                "order_by": "created_at",
                "sort": "asc",
                "per_page": "100",
                "page": str(page),
            }
        )
        return f"{self.api_url}/projects/{self.project_id}/packages?{query}"

    def packages(self):
        page = "1"
        seen_pages = set()
        while page:
            if page in seen_pages:
                raise CleanupError(f"package API pagination loop at page {page}")
            seen_pages.add(page)
            payload, headers = self.requester(self._list_url(page), self.headers)
            if not isinstance(payload, list):
                raise CleanupError(
                    f"package API response on page {page} must be a list"
                )
            yield from payload
            if not isinstance(headers, dict):
                raise CleanupError(
                    f"package API headers on page {page} must be an object"
                )
            next_page = headers.get("X-Next-Page", headers.get("x-next-page", ""))
            if next_page and not re.fullmatch(r"[1-9][0-9]*", str(next_page)):
                raise CleanupError(f"invalid X-Next-Page value: {next_page}")
            page = str(next_page) if next_page else ""

    def delete_package(self, package_id):
        url = f"{self.api_url}/projects/{self.project_id}/packages/{package_id}"
        self.deleter(url, self.headers)


def select_expired_packages(packages, now):
    if now.tzinfo is None:
        raise CleanupError("retention clock must include a timezone")
    cutoff = now.astimezone(datetime.timezone.utc) - datetime.timedelta(
        days=RETENTION_DAYS
    )
    selected = []
    seen_ids = set()
    for index, package in enumerate(packages):
        context = f"package response item {index}"
        if not isinstance(package, dict):
            raise CleanupError(f"{context} must be an object")
        package_id = package.get("id")
        if (
            not isinstance(package_id, int)
            or isinstance(package_id, bool)
            or package_id <= 0
        ):
            raise CleanupError(f"{context}.id must be a positive integer")
        if package_id in seen_ids:
            raise CleanupError(f"duplicate package id across API pages: {package_id}")
        seen_ids.add(package_id)
        name = package.get("name")
        version = package.get("version")
        package_type = package.get("package_type")
        if not isinstance(name, str) or not name:
            raise CleanupError(f"{context}.name must be a non-empty string")
        if not isinstance(version, str) or not version:
            raise CleanupError(f"{context}.version must be a non-empty string")
        if not isinstance(package_type, str) or not package_type:
            raise CleanupError(f"{context}.package_type must be a non-empty string")
        created_at = _parse_timestamp(
            package.get("created_at"), f"{context}.created_at"
        )
        if name != PACKAGE_NAME:
            continue
        if package_type != "generic":
            raise CleanupError(
                f"matching package {package_id} is not a generic package"
            )
        if created_at < cutoff:
            selected.append(
                {
                    "id": package_id,
                    "version": version,
                    "created_at": created_at,
                }
            )
    return cutoff, selected


def expire_packages(client, now=None):
    current_time = datetime.datetime.now(datetime.timezone.utc) if now is None else now
    packages = list(client.packages())
    cutoff, selected = select_expired_packages(packages, current_time)
    print(f"Package retention cutoff: {cutoff.isoformat().replace('+00:00', 'Z')}")
    if not selected:
        print("No expired stable-image security report packages found")
        return []
    for package in selected:
        print(
            "Selected package for deletion: "
            f"id={package['id']} version={package['version']} "
            f"created_at={package['created_at'].isoformat().replace('+00:00', 'Z')}"
        )
    for package in selected:
        client.delete_package(package["id"])
        print(f"Deleted package: id={package['id']} version={package['version']}")
    return selected


def main():
    parser = argparse.ArgumentParser(
        description="Expire old stable-image security report packages"
    )
    parser.parse_args()
    try:
        client = GitLabPackageClient(
            os.environ.get("CI_API_V4_URL"),
            os.environ.get("CI_PROJECT_ID"),
            os.environ.get("CI_JOB_TOKEN"),
        )
        expire_packages(client)
    except CleanupError as error:
        print(f"scan report package cleanup failed: {error}", file=sys.stderr)
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main())
