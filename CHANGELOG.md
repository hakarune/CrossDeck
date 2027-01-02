# Changelog

What changed in each version, newest first. The files are on the
[releases page](https://github.com/hakarune/CrossDeck/releases).

## 1.16.3 (2027-01-01)

- **Finished articles are not finished books.** What you read in the `Read Later` folder
  still counts as reading time, days in a row and hours, but no longer as a book in Stats,
  the Book Pass and the medals for books. Your log is counted again once, so these numbers
  may go down. Medals you have stay.
- **Maps opens more, with Maps 1.1.0 in the Store.** The
  [page that makes maps](https://hakarune.github.io/CrossDeck-apps/maps/) now reads the
  `.map` files of Mapsforge, such as a whole state, and adds the pins, routes and areas of
  `.kmz` and `.kml` files.
- **American spelling** in every app and in these pages.

## 1.16.2 (2027-01-01)

- **Articles and text documents no longer end with an end card.** After the last page of
  one from Read Later, or of a `.txt` or `.md` file, comes the plain list of what to read
  next, without the Book Pass, its QR code, a saved picture or an app's card.
- **The Library's Recent tab keeps to the book folders** unless Show Books From All
  Folders is on. It put everything you had opened at the top, also Read Later articles.
- **Drawing follows the finger better.** The reader looks at it more often while the screen
  updates, so that quick lines are no longer cut short, and cleaning refreshes no longer
  come in the middle of a line. Get Drawing 1.2.0 from the Store too.
- **Two new apps in the Store:** Maps, street maps that need no internet, and Companion, a
  small character whose mood follows how much you read.

## 1.16.1 (2027-01-01)

- **The Preview of the end card shows the Book Pass with its barcode.** It always showed a
  medal there, which a real pass only has when you earned one. A tap or a button goes on
  to the one with a medal.
- **Apps from the Store can bring an end card.** One with a long folder name, as the
  Store gives them, was never offered. End Cards, a new app, has four: a certificate, a
  highlight, a library card and a newspaper.

## 1.16.0 (2027-01-01)

- **Apps and games run faster, all of them.** The reader now needs half the work for each
  step of an app, no longer stops between an app's small requests, and draws an app's
  pictures a stretch at a time. Coloring and Jigsaw gain the most, with their updates in
  the Store.
- **The Store and the shelves need less memory** when many apps are installed.

## 1.15.1 (2026-12-31)

- **Apps can save to folders that do not exist yet.** The reader makes the folder now.
  Before, Read Later brought no articles on a card without a `Read Later` folder and said
  that the card may be full, and Drawing could not save without a `sketches` folder.

## 1.15.0 (2026-12-31)

- **The Book Pass has a new layout.** The dates stand at the top, with the year, and a QR
  code beside the cover leads a phone to the book on Goodreads, StoryGraph or Open Library.
  Settings, Reader, End Card has the choice, or none.
- **Without a new medal the pass has a real boarding pass code**, with one of 21 lines below
  it. There are 42 messages to find. Scan it and see.
- **Books whose file gives the ISBN alone**, without calling it one, have it recognized.
- **QR codes for texts of 79 to 114 characters**, and some longer ones, could not be scanned.

## 1.14.0 (2026-12-31)

- **An end card when you finish a book**: a Book Pass with the cover, the dates, your
  reading time and any new medal, or a Large Cover. The screen with the list is still
  there as Book and List. Settings, Reader, End Card has the choice, what stands on the
  card, a preview, and a way back to the default.
- **Collect your end cards.** With Save as Picture on, the card of every book you finish is
  kept in the `End Cards` folder of the SD card, as a BMP that any computer opens.
  That goes for the end cards of apps and games too.
- **Apps offer an end card and no longer take over.** The first time you finish a book
  after installing one, CrossDeck asks whether to use it.
- **The Picture widget shows the whole picture**, as large as its place allows. It used to
  cut off what did not fit.

## 1.13.0 (2026-12-31)

- **Apps made for Dessen work better.** They get book covers, and those that save files, like
  its Flashcards, no longer think that saving failed. CrossDeck's own apps work as before.
  Its end-of-book Ticket shows the cover on the X4 and X3 too. For that, apps may read the
  covers and titles CrossDeck keeps of your books, and still nothing else of its folder.
- **Widgets grow.** Choose None for a place and the widget before it takes the room: a
  picture over two thirds of Home, or one widget over all of it.
- **A Reading Stats widget**, with the numbers of the Reading home and, in a large place,
  the last two weeks.
- **The Medals widget** shows what the Reading home does: your newest medal or that there
  is none yet, the next one, and how close it is.
- **The Current Book widget** has a Keep Reading button on Home and more room for the title.
- **PNG pictures with one see-through color** had black in its place. It is white now, as
  in other see-through pictures.

## 1.12.0 (2026-12-30)

- **The Weather widget keeps itself up to date.** When its forecast is over an hour old
  and Home is on the screen, CrossDeck looks for a Wi-Fi network you saved, fetches a new
  one and turns Wi-Fi off again. Never asleep, in a book or in an app. Without a network
  in reach, or below 20% battery, the forecast stays as it is.

## 1.11.0 (2026-12-30)

- **JPG and PNG pictures on the sleep screen.** Put them in `.sleep` as they are, next to
  your BMP files. The Picture widget shows them too. Photos straight from a phone work,
  up to 12 megapixels and more, and one taken with the phone on its side stands upright.
  Each is converted once, so the first time takes longer.
- **A Weather widget** for the sleep screen and for Home, offered when the Weather app is
  installed. It shows the forecast the app saved: today, the days after, and when it was
  read. On Home it opens the app.

## 1.10.0 (2026-12-29)

- **Typing on the X4 Pro no longer loses letters.** Two thumbs that touched the screen at
  the same moment cost both letters. Each finger now counts for itself, the screen draws
  once for a letter instead of twice, and a letter has to be held a little longer (half a
  second) before it gives its second character.
- **A shorter menu on Home** that fits on one screen: Library, Browse Files, your Games,
  Apps and Kids shelves, Tools and Settings. The Store, Notes, Reading Stats, File
  Transfer, OPDS and plugins are in Tools, and nothing is listed twice.
- The menu for selected text opens in about half the time on the X4 Pro.
- The Bookshelf no longer draws the same page again when its covers are ready after you
  moved to another tab.

## 1.9.0 (2026-12-29)

- **MOBI and AZW3 books** (also `.azw`), without copy protection. They open like any
  other book. The first time takes longer: the book is unpacked into its cache folder,
  and your file stays as it is. [What works](docs/crossdeck/mobi.md).

## 1.8.0 (2026-12-29)

- **Themes for the Bookshelf**: Simple, Dark Wood and Light Wood, under Settings,
  Display, Bookshelf Theme. In the wood ones the books stand in a bookcase, with the
  name of the shelf on its board.
- The clock widget no longer shows the next minute up to 20 seconds early on the sleep
  screen, and the small clock in the corner no longer falls a minute behind it on Home.
- The Picture widget lists every picture in the sleep folders, on a page of its own. It
  showed 60 at most, and none with a long name. Shuffle draws from all of them too.

## 1.7.0 (2026-12-29)

- **A Home screen of widgets**, as a fourth choice: Settings, Display, Home Screen,
  Widgets. The same layouts and widgets as on the sleep screen, and each opens what it
  shows. [How it works](docs/crossdeck/widgets.md#on-home).
- **A Shelf widget**, for Home and the sleep screen: the covers of your favorites or of
  a collection you choose.
- The sleep screen's widgets are now under Settings, Display, **Sleep Widgets**.
- The Home key closes a menu that is open on Home.
- **Apps open again on the X4 and X3.** The larger ones asked for more memory than
  those readers have, and apps that use Wi-Fi had none left for a secure connection.
  Update CrossDeck and the apps together.

**For app makers**

- Runtime 1.2: `request_to_sd`, more request methods, and
  [how much memory an app may take](docs/runtime/writing-apps.md#memory).

## 1.6.0 (2026-12-28)

- **A sleep screen of widgets**, off until you turn it on: Settings, Display, Widgets.
  Three places, in three layouts, for this month's reading as a heat map, the book you
  are reading, recent books, medals, a picture or a note. On the X4 Pro also a clock
  that keeps going while the reader sleeps. [How it works](docs/crossdeck/widgets.md).

## 1.5.0 (2026-12-28)

- **A free dictionary in one tap.** Look a word up with no dictionary on the card, and
  CrossDeck offers to download Open English WordNet: 136,000 words, 23 MB, offline
  from then on. It is also under Settings, Reader, Get Dictionaries. Your own StarDict
  dictionaries work as before.
- **Look Up** is always in the reader menu.
- **[A page for your own font](https://hakarune.github.io/CrossDeck-apps/fonts/)** makes
  a TTF or OTF into the files the X4 and X3 need, in your browser.

## 1.4.0 (2026-12-28)

- **Kids Home** shows the apps by their pictures, with page numbers when there are
  many, and the first one no longer touches the header.

**From CrossPoint**

- **Tap Zones** (Settings, Controls, Taps and gestures), on touchscreens: choose what
  a tap does in each of nine parts of the page. Your tap and swipe choices carry over.
- **Reading Guidelines** (Settings, Reader): a thin line under each line of text.
- A footnote opens on the right page.
- Pairing a second Bluetooth remote no longer forgets the first.
- An open book leaves more memory free.
- Vancouver's time zone is right.

**Under the hood**

- A newer FreeInk SDK. The X4 Pro reads its SD card ahead, and the X3 gives a slow
  card more time to start.

## 1.3.0 (2026-12-28)

**New**

- **Search in Book**, in the reader menu: every place some words are, with the text
  around them and the chapter. The words are marked on the page, and Back returns to
  where you were reading.
- Forgot who someone is? On a touchscreen, hold the name and choose **Find**: the
  places it came up before, and nothing from further on.

**Faster**

- Books open sooner, above all on the X4 Pro, where an opened book is on the screen
  in about a second instead of nearly three.
- The next chapter is prepared while you read the end of this one, so turning into it
  takes as long as any other page.
- Pictures on the next page are prepared too. On the X4 such a page took 1.7 seconds
  and now takes 1.1.
- Every page turn is a little shorter on both. [Measured](docs/crossdeck/speed.md#version-130)
  in an emulator.

## 1.2.0 (2026-12-28)

**New**

- The bottom of the page says how long the rest of the chapter takes, at your own
  reading speed. Settings, Reader, Customise Status Bar turns it off.
- After a few days away a book opens with *Last time you were here*: when, which
  chapter, how far in, and the lines before your page.
- **Notes**: select text and choose Note to write about it. All bookmarks, highlights
  and notes of a book are under Notes in the reader menu, and those of every book under
  Notes in Home's menu. Notes are added to `My Clippings.txt` too.
- The end of a book shows its cover, how long you read it, your highlights, a new
  medal, and the next book in the series.

**Changed**

- Notes in the reader menu takes the place of Bookmarks and View Clippings.

**Fixed**

- See-through parts of PNG pictures are white, not black, in covers and in apps.
- Apps can download from sites that send them on to another address.

## 1.1.3 (2026-12-27)

**New**

- Books from the [LocalSend](docs/crossdeck/localsend.md) app: Tools, LocalSend.
- Books from OPDS go to `opds` inside your `Books` folder, in any spelling. A folder
  chosen in the OPDS settings is still used.
- The [user guide](USER_GUIDE.md) covers all of CrossDeck, and there is an
  [index of the documents](docs/README.md).

**Fixed**

- The Library and the Bookshelf list your book folders and the books lying loose on
  the card, not every folder. Settings, Library, Show Books From All Folders brings
  the rest back.
- A book that was moved to `Read`, or moved, renamed or deleted in Files or over
  Wi-Fi, opens from the Library again.
- Books sent over Bluetooth no longer make a `Books` folder on a card without one.

## 1.1.2 (2026-12-27)

- Fixed: Home, Games, Apps and Kids open fast with many apps installed.

## 1.1.1 (2026-12-27)

- Fixed: apps from the store no longer show under Plugins.

## 1.1.0 (2026-12-27)

- Icons for apps and games in the store, on the shelves and in the apps.
- The Library by cover, three in a row.
- Fixed: a swipe while covers were being drawn could open a book.

## 1.0.0 (2026-12-25)

- The first official release, with a new front page and pictures of every screen.
- The store asks before it installs, and leaving it no longer restarts the X4 Pro.
- Fixed: choosing the Bookshelf for the first time crashed the reader.

## 0.6.1 (2026-12-24)

- CrossDeck's own name and logo on the boot and sleep screens.

## 0.6.0 (2026-12-24)

- X4 Pro: Bluetooth gamepads, keyboards and page remotes work outside books.
- From CrossPoint: the book's own paragraph indention, pictures in Night Mode, and
  fixes for fonts, uploads and JPEG pictures.

## 0.5.0 (2026-12-24)

- [Books over Bluetooth](docs/crossdeck/bluetooth-transfer.md), without Wi-Fi.
- From CrossPoint: footnote links open the right page; quicker page turns on the X4 Pro.

## 0.4.2 (2026-12-24)

- The store shows every catalog at once, in tabs and pages.
- Fixed: installing on the X4 Pro, and the store restarting the X4 and X3.

## 0.4.1 (2026-12-23)

- A `sleep.bmp` inside `.sleep` shows every time; see
  [wallpapers](docs/crossdeck/wallpapers.md).

## 0.4.0 (2026-12-23)

- The [Bookshelf home](docs/crossdeck/home-screens.md), with collections and favorites.

## 0.3.0 (2026-12-23)

- The Reading home, reading stats and medals.

## 0.2.0 (2026-12-23)

- App runtime 1.1: larger apps run on every reader.

## 0.1.0 (2026-12-21)

- The first release: CrossPoint Reader 2.1.0 with the app runtime, the app store,
  refresh modes, and updates of its own.
