# Home screens, stats and medals

Settings -> Display -> **Home Screen** picks what Home is:

| Choice | What |
| --- | --- |
| **Simple** (the default) | CrossPoint's Home, in whichever UI theme is set |
| **Reading** | the current book, how reading is going, and the medals |
| **Bookshelf** | the current book on top, and the library as spines on shelves |
| **Widgets** | up to three [widgets](widgets.md) of your choice, such as a shelf of your favorites |

Kids Home (Settings -> System) replaces any of them while it is on. It is the
Kids shelf with Settings after the apps, and Back does nothing there.

## The Reading home

- The cover of the book in hand and, beside it, how far it is, the reading
  time left, the time read today and the days read in a row.
- **Keep Reading** opens the book. So does a tap on the cover or its title, and
  Back on readers with buttons. Without a book the button opens the Library.
- The menu button beside it leads to the Library, files, the Games, Apps and
  Kids shelves, Tools and Settings. Tools has the Store, Notes, Reading Stats, File
  Transfer and the other ways to get books, OPDS and plugins.
- The newest medal and the one closest to being earned. It opens all medals.
- All books together: finished, hours read, time a day and books a month. It
  opens the stats.

On a reader with buttons, Up and Down move between the four and Select opens.

## The Bookshelf home

The card on top is the book in hand; a tap opens it. Below are three tabs and
the menu button, which leads to the same places as on the Reading home.

- **Recent**: the books opened last, covers out.
- **Home**: every book the [Library](../../USER_GUIDE.md#34-library-screen) lists, on shelves by author, by series or by folder. Choose
  the tab again while it is open to change that, to jump to a letter or to look
  for new books. The setting is also Settings -> Display -> **Bookshelf
  Shelves**.
- **Collections**: favorites and up to 19 collections of your own, up to 200
  books each. Choose the tab again to make or delete one. Deleting a collection
  leaves its books alone.

On the shelves:

- Settings -> Display -> **Bookshelf Theme** is Simple, Dark Wood or Light Wood. In
  the wood ones the name of a shelf is on the front of its board. In night mode
  both are dark. A screen less than 480 pixels wide has Simple only.
- A longer book has a thicker spine. The books of a series share one design and
  carry their number, and a book looks the same every time.
- Favorites stand with the cover out. A finished book has a tick.
- Authors, series or folders with fewer than three books share a board.
- A tap takes a book out: its cover, how long it is, how far you are, and
  buttons to open it, make it a favorite or put it into collections. Holding a
  finger on a book, or holding Select, offers the same as a menu.
- A swipe or the arrows at the bottom turn the page. With buttons, Up and Down
  go through the card, the tabs, the menu and then the books; held down among
  the books they turn whole pages. Back returns to the card, and from there
  opens the book.

The first time, every book is opened once for its series and length. That takes
a while on a large card; afterwards only new and changed books are read. If a
book stops the reader while this runs, Home does not start it again by itself:
Look for new books does.

The length is an estimate, from the packed size of the text for EPUB, from the
file size for plain text and from the pages for XTC. Series come from the
EPUB's own metadata.

## Reading stats and medals

Three pages: the numbers with a chart of the last 14 days, then the 26 medals.
A medal that was earned is black with its date; the others show how far they
are. They are for finished books (1 to 100), hours read (1 to 500), days in a
row (3 to 365), and reading past midnight, before 7 am, for an hour at once,
for three hours in a day, a book in a week and three books in 30 days. Two need
the Bookshelf to have been filled once: a finished book of 150,000 words or
more, and every book of a series of three or more on the card.

Everything comes from the reading log CrossPoint already keeps
(`/.crosspoint/reading_sessions.jsonl`), so reading from before this version
counts. New medals show up on return to Home, never while reading.

- A book is finished when reading reaches 99% of it. An article in the `Read Later`
  folder is not a book: only its reading time counts.
- A day counts for the row from one minute of reading. Today does not break the
  row until it is over.
- The time left appears once enough of the book was read to know the pace.
- Days need a date: until the clock is set (join Wi-Fi once), today, the row
  and the averages show a dash.

## How the shelves are kept

`src/shelf/ShelfBuilder` goes through the library index and writes two files:
`/.crosspoint/bookshelf.books`, what is known of each book, and
`/.crosspoint/bookshelf.rows`, the books in order for each of the three
groupings. `ShelfFile` reads the second one a few rows at a time, so a large
library does not need more memory. Both can be deleted. Collections are in
`/.crosspoint/collections.bin`; that file is the only copy. Collections know a
book by its file name, so moving it is fine and renaming it is not.

`src/components/ShelfViews` draws the shelves. `test/bookshelf` covers the
filling, the boards and the collections, and `test/reading_views` the drawing.

### The wood

The bookcase is one picture for each theme, `src/images/ShelfDarkWood.png` and
`ShelfLightWood.png`. `scripts/gen_shelf_art.py` turns them into black and white
dots in `ShelfWoodArt.h`. To change the wood, replace a picture and run the script.
It may be in color and of any size with this shape; 1440 x 1560 is a good one:

| Part | Where, at 1440 x 1560 |
| --- | --- |
| Posts | 42 wide, at the left and at the right |
| Upper books | x 60 to 1380, y 42 to 681 |
| Upper board | y 681 to 780 |
| Lower books | x 60 to 1380, y 822 to 1461 |
| Lower board | y 1461 to 1560 |

The label covers the middle of a board. On a wider screen the middle of the picture
is made longer; where the shelves are lower or higher, the back panel is made
shorter or longer at its foot. A third shelf looks like the first.

The idea comes from AndyHazz's
[Bookshelf](https://github.com/AndyHazz/bookshelf.koplugin) plugin for KOReader
and girlwithakeyboard's
[crosspoint-bookshelf](https://github.com/girlwithakeyboard/crosspoint-bookshelf).
No code is taken from either.

## How the stats are kept

`src/stats/ReadingStats` holds the rules and nothing else: no files, no clock.
`src/stats/ReadingStatsStore` saves the count in
`/.crosspoint/reading_stats.bin` with the place in the log it reached, and
reads only what is new since. The file can be deleted: it is counted again from
the log. If the log itself is gone or was replaced, medals already earned stay.
`MEDALS` is saved by position, so new medals go at its end.

`src/components/ReadingViews` and `MedalArt` draw the screens from plain values.
`test/reading_views` draws them on a computer with the reader's fonts at every
screen size and fails when text overlaps or leaves the screen;
`READING_VIEWS_OUT=<folder>` keeps the pictures.
