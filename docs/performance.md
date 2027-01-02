# Host performance

If your application makes many calls, try keeping a plug-in open. If each request needs fresh state,
try a pool. If your application starts a new process for each request, try a disk cache.
Measure your own guest before you decide.

## Native measurements

The SDK sent a four-byte message to an echo plug-in on three GitHub Actions runners.
On each runner, opening a plug-in with a warm disk cache took less time than compiling
it again. A first open with an empty cache also paid for directory creation and writes.

Each value is the median of five run medians in **nanoseconds per sample**.
One sample includes the call and any cleanup. Both batch cases measure a complete
group of 16 requests with up to four concurrent tasks. For all other cases a sample is one request.
See [the case descriptions](tasks.md#compare-startup-and-call-costs) for the setup.

| Case | Samples per run | Linux x86-64 | macOS arm64 | Windows x86-64 |
| --- | --- | --- | --- | --- |
| `open` | 51 | 2,585,473 | 2,289,750 | 4,571,300 |
| `cold_open` | 51 | 3,130,547 | 3,664,167 | 10,487,500 |
| `cached_open` | 51 | 470,042 | 658,084 | 1,819,400 |
| `instantiate` | 201 | 104,005 | 109,416 | 248,600 |
| `pool` | 201 | 70,896 | 57,625 | 104,500 |
| `pool_wait` | 201 | 63,655 | 57,417 | 102,700 |
| `batch_pool_1` | 51 | 1,236,948 | 1,153,459 | 2,157,000 |
| `batch_pool_4` | 51 | 682,890 | 724,958 | 1,002,300 |
| `warm_call` | 1,001 | 15,565 | 9,750 | 1,600 |
| `warm_metrics` | 1,001 | 16,447 | 9,750 | 1,600 |
| `warm_trace` | 1,001 | 16,665 | 7,875 | 1,600 |

Compare cases within a column. Hardware, system clocks and load differ between runners.
On macOS, the five `warm_call` medians ranged from 7,958 to 12,167 ns.
The lower median for tracing does not establish a speed improvement.
The trace receiver only counted events in memory.

## Allocations

All three runners gave the same counts. Each row gives totals for **100 calls** on the calling
Blood thread after five warm-ups. Input size is measured before JSON encoding.
These counters exclude C and Wasmtime allocations. Allocated bytes accumulate over the test.

| Case | Heap allocations | Bytes allocated |
| --- | --- | --- |
| `bytes_4` | 100 | 1,200 |
| `text_4` | 100 | 1,200 |
| `json_4` | 100 | 1,400 |
| `bytes_65536` | 100 | 6,554,400 |
| `text_65536` | 100 | 6,554,400 |
| `json_65536` | 300 | 19,663,600 |

## Test conditions

[Run 53237832923](https://github.com/Eleven19/extism-blood-sdk/actions/runs/53237832923)
used [commit a54d493](https://github.com/Eleven19/extism-blood-sdk/commit/a54d493b5bc9dbd110873f026164a862869ed79a)
on 2 January 2027 UTC, after the call optimizations. The package still carried version 0.9.0
at that commit. The release build used Blood 0.0.30, Wasmtime 48.0.12, the default CPU target,
four Blood threads and five warm-ups per case. Linux and Windows had four logical CPUs each.
macOS had three.

The [raw reports](https://github.com/Eleven19/extism-blood-sdk/tree/main/benchmarks/baselines)
include each run's median, 95th percentile and allocation counts. CI also saves the reports as
workflow artifacts.

## Check a change

Run these commands at the repository root. Use `python` on Windows. Keep the first report
when you change the SDK. Use the same computer and build settings for both runs.

```sh
python3 benchmarks/run.py --runs 5 --output dist/before.json
# Make the change, then run the next two commands.
python3 benchmarks/run.py --runs 5 --output dist/after.json
python3 benchmarks/compare.py dist/before.json dist/after.json
```

The comparison needs at least three runs per report. It checks the median and the
95th percentile separately. For each timing measure, the median of the new runs must
exceed **all three** limits to trigger a warning.

- The largest value in the baseline runs.
- The baseline median plus 20 percent.
- The baseline median plus four times the median absolute deviation. This measures
  how far the runs usually fall from their median.

For each allocation counter, a warning means the new median exceeds the largest baseline value.
The command returns 0 for no increase above a limit, 1 for a warning and 2 for invalid or
incompatible reports. CI uses `--advisory` to show warnings without failing the build.
Repeat a warning on the same hardware before attributing it to a code change.
