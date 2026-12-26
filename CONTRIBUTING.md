# Contributing to Shadow Wiki

A useful bug report includes a tiny Markdown example, the result you expected, the result you saw and your operating system. Keep private documents and configuration out of issues. For changes to the UI, include keyboard navigation and a narrow window in your checks.

## Build and test

Start with the [build instructions](README.md#build). Use a separate directory under `build` for each toolchain. The reader tests run headlessly.

```sh
cmake --build build/release --parallel 4
ctest --test-dir build/release --output-on-failure
build/release/shadow-wiki . --check
build/release/shadow-wiki examples/field-notes --check
python3 -m venv build/lint
build/lint/bin/pip install lizard==1.24.1
build/lint/bin/lizard -w -C 15 src tests include bench
```

Use C++20, keep the build warning-free and keep each function at or below 15 cyclomatic complexity. Follow the repository's clang-format style. Add a regression test and update the relevant guide. Changes to the shared reader should work both in a window and in an embedded context. Application-specific adapters belong to the application.

## Measure a change

```sh
python3 bench/benchmark.py --reader build/release/shadow-wiki --pages 1000 --runs 5
```

This generates a linked collection under the build directory and reports the median duration of a fresh check and a fresh search, including process startup and indexing. For a comparison, use the same machine, build type and page count. The benchmark verifies its answers and removes its temporary pages.

## Send a change

Open a pull request with a focused description, reproduction steps and the checks you ran. Identify substantial AI assistance, the tools involved and the affected files. Human authors are responsible for checking the submitted work and its provenance.

Shadow Wiki uses [GPL-3.0-only](LICENSE) and offers [commercial terms](LICENSES/LicenseRef-ShadowWiki-Commercial.txt) separately. Contributions require project-specific rights for both distribution paths. The [individual agreement](CLA.md) and [corporate agreement](CORPORATE-CLA.md) are drafts for maintainer review. Reports and proposals are welcome while the agreements are under review. Please wait for the maintainer to confirm the final forms before signing. Keep signed documents and personal details private.

Before merging an outside contribution, maintainers must confirm the approved agreement version and coverage of every author and applicable rights holder. An automated test result or a checked box cannot replace that review.
