# ![Shadow Wiki](docs/assets/banner.svg)

<div align="center">

**Turn a folder of Markdown into a searchable desktop wiki.**<br> Read offline, follow backlinks and jump straight to the right line in your editor.

<p>
  <a href="https://github.com/cyberfracture/shadow-wiki/releases/latest"><img src="docs/assets/download.svg" alt="Download Shadow Wiki"></a>
  <a href="#build"><img src="docs/assets/build.svg" alt="Build from source"></a>
  <a href="docs/reading.md"><img src="docs/assets/guide.svg" alt="Reader guide"></a>
  <a href="docs/embedding.md"><img src="docs/assets/embed.svg" alt="Embed in C++"></a>
</p>

<p>
  <a href="https://github.com/cyberfracture/shadow-wiki/actions/workflows/quality.yml"><img src="https://github.com/cyberfracture/shadow-wiki/actions/workflows/quality.yml/badge.svg?branch=main" alt="Quality workflow status"></a>
  <a href="docs/configuration.md"><img src="docs/assets/markdown.svg" alt="Offline Markdown"></a>
  <a href="https://github.com/cyberfracture/nuski"><img src="docs/assets/nuski-ui.svg" alt="Native UI built with Nuski"></a>
  <a href="#build"><img src="docs/assets/cpp.svg" alt="C++20"></a>
  <a href="LICENSE"><img src="docs/assets/license.svg" alt="GPL-3.0-only"></a>
</p>

</div>

<p align="center">
  <a href="docs/assets/field-notes.png"><img src="docs/assets/field-notes.png" width="100%" alt="Shadow Wiki in dark mode showing the Field Notes home page, with three starting points, bookmarks and a list of Markdown files"></a>
</p>

## Try it

Open a directory in Shadow Wiki and keep editing the Markdown in your usual tools. New pages, edits and moves appear as you work. The reader builds its index on your machine and saves your tabs, bookmarks and reading position separately for each folder.

Once you’ve [built the reader](#build), open the [Field Notes example](examples/field-notes/README.md) from the project directory.

```sh
build/release/shadow-wiki examples/field-notes
```

Choose **Identify a shorebird** and follow the **sighting** link to the log. Press **Alt+Left** to return. Now save a new Markdown page in the same folder and press **Ctrl+K** to find it by title.

<table>
  <tr>
    <td width="50%" valign="top">
      <a href="docs/assets/shorebirds.png"><img src="docs/assets/shorebirds.png" width="100%" alt="The Shorebirds article in light mode, with a comparison table and a Related Reading sidebar"></a>
      <br><strong>Follow a trail of links</strong><br>
      See which pages link back to the article you’re reading.
    </td>
    <td width="50%" valign="top">
      <a href="docs/assets/search.png"><img src="docs/assets/search.png" width="100%" alt="Searching the Nuski handbook for window shows section titles, snippets and an option to include archives"></a>
      <br><strong>Jump to a section</strong><br>
      Search the whole library with <kbd>Ctrl</kbd> + <kbd>K</kbd> or find text on a page with <kbd>Ctrl</kbd> + <kbd>F</kbd>.
    </td>
  </tr>
</table>

## Download

Prebuilt desktop packages for macOS, Windows and Linux are published on [GitHub Releases](https://github.com/cyberfracture/shadow-wiki/releases/latest) alongside `SHA256SUMS`.

| Platform | Package | Notes |
| --- | --- | --- |
| macOS (Apple Silicon & Intel) | `shadow-wiki-<ver>-macos-universal.dmg` | Universal app bundle (macOS 13.3+), drag to Applications |
| Windows (x64) | `shadow-wiki_<ver>_windows_amd64_setup.exe` | User-scope installer; portable `.zip` also provided |
| Debian / Ubuntu (amd64) | `shadow-wiki_<ver>_amd64.deb` | Install with `sudo apt install ./shadow-wiki_<ver>_amd64.deb` |
| Arch Linux (x86_64) | `shadow-wiki-<ver>-1-x86_64.pkg.tar.zst` | Install with `sudo pacman -U ./shadow-wiki-<ver>-1-x86_64.pkg.tar.zst` |
| Linux (AppImage, x86_64) | `shadow-wiki-<ver>-x86_64.AppImage` | Portable glibc 2.35+ bundle with `.zsync` delta updates |

Launch Shadow Wiki without arguments to open the bundled handbook, or pass any local Markdown directory on the command line. Desktop packages are currently unsigned; verify downloads against `SHA256SUMS` before running.

## Build

On Linux, install Git, CMake 3.24 or newer, Ninja, a C compiler, a C++20 compiler and a desktop font such as DejaVu Sans. The first configure downloads any missing dependencies. Once built, the reader and link checker work offline.

```sh
git clone https://github.com/cyberfracture/shadow-wiki.git
cd shadow-wiki
cmake -S . -B build/release -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build/release --parallel 4
ctest --test-dir build/release --output-on-failure
build/release/shadow-wiki .
```

The last command opens Shadow Wiki’s own handbook. Replace `.` with the path to your notes. The [reader guide](docs/reading.md) covers shortcuts, bookmarks and editor setup.

If you downloaded the source ZIP, open a terminal in the extracted folder and start with the first `cmake` command. To use a local Nuski checkout, add `-DSHADOWWIKI_NUSKI_ROOT=/path/to/nuski` to that command.

### Install or package

```sh
cmake --install build/release --prefix "$HOME/.local"
cpack --config build/release/CPackConfig.cmake -B build/packages
```

The first command installs the reader in `$HOME/.local/bin`. Add that directory to your `PATH` to run `shadow-wiki` from anywhere. The second creates a Linux archive under `build/packages`.

## Make it yours

**For a team handbook**, add an optional [`.shadow-wiki.json`](.shadow-wiki.json) to choose a title, starting pages, categories and archives. Point a category at a directory and new pages join it automatically. See [Organizing a handbook](docs/configuration.md) for a complete example.

**For a desktop app**, use the same reader as a [Nuski](https://github.com/cyberfracture/nuski) widget. Link `ShadowWiki::Markdown` to read local files or `ShadowWiki::Reader` to supply your own catalogue. The [embedding guide](docs/embedding.md) includes a working C++ window and CMake setup.

<p align="center">
  <a href="docs/assets/nuski.png"><img src="docs/assets/nuski.png" width="100%" alt="The Nuski application guide open in Shadow Wiki, with a bookmarked section, syntax-highlighted C++ code, page outline and related reading"></a>
</p>

In the [Nuski application guide](https://github.com/cyberfracture/nuski/blob/main/docs/application.md), you can copy a code block or jump between sections using the outline. Set `SHADOW_WIKI_EDITOR` to your editor executable and choose **Source** to open the file at the section you’re reading.

## Work from the terminal

```sh
shadow-wiki examples/field-notes --open 'README.md#before-you-go'
shadow-wiki examples/field-notes --search sanderling
shadow-wiki examples/field-notes --check
shadow-wiki examples/field-notes --catalog
```

Only `--open` launches a window here. Use `--search` to print matching sections and line numbers, or `--catalog` to inspect the JSON behind the reader.

Add `shadow-wiki . --check` to a documentation build. A broken local link, missing heading or invalid landing page produces a finding and a nonzero exit code.

## Contributing

A small Markdown example makes a great bug report. For a code change, start with the [test and review guide](CONTRIBUTING.md) or [measure indexing and search](CONTRIBUTING.md#measure-a-change) before and after your change.

<p align="center">
  <a href="https://github.com/cyberfracture/shadow-wiki/issues/new"><img src="docs/assets/issue.svg" alt="Report an issue"></a>
  <a href="CONTRIBUTING.md"><img src="docs/assets/contribute.svg" alt="Contribute to Shadow Wiki"></a>
</p>

## Licensing

Shadow Wiki is available under [GPL-3.0-only](LICENSE). [Separate commercial terms](LICENSES/LicenseRef-ShadowWiki-Commercial.txt) are available by agreement with Cyber System Technologies LLC. See [components and notices](THIRD_PARTY.md) for the dependencies and their licenses.
