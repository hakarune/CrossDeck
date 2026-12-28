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
