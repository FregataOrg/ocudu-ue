# SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
# SPDX-License-Identifier: BSD-3-Clause-Open-MPI

"""Check UE C and C++ test sources for assertions and sleep-based waits."""

import re
import sys
from bisect import bisect_right
from dataclasses import dataclass
from pathlib import Path, PurePosixPath
from typing import Iterator


ALLOWLIST = Path("scripts/ue/check_tests_allowlist.txt")
UE_TEST_ROOTS = tuple(
    PurePosixPath("tests", level, "ue") for level in ("fuzz", "integrationtests", "test_doubles", "unittests")
)
SOURCE_SUFFIXES = {".c", ".cc", ".cpp", ".cxx", ".c++", ".h", ".hh", ".hpp", ".hxx"}
TEST_MACROS = {"TEST", "TEST_F", "TEST_P", "TYPED_TEST", "TYPED_TEST_P", "GTEST_TEST", "GTEST_TEST_F"}
IDENTIFIER = r"[a-zA-Z_]\w*"
THREAD_SLEEPS = {"sleep_for", "sleep_until"}
SLEEP_CALLS = THREAD_SLEEPS | {"sleep", "usleep", "nanosleep", "clock_nanosleep"}
THIS_THREAD = ["std", "::", "this_thread", "::"]
LINE_SPLICE = re.compile(r"\\[ \t\v\f]*\r?\n")
CPP_IDENTIFIER = re.compile(IDENTIFIER)

CPP_TOKEN = re.compile(
    rf"""
    (?P<newline> \n )
    | (?P<ignored> [^\S\n]+ | //[^\n]* | /\*[\s\S]*?\*/ )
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


@dataclass
class Conditional:
    parent_active: bool
    can_fall_through: bool = True


def is_ue_source(path: PurePosixPath) -> bool:
    return path.suffix in SOURCE_SUFFIXES and any(root in path.parents for root in UE_TEST_ROOTS)


def read_allowlist(path: Path) -> Allowlist:
    allowlist = Allowlist(set(), set())
    for line_number, line in enumerate(path.read_text(encoding="utf-8").splitlines(), 1):
        entry, _, reason = line.partition("#")
        fields = entry.split(maxsplit=1)
        if not fields:
            continue

        if len(fields) == 2 and reason.strip():
            kind, value = fields
            value = value.rstrip()
            if kind == "assertion" and value != "SUCCEED" and re.fullmatch(IDENTIFIER, value):
                allowlist.assertion_helpers.add(value)
                continue
            if kind == "sleep":
                source_path = PurePosixPath(value)
                if source_path.as_posix() == value and ".." not in source_path.parts and is_ue_source(source_path):
                    allowlist.sleep_files.add(value)
                    continue

        raise ValueError(f"{path}:{line_number}: expected 'assertion NAME # reason' or 'sleep PATH # reason'")
    return allowlist


def splice_lines(source: str) -> tuple[str, list[tuple[int, int]]]:
    chunks = []
    splice_offsets = []
    start = 0
    offset = 0
    for splice in LINE_SPLICE.finditer(source):
        chunks.append(source[start : splice.start()])
        offset += splice.start() - start
        splice_offsets.append((offset, splice.end()))
        start = splice.end()
    chunks.append(source[start:])
    return "".join(chunks), splice_offsets


def cpp_token_lines(original: str) -> Iterator[list[tuple[str, int]]]:
    source, splice_offsets = splice_lines(original)
    line = 1
    offset = 0
    tokens = []
    while match := CPP_TOKEN.match(source, offset):
        end = match.end()
        if match.lastgroup == "newline":
            yield tokens
            tokens = []
        elif match.lastgroup != "ignored":
            delimiter = match["delimiter"]
            if delimiter is not None and splice_offsets:
                # Raw string contents retain physical line breaks, including possible delimiter fragments.
                opener = match.end("delimiter")
                splice = bisect_right(splice_offsets, opener, key=lambda offsets: offsets[0])
                if splice:
                    logical, physical = splice_offsets[splice - 1]
                    opener += physical - logical
                closing = f'){delimiter}"'
                closer = original.find(closing, opener + 1)
                if closer != -1:
                    end = closer + len(closing)
                    splice = bisect_right(splice_offsets, end, key=lambda offsets: offsets[1])
                    if splice:
                        logical, physical = splice_offsets[splice - 1]
                        end -= physical - logical
                    suffix = CPP_IDENTIFIER.match(source, end)
                    if suffix:
                        end = suffix.end()
            # Keep an opaque token so a literal cannot join tokens on either side.
            token = "<literal>" if match.lastgroup == "literal" else match.group()
            tokens.append((token, line + bisect_right(splice_offsets, offset, key=lambda offsets: offsets[0])))
        line += source.count("\n", offset, end)
        offset = end
    if tokens:
        yield tokens


def literal_condition(tokens: list[tuple[str, int]]) -> bool | None:
    expression = [token for token, _ in tokens]
    while expression[:1] == ["("] and expression[-1:] == [")"]:
        expression = expression[1:-1]
    if expression == ["0"]:
        return False
    if expression == ["1"]:
        return True
    return None


def cpp_tokens(source: str) -> Iterator[tuple[str, int]]:
    conditionals: list[Conditional] = []
    active = True
    for tokens in cpp_token_lines(source):
        if not tokens or tokens[0][0] != "#":
            if active:
                yield from tokens
            continue

        directive = tokens[1][0] if len(tokens) > 1 else ""
        if directive in {"if", "ifdef", "ifndef"}:
            conditionals.append(Conditional(active))
        elif directive == "endif" and conditionals:
            active = conditionals.pop().parent_active
            continue
        elif directive not in {"elif", "elifdef", "elifndef", "else"} or not conditionals:
            if active and directive == "define":
                yield from tokens
            continue

        condition = literal_condition(tokens[2:]) if directive in {"if", "elif"} else None
        group = conditionals[-1]
        active = group.parent_active and group.can_fall_through and condition is not False
        # Unresolved conditions leave both outcomes possible.
        group.can_fall_through = group.can_fall_through and condition is not True and directive != "else"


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


def is_helper_call(tokens: list[str], index: int, body_end: int) -> bool:
    next_index = index + 1
    if tokens[next_index : next_index + 1] == ["<"]:
        closing = [">"]
        brackets = {"(": ")", "[": "]", "{": "}"}
        for next_index in range(next_index + 1, body_end):
            token = tokens[next_index]
            if token == closing[-1]:
                closing.pop()
                if not closing:
                    return tokens[next_index + 1] == "("
            elif token in brackets:
                closing.append(brackets[token])
            elif closing[-1] == ">":
                if token == "<":
                    closing.append(">")
                elif token in {";", ")", "]", "}"}:
                    break
        return False
    return tokens[next_index] == "("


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

        has_succeed = False
        for call_index in range(body_start + 1, body_end - 1):
            name = tokens[call_index]
            if name in helpers and is_helper_call(tokens, call_index, body_end):
                break
            if tokens[call_index + 1] == "(":
                if name.startswith(("ASSERT_", "EXPECT_")):
                    break
                has_succeed |= name == "SUCCEED"
        else:
            message = f"{macro} body has no ASSERT_* or EXPECT_* assertion or allow-listed helper call"
            if has_succeed:
                message += " (SUCCEED() does not count)"
            yield index, (
                message + ". Wrap assertion helpers in ASSERT_NO_FATAL_FAILURE(helper(...)) or add them to the allow-list."
            )


def sleep_diagnostics(tokens: list[str]) -> Iterator[tuple[int, str]]:
    for index, token in enumerate(tokens):
        if token not in SLEEP_CALLS:
            continue
        qualifier = index - len(THIS_THREAD)
        if token in THREAD_SLEEPS and qualifier >= 0 and tokens[qualifier:index] == THIS_THREAD:
            yield qualifier, f"std::this_thread::{token} is a sleep-based wait"
        elif tokens[index + 1 : index + 2] == ["("]:
            yield index, f"{token}() is a sleep-based wait"


def check_source(path: str, source: str, allowlist: Allowlist) -> list[str]:
    tokens_with_lines = list(cpp_tokens(source))
    tokens = [token for token, _ in tokens_with_lines]
    diagnostics = list(assertion_diagnostics(tokens, allowlist.assertion_helpers))
    if path not in allowlist.sleep_files:
        diagnostics.extend(sleep_diagnostics(tokens))

    return [f"{path}:{tokens_with_lines[index][1]}: {message}" for index, message in sorted(diagnostics)]


def check_tree(root: Path) -> Iterator[str]:
    allowlist = read_allowlist(root / ALLOWLIST)
    paths = (path for test_root in UE_TEST_ROOTS for path in (root / test_root).rglob("*"))
    for path in sorted(paths):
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
