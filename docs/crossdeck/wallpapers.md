# Wallpapers and the sleep screen

For reading numbers, a clock or a note instead of a picture, see
[widgets](widgets.md).

Set **Settings > Display > Sleep Screen** to **Custom** and put your pictures in
a folder named `.sleep` at the top of the SD card. A folder named `sleep` works
too, and is easier to see on a computer.

## Which picture is shown

Each time the reader goes to sleep it shows the first of these that it finds:

| | Where | What it is for |
| --- | --- | --- |
| 1 | a picture named `sleep` (`sleep.bmp`, `sleep.jpg`, `sleep.jpeg` or `sleep.png`) at the top of the card, outside every folder | a card or badge from the Cards app, for as long as you want it there |
| 2 | one named `sleep` inside `.sleep`, or else inside `sleep` | the one wallpaper you always want to see |
| 3 | any picture in `.sleep` and `sleep` | a shuffle: each is shown once before any comes back |

```
SD card
|-- sleep.bmp            only while a card is on the sleep screen
`-- .sleep
    |-- sleep.bmp        shown every time; rename it to have the shuffle
    |-- 001-first.jpg
    `-- 002-second.png
```

The second line is CrossDeck's own, from 0.4.1. In CrossPoint and older versions
a `sleep.bmp` inside the folder is one picture among the others.

**Cover + Custom** goes by the same order when no book is open.

## Cards and badges

In the [Cards](https://hakarune.github.io/CrossDeck-apps/apps/cards.html) app,
**Options > Show it while asleep** writes the card to `sleep.bmp` at the top of
the card, so it comes before every wallpaper and none has to be moved. If you had
a `sleep.bmp` there, it is kept as `sleep.before-cards.bmp`. **Return wallpapers**
takes the card away and puts yours back.

**Set Sleep Cover** in the file browser writes to the same place.

## Pictures that work

| | Up to | Not shown |
| --- | --- | --- |
| JPG (`.jpg`, `.jpeg`) | 8192 x 12288 dots | the rare kinds: arithmetic coding, lossless |
| PNG | 4096 x 8192 dots | interlaced ones |
| BMP | 2048 x 3072 dots | compressed ones |

- 480 x 800 fits the X4 and X4 Pro, and 528 x 792 the X3. All others are scaled.
- A photo taken with the phone on its side is turned upright, as the phone marked it.
- A JPG or PNG is converted the first time it is shown, which takes some seconds and
  longer for a large photo. The copy is kept in `/.crosspoint`; your own file is not
  changed.
- A *progressive* JPG, as some websites make them, is read at an eighth of its size and
  looks softer. Saved again as a normal JPG it is sharp.
- WebP and GIF files are passed over.

A picture the reader cannot use is passed over without a message, and the next in
the order is shown. So if a picture never appears, look at where it is, then at
what kind of file it is: in Paint, **Save as > JPEG picture** makes one that works.

To turn a JPEG into the sleep picture on the reader itself, open it in **Browse
Files** and hold the picture (or press Select), then confirm **Set Sleep Cover?**
