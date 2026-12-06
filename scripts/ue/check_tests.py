# SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
# SPDX-License-Identifier: BSD-3-Clause-Open-MPI

"""Check UE C and C++ test sources for assertions and sleep-based waits."""

import re
import sys
from dataclasses import dataclass
from pathlib import Path, PurePosixPath
from typing import Iterator


ALLOWLIST = Path("scripts/ue/check_tests_allowlist.txt")
SOURCE_SUFFIXES = {".c", ".cc", ".cpp", ".cxx", ".c++", ".h", ".hh", ".hpp", ".hxx"}
TEST_MACROS = {"TEST", "TEST_F", "TEST_P", "TYPED_TEST", "TYPED_TEST_P", "GTEST_TEST", "GTEST_TEST_F"}
IDENTIFIER = r"[a-zA-Z_]\w*"
SLEEP_FOR = ["std", "::", "this_thread", "::", "sleep_for"]

CPP_TOKEN = re.compile(
    rf"""
    (?P<ignored> \s+ | //(?:\\\n|[^\n])* | /\*[\s\S]*?\*/ )
    | (?P<literal>
        (?:u8|u|U|L)?R"(?P<delimiter>[^()\s\\]{{0,16}})\([\s\S]*?\)(?P=delimiter)"
        | (?:u8|u|U|L)?(?:"(?:\\[\s\S]|[^"\\\n])*"|'(?:\\[\s\S]|[^'\\\n])*')
      )(?:{IDENTIFIER})?
    | (?:[0-9]|\.[0-9])(?:[eEpP][+-]|[\w.]|'\w)*
    | {IDENTIFIER} | :: | .
    """,
    re.VERBOSE,
)


@dataclass
class Allowlist:
    assertion_helpers: set[str]
    sleep_files: set[str]


def is_ue_source(path: PurePosixPath) -> bool:
    return path.parts[:1] == ("tests",) and "ue" in path.parts[1:-1] and path.suffix in SOURCE_SUFFIXES


def read_allowlist(path: Path) -> Allowlist:
    allowlist = Allowlist(set(), set())
    for line_number, line in enumerate(path.read_text(encoding="utf-8").splitlines(), 1):
        entry, _, reason = line.partition("#")
        fields = entry.split(maxsplit=1)
        if not fields:
            continue

        if len(fields) == 2:
            kind, value = fields
            value = value.rstrip()
            if kind == "assertion" and value != "SUCCEED" and re.fullmatch(IDENTIFIER, value):
                allowlist.assertion_helpers.add(value)
                continue
            if kind == "sleep" and reason.strip():
                source_path = PurePosixPath(value)
                if source_path.as_posix() == value and ".." not in source_path.parts and is_ue_source(source_path):
                    allowlist.sleep_files.add(value)
                    continue

        raise ValueError(f"{path}:{line_number}: expected 'assertion NAME' or 'sleep PATH # reason'")
    return allowlist


def cpp_tokens(source: str) -> Iterator[tuple[str, int]]:
    line = 1
    for match in CPP_TOKEN.finditer(source):
        spelling = match.group()
        if match.lastgroup != "ignored":
            # Keep an opaque token so a literal cannot join tokens on either side.
            yield ("<literal>" if match.lastgroup == "literal" else spelling, line)
        line += spelling.count("\n")


def closing_token(tokens: list[str], start: int, close: str) -> int | None:
    depth = 0
    for index in range(start, len(tokens)):
        if tokens[index] == tokens[start]:
            depth += 1
        elif tokens[index] == close:
            depth -= 1
            if depth == 0:
                return index
    return None


def assertion_diagnostics(tokens: list[str], helpers: set[str]) -> Iterator[tuple[int, str]]:
    for index, macro in enumerate(tokens[:-1]):
        if macro not in TEST_MACROS or tokens[index + 1] != "(":
            continue
        args_end = closing_token(tokens, index + 1, ")")
        if args_end is None or tokens[args_end + 1 : args_end + 2] != ["{"]:
            continue

        body_start = args_end + 1
        body_end = closing_token(tokens, body_start, "}")
        if body_end is None:
            yield index, f"{macro} body has no closing brace"
            continue

        calls = (tokens[i] for i in range(body_start + 1, body_end - 1) if tokens[i + 1] == "(")
        has_succeed = False
        for name in calls:
            if name == "SUCCEED":
                has_succeed = True
            elif name.startswith(("ASSERT_", "EXPECT_")) or name in helpers:
                break
        else:
            message = f"{macro} body has no ASSERT_* or EXPECT_* assertion or allow-listed helper call"
            if has_succeed:
                message += " (SUCCEED() does not count)"
            yield index, message


def sleep_diagnostics(tokens: list[str]) -> Iterator[tuple[int, str]]:
    for index, token in enumerate(tokens):
        if token in {"sleep", "usleep"} and tokens[index + 1 : index + 2] == ["("]:
            yield index, f"{token}() is a sleep-based wait"
        elif token == "std" and tokens[index : index + len(SLEEP_FOR)] == SLEEP_FOR:
            yield index, "std::this_thread::sleep_for is a sleep-based wait"


def check_source(path: str, source: str, allowlist: Allowlist) -> list[str]:
    tokens_with_lines = list(cpp_tokens(source))
    tokens = [token for token, _ in tokens_with_lines]
    diagnostics = list(assertion_diagnostics(tokens, allowlist.assertion_helpers))
    if path not in allowlist.sleep_files:
        diagnostics.extend(sleep_diagnostics(tokens))

    return [f"{path}:{tokens_with_lines[index][1]}: {message}" for index, message in sorted(diagnostics)]


def check_tree(root: Path) -> Iterator[str]:
    allowlist = read_allowlist(root / ALLOWLIST)
    for path in sorted((root / "tests").rglob("*")):
        relative = path.relative_to(root)
        if is_ue_source(relative) and not path.is_symlink() and path.is_file():
            yield from check_source(relative.as_posix(), path.read_text(encoding="utf-8"), allowlist)


def main() -> int:
    root = Path(__file__).resolve().parents[2]
    try:
        diagnostics = list(check_tree(root))
    except (OSError, ValueError) as error:
        print(error, file=sys.stderr)
        return 2
    for diagnostic in diagnostics:
        print(diagnostic, file=sys.stderr)
    return int(bool(diagnostics))


if __name__ == "__main__":
    sys.exit(main())
