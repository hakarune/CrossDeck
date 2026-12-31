# Widgets

Up to three widgets make a sleep screen, a Home screen, or both. Each has a layout and
widgets of its own. Both are off until you turn them on, and while they are off nothing
about sleep or Home is different.

## On the sleep screen

**Settings > Display > Sleep Widgets > Use as Sleep Screen**, or choose **Widgets** under
**Sleep Screen**. Turning it off brings back the sleep screen you had before.

While it is on, cards from the Cards app and your wallpapers are not shown on the sleep
screen. They stay on the card, and come back when you turn the widgets off.

**Preview** shows the screen as it will be. Any button or a tap closes it.

## On Home

**Settings > Display > Home Screen > Widgets**, or **Home Widgets > Use as Home Screen**.
Turning it off brings back the Home you had before.

Each widget opens what it shows:

| Widget | What it opens |
| --- | --- |
| Current Book, or any cover | the book |
| Shelf, away from the covers | all of the shelf's books that fit a list |
| This Month, Reading Stats | your reading stats |
| Medals | all medals |
| Note | the note, to change it |
| Weather | the Weather app |
| Clock, Picture | the Library |

- **Hold a book** for its page, where you make it a favorite or put it into a
  collection.
- The button at the bottom is the menu. Its last entry, **Home Widgets**, changes this
  screen.
- With buttons, Up and Down move between the widgets and their covers, Select opens, and
  Back opens the book you are reading.

## Layouts

| | |
| --- | --- |
| **Three stacked** | three wide widgets, one under the other |
| **Two on top, one below** | two tall ones side by side, a wide one under them |
| **One on top, two below** | a wide one, two tall ones under it |

**Fewer than three:** choose **None** for a place, and the widget before it grows into it.
With Current Book, Picture, None the picture is twice as high. With a single widget it
fills the screen, for a picture or a book as large as Home allows. An empty first place
goes to the next widget. In the layouts with two side by side, one takes the whole row
when the other is None.

## The widgets

| Widget | What it shows |
| --- | --- |
| Clock | the time, large, and the date. X4 Pro only |
| This Month | each day's reading as a heat map, hours read, books finished, days in a row |
| Reading Stats | today, the last 7 days, days in a row, books finished, time read, and your averages. In a large place also the last two weeks, day by day |
| Current Book | cover, title, author, how far you are and the time left, and on Home **Keep Reading**. Where there is room, today's reading |
| Recent Books | the last books you opened |
| Shelf | the covers of one collection, newest first. Favorites, or one you choose under **Books on the Shelf**; Home and the sleep screen share it |
| Medals | your newest medal, the next one, and how close it is |
| Picture | one picture (JPG, PNG or BMP) from `.sleep` or `sleep`, or a different one each time |
| Note | a few words of your own, such as who to call if the reader is found |
| Weather | today's highest and lowest temperature, the sky, how likely rain is, and the days after. In the list only while the Weather app is installed |

The note is kept in `/.sleep/note.txt`, so you can also write it on a computer: plain
text, up to 300 bytes. The same place on the card holds your
[wallpapers](wallpapers.md); the whole picture is shown, as large as the
widget allows.

The picture, the note and the shelf's collection are the same on both screens.

## The weather

Install **Weather** from the Store, open it once and choose a place. The widget then
shows the forecast the app has saved.

- **It keeps itself up to date.** When the forecast is over an hour old and Home is on the
  screen, CrossDeck looks for a Wi-Fi network you saved, fetches a new forecast and turns
  Wi-Fi off again. *As of* tells when the forecast was read.
- The X4 is switched off when asleep and its clock stands still, so it cannot tell how long
  that was. There CrossDeck looks once each time the reader is switched on, after ten
  seconds on Home. It sets the clock first and fetches only when an hour has passed. The
  X4 and X3 then show *Loading* for a moment: Home starts afresh to get its memory back.
- It never does so asleep, in a book or in an app. When no saved network is in reach it
  tries again after 15 minutes. It leaves Wi-Fi alone below 20% battery, and while a
  Bluetooth remote is on, as both need the same antenna.
- Open-Meteo is told the place and nothing else, as by the app. To stop it, take the
  widget off both screens. A new forecast at once: open the app (on Home, choose the
  widget) and take **Update now**.
- A forecast holds seven days. The widget starts with today's, so it stays useful for
  most of a week, and says so when all its days are over.
- A reader whose clock was never set cannot tell which day it is, and shows the day the
  forecast was read.
- A sleeping screen keeps what it showed when the reader fell asleep. Only next to a
  Clock, on the X4 Pro, is it drawn again on a new day.
- Celsius or Fahrenheit is as set in the app.

## The clock

Only the X4 Pro has it. Asleep, the X4 and X3 are switched off completely, which is why
their battery lasts so long, and nothing can wake them to move a clock on. They do not
offer the widget.

- The X4 Pro wakes about every 5 minutes, or every minute while it charges, changes only
  the clock and sleeps again. That takes about two seconds. It never shows a minute
  before its time; between two wakes it is up to about 5 minutes behind.
- Once an hour the screen gets a cleaning refresh, and on a new day every widget is
  drawn again.
- At 10 % battery or less, away from a charger, the clock stops and only the date is
  shown.
- It uses some battery. How much has not been measured yet; without the clock widget the
  reader never wakes by itself.
- Set the clock and the time zone first, under Settings.
