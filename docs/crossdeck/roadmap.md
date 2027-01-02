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
| The runtime | [specification](../runtime/spec.md), version 1.2 |
| The store | [catalogs, packages, icons](app-store.md) |
| Shelves and Home | Games, Apps, Kids, Tools, and [four home screens](home-screens.md) |
| Apps | every app and game of CrossRetro's shelf except the emulators and the Z-machine, and three new ones |
| Reading | time left in the chapter, *Last time you were here*, notes, the end of a book with its [Book Pass](../../USER_GUIDE.md#the-end-of-a-book), and search inside one |
| Books without a cable | [Bluetooth](bluetooth-transfer.md) and [LocalSend](localsend.md) |

## Next

- The speed of starting up, the store and apps. Typing, menus and Home are measured in
  [speed.md](speed.md): what is left there is the panel's own half second.
- The [tests on a reader](device-tests.md), on the X4 and X3 above all.
- Measure stock firmware against CrossDeck on the same reader, as
  [speed.md](speed.md) describes. The table there is still empty.
- CrossPoint's newest changes, one by one. Among them is its support for the Metalio
  E-Ink 4 Plus, merged on 2026-12-27.
- The [known issues](status.md#known-issues).

## Planned: your own sync

Everything here is off until it is set up, and talks only to the server you name.

**Reading place.** Already there: KOReader Sync with a server of your own, and Sync On
Sleep. A second way over WebDAV is not planned any more.

**Library Sync.** Not planned any more. A plugin for CrossPoint's Plugin Hub browses a
WebDAV server and downloads the books you pick. Fetching a whole library would take long
over the reader's Wi-Fi and drain the battery.

## Planned: more to read, and more to do with it

In the order they are meant to be built.

1. **A dictionary in one tap.** In 1.5.0: the first time a word is
   looked up with no dictionary on the card, CrossDeck offers to download Open English
   WordNet to `/dictionaries/` ([guide](../dictionary.md)). Your own go in the same
   folder, as before.
   - For other languages, the Dictionaries plugin of CrossPoint's Plugin Hub has about 20
     as StarDict files. It works on CrossDeck, tried on a reader.
   - Not inside the firmware: the X4 Pro has under 1 MB left, a good free dictionary
     is many times that, and every update would carry it.
   - StarDict stays the one format. MDict, Slob and ZIM are converted on a computer.
   - Hunspell files hold spelling, not meanings. They may help to find the base word in
     languages other than English.
2. **Widgets**, on the sleep screen in 1.6.0 and on Home in 1.7.0
   ([guide](widgets.md)). To measure on a real X4 Pro: what the clock costs the battery.
   - The Weather widget fetches a new forecast by itself, at most once an hour and only
     while Home is on the screen.
3. **A Tasks app** for the store: lists with checkboxes, due dates and repeats, kept as
   a `todo.txt` on the card, working with no account. Built. It syncs with a server of
   your own over CalDAV, which Vikunja, Nextcloud Tasks, Radicale and Baikal all speak.
   To try: each of those servers; so far it was tested against small ones of our own.
   - After that, perhaps: services such as Todoist.
   - Google Tasks cannot be signed in to from a device like this, so it would need a
     helper on a computer or phone.
4. **A Read Later app.** Built: wallabag and Readeck on your own server, or Readwise
   Reader with your own key. Articles are saved as books, so they have your fonts,
   highlights and notes. When the server cannot make a book, the app makes it from the
   article's words. Works with a real wallabag server. To try: Readeck and Readwise Reader.
5. **MOBI and AZW3 books**, without copy protection. In 1.9.0 ([guide](mobi.md)). To try:
   books bought or made in many places, and the time the first opening takes on a real
   X4.
6. **Offline maps.** Built: Maps, in the Store, and a page that makes the maps on a phone
   or a computer. The data is OpenStreetMap's, from OpenFreeMap, which allows offline
   downloads within limits the page keeps, or from a `.map` file of Mapsforge, which each
   country and state has. Pins and routes come from `.kmz` and `.kml` files. To try: how
   fast it moves on a real reader.
7. **Themes for the Bookshelf home screen**: Simple, Dark Wood and Light Wood. Built
   ([guide](home-screens.md#the-bookshelf-home)).

## Later

- Choosing which tabs the Bookshelf shows, renaming collections, and marking a book
  read again.
- Signed catalogs.
- Reading CrossPoint Plugin Hub catalogs in the store.
- **Dessen apps.** Those tried run ([clean-room.md](clean-room.md)). A home screen app opens
  from Apps, not in place of Home.

The emulators and the Z-machine are too heavy for an interpreter and stay out.
