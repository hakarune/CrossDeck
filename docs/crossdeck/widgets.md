# The widgets sleep screen

A sleep screen put together from up to three widgets. It is off until you turn it on,
and while it is off nothing about sleep is different.

## Turning it on

**Settings > Display > Widgets > Use as Sleep Screen**, or choose **Widgets** under
**Sleep Screen**. Turning it off brings back the sleep screen you had before.

While it is on, cards from the Cards app and your wallpapers are not shown on the sleep
screen. They stay on the card, and come back when you turn the widgets off.

## Layouts

| | |
| --- | --- |
| **Three stacked** | three wide widgets, one under the other |
| **Wide below** | two tall ones side by side, a wide one under them |
| **Wide above** | a wide one, two tall ones under it |

**Preview** shows the screen as it will be. Any button or a tap closes it.

## Widgets

| Widget | What it shows |
| --- | --- |
| Clock | the time, large, and the date. X4 Pro only |
| This Month | each day's reading as a heat map, hours read, books finished, days in a row |
| Current Book | cover, title, how far you are, and today's reading |
| Recent Books | the last books you opened |
| Medals | your latest reading medals |
| Picture | one BMP picture from `.sleep` or `sleep`, or a different one each time |
| Note | a few words of your own, such as who to call if the reader is found |

The note is kept in `/.sleep/note.txt`, so you can also write it on a computer: plain
text, up to 300 bytes. The same place on the card holds your
[wallpapers](wallpapers.md); a picture is cut to the shape of its widget.

## The clock

Only the X4 Pro has it. Asleep, the X4 and X3 are switched off completely, which is why
their battery lasts so long, and nothing can wake them to move a clock on. They do not
offer the widget.

- The X4 Pro wakes about every 5 minutes, or every minute while it charges, changes only
  the clock and sleeps again. That takes about two seconds.
- Once an hour the screen gets a cleaning refresh, and on a new day every widget is
  drawn again.
- At 10 % battery or less, away from a charger, the clock stops and only the date is
  shown.
- It uses some battery. How much has not been measured yet; without the clock widget the
  reader never wakes by itself.
- Set the clock and the time zone first, under Settings.
