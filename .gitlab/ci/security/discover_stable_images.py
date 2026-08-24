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


class DiscoveryError(RuntimeError):
    pass


def _parse_timestamp(value):
    if not isinstance(value, str):
        raise DiscoveryError("registry tag created_at must be a string")
    try:
        return datetime.datetime.fromisoformat(value.replace("Z", "+00:00"))
    except ValueError as error:
        raise DiscoveryError(f"invalid registry tag created_at: {value}") from error


def _require_string(mapping, field, context):
    value = mapping.get(field)
    if not isinstance(value, str) or not value:
        raise DiscoveryError(f"{context}.{field} must be a non-empty string")
    return value


def load_inventory(path):
    try:
        with open(path, encoding="utf-8") as inventory_file:
            inventory = json.load(inventory_file)
    except (OSError, json.JSONDecodeError) as error:
        raise DiscoveryError(f"cannot load inventory {path}: {error}") from error

    if not isinstance(inventory, dict) or inventory.get("schema_version") != 1:
        raise DiscoveryError("inventory schema_version must be 1")
    sources = inventory.get("sources")
    images = inventory.get("images")
    if not isinstance(sources, list) or not sources:
        raise DiscoveryError("inventory sources must be a non-empty list")
    if not isinstance(images, list) or not images:
        raise DiscoveryError("inventory images must be a non-empty list")

    source_ids = set()
    for index, source in enumerate(sources):
        context = f"sources[{index}]"
        if not isinstance(source, dict):
            raise DiscoveryError(f"{context} must be an object")
        source_id = _require_string(source, "id", context)
        if source_id in source_ids:
            raise DiscoveryError(f"duplicate source id: {source_id}")
        source_ids.add(source_id)
        if source.get("type") != "gitlab_registry":
            raise DiscoveryError(f"unsupported source type for {source_id}")
        for field in ("api_url_env", "project_id_env", "project_path_env", "token_env"):
            _require_string(source, field, context)
        if source.get("report_visibility") not in ("public", "private"):
            raise DiscoveryError(f"{context}.report_visibility must be public or private")

    image_ids = set()
    for index, image in enumerate(images):
        context = f"images[{index}]"
        if not isinstance(image, dict):
            raise DiscoveryError(f"{context} must be an object")
        image_id = _require_string(image, "id", context)
        if image_id in image_ids:
            raise DiscoveryError(f"duplicate image id: {image_id}")
        image_ids.add(image_id)
        if _require_string(image, "source", context) not in source_ids:
            raise DiscoveryError(f"unknown source for image {image_id}")
        for field in ("repository_pattern", "stable_tag_pattern", "platform", "variant"):
            _require_string(image, field, context)
        try:
            re.compile(image["repository_pattern"])
            re.compile(image["stable_tag_pattern"])
        except re.error as error:
            raise DiscoveryError(f"invalid pattern for image {image_id}: {error}") from error
        if image.get("report_visibility") not in ("public", "private"):
            raise DiscoveryError(f"{context}.report_visibility must be public or private")

    return inventory


def _default_request(url, headers):
    request = urllib.request.Request(url, headers=headers)
    try:
        with urllib.request.urlopen(request) as response:
            return json.load(response), dict(response.headers.items())
    except (OSError, urllib.error.HTTPError, urllib.error.URLError, json.JSONDecodeError) as error:
        raise DiscoveryError(f"GitLab registry API request failed for {url}: {error}") from error


class GitLabRegistryClient:
    def __init__(self, source, environment=None, requester=None):
        environment = os.environ if environment is None else environment
        self.api_url = self._environment_value(source, environment, "api_url_env").rstrip("/")
        self.project_id = self._environment_value(source, environment, "project_id_env")
        self.project_path = self._environment_value(source, environment, "project_path_env").strip("/")
        token = self._environment_value(source, environment, "token_env")
        self.headers = {"JOB-TOKEN": token, "User-Agent": "ocudu-stable-image-discovery"}
        self.requester = _default_request if requester is None else requester

    @staticmethod
    def _environment_value(source, environment, field):
        variable = source[field]
        value = environment.get(variable)
        if not value:
            raise DiscoveryError(f"required environment variable is not set: {variable}")
        return value

    def _url(self, path, page=None):
        query = {"per_page": "100"}
        if page:
            query["page"] = page
        project = urllib.parse.quote(self.project_id, safe="")
        return f"{self.api_url}/projects/{project}/registry/{path}?{urllib.parse.urlencode(query)}"

    def _pages(self, path):
        page = "1"
        seen_pages = set()
        while page:
            if page in seen_pages:
                raise DiscoveryError(f"registry API pagination loop at page {page}")
            seen_pages.add(page)
            payload, headers = self.requester(self._url(path, page), self.headers)
            if not isinstance(payload, list):
                raise DiscoveryError(f"registry API response for {path} must be a list")
            yield payload
            next_page = headers.get("X-Next-Page", headers.get("x-next-page", ""))
            if next_page and not str(next_page).isdigit():
                raise DiscoveryError(f"invalid X-Next-Page value: {next_page}")
            page = str(next_page) if next_page else ""

    def repositories(self):
        for page in self._pages("repositories"):
            yield from page

    def tags(self, repository_id):
        encoded_id = urllib.parse.quote(str(repository_id), safe="")
        for page in self._pages(f"repositories/{encoded_id}/tags"):
            yield from page

    def tag(self, repository_id, tag_name):
        encoded_id = urllib.parse.quote(str(repository_id), safe="")
        encoded_tag = urllib.parse.quote(tag_name, safe="")
        url = self._url(f"repositories/{encoded_id}/tags/{encoded_tag}")
        payload, unused_headers = self.requester(url, self.headers)
        if not isinstance(payload, dict):
            raise DiscoveryError(f"registry API tag response for {tag_name} must be an object")
        return payload


def _relative_repository(repository, project_path):
    path = _require_string(repository, "path", "registry repository")
    prefix = f"{project_path}/"
    if not path.startswith(prefix) or path == prefix:
        raise DiscoveryError(f"registry repository is outside project path: {path}")
    return path[len(prefix) :]


def _validate_tag_summary(tag):
    if not isinstance(tag, dict):
        raise DiscoveryError("registry tag summary must be an object")
    return _require_string(tag, "name", "registry tag")


def _validate_tag_detail(detail, expected_name):
    name = _require_string(detail, "name", "registry tag detail")
    if name != expected_name:
        raise DiscoveryError(f"registry tag detail name mismatch: {name} != {expected_name}")
    digest = _require_string(detail, "digest", "registry tag detail")
    if not re.fullmatch(r"sha256:[0-9a-f]{64}", digest):
        raise DiscoveryError(f"invalid registry digest for {name}: {digest}")
    location = _require_string(detail, "location", "registry tag detail")
    created_at = _require_string(detail, "created_at", "registry tag detail")
    created = _parse_timestamp(created_at)
    if created.tzinfo is None:
        raise DiscoveryError(f"registry tag created_at lacks timezone: {created_at}")
    return created, digest, location, created_at


def discover(inventory, clients, generated_at=None, publication_visibility="public"):
    if publication_visibility not in ("public", "private"):
        raise DiscoveryError("publication visibility must be public or private")

    sources = {source["id"]: source for source in inventory["sources"]}
    candidates = {image["id"]: [] for image in inventory["images"]}
    images_by_source = {
        source_id: [image for image in inventory["images"] if image["source"] == source_id] for source_id in sources
    }

    for source_id, source in sources.items():
        client = clients[source_id]
        for repository in client.repositories():
            if not isinstance(repository, dict) or "id" not in repository:
                raise DiscoveryError("registry repository response is malformed")
            repository_id = repository["id"]
            relative_path = _relative_repository(repository, client.project_path)
            for tag_summary in client.tags(repository_id):
                tag_name = _validate_tag_summary(tag_summary)
                if not tag_name.endswith("-stable"):
                    continue
                matches = [
                    image
                    for image in images_by_source[source_id]
                    if re.fullmatch(image["repository_pattern"], relative_path)
                    and re.fullmatch(image["stable_tag_pattern"], tag_name)
                ]
                if not matches:
                    raise DiscoveryError(f"unmapped stable image: {relative_path}:{tag_name}")
                if len(matches) != 1:
                    match_ids = ", ".join(sorted(image["id"] for image in matches))
                    raise DiscoveryError(
                        f"stable image has duplicate mappings: {relative_path}:{tag_name} ({match_ids})"
                    )
                candidates[matches[0]["id"]].append((repository_id, relative_path, tag_name))

    selected = []
    for image in inventory["images"]:
        image_candidates = candidates[image["id"]]
        if not image_candidates:
            raise DiscoveryError(f"configured stable image is missing: {image['id']}")
        resolved = []
        client = clients[image["source"]]
        for repository_id, relative_path, tag_name in image_candidates:
            detail = client.tag(repository_id, tag_name)
            created, digest, location, created_at = _validate_tag_detail(detail, tag_name)
            resolved.append((created, relative_path, tag_name, digest, location, created_at))
        resolved.sort(key=lambda item: (item[0], item[2]), reverse=True)
        newest = resolved[0]
        if len(resolved) > 1 and resolved[1][0] == newest[0]:
            raise DiscoveryError(f"ambiguous newest stable tag for {image['id']}")
        if image["report_visibility"] != publication_visibility:
            continue
        if sources[image["source"]]["report_visibility"] != publication_visibility:
            continue
        selected.append(
            {
                "id": image["id"],
                "source": image["source"],
                "repository": newest[1],
                "tag": newest[2],
                "digest": newest[3],
                "image": newest[4],
                "immutable_image": f"{newest[4].rsplit(':', 1)[0]}@{newest[3]}",
                "platform": image["platform"],
                "variant": image["variant"],
                "report_visibility": image["report_visibility"],
                "created_at": newest[5],
            }
        )

    selected.sort(key=lambda image: image["id"])
    timestamp = generated_at or datetime.datetime.now(datetime.timezone.utc).replace(microsecond=0).isoformat()
    return {"schema_version": 1, "generated_at": timestamp, "images": selected}


def main():
    parser = argparse.ArgumentParser(description="Discover immutable stable container images")
    parser.add_argument("--inventory", required=True)
    parser.add_argument("--output", required=True)
    arguments = parser.parse_args()

    try:
        inventory = load_inventory(arguments.inventory)
        clients = {source["id"]: GitLabRegistryClient(source) for source in inventory["sources"]}
        result = discover(inventory, clients)
        with open(arguments.output, "w", encoding="utf-8") as output_file:
            json.dump(result, output_file, indent=2, sort_keys=True)
            output_file.write("\n")
    except (DiscoveryError, OSError) as error:
        print(f"stable image discovery failed: {error}", file=sys.stderr)
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main())
