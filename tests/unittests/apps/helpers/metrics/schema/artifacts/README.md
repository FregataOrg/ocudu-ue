# Metrics renderer test vector

Fixtures of `metrics_schema_test`, and the test vector a parser of the OCUDU metrics output can check
itself against. They describe a struct that exists only in the test, so unlike the application schema
they cannot be obtained from a binary. Regenerate every file here with:

```bash
OCUDU_UPDATE_METRICS_ARTIFACTS=1 ./tests/unittests/apps/helpers/metrics/schema/metrics_schema_test
```

`metrics_schema_test` fails when these files disagree with the renderers, so a change in how a metric
is rendered shows up as a diff here.

## The schema itself is not checked in

Ask the binary for it:

```bash
gnb --dump-metrics-schema
```

Each application reports the metrics it can actually emit, so the dump matches the binary that
produced a given log. The schema carries a `schema_major` and a `schema_hash` derived from the metric
descriptors, both printed once by the application at startup.

## Files

| File | Contents |
|---|---|
| `conformance_schema.yml` | Schema of the synthetic conformance metrics. |
| `conformance.log` | Log line rendered from the conformance metrics. |
| `conformance.json` | JSON rendered from the same conformance metrics. |

## Using this as a parser test vector

The conformance metrics exercise every display format, absent value policy and cardinality the
renderers support, exactly once. A parser that decodes `conformance.log` using
`conformance_schema.yml` should reach the values in `conformance.json`, with one documented
difference: the log renders a metric with no value as `n/a`, while JSON applies the per field
`absent` policy from the schema, which may omit the key, write `0` or write a sentinel.
