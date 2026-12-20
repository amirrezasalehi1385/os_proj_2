# OS project — reproducible benchmark extension

The benchmark is already integrated into this advanced C11/POSIX project. The grader and student API are unchanged. The instructor archive includes `reference_results/`, containing actual reference timings on Linux; the student archive does not. Do not treat reference timings as minimum performance requirements.

## Setup

From the extracted project directory (inside Docker, WSL2 or native Linux), run the commands below. The enhanced generator is already in `src/generator.c`; no copying or changes are needed. The starter public test will fail until the corresponding TODOs are implemented.

```sh
make clean && make
make test
```

The default TCP invocation emits the original records with the same xorshift32 sequence and exact alert matches; the optional `OSLAB_WORKLOAD=rich` changes non-login message text and timestamps using a separate PRNG, not the severity or login-failure sequence. `src/student.c`, `src/lab.h` and the private grader are not modified. The new input remains within all provided parser field limits. The seed is fixed for fair comparisons. The synthetic time-of-day advances once per record and wraps after 86,400 records; it is not wall time. Alert windows in the assignment use the monotonic processing clock, not the text timestamps. The 40% ERROR, 30% WARN, 30% INFO approximate mix (including 20% exact login-failure records) is deliberately stress-heavy, not a measured real-world severity distribution.

## Run the reference workload

```sh
python3 benchmark_extended.py --profile rich --records 50000 --trials 5 --output my_results
```

Defaults: 1, 5, 10 producers × 1, 2, 4, 8 processing workers × 5 measured repetitions, plus 1 unmeasured warmup per configuration. Each producer emits 50,000 records. Capacity 256, seed 123, unpaced input, WORK_US=0. Case order is shuffled reproducibly each round. Each run verifies total accepted and processed, exact per-server ERROR and WARN counts, no runtime failure, no interruption, and queue peak within capacity. No artificial worker delays are used. Exact time-dependent alert counts are not used as a correctness oracle; the existing injected-clock tests are for those semantics.

A shorter run covering the four configurations in the original handout:

```sh
python3 benchmark_extended.py --profile rich --servers 1,10 --workers 1,4 --records 50000 --trials 5 --output basic_results
```

Optional queue contention experiment (capacity 1, 16, 256):

```sh
python3 benchmark_extended.py --profile rich --servers 10 --workers 1,4,8 --capacities 1,16,256 --records 50000 --trials 5 --output pressure_results
```

Use `--profile classic` (the script default) for the original log sequence, or explicitly select `--profile rich` for the larger and more varied workload. Run `python3 benchmark_extended.py --help` for supported options. Set `--delay-us` for a paced workload if desired, but do not compare paced results against unpaced as if inputs were equivalent. Use unique output directories for different runs. The benchmark stops on a failure; partial raw results may remain.

Outputs: `raw.csv` (one row per measured run), `summary.csv` (median time/throughput, min/max and standard deviation of throughput, median CPU%, peak RSS and queue occupancy, speedup and parallel efficiency), `environment.json` (OS, CPU quota/affinity, settings and executable hashes). `speedup_vs_1` uses median single-worker time for the same server count and queue capacity; efficiency = speedup / workers.

CPU and RSS are **collector-process-only** measurements from the existing summary, excluding generator and audit-child CPU/RSS. Linux peak RSS may reflect the process-launch environment and should not be overinterpreted (the sample environment reports an identical high-water mark across runs). End-to-end throughput includes process startup, socket I/O and queue contention; it is not a CPU-only microbenchmark. More workers can reduce throughput. Compare within the same machine and environment, do not use the instructor measurements as a speed requirement.

## Export the same workload as files

```sh
python3 generate_corpus.py --servers 10 --records 50000 --seed 123 --output corpus_new
# Or generate a larger dataset on demand:
python3 generate_corpus.py --servers 10 --records 1000000 --seed 123 --output corpus_large
```

The export writes one gzip file per server and `manifest.csv` with counts and SHA-256 digests of the uncompressed records. It uses the same rich generator code as the live TCP experiment. The live benchmark generates the input on demand; it does not read the exported files. The included `corpus/` (500,000 records, 50,000 per server) is synthetic, not collected from real servers. It is suitable for offline inspection, parser experiments and future replay extensions.

Example direct output: `./bin/loggen --stdout 1 10 123`.

## Public datasets for optional extensions

Loghub (https://github.com/logpai/loghub) provides real Linux, Apache, OpenSSH and HDFS logs. Their formats differ from the lab protocol; students would need a separate normalization/replay adapter and would not have the same expected alert counts. Cite Loghub if using its data. It is not required for this synthetic benchmark.
