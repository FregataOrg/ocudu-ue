# SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
# SPDX-License-Identifier: BSD-3-Clause-Open-MPI

import tempfile
import unittest
from pathlib import Path

from scripts.ue import check_tests


SOURCE_PATH = "tests/unittests/ue/example.cpp"
NO_ASSERTION = "body has no ASSERT_* or EXPECT_* assertion"


class CheckSourceTest(unittest.TestCase):
    def check(self, source, *, helpers=(), sleep_files=()):
        allowlist = check_tests.Allowlist(set(helpers), set(sleep_files))
        return check_tests.check_source(SOURCE_PATH, source, allowlist)

    def test_rejects_succeed_without_assertion(self):
        for body in ("SUCCEED();", "setup(); SUCCEED() << \"done\";"):
            with self.subTest(body=body):
                diagnostic, = self.check(f"TEST(X, Y) {{ {body} }}")
                self.assertIn(NO_ASSERTION, diagnostic)
                self.assertIn("SUCCEED() does not count", diagnostic)
                self.assertLess(
                    diagnostic.index("ASSERT_NO_FATAL_FAILURE(helper(...))"), diagnostic.index("add them to the allow-list")
                )

    def test_rejects_assertion_free_google_test_macros(self):
        for macro in ("TEST", "TEST_F", "TEST_P", "TYPED_TEST", "TYPED_TEST_P", "GTEST_TEST", "GTEST_TEST_F"):
            with self.subTest(macro=macro):
                diagnostic, = self.check(f"{macro}(X, Y) {{ int a = 1; }}")
                self.assertTrue(diagnostic.startswith(f"{SOURCE_PATH}:1: {macro} {NO_ASSERTION}"))

    def test_ignores_assertions_in_comments_and_literals(self):
        for body in (
            "/* EXPECT_TRUE(true); */",
            "// EXPECT_TRUE(true);\n",
            "// comment continued to the next line \\\nEXPECT_TRUE(true);\n",
            r'log("escaped \" EXPECT_TRUE(true); }");',
            "log('EXPECT_TRUE(true); }');",
            'log(u8R"tag(" )" EXPECT_TRUE(true); } )tag");',
        ):
            with self.subTest(body=body):
                diagnostic, = self.check(f"TEST(X, Y) {{ {body} }}")
                self.assertIn(NO_ASSERTION, diagnostic)

    def test_requires_assertion_call(self):
        diagnostic, = self.check("TEST(X, Y) { auto EXPECT_value = true; MY_EXPECT_TRUE(true); }")
        self.assertIn(NO_ASSERTION, diagnostic)

    def test_allows_listed_assertion_helper_calls(self):
        self.assertEqual(self.check("TEST(X, Y) { helper_check(); }", helpers=("helper_check",)), [])
        self.assertEqual(self.check("TEST(X, Y) { checks::helper_check(); }", helpers=("helper_check",)), [])
        diagnostic, = self.check("TEST(X, Y) { helper_check(); }")
        self.assertIn(NO_ASSERTION, diagnostic)
        diagnostic, = self.check("TEST(X, Y) { auto fn = helper_check; }", helpers=("helper_check",))
        self.assertIn(NO_ASSERTION, diagnostic)

    def test_allows_listed_templated_assertion_helper_calls(self):
        for call in (
            "helper_check<int>()",
            "checks::helper_check<std::vector<int>>()",
            "helper_check<>()",
            "helper_check<(sizeof(int) > 1)>()",
        ):
            with self.subTest(call=call):
                self.assertEqual(self.check(f"TEST(X, Y) {{ {call}; }}", helpers=("helper_check",)), [])
                diagnostic, = self.check(f"TEST(X, Y) {{ {call}; }}")
                self.assertIn(NO_ASSERTION, diagnostic)
        diagnostic, = self.check("TEST(X, Y) { auto fn = helper_check<int>; }", helpers=("helper_check",))
        self.assertIn(NO_ASSERTION, diagnostic)
        diagnostic, = self.check("TEST(X, Y) { helper_check < a; b > (c); }", helpers=("helper_check",))
        self.assertIn(NO_ASSERTION, diagnostic)

    def test_accepts_real_assertions_and_succeed_together(self):
        self.assertEqual(self.check("TEST(X, Y) { ASSERT_TRUE(true); SUCCEED(); }"), [])
        self.assertEqual(self.check("TEST(X, Y) { EXPECT_TRUE /* comment */ (true); }"), [])

    def test_tracks_nested_braces_and_separate_test_bodies(self):
        source = r'''TEST(SUITE(X), first)
        {
          const auto check = [] {
            if (true) {
              log("escaped \" } }}", R"tag({ " } )" )tag", '}');
              ASSERT_EQ(1'000, 0x3'e8);
            }
          };
          check();
        }

        TEST(X, second) { auto fn = [] { return "{"; }; fn(); }
        EXPECT_TRUE(true);
        '''
        diagnostic, = self.check(source)
        self.assertTrue(diagnostic.startswith(f"{SOURCE_PATH}:12: TEST {NO_ASSERTION}"))

    def test_ignores_test_names_outside_definitions(self):
        source = '''TYPED_TEST_SUITE(X, Types);
        REGISTER_TYPED_TEST_SUITE_P(X, first);
        FRIEND_TEST(X, first);
        log(R"(TEST(X, first) { SUCCEED(); })");
        // TEST(X, first) { SUCCEED(); }
        '''
        self.assertEqual(self.check(source), [])

    def test_rejects_unclosed_test_body(self):
        diagnostic, = self.check("TEST(X, Y) { EXPECT_TRUE(true);")
        self.assertIn("body has no closing brace", diagnostic)

    def test_rejects_test_macro_on_continued_lines(self):
        source = "#define EMPTY_TEST(name) \\\nTE\\\nST(X, name) \\\n{ SUCCEED(); }\nEMPTY_TEST(Y)\n"
        diagnostic, = self.check(source)
        self.assertTrue(diagnostic.startswith(f"{SOURCE_PATH}:2: TEST {NO_ASSERTION}"))

    def test_rejects_wait_on_continued_lines(self):
        source = "// setup \\\r\n// continued\r\nvoid helper() { std::this_thread::\\\r\nsleep_for(delay); }"
        diagnostic, = self.check(source)
        self.assertEqual(diagnostic, f"{SOURCE_PATH}:3: std::this_thread::sleep_for is a sleep-based wait")

    def test_splicing_preserves_raw_literal_boundaries(self):
        source = 'log(R"tag( )tag\\\n" sleep(1); )tag");\nTEST(X, Y) { SUCCEED(); }'
        diagnostic, = self.check(source)
        self.assertTrue(diagnostic.startswith(f"{SOURCE_PATH}:3: TEST {NO_ASSERTION}"))

    def test_ignores_assertions_and_waits_in_inactive_if_zero(self):
        source = """TEST(X, Y) {
        #if \\
          0
          EXPECT_TRUE(true);
          sleep_for(delay);
          #if FEATURE
            }
          #else
            nanosleep(&delay, nullptr);
          #endif
        #elif 0
          sleep_until(deadline);
          ASSERT_TRUE(true);
        #else
          SUCCEED();
        #endif
        }
        """
        diagnostic, = self.check(source)
        self.assertIn(NO_ASSERTION, diagnostic)

    def test_counts_assertions_and_rejects_waits_in_active_branches(self):
        source = """TEST(X, Y) {
        #if 0
          SUCCEED();
        #elif (1)
          #if (0)
            sleep(1);
          #else
            ASSERT_TRUE(true);
            sleep_until(deadline);
          #endif
        #elif FEATURE
          nanosleep(&delay, nullptr);
        #else
          usleep(1);
        #endif
        }
        """
        diagnostic, = self.check(source)
        self.assertEqual(diagnostic, f"{SOURCE_PATH}:9: sleep_until() is a sleep-based wait")

    def test_scans_possible_branches_of_unknown_conditions(self):
        source = """#if FEATURE
        TEST(X, enabled) { SUCCEED(); }
        #elif 0
        TEST(X, disabled) { SUCCEED(); }
        #else
        TEST(X, fallback) { SUCCEED(); }
        #endif
        """
        self.assertEqual([diagnostic.split(":")[1] for diagnostic in self.check(source)], ["2", "6"])

    def test_ignores_directives_in_comments_and_literals(self):
        source = '''/*
        #if 0
        */
        log(R"tag(
        #if 0
        )tag");
        TEST(X, Y) { SUCCEED(); }
        '''
        diagnostic, = self.check(source)
        self.assertTrue(diagnostic.startswith(f"{SOURCE_PATH}:7: TEST {NO_ASSERTION}"))

    def test_rejects_waits_even_with_an_assertion(self):
        for call, api in (
            ("std::this_thread::sleep_for(delay)", "std::this_thread::sleep_for"),
            ("sleep(1)", "sleep()"),
            ("::usleep(10)", "usleep()"),
            ("::nanosleep(&delay, nullptr)", "nanosleep()"),
            ("clock_nanosleep(CLOCK_MONOTONIC, 0, &delay, nullptr)", "clock_nanosleep()"),
            ("sleep_for(delay)", "sleep_for()"),
            ("sleep_until(deadline)", "sleep_until()"),
            ("std::this_thread::sleep_until(deadline)", "std::this_thread::sleep_until"),
            ("std /* comment */ :: this_thread ::\nsleep_for(delay)", "std::this_thread::sleep_for"),
        ):
            with self.subTest(call=call):
                diagnostic, = self.check(f"TEST(X, Y) {{\n  {call};\n  ASSERT_TRUE(true);\n}}")
                self.assertEqual(diagnostic, f"{SOURCE_PATH}:2: {api} is a sleep-based wait")

    def test_finds_waits_outside_test_bodies(self):
        diagnostic, = self.check("void helper() { sleep(1); }")
        self.assertEqual(diagnostic, f"{SOURCE_PATH}:1: sleep() is a sleep-based wait")

    def test_ignores_sleep_substrings_comments_and_literals(self):
        source = r'''TEST(X, Y) {
          my_sleep(1);
          foo_usleep(10);
          auto deadline_wait = sleep_until;
          // std::this_thread::sleep_for(delay);
          /* usleep(10); sleep(1); */
          log("sleep(1);", R"(std::this_thread::sleep_for(delay); usleep(10);)");
          EXPECT_TRUE(true);
        }'''
        self.assertEqual(self.check(source), [])

    def test_sleep_exception_applies_only_to_one_file_and_only_to_waits(self):
        with_sleep = "TEST(X, Y) { sleep(1); usleep(10); std::this_thread::sleep_for(delay); EXPECT_TRUE(true); }"
        self.assertEqual(self.check(with_sleep, sleep_files=(SOURCE_PATH,)), [])
        self.assertEqual(len(self.check(with_sleep, sleep_files=("tests/unittests/ue/other.cpp",))), 3)
        diagnostic, = self.check("TEST(X, Y) { sleep(1); }", sleep_files=(SOURCE_PATH,))
        self.assertIn(NO_ASSERTION, diagnostic)


class CheckTreeTest(unittest.TestCase):
    def setUp(self):
        directory = tempfile.TemporaryDirectory()
        self.addCleanup(directory.cleanup)
        self.root = Path(directory.name)
        self.write(check_tests.ALLOWLIST, "# No exceptions\n")

    def write(self, relative, content):
        path = self.root / relative
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_text(content, encoding="utf-8")

    def test_scans_cpp_sources_in_adr_0002_ue_roots_only(self):
        scanned = (
            "tests/unittests/ue/unit.cpp",
            "tests/integrationtests/ue/e2e.cc",
            "tests/test_doubles/ue/nested/helpers.h",
            "tests/fuzz/ue/codec.cpp",
        )
        ignored = (
            "tests/ue/root.cpp",
            "tests/unittests/rrc/ue/example.cpp",
            "tests/unittests/other/ue.cpp",
            "tests/unittests/ue/notes.txt",
            "tests/additional/level/ue/example.hpp",
            "lib/ue/test.cpp",
        )
        for path in (*scanned, *ignored):
            self.write(path, "TEST(X, Y) { SUCCEED(); }")

        self.assertEqual(
            [diagnostic.split(":", 1)[0] for diagnostic in check_tests.check_tree(self.root)], sorted(scanned)
        )

    def test_reads_both_kinds_of_allowlist_entries(self):
        self.write(
            check_tests.ALLOWLIST,
            f"\nassertion helper_check # verifies a result\nsleep {SOURCE_PATH} # E2E timing\n",
        )
        self.write(SOURCE_PATH, "TEST(X, Y) { usleep(10); helper_check(); }")
        self.assertEqual(list(check_tests.check_tree(self.root)), [])

    def test_rejects_invalid_allowlist_entries(self):
        for entry in (
            "assertion SUCCEED # reason",
            "assertion helper() # reason",
            "assertion helper_check",
            "assertion helper_check #   ",
            f"sleep {SOURCE_PATH}",
            "sleep . # reason",
            "sleep tests/unittests/rrc/ue/example.cpp # reason",
        ):
            with self.subTest(entry=entry):
                self.write(check_tests.ALLOWLIST, f"# comment\n{entry}\n")
                with self.assertRaisesRegex(ValueError, r"check_tests_allowlist\.txt:2:"):
                    list(check_tests.check_tree(self.root))

    def test_accepts_existing_ue_version_tests(self):
        root = Path(__file__).resolve().parents[3]
        path = "tests/unittests/ue/support/ue_version_test.cpp"
        source = (root / path).read_text(encoding="utf-8")
        allowlist = check_tests.Allowlist(set(), set())
        self.assertEqual(check_tests.check_source(path, source, allowlist), [])
