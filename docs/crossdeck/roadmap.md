# CrossDeck roadmap

CrossDeck is CrossPoint Reader with a runtime that runs apps from the SD card, a
store fed by catalogs you choose, a faster screen, and a home for your library. What
is finished is in the [changelog](../../CHANGELOG.md).

## Rules

- **Reading comes first.** Nothing gets in the way of opening a book.
- **Local and private.** No server address is built in, apart from the store's one
  preset catalog, the page that sends books over Bluetooth, and the update check on
  CrossDeck's GitHub releases. CrossPoint's own, such as its sync service, stay as
  they are. Whatever goes online is something you turned on or asked for.
- **No ROMs or copyrighted game data.**
- **Unused features cost nothing.** Optional parts are behind build flags.

## Done

| Phase | |
| --- | --- |
| Speed | [refresh modes](refresh-modes.md), Turbo, faster page turns |
| The runtime | [specification](../runtime/spec.md), version 1.1 |
| The store | [catalogs, packages, icons](app-store.md) |
| Shelves and Home | Games, Apps, Kids, Tools, and [three home screens](home-screens.md) |
| Apps | every app and game of CrossRetro's shelf except the emulators and the Z-machine, and three new ones |
| Reading | time left in the chapter, *Last time you were here*, notes, the end of a book, and search inside one |
| Books without a cable | [Bluetooth](bluetooth-transfer.md) and [LocalSend](localsend.md) |

## Next

- The speed of everything outside the page: starting up, Home, menus, the store and
  apps. A first find: on the X4 Pro the reader's toolbar and the selection buttons
  wait for a 1.3 second cleaning refresh, where a fast one takes half a second.
- The [tests on a reader](device-tests.md), on the X4 and X3 above all.
- Measure stock firmware against CrossDeck on the same reader, as
  [speed.md](speed.md) describes. The table there is still empty.
- The [known issues](status.md#known-issues).

## Planned: your own sync

Everything here is off until it is set up, and talks only to the server you name.

**Reading place over WebDAV.** CrossDeck can already sync with a KOReader sync server
(KOSync), your own included. This adds a second way that needs no such server: a small
file for each book in a WebDAV folder, on Nextcloud, a NAS or a hosted service.

- The place in the book first; then bookmarks, highlights, notes and reading stats.
- Each reader writes its own file, so that two of them never overwrite each other.
- To decide: whether a new KOReader Sync setup should still start with CrossPoint's
  server, or ask for one.

**Library Sync.** A folder of books you keep on a computer or server, copied to
`/books/sync` when you open Library Sync.

- WebDAV first. SMB (Windows shares) later, if its memory use allows: most NAS boxes
  offer WebDAV as well.
- Only new and changed books are fetched. A book that left the folder is removed only
  if you turned that on, and never outside `/books/sync`.

**Google Drive, for either one.** Google lets a device like this see only the files it
made itself, not a folder you already have. That is enough for the reading place, but
not for a library. It would also need a Google project registered for CrossDeck.

## Planned: more to read, and more to do with it

In the order they are meant to be built.

1. **A dictionary in one tap.** In 1.5.0: the first time a word is
   looked up with no dictionary on the card, CrossDeck offers to download Open English
   WordNet to `/dictionaries/` ([guide](../dictionary.md)). Your own go in the same
   folder, as before.
   - Next: free dictionaries for other languages, on the same list.
   - Not inside the firmware: the X4 Pro has under 1 MB left, a good free dictionary
     is many times that, and every update would carry it.
   - StarDict stays the one format. MDict, Slob and ZIM are converted on a computer.
   - Hunspell files hold spelling, not meanings. They may help to find the base word in
     languages other than English.
2. **A sleep screen of widgets.** In 1.6.0
   ([guide](widgets.md)). To measure on a real X4 Pro: what the clock costs the battery.
3. **A Tasks app** for the store: lists with checkboxes, due dates and repeats, kept as
   a `todo.txt` on the card, working with no account. Built, not yet in the store.
   - Next: sync with a server of your own over CalDAV, which Vikunja, Nextcloud Tasks,
     Radicale and Baikal all speak. Apps can only send GET, POST and PUT requests so
     far, and CalDAV also needs PROPFIND, REPORT and DELETE, so the firmware comes first.
   - After that, perhaps: services such as Todoist.
   - Google Tasks cannot be signed in to from a device like this, so it would need a
     helper on a computer or phone.
4. **A Read Later app**: one app, with the service of your choice. wallabag (your own
   server or a hosted one) and Readwise Reader (with your own key) first, others such
   as Instapaper after. Articles are saved as books, so they have your fonts,
   highlights and notes.
5. **Highlight review**, an app: a few of your old highlights each day, and *make this a
   flashcard*. The words you looked up, already kept in `/vocabulary.jsonl`, can become
   cards too.
6. **MOBI and AZW3 books**, without copy protection. Each is made into an EPUB on the
   card once, so that search, notes and highlights work as in any book. libmobi
   (LGPL-3.0 or later) is the first candidate; whether it fits the X4's memory is the
   first thing to find out.
7. **Offline maps**, an app that shows a map pack made on a computer, as Encyclopedia
   does with Wikipedia. The packs come from OpenStreetMap's data, not from its tile
   servers, which do not allow offline downloads.

8. **A home screen of widgets**, as a choice beside the three there are. It draws the
   sleep screen's widgets, and each opens what it shows. A new one is a shelf: the
   covers of one collection, such as Favorites.
9. **Themes for the Bookshelf home screen**: Simple (as now), Dark Wood and Light Wood.
   The screen has black, white and a few grays, so the wood is grain drawn in dots, our
   own art. It must not make Home slower on the X4 and X3.

Also: offer TTF and OTF fonts larger than 18 pt on the X4 Pro.

## Later

- Choosing which tabs the Bookshelf shows, renaming collections, and marking a book
  read again.
- Signed catalogs.
- Reading CrossPoint Plugin Hub catalogs in the store.
- CrossDeck's own texts in other languages.
- Sending from the reader with LocalSend.
- If Dessen gets a compatible licence: compare, and consider adopting it
  ([clean-room.md](clean-room.md)).

The emulators and the Z-machine are too heavy for an interpreter and stay out.
