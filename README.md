# Shadow Wiki

Read a folder of Markdown as a desktop handbook. Follow a link to a section, see which pages point back to it, and jump from a search result to the source file in your editor. Leave the reader open while you write. It picks up new pages, moves and edits automatically.

Shadow Wiki is a native C++20 application and an embeddable widget built with [Nuski](https://github.com/cyberfracture/nuski). Reading and indexing happen locally. You can use an existing repository, a collection of personal notes or a team handbook. You control where the files live and how you share them.

## Try it

Once built, run the following commands from the checkout.

```sh
build/release/shadow-wiki examples/field-notes
build/release/shadow-wiki .
build/release/shadow-wiki /path/to/your/notes
```

In the field notes, choose **Identify a shorebird**, follow the link to the sighting log and use **Alt+Left** to return. Press **Ctrl+K** to search across the collection. To try live updates, save a new Markdown file alongside the log and search for its title.

## Build

Use CMake 3.24 or newer, Ninja, a C compiler and a C++20 compiler. The commands below target Linux. Install a desktop font such as DejaVu Sans for text rendering. The first configure can download pinned dependencies. Later reading and link checks work offline.

```sh
git clone https://github.com/cyberfracture/shadow-wiki.git
cd shadow-wiki
cmake -S . -B build/release -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build/release --parallel 4
ctest --test-dir build/release --output-on-failure
cmake --install build/release --prefix "$HOME/.local"
```

Run `$HOME/.local/bin/shadow-wiki .` to open this handbook. Add that bin directory to your PATH for the shorter `shadow-wiki` command. Use `cpack --config build/release/CPackConfig.cmake -B build/packages` to assemble a local archive.

For a local Nuski checkout, add `-DSHADOWWIKI_NUSKI_ROOT=/path/to/nuski` to the configure command. See the [embedding guide](docs/embedding.md) for dependency overrides and library targets.

## Work from the terminal

```sh
shadow-wiki examples/field-notes --open 'README.md#before-you-go'
shadow-wiki examples/field-notes --search shorebird
shadow-wiki examples/field-notes --check
shadow-wiki examples/field-notes --catalog
```

Only the first command opens a window. Use `--check` in a documentation build to catch missing local links, headings and landing pages. Use `--catalog` to inspect the JSON that drives the reader.

## Make it yours

- [Reading and writing](docs/reading.md) covers shortcuts, sessions, links and the editor handoff.
- [Organizing a handbook](docs/configuration.md) shows how to add a title, starting points and an archive. A configuration file is optional.
- [Embedding](docs/embedding.md) shows how to put the reader in a Nuski application and supply a custom catalogue.
- [Contributing](CONTRIBUTING.md) covers testing, benchmarks and review.

## Licensing

Shadow Wiki is available under [GPL-3.0-only](LICENSE). [Separate commercial terms](LICENSES/LicenseRef-ShadowWiki-Commercial.txt) are available by agreement with Cyber System Technologies LLC. See [components and notices](THIRD_PARTY.md) for the dependencies and their licenses.
