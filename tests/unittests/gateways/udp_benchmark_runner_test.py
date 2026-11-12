#!/usr/bin/env python3

# SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
# SPDX-License-Identifier: BSD-3-Clause-Open-MPI

import importlib.util
import sys
import unittest
from pathlib import Path

sys.dont_write_bytecode = True
runner_path = Path(__file__).resolve().parents[3] / "tests/benchmarks/gateways/run_udp_benchmark.py"
spec = importlib.util.spec_from_file_location("udp_benchmark_runner", runner_path)
runner = importlib.util.module_from_spec(spec)
spec.loader.exec_module(runner)


class ResultAggregationTest(unittest.TestCase):
    def test_failed_and_unavailable_runs_are_not_zero_samples(self):
        records = [
            {"status": "completed", "metrics": {"delivery_ratio": 0.5, "rx_valid_pps": None}},
            {"status": "failed", "error": "sender failed", "metrics": {"delivery_ratio": 0}},
            {"status": "completed", "metrics": {"delivery_ratio": 1.0, "rx_valid_pps": 12000}},
        ]
        summary = runner.summarize_runs(records)
        self.assertEqual(summary["attempted"], 3)
        self.assertEqual(summary["completed"], 2)
        self.assertEqual(summary["failed"], 1)
        self.assertEqual(summary["statistics"]["delivery_ratio"],
                         {"samples": 2, "unavailable": 0, "median": 0.75, "min": 0.5, "max": 1.0})
        self.assertEqual(summary["statistics"]["rx_valid_pps"],
                         {"samples": 1, "unavailable": 1, "median": 12000, "min": 12000, "max": 12000})

    def test_entirely_unavailable_measurement_stays_unavailable(self):
        self.assertEqual(runner.describe_samples([None, None]),
                         {"samples": 0, "unavailable": 2, "median": None, "min": None, "max": None})

    def test_failed_only_series_has_no_fabricated_statistics(self):
        summary = runner.summarize_runs([{"status": "failed"}, {"status": "interrupted"}])
        self.assertEqual(summary["completed"], 0)
        self.assertEqual(summary["failed"], 1)
        self.assertEqual(summary["interrupted"], 1)
        self.assertEqual(summary["statistics"], {})


class LossAccountingTest(unittest.TestCase):
    def result(self):
        result = {}
        for role in ("sender", "gateway", "receiver"):
            result[role] = {"loss": {"send_queue_dropped": 0, "tx_socket_dropped": 0,
                                     "tx_application_dropped": 0, "application_dropped": 0,
                                     "kernel_socket_dropped": 0}}
        result["sender"]["loss"]["send_queue_dropped"] = 2
        result["gateway"]["loss"]["kernel_socket_dropped"] = 3
        result["receiver"]["loss"]["application_dropped"] = 1
        result["receiver"].update(missing=8, duplicates=0, truncated=0, corrupted=0)
        return result

    def test_distinct_drop_boundaries_leave_explicit_unattributed_residual(self):
        accounting = runner.reconcile_loss(self.result())
        self.assertEqual(accounting["observed_drop_events"], 6)
        self.assertEqual(accounting["unattributed_missing"], 2)

    def test_unknown_kernel_count_is_not_zero(self):
        result = self.result()
        result["gateway"]["loss"]["kernel_socket_dropped"] = None
        accounting = runner.reconcile_loss(result)
        self.assertFalse(accounting["kernel_counters_complete"])
        self.assertIsNone(accounting["loss_balance"])
        self.assertIsNone(accounting["unattributed_missing"])

    def test_corrupt_packet_cannot_be_assigned_a_missing_identity(self):
        result = self.result()
        result["receiver"]["corrupted"] = 1
        accounting = runner.reconcile_loss(result)
        self.assertEqual(accounting["loss_balance"], 2)
        self.assertIsNone(accounting["unattributed_missing"])

    def test_excess_drop_events_remain_visible_not_clamped_to_zero(self):
        result = self.result()
        result["receiver"]["missing"] = 4
        accounting = runner.reconcile_loss(result)
        self.assertEqual(accounting["loss_balance"], -2)
        self.assertIsNone(accounting["unattributed_missing"])


if __name__ == "__main__":
    unittest.main()
