# Reading and writing

Run `shadow-wiki` in a Markdown folder, pass a directory as the first argument, or use `shadow-wiki --project DIRECTORY`. Choose the library name in the top bar to switch folders. Start with the [sample](../examples/field-notes/README.md) if you want a small library to experiment with.

## Get around

| Action | Shortcut |
| --- | --- |
| Search across the library | Ctrl+K |
| Find text in an article | Ctrl+F |
| Next or previous match | F3 or Shift+F3 |
| Back or forward | Alt+Left or Alt+Right |
| Bookmark this page | Ctrl+D |
| Open or close a tab | Ctrl+T or Ctrl+W |
| Dismiss a search | Escape |

Use **Links** to explore references and backlinks. Bookmarks, tabs, recent visits and reading preferences are stored separately for each library under the user configuration directory, in a `shadow-wiki` subdirectory. Moving a library to a different absolute path starts a separate session.

## Write a page

Save a UTF-8 `.md` or `.markdown` file with a descriptive first heading. The reader polls for changes in the background and reuses parsed pages when their size and modification time are unchanged. If an edit breaks the configuration, the last successful catalogue stays visible while you fix it.

Use a normal Markdown link such as `[Packing](../README.md#before-you-go)`. In wiki links, `[[Log|sighting log]]` opens `Log.md` beside the current page and uses the label after the bar. Try `[[Log#Day one]]` for a heading. Prefer ordinary Markdown links when the same pages are also read on a code hosting site. Filenames containing `#` are skipped because it separates a page from a heading.

Choose **Source** to open a file. Set `SHADOW_WIKI_EDITOR` to the executable path of your preferred editor. The reader passes `--goto file:line` to Code and Codium and `+line file` to other configured editors. Otherwise it tries the desktop association for supported text formats. It copies the location if it cannot launch an editor.

## Check a library

```sh
shadow-wiki . --check
shadow-wiki . --search 'your search terms'
shadow-wiki . --catalog > /tmp/my-handbook.json
```

Checks report missing local targets, heading fragments and configured landing pages. They do not contact external websites. A check with findings, a search without matches or a load failure exits with status 1. Invalid usage exits with status 2. A successful command exits with status 0.

The catalogue includes page text. Treat exported catalogues like the source documents. For a shared repository, see [organizing a handbook](configuration.md) to choose which files to include.
