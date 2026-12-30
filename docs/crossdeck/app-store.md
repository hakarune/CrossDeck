# The app store: catalogs you choose

CrossDeck has no store server of its own. The store works from **catalog
links**: each is the address of a JSON file listing apps. One link comes
preset, the [CrossDeck Apps](https://github.com/hakarune/CrossDeck-apps)
catalog on GitHub, where every app's source can be read; the reader can
remove it and add others. The
store reads those files only when the reader asks it to (Check for updates,
or opening a catalog), and downloads only what the reader picks.

This keeps the device local and private: nothing is fetched on a schedule,
and nothing is sent but the requests for the files themselves.

## A catalog

A catalog is one JSON file anyone can host: a GitHub release asset, GitHub
Pages, any web server, or a file on the card.

```json
{
  "catalog": 1,
  "name": "CrossDeck Games",
  "description": "Games ported from CrossRetro.",
  "homepage": "https://github.com/hakarune/crossdeck-apps",
  "icons": {
    "url": "https://raw.githubusercontent.com/hakarune/CrossDeck-apps/main/icons.bin",
    "size": 77460,
    "sha256": "51c0...7d"
  },
  "apps": [
    {
      "id": "io.github.hakarune.mancala",
      "title": "Mancala",
      "description": "Sow seeds round the board. Three levels, or two players.",
      "version": "1.0.2",
      "tags": ["game", "kids"],
      "requires": [],
      "min_runtime": "1.0",
      "size": 48213,
      "sha256": "9f2c...e1",
      "url": "https://github.com/hakarune/crossdeck-apps/releases/download/mancala-1.0.2/mancala.zip",
      "icon": "https://github.com/hakarune/crossdeck-apps/releases/download/mancala-1.0.2/icon.png",
      "website": "https://github.com/hakarune/crossdeck-apps/tree/main/mancala",
      "authors": ["Ace Elliott"],
      "changes": "Fixes the seed count after a capture."
    }
  ]
}
```

| Key | Needed | Meaning |
| --- | --- | --- |
| `catalog` | yes | the format version, `1` |
| `name` | yes | shown in the store's list of catalogs |
| `icons` | no | one file with the icons of all the catalog's apps (below), by `url`, `size` and `sha256` |
| `apps[].id` | yes | the app's reverse-DNS id, as in its manifest |
| `apps[].title`, `description` | yes | shown in the list |
| `apps[].version` | yes | `major.minor.patch`; newer than the installed one means an update |
| `apps[].url` | yes | the package (below) |
| `apps[].sha256` | yes | the package's SHA-256, in hex. A download that does not match is deleted and reported |
| `apps[].size` | yes | the package's size in bytes, checked before and after download |
| `apps[].mirror` | no | the same package at a second address, tried when `url` fails. The size and SHA-256 apply to both |
| `apps[].tags`, `requires`, `min_runtime` | no | as in the manifest; apps the board cannot run are shown greyed with the reason |
| the rest | no | the detail page |

## Icons

An app's icon is 96 by 96 pixels in black and white. Its package has it as
`icon.bmp`, 1 bit a pixel. A catalog can also bring the icons of all its apps in
one file, so the store shows them for apps that are not installed. That file is:

| Bytes | What |
| --- | --- |
| 4 | `CDIC` |
| 1 | the version, 1 |
| 1 | the side in pixels, 96 |
| 2 | how many icons, low byte first |
| 4 each | the 32-bit FNV-1a of each app's id, low byte first, in rising order |
| 1152 each | the icons in the same order: rows from the top, a set bit is ink |

The reader looks for `icon.bmp` in the app's folder, then in the icon files of the
catalogs in its list. An app without either gets a tile with its first letter.
`tools/make_catalog.py` in CrossDeck-apps writes the file.

## A package

A zip of the app's folder: `app.bin`, `manifest.json`, and optionally
`icon.bmp` and any starting data. The store:

1. downloads it to `/.crossdeck/store/tmp/`;
2. checks the size and the SHA-256;
3. checks that the zip holds `app.bin` and a `manifest.json` whose `id` and
   `version` match the catalog entry, and no path that is absolute or has
   `..`;
4. unpacks it to `/plugins/<id>/`, **keeping the files the app wrote** (any
   file not in the package stays), so an update keeps saves and settings;
5. deletes the temporary file.

Removing an app deletes its folder after asking, saying that its saves go
with it.

## On the device

**Home, Tools, Store**:

- **Catalogs**: the list of catalog links. Add one by typing it on the
  keyboard, or from the web page (below). Each can be removed.
- **Browse Apps**: every app from every catalog in the list, A to Z, in tabs
  (All, Games, Tools, Apps, Kids, Reading) and numbered pages. The same id in
  two catalogs shows once, from the catalog added first.
- **Updates**: installed apps with a newer version in a catalog. Update one,
  or all.
- **Installed**: everything in `/plugins/`, with Remove.

Browse Apps and the Games, Apps and Kids shelves show apps as **icons or a list**.
The shelves have the two as tabs at the top; Browse has a button at the right end
of its tabs. The choice is one for all of them, and is also in Settings, Display,
Games and Apps View.

Catalog links live in `/.crossdeck/store/catalogs.json`. Downloaded catalogs
are cached there too, so Browse Apps can show them without Wi-Fi.

## From the computer

CrossPoint's web page on the device (File Transfer) gets a Store tab: paste a
catalog link, see what is installed, install a package zip from the computer
without a catalog.

## Trust

A catalog's apps run in the sandbox (spec 2.2 and 7): they cannot reach
firmware memory, other apps' folders or the firmware's settings. The SHA-256
in the catalog only proves the package is the one the catalog meant. It is
not a signature. Signed catalogs (an Ed25519 key per catalog, pinned when the
link is added) are a later step.

## Compatibility with CrossPoint's Plugin Hub

CrossPoint's Plugin Hub uses its own catalog format for browser and
`device.json` plugins. A later step can let the store read those catalogs as
well, listing only entries that contain an `app.bin`.

## Implementation notes (CrossDeck)

- **Where things live.** Catalog links are stored in
  `/.crossdeck/store/catalogs.json` as `{"catalogs":[{"url":"..."}]}` (at most
  32 links). Until that file exists the list is the one preset link,
  `https://raw.githubusercontent.com/hakarune/CrossDeck-apps/main/catalog.json`
  (`DEFAULT_CATALOG_URL` in `src/store/AppStoreCore.h`); adding or removing a
  link writes the file, so a removed preset stays removed. A downloaded catalog is cached at
  `/.crossdeck/store/cache/<fnv64hex(url)>.json` (files up to 128 KB), and its icon
  file beside it as `.icons`; that one is downloaded again only when its SHA-256
  in the catalog changes, and failing to get it does not fail the catalog.
  Packages are downloaded to `/.crossdeck/store/tmp/<id>.zip` and deleted
  after install or failure. A new app unpacks to `/plugins/<id>/`; if an app
  with the same manifest id is already installed in any plugin root, the
  package updates that folder instead, so the copy the reader shows is the one
  replaced and its saves stay. Every file is staged through `<file>.part`;
  `.installing` marks the folder while unpacking and stays on failure, which
  hides the half-replaced app until a successful reinstall. Existing files not
  in the package are kept.
- **Links.** A catalog link or package URL may be `http://`, `https://`, or an
  absolute path on the card starting with `/` (read from the card without
  Wi-Fi). HTTP links use the reader's Wi-Fi connection; if it is offline, the
  store opens the Wi-Fi chooser. On readers without
  PSRAM, ending a screen that brought Wi-Fi up does CrossPoint's normal
  disconnect and silent restart. With PSRAM the store's screens share the
  connection, and leaving the store turns Wi-Fi off without a restart.
- **Catalogs screen.** Activating a link shows Open Catalog and Remove
  Catalog. Open Catalog downloads and caches the catalog and opens its apps.
- **Browse Apps.** Opening it reads every catalog link again, joining Wi-Fi if a
  link needs it, and lists all their apps together. Leave the Wi-Fi screen with
  Back to see what was read last time; so does a catalog that cannot be reached.
  Incompatible entries are greyed with the reason (touch, buttons, PSRAM,
  minimum runtime, or an unknown requirement). A touch screen satisfies
  `buttons` too. Choosing an app opens a popup with its version,
  size and description, and Cancel and Install. Only Install (or Update, for an
  installed app with a newer version) downloads, verifies and installs it.
- **Tabs and pages.** A tab shows only when it has apps. Apps holds what is
  tagged `app` and everything not tagged `game`, `tool` or `kids`. Every store
  list and shelf that is longer than the screen has a bar at the bottom:
  previous, up to five page numbers, next. By touch, tap it or swipe. With
  buttons, Down past the last row reaches Next and Up from the first row
  reaches the tabs, where Confirm goes to the next tab; holding Up or Down
  turns pages.
- **Shelves.** Home's Games and Kids shelves list the apps with that tag. Its
  Apps shelf lists what Browse has under Apps and Tools, so every installed app
  is on a shelf.
- **Updates.** Opening Updates refreshes every catalog link (Wi-Fi for HTTP
  links, card reads for local ones), then lists apps whose catalog version is
  newer than the installed manifest version. Update All and single updates ask
  first, then use the same download and install path.
- **Installed.** Lists the non-quarantined app folders (folders containing
  `app.bin`) under the plugin roots with title, version and path; Remove asks
  first and deletes that folder (only direct children of a plugin root can be
  removed). Browser and device plugin folders without `app.bin` are not listed
  by the store. The store is a CrossDeck feature and works whether the browser
  Plugin System switch is on or off; that switch still governs the Plugins
  screen, which does not list the store's apps.
- **Web Store tab.** `/store` (also linked in the site header) adds and
  removes catalog links, lists the installed apps and their folders, removes
  an installed app, and uploads a package zip for installing without a
  catalog. The web install still checks every zip path, requires `app.bin` and
  a valid `manifest.json`, and takes the id and version from that manifest.
  Uploads are capped at 32 MB plus 64 KB of zip overhead, the manifest size is
  checked before it is read into memory, and archives with comments over 1000
  bytes are refused because `ZipFile` only scans the last 1024 bytes for the
  end record.
- **Network checks.** Before an HTTP catalog or package operation the store
  releases the rebuildable SD-font caches and asks
  `HttpDownloader::hasMemoryForTls()`; when it says no, the store reports a
  memory error instead of starting TLS. With PSRAM the large TLS buffers go
  there, so the floor for internal memory is lower than on the X4.
- **Long catalogs.** A catalog is downloaded to the card, checked there and only
  then replaces the last copy. It is read one app at a time, and Browse keeps
  only what its rows show, since the X4 has about 80 KB free with Wi-Fi on. If a
  list still does not fit, it stops there and a memory error says so.
- **Package size.** A download stops as soon as the server's announced length
  differs from the catalog's `size` or more bytes than `size` arrive, and the
  temporary file is deleted; the SHA-256 and exact size are checked after.
- **Limitation of the cover grid Home theme.** Shelves and Tools, which has
  the Store, are rows in the standard Home menu. The Cover Grid theme keeps its five existing
  tabs and does not show those rows.
