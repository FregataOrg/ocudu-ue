# SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
# SPDX-License-Identifier: BSD-3-Clause-Open-MPI

import datetime
import pathlib
import sys
import unittest
import urllib.parse


SECURITY_DIRECTORY = pathlib.Path(__file__).resolve().parents[1]
sys.path.insert(0, str(SECURITY_DIRECTORY))

from expire_scan_reports import (
    PACKAGE_NAME,
    CleanupError,
    GitLabPackageClient,
    expire_packages,
    select_expired_packages,
)


NOW = datetime.datetime(2026, 8, 24, 12, 0, 0, tzinfo=datetime.timezone.utc)


def package(
    package_id,
    name=PACKAGE_NAME,
    created_at="2025-08-24T11:59:59Z",
    package_type="generic",
):
    return {
        "id": package_id,
        "name": name,
        "version": f"version-{package_id}",
        "package_type": package_type,
        "created_at": created_at,
    }


class PackageSelectionTest(unittest.TestCase):
    def test_selects_only_matching_packages_strictly_older_than_365_days(self):
        packages = [
            package(1, created_at="2025-08-24T12:00:01Z"),
            package(2, created_at="2025-08-24T12:00:00Z"),
            package(3, created_at="2025-08-24T11:59:59Z"),
            package(
                4,
                name="stable-image-security-reports-preview",
                created_at="2024-01-01T00:00:00Z",
            ),
        ]
        cutoff, selected = select_expired_packages(packages, NOW)
        self.assertEqual(
            datetime.datetime(2025, 8, 24, 12, 0, tzinfo=datetime.timezone.utc), cutoff
        )
        self.assertEqual([3], [entry["id"] for entry in selected])

    def test_rejects_matching_non_generic_package(self):
        with self.assertRaisesRegex(CleanupError, "is not a generic package"):
            select_expired_packages([package(1, package_type="npm")], NOW)

    def test_rejects_malformed_timestamp(self):
        with self.assertRaisesRegex(
            CleanupError, "invalid package response item 0.created_at"
        ):
            select_expired_packages([package(1, created_at="yesterday")], NOW)

    def test_rejects_duplicate_ids(self):
        with self.assertRaisesRegex(CleanupError, "duplicate package id"):
            select_expired_packages([package(1), package(1)], NOW)


class PackageCleanupTest(unittest.TestCase):
    def test_lists_every_page_before_deleting_selected_packages(self):
        requests = []
        deletions = []

        def requester(url, headers):
            requests.append((url, headers))
            page = urllib.parse.parse_qs(urllib.parse.urlparse(url).query)["page"][0]
            if page == "1":
                return [package(1), package(2, created_at="2025-08-24T12:00:00Z")], {
                    "X-Next-Page": "2"
                }
            return [package(3, name="unrelated", created_at="2024-01-01T00:00:00Z")], {
                "X-Next-Page": ""
            }

        def deleter(url, headers):
            deletions.append((url, headers))

        client = GitLabPackageClient(
            "https://gitlab.example/api/v4",
            "123",
            "token",
            requester=requester,
            deleter=deleter,
        )
        selected = expire_packages(client, now=NOW)
        self.assertEqual(2, len(requests))
        self.assertEqual([1], [entry["id"] for entry in selected])
        self.assertEqual(1, len(deletions))
        self.assertTrue(deletions[0][0].endswith("/projects/123/packages/1"))
        query = urllib.parse.parse_qs(urllib.parse.urlparse(requests[0][0]).query)
        self.assertEqual(["generic"], query["package_type"])
        self.assertEqual([PACKAGE_NAME], query["package_name"])
        self.assertEqual(["100"], query["per_page"])

    def test_listing_failure_on_later_page_deletes_nothing(self):
        deletions = []

        def requester(url, unused_headers):
            page = urllib.parse.parse_qs(urllib.parse.urlparse(url).query)["page"][0]
            if page == "1":
                return [package(1)], {"X-Next-Page": "2"}
            raise CleanupError("API failure")

        client = GitLabPackageClient(
            "https://gitlab.example/api/v4",
            "123",
            "token",
            requester=requester,
            deleter=lambda url, headers: deletions.append(url),
        )
        with self.assertRaisesRegex(CleanupError, "API failure"):
            expire_packages(client, now=NOW)
        self.assertEqual([], deletions)

    def test_malformed_later_page_deletes_nothing(self):
        deletions = []
        pages = iter(
            [
                ([package(1)], {"X-Next-Page": "2"}),
                ({"not": "a list"}, {"X-Next-Page": ""}),
            ]
        )
        client = GitLabPackageClient(
            "https://gitlab.example/api/v4",
            "123",
            "token",
            requester=lambda url, headers: next(pages),
            deleter=lambda url, headers: deletions.append(url),
        )
        with self.assertRaisesRegex(CleanupError, "must be a list"):
            expire_packages(client, now=NOW)
        self.assertEqual([], deletions)

    def test_invalid_pagination_deletes_nothing(self):
        deletions = []
        client = GitLabPackageClient(
            "https://gitlab.example/api/v4",
            "123",
            "token",
            requester=lambda url, headers: ([package(1)], {"X-Next-Page": "next"}),
            deleter=lambda url, headers: deletions.append(url),
        )
        with self.assertRaisesRegex(CleanupError, "invalid X-Next-Page"):
            expire_packages(client, now=NOW)
        self.assertEqual([], deletions)


if __name__ == "__main__":
    unittest.main()
