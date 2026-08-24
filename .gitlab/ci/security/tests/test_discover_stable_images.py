# SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
# SPDX-License-Identifier: BSD-3-Clause-Open-MPI

import copy
import json
import pathlib
import sys
import unittest
import urllib.parse


SECURITY_DIRECTORY = pathlib.Path(__file__).resolve().parents[1]
sys.path.insert(0, str(SECURITY_DIRECTORY))

from discover_stable_images import DiscoveryError, GitLabRegistryClient, discover, load_inventory


class FixtureRequester:
    def __init__(self, fixture):
        self.fixture = fixture
        self.requests = []
        self.failure = None

    def __call__(self, url, headers):
        self.requests.append(url)
        if self.failure:
            raise DiscoveryError(self.failure)
        parsed = urllib.parse.urlparse(url)
        route = parsed.path.split("/registry/", 1)[1].split("/")
        page = int(urllib.parse.parse_qs(parsed.query).get("page", ["1"])[0])
        if route == ["repositories"]:
            return self._page(self.fixture["repositories"], page)
        if len(route) == 3 and route[0] == "repositories" and route[2] == "tags":
            return self._page(self.fixture["tags"][route[1]], page)
        if len(route) == 4 and route[0] == "repositories" and route[2] == "tags":
            key = f"{route[1]}|{urllib.parse.unquote(route[3])}"
            return copy.deepcopy(self.fixture["details"][key]), {}
        raise AssertionError(f"unexpected fixture request: {url}")

    @staticmethod
    def _page(pages, page):
        payload = copy.deepcopy(pages[page - 1])
        next_page = str(page + 1) if page < len(pages) else ""
        return payload, {"X-Next-Page": next_page}


class StableImageDiscoveryTest(unittest.TestCase):
    def setUp(self):
        fixture_path = pathlib.Path(__file__).parent / "fixtures" / "registry.json"
        with open(fixture_path, encoding="utf-8") as fixture_file:
            self.fixture = json.load(fixture_file)
        self.inventory = {
            "schema_version": 1,
            "sources": [
                {
                    "id": "ocudu",
                    "type": "gitlab_registry",
                    "api_url_env": "CI_API_V4_URL",
                    "project_id_env": "CI_PROJECT_ID",
                    "project_path_env": "CI_PROJECT_PATH",
                    "token_env": "CI_JOB_TOKEN",
                    "report_visibility": "public",
                }
            ],
            "images": [
                {
                    "id": "ocudu-avx2",
                    "source": "ocudu",
                    "repository_pattern": "^ocudu_nightly_avx2$",
                    "stable_tag_pattern": "^.+-stable$",
                    "platform": "linux/amd64",
                    "variant": "avx2",
                    "report_visibility": "public",
                },
                {
                    "id": "cu-avx2",
                    "source": "ocudu",
                    "repository_pattern": "^images/cu$",
                    "stable_tag_pattern": "^.+-avx2-.+-stable$",
                    "platform": "linux/amd64",
                    "variant": "avx2",
                    "report_visibility": "public",
                },
                {
                    "id": "cu-neon",
                    "source": "ocudu",
                    "repository_pattern": "^images/cu$",
                    "stable_tag_pattern": "^.+-neon-.+-stable$",
                    "platform": "linux/arm64",
                    "variant": "neon",
                    "report_visibility": "public",
                },
            ],
        }

    def _discover(self, fixture=None, inventory=None, requester=None):
        requester = requester or FixtureRequester(fixture or self.fixture)
        source = (inventory or self.inventory)["sources"][0]
        client = GitLabRegistryClient(
            source,
            environment={
                "CI_API_V4_URL": "https://gitlab.example/api/v4",
                "CI_PROJECT_ID": "55",
                "CI_PROJECT_PATH": "ocudu/ocudu",
                "CI_JOB_TOKEN": "token",
            },
            requester=requester,
        )
        result = discover(
            inventory or self.inventory,
            {"ocudu": client},
            generated_at="2026-01-03T00:00:00+00:00",
        )
        return result, requester

    def test_selects_newest_tag_and_follows_every_page(self):
        result, requester = self._discover()
        self.assertEqual(3, len(result["images"]))
        selected = {image["id"]: image for image in result["images"]}
        self.assertEqual("20260102_feedface-stable", selected["ocudu-avx2"]["tag"])
        self.assertEqual(
            "registry.gitlab.com/ocudu/ocudu/ocudu_nightly_avx2@sha256:" + "2" * 64,
            selected["ocudu-avx2"]["immutable_image"],
        )
        self.assertTrue(any("page=2" in request for request in requester.requests))

    def test_fails_when_a_configured_image_is_missing(self):
        inventory = copy.deepcopy(self.inventory)
        inventory["images"].append(
            {
                "id": "missing",
                "source": "ocudu",
                "repository_pattern": "^images/missing$",
                "stable_tag_pattern": "^.+-stable$",
                "platform": "linux/amd64",
                "variant": "avx2",
                "report_visibility": "public",
            }
        )
        with self.assertRaisesRegex(DiscoveryError, "configured stable image is missing"):
            self._discover(inventory=inventory)

    def test_fails_on_duplicate_mapping(self):
        inventory = copy.deepcopy(self.inventory)
        duplicate = copy.deepcopy(inventory["images"][1])
        duplicate["id"] = "duplicate-cu-avx2"
        inventory["images"].append(duplicate)
        with self.assertRaisesRegex(DiscoveryError, "duplicate mappings"):
            self._discover(inventory=inventory)

    def test_fails_on_unexpected_stable_variant(self):
        fixture = copy.deepcopy(self.fixture)
        fixture["tags"]["202"][0].append({"name": "ubuntu-24.04-sve-20260102_feedface-stable"})
        with self.assertRaisesRegex(DiscoveryError, "unmapped stable image"):
            self._discover(fixture=fixture)

    def test_fails_on_malformed_api_response(self):
        fixture = copy.deepcopy(self.fixture)
        fixture["repositories"][0] = {"id": 101}
        with self.assertRaisesRegex(DiscoveryError, "must be a list"):
            self._discover(fixture=fixture)

    def test_fails_on_api_error(self):
        requester = FixtureRequester(self.fixture)
        requester.failure = "simulated API failure"
        with self.assertRaisesRegex(DiscoveryError, "simulated API failure"):
            self._discover(requester=requester)

    def test_excludes_private_images_from_public_results(self):
        inventory = copy.deepcopy(self.inventory)
        inventory["images"][2]["report_visibility"] = "private"
        result, unused_requester = self._discover(inventory=inventory)
        self.assertEqual(["cu-avx2", "ocudu-avx2"], [image["id"] for image in result["images"]])

    def test_fails_when_newest_tag_is_ambiguous(self):
        fixture = copy.deepcopy(self.fixture)
        fixture["details"]["101|20260101_deadbeef-stable"]["created_at"] = fixture["details"][
            "101|20260102_feedface-stable"
        ]["created_at"]
        with self.assertRaisesRegex(DiscoveryError, "ambiguous newest stable tag"):
            self._discover(fixture=fixture)


class StableImageInventoryTest(unittest.TestCase):
    def test_inventory_contains_30_public_variants(self):
        inventory = load_inventory(SECURITY_DIRECTORY / "stable-images.json")
        self.assertEqual(30, len(inventory["images"]))
        self.assertEqual(30, len({image["id"] for image in inventory["images"]}))
        self.assertEqual({"public"}, {image["report_visibility"] for image in inventory["images"]})
        self.assertEqual(
            8,
            sum(
                image["variant"] == "neon" and image["repository_pattern"].startswith("^images/")
                for image in inventory["images"]
            ),
        )


if __name__ == "__main__":
    unittest.main()
