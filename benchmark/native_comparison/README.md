# Native ephemeris throughput comparison

This benchmark measures native single-threaded API calls, not Python, Dart,
JavaScript, or WASM binding overhead. All four implementations use their
normal numerical ephemerides and public calculation interfaces. There is no
combined binary linking Swiss Ephemeris and Taiyin; obtain each Swiss source
tree and its data separately under its own license.

## Data and workload

- Taiyin Ephemeris C++ 1.4.0 development snapshot (`85bd24c`, public tree)
  and RustEph 0.1.0 development snapshot (`f910574`), plus the batch/FMA
  optimization derived from those versions: the exact same eleven
  OPM2 files from `shard-025-jd-2382295` of the
  [full DE441 v2 release](https://github.com/RedSC1/taiyin-ephemeris/releases/tag/opm2-de441-full-v2).
  The C++ route is explicitly OPM2, with no packaged data or automatic
  fallback; Rust opens the same files. See `opm2.sha256`.
- Swiss Ephemeris 2.10.03: its DE441 `sepl_18.se1` and `semo_18.se1` files.
  Swiss Ephemeris 3.00.01: its DE441 `sepl_18.se3`, using
  `SE3_NOBUILTIN` to select the original external compressed data file.
  The driver checks the position return flags and reports the opened file
  and JPL release.
- Positions: 4,096 TT epochs per batch. The sequential grid uses 15-minute
  intervals from J2000; the spread grid permutes 4,096 epochs across 30
  Julian years. The ten-body workload calculates Sun, Moon, Mercury,
  Venus, Mars, Jupiter, Saturn, Uranus, Neptune and Pluto at each epoch.
  Each call returns Cartesian apparent position and velocity in the true
  ecliptic of date. The libraries use their own default astronomical
  models and numerical implementations (not a forced common algorithm).
  Sequential and spread charts are also measured through the actual
  same-epoch batch APIs in C++ and Rust. The fixed-seed random workload
  uses 16,384 single-body samples or 4,096 ten-body epochs in 1900–2000.
  Separate geometric, astrometric and apparent ICRF chart timings isolate
  the cost of the corrections. Swiss uses its corresponding single-body
  calls at one epoch per chart.
- Eclipses: 68 consecutive global solar and 69 consecutive global lunar
  eclipses from J2000 UT1, with contacts. Advance each next-event search
  by one second from the previous maximum to avoid duplicate events.
  The Dallas local solar search uses 30 annual starts, east longitude
  −96.797°, latitude 32.7767°, altitude 131 m, with local visibility.
  Annual queries can return the same event. The libraries retain their
  native definitions of geometric/visible maximum and contacts, so the
  local timings compare native search workloads, not identical output fields.

The drivers reject failed calls, check monotonic global-event dates,
check the outer global contacts, and print event classifications and
maximum times separately from the timed sections. The position checksums
are computed in AU and AU/day. Each timed case warms once, then reports the
median elapsed time of seven rounds divided by the operation count. Data
loading, build time, and output serialization are excluded.

## Build and reproduce

From the Taiyin repository root on Linux, using the same GCC optimization
level for the C++ drivers and Swiss C sources:

```sh
cmake -S . -B build-perf -DCMAKE_BUILD_TYPE=Release \
  -DTAIYIN_BUILD_CHINESE_METAPHYSICS_EXTENSIONS=OFF \
  -DTAIYIN_BUILD_MAINTAINER_TOOLS=OFF
cmake --build build-perf --target taiyin_ephemeris -j4
g++ -std=c++11 -O3 -DNDEBUG -Iinclude \
  benchmark/native_comparison/taiyin.cpp build-perf/libtaiyin_ephemeris.a \
  -pthread -o /tmp/taiyin-native-bench
/tmp/taiyin-native-bench /path/to/shard-025-jd-2382295
```

In a separate checkout of RustEph, copy `rusteph.rs` into
`examples/compare_performance.rs` and run:

```sh
cargo run --release --locked --example compare_performance -- /path/to/shard-025-jd-2382295
```

For Swiss 2/3, build the version's original C sources separately with
`gcc -O3 -DNDEBUG` (`-DSE3_NOBUILTIN` for Swiss 3), archive the object files,
then link the driver with that archive and run it against the corresponding
compressed-file directory:

```sh
g++ -std=c++11 -O3 -DNDEBUG -I/path/to/swiss-source \
  benchmark/native_comparison/swiss.cpp /path/to/libswe.a -lm -o /tmp/swiss-native-bench
/tmp/swiss-native-bench /path/to/swiss-compressed-data
```

For comparable results run all four drivers sequentially on the same
machine and CPU core (e.g. `taskset -c 2`), with no concurrent benchmark
or compilation jobs. Repeat in reverse order to check order effects.

## Interpretation

The [original two-run timing results](results-arch-i7.tsv) were collected on an Intel
Core i7-4785T under Arch Linux, with GCC 16.2.1 and Rust 1.96.0 Release
builds pinned to CPU 2. The original Rust driver inadvertently requested
acceleration as well as velocity. It has been corrected to request position
and velocity only, as in the other drivers.

The [batch optimization rerun](results-batch-arch-i7.tsv) uses the same
machine, compiler versions, CPU core, and SHA-256-verified OPM2 inputs,
with the corrected driver for both baseline and optimized builds. Each
entry is the median of seven warm rounds, from one serial run (not the
average of two runs). C++ uses the default 512-entry segment cache and
Rust uses its unchanged default cache. Rust is built for the generic x86-64
target; the fused Chebyshev recurrence uses runtime FMA detection, rather
than a globally enabled target feature.

For every engine, 101 randomly selected epochs × 10 bodies × 3 modes
were also written as Cartesian positions and velocities (AU and AU/day).
Each optimized engine matched its own baseline in all 3,030 rows,
and its batch output matched its individual calls exactly. The hardware
FMA recurrence matched the portable fused recurrence in the separate
1,025-point regression test. C++ and Rust had the same maximum mutual
differences before and after optimization: about 2.20e-11 AU in position
and 1.54e-12 AU/day in velocity. In the geometric ICRF comparison, maximum
direction differences relative to Swiss 2 and 3 were 3.481 and 1.630 mas,
respectively; these compare different ephemeris files and modeling
conventions, not the compression error alone.

The [segment rotation rerun](results-rotation-arch-i7.tsv) repeats the
same benchmark and compares the already-optimized batch/FMA version to
the version that prepares the intrinsic OPM2 rotation at segment decode.
Neither segment cache
capacity was increased. The optimized C++ cache bucket stores one
immutable rotation per decoded segment, and Rust stores it alongside
the decoded coefficient block. The rotation depends only on the OPM2
file and segment, not the caller's precession, nutation or output frame.
The 3,030 apparent/geometric state rows and 167 eclipse-search results
were unchanged within each engine. A separate same-file probe using
2,816 raw states over 11 bodies, including segment boundaries, also
matched position, velocity and acceleration exactly before and after
the change in each engine.

The subsequent [Rust-only position evaluation rerun](results-position-only-arch-i7.tsv)
compares the rotation-optimized Rust baseline with component-aware OPM2,
SPK and Kepler evaluation. Intermediate light-time and Shapiro
position queries now skip unrequested velocity/acceleration work; the
convergence criterion, retarded epoch and final velocity evaluation are
unchanged. The four binaries were run serially on the same Arch core
with the same seven-round timing procedure. The 3,030 state rows and
167 eclipse-search results again matched the Rust baseline exactly.
The separate 4,641-row DE441 OPM2 test also verified that position-only
results matched the position component of full state evaluation, including
segment seams. The C++ source was not changed or rebenchmarked in this run.

The [C++ component and route allocation rerun](results-route-components-arch-i7.tsv)
compares that C++ rotation-optimized baseline with the version that keeps
light-time intermediate callbacks position-only, pins immutable catalog
descriptors instead of copying them, and avoids building a route queue when
its order is already established. The latest Rust position-only build and
both Swiss binaries were also rerun serially on the same core and data.
The main README reports this latest serial run.
All 3,030 C++ state rows and 167 eclipse outputs matched the C++ baseline
exactly; the existing route precedence and cache capacities were unchanged.
The gain is modest: the ordinary routed C++ path still performs substantially
more dispatch work than Rust's explicit-source path.

The two same-OPM2 implementations returned the same 68 solar and 69 lunar
eclipse classifications and the same 30 Dallas search results, with their
reported maximum times agreeing to 0.121 ms or better in the rerun (the CSV-like output
is rounded to a single double JD). Both Swiss versions returned the same
global eclipse sequence and classification as Taiyin. Seven Dallas queries
return the same May 2012 sunset event: Taiyin retains its geometric annular
maximum and reports visibility separately, while Swiss reports a partial
visible maximum before sunset. This is an output-convention difference;
an explicit Taiyin visibility query for that event confirmed a geometric
Sun altitude of −3.04° and a separate visible maximum at sunset, with
no visible interior contacts. The two greatest-phase definitions differ
by about 14 minutes in the legacy outputs.
Do not interpret the local timing row as a comparison of identical
geometric and visibility solutions. These timings are not accuracy bounds.
