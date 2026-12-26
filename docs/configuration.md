# Organizing a handbook

Open a directory directly to discover Markdown recursively. Add a UTF-8 `.shadow-wiki.json` at its root when you want to curate the home page. Most projects only need to set a few fields.

```json
{
  "version": 1,
  "title": "Field notes",
  "headline": "A walk on the coast",
  "description": "Plan an outing and record what you find.",
  "include": ["README.md", "docs"],
  "exclude": ["docs/drafts"],
  "archives": ["docs/old"],
  "start": "README.md",
  "cards": [
    {"title": "Pack a bag", "page": "README.md#before-you-go", "description": "A short checklist"},
    {"title": "Identify a shorebird", "page": "docs/Shorebirds.md"}
  ],
  "categories": [
    {"title": "Birds", "paths": ["docs/Shorebirds.md", "docs/Log.md"]}
  ]
}
```

## Choose the scope

Use paths relative to the library root and forward slashes. Each path matches a file or a directory and its descendants. Leave `include` empty for all eligible files. An exclusion wins over an inclusion. These are literal paths. Git ignore patterns have no effect.

Discovery skips symbolic links, dot-prefixed entries, and directories named `build`, `out`, `node_modules`, `vendor`, `target`, `dist` and `__pycache__`. A single text file can be at most 16 MiB. Archives remain available for historical searches. External links are opened only on request.

## Design the home page

Use `start` to set the index link. A root `README.md` is used by default when present. Choose up to three cards with a title, a page and an optional description. The reader checks each target, including its heading. With no cards, the reader chooses up to three current pages automatically.

The first matching category wins. New pages automatically appear in their matching category or the default Guide group. Category titles must be unique. The built-in names All, Guide, Current, Archive, Health, Recent, Bookmarks and Reference are reserved.

## Keep it current

Save a new file under an included directory. The live reader updates automatically. In continuous integration, run `shadow-wiki . --check` on each proposed change. Check the [sample configuration](../examples/field-notes/.shadow-wiki.json) and [this handbook's settings](../.shadow-wiki.json) for working examples.
