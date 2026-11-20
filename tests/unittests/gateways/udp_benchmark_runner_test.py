#!/usr/bin/env python3

# SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
# SPDX-License-Identifier: BSD-3-Clause-Open-MPI

import importlib.util
import sys
import unittest
from pathlib import Path
from types import SimpleNamespace

sys.dont_write_bytecode = True
runner_path = Path(__file__).resolve().parents[3] / "tests/benchmarks/gateways/run_udp_benchmark.py"
spec = importlib.util.spec_from_file_location("udp_benchmark_runner", runner_path)
runner = importlib.util.module_from_spec(spec)
spec.loader.exec_module(runner)


class ResultAggregationTest(unittest.TestCase):
    def test_failed_runs_are_excluded_from_statistics(self):
        records = [
            {"status": "completed", "metrics": {"delivery_ratio": 0.5, "rx_valid_pps": None}},
            {"status": "failed", "error": "sender failed", "metrics": {"delivery_ratio": 0}},
            {"status": "completed", "metrics": {"delivery_ratio": 1.0, "rx_valid_pps": 12000}},
        ]
        summary = runner.summarize_runs(records)
        self.assertEqual(summary["attempted"], 3)
        self.assertEqual(summary["completed"], 2)
        self.assertEqual(summary["failed"], 1)
        self.assertEqual(summary["statistics"]["delivery_ratio"], {"median": 0.75, "min": 0.5, "max": 1.0})
        self.assertEqual(summary["statistics"]["rx_valid_pps"], {"median": 12000, "min": 12000, "max": 12000})

    def test_entirely_unavailable_measurement_is_null(self):
        self.assertIsNone(runner.describe_samples([None, None]))

    def test_failed_only_series_has_no_fabricated_statistics(self):
        summary = runner.summarize_runs([{"status": "failed"}, {"status": "interrupted"}])
        self.assertEqual(summary["completed"], 0)
        self.assertEqual(summary["failed"], 1)
        self.assertEqual(summary["interrupted"], 1)
        self.assertEqual(summary["statistics"], {})


class CpuSelectionTest(unittest.TestCase):
    cores = {0: (0, 0), 1: (0, 0), 2: (0, 1), 3: (0, 2), 4: (1, 0), 5: (1, 1)}

    def core(self, cpu):
        return self.cores[cpu]

    def test_auto_selection_uses_distinct_physical_cores(self):
        self.assertEqual(runner.select_cpus(None, allowed={0, 1, 2, 3}, core=self.core), (0, 2, 3))

    def test_explicit_smt_siblings_are_rejected(self):
        with self.assertRaisesRegex(ValueError, "SMT siblings"):
            runner.select_cpus((0, 1, 2), allowed={0, 1, 2, 3}, core=self.core)

    def test_explicit_cpu_outside_affinity_is_rejected(self):
        with self.assertRaises(ValueError):
            runner.select_cpus((0, 2, 4), allowed={0, 1, 2, 3}, core=self.core)

    def test_coordinator_uses_spare_physical_core(self):
        self.assertEqual(runner.select_coordinator((0, 2, 3), allowed={0, 1, 2, 3, 4}, core=self.core), 4)
        self.assertEqual(runner.select_coordinator((0, 2, 3), allowed={0, 2, 3, 5}, core=self.core), 5)

    def test_coordinator_stays_unpinned_without_spare_core(self):
        self.assertIsNone(runner.select_coordinator((0, 2, 3), allowed={0, 1, 2, 3}, core=self.core))


class MetricsTest(unittest.TestCase):
    def test_unavailable_spans_leave_rates_null(self):
        loss = {"tx_submitted": 1, "tx_sent": 1, "send_queue_dropped": 0,
                "tx_socket_dropped": 0, "tx_application_dropped": 0,
                "rx_delivered": 2, "application_dropped": 0, "kernel_socket_dropped": 0}
        result = {role: {"loss": dict(loss)} for role in ("sender", "gateway", "receiver")}
        result["sender"].update(submitted=1, tx_seconds=0.0)
        result["receiver"].update(received=2, rx_seconds=None, missing=1, duplicates=1,
                                  out_of_order=0, truncated=0, corrupted=0)
        metrics = runner.run_metrics(result, SimpleNamespace(count=4, length=1400))
        self.assertIsNone(metrics["tx_submission_pps"])
        self.assertIsNone(metrics["rx_observed_pps"])
        self.assertIsNone(metrics["rx_valid_pps"])
        self.assertIsNone(metrics["rx_valid_mbit_s"])
        self.assertEqual(metrics["delivery_ratio"], 0.75)
        self.assertEqual(metrics["missing"], 1)
        self.assertEqual(metrics["duplicates"], 1)

    def test_only_role_relevant_loss_series_are_reported(self):
        loss = {"tx_submitted": 1, "tx_sent": 1, "send_queue_dropped": 0,
                "tx_socket_dropped": 0, "tx_application_dropped": 0,
                "rx_delivered": 0, "application_dropped": 0, "kernel_socket_dropped": 0}
        result = {role: {"loss": dict(loss)} for role in ("sender", "gateway", "receiver")}
        result["sender"].update(submitted=1, tx_seconds=1.0)
        result["receiver"].update(received=1, rx_seconds=1.0, missing=0, duplicates=0,
                                  out_of_order=0, truncated=0, corrupted=0)
        metrics = runner.run_metrics(result, SimpleNamespace(count=1, length=100))
        self.assertIn("sender.send_queue_dropped", metrics)
        self.assertNotIn("sender.kernel_socket_dropped", metrics)
        self.assertIn("receiver.kernel_socket_dropped", metrics)
        self.assertNotIn("receiver.tx_submitted", metrics)


if __name__ == "__main__":
    unittest.main()
