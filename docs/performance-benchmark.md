# PRIME performance benchmark

## Purpose

The benchmark measures the native C++ engine on deterministic synthetic roster and demand data. It reports input-validation time and allocation time separately, plus the number of assigned and unfilled slots. It does not impose a pass/fail performance threshold and must not be used as a production capacity guarantee.

## Run locally

Build the release executable first:

```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release -DBUILD_TESTING=OFF
cmake --build build --config Release --parallel 2
```

Run the default 5,000-officer, 30-day, five-zone workload:

```bash
python benchmarks/benchmark_allocator.py --executable build/prime
```

Increase the workload:

```bash
python benchmarks/benchmark_allocator.py \
  --executable build/prime \
  --officers 20000 \
  --days 60 \
  --zones 5 \
  --required-per-demand 5 \
  --json-output results/prime-benchmark.json
```

The engine enforces 100,000 officer and 100,000 total demand-slot limits. The benchmark validates argument ranges before generating files.

## Measurements

The JSON output records:
- Platform and Python runtime.
- SHA-256 hash of the exact native executable.
- Synthetic roster and demand dimensions.
- Native input-validation elapsed time.
- Native allocation elapsed time.
- Assigned and unfilled slot totals and fill rate.

The tool runs one measurement per invocation. For useful comparisons, run multiple repetitions on an otherwise idle machine, use the same executable hash and workload dimensions, and compare medians. Record CPU, memory, compiler, build flags, and host conditions with any externally published benchmark.

## Continuous integration

The CI workflow runs a 5,000-officer, 150-demand-row synthetic workload after all three native/Python platform test jobs pass. The JSON result is retained as the `prime-allocation-benchmark` workflow artifact for 30 days. The CI job records measurements; it does not fail on a timing threshold because runner performance varies.

## Interpretation limits

The workload is synthetic and does not model agency data distributions, complex shift patterns, qualification rarity, travel time, leave, policy exceptions, or production contention. A successful benchmark is not a guarantee of service capacity or response time. Use representative, approved synthetic datasets and a separate load test before operational deployment.
