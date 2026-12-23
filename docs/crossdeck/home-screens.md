# Home screens, stats and medals

Settings -> Display -> **Home Screen** picks what Home is:

| Choice | What |
| --- | --- |
| **Simple** (the default) | CrossPoint's Home, in whichever UI theme is set |
| **Reading** | the current book, how reading is going, and the medals |

A third one, **Bookshelf** (spines on shelves), is planned; see
[roadmap.md](roadmap.md). Kids Home, when it is on, replaces either.

## The Reading home

- The cover of the book in hand and, beside it, how far it is, the reading
  time left, the time read today and the days read in a row.
- **Keep Reading** opens the book. So does a tap on the cover or its title, and
  Back on readers with buttons. Without a book the button opens the Library.
- The menu button beside it leads to the Library, files, the Games, Apps and
  Kids shelves, the Store, plugins, OPDS, File Transfer, Tools, Reading Stats
  and Settings.
- The newest medal and the one closest to being earned. It opens all medals.
- All books together: finished, hours read, time a day and books a month. It
  opens the stats.

On a reader with buttons, Up and Down move between the four and Select opens.

## Reading stats and medals

Three pages: the numbers with a chart of the last 14 days, then the 24 medals.
A medal that was earned is black with its date; the others show how far they
are. They are for finished books (1 to 100), hours read (1 to 500), days in a
row (3 to 365), and reading past midnight, before 7 am, for an hour at once,
for three hours in a day, a book in a week and three books in 30 days.

Everything comes from the reading log CrossPoint already keeps
(`/.crosspoint/reading_sessions.jsonl`), so reading from before this version
counts. New medals show up on return to Home, never while reading.

- A book is finished when reading reaches 99% of it.
- A day counts for the row from one minute of reading. Today does not break the
  row until it is over.
- The time left appears once enough of the book was read to know the pace.
- Days need a date: until the clock is set (join Wi-Fi once), today, the row
  and the averages show a dash.

## How it is kept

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
