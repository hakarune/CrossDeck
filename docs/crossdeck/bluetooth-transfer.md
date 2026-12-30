# Books over Bluetooth

File Transfer -> **Bluetooth** takes books from a phone or a computer without Wi-Fi.

**Not tried on a reader yet.** The transfer rules and the sending page are tested on a computer; the radio is not.

## Using it

1. On the reader open File Transfer, then Bluetooth. It shows an address, its own name and a code of six digits.
2. Open the address, https://hakarune.github.io/CrossDeck-apps/send/, in Chrome or Edge on Android, Windows, macOS
   or ChromeOS. Safari and Firefox have no Bluetooth for web pages, so iPhones and iPads cannot send.
3. Choose books or drop them on the page, type the code, choose the reader in the browser's list.

Books go to the card's `Books` folder, or to the top of the card when it has none: EPUB, MOBI, AZW3, TXT, MD, XTC and XTCH, up to 512 MB each. While one arrives it is
`/.crossdeck/bluetooth.part`; it gets its name when it is complete and its checksum is right. A book with the same
name is replaced only when you say so on the page. Nothing is kept of half a book, and a broken transfer starts again
from the beginning.

The X4 and X3 restart quickly on the way in and out, as they do for Wi-Fi, because the radio needs memory in one
piece. The Bluetooth page turner is off while the screen is open. The screen closes after ten minutes without use.

## Who can send

- The radio listens only while the screen is open, to one sender at a time.
- A sender must know the code. It is new each time the screen opens, and five wrong ones lock the screen.
- A sender can add and replace books in that folder and nothing else: names with folders in them, hidden files and other
  kinds of files are refused.
- The connection is **not encrypted**. Somebody nearby with a Bluetooth recorder can read the books and the code.

## The protocol, version 1

Service `c0d30001-5b1e-4c5a-9d2a-7a4e0b8c1f60`, advertised with the name `CrossDeck XXXX`. Numbers are little endian.

| Characteristic | Use |
| --- | --- |
| `c0d30002-...` control | write with response |
| `c0d30003-...` data | write without response |
| `c0d30004-...` status | notify; turn it on before the first message |

| Control message | Bytes | Answer |
| --- | --- | --- |
| Hello | `01`, version, six digits | Welcome |
| Begin | `02`, flags (bit 0: replace), size u32, name in UTF-8 (at most 180 bytes) | Ready |
| End | `03`, CRC-32 of the book u32 | Done |
| Cancel | `04` | none |

A data packet is the offset u32 and the bytes of the book from there.

| Status message | Bytes |
| --- | --- |
| Welcome | `81`, version, chunk u16 (bytes of book per packet), window u32 (bytes that may be on the way) |
| Ready | `82` |
| Got | `83`, bytes on the reader u32, 1 when a packet went missing: go on from there |
| Done | `84` |
| Refused | `85`, reason |

Reasons: 1 wrong code, 2 locked, 3 not understood, 4 not a book, 5 exists, 6 card error, 7 damaged, 8 empty or too
big, 9 bad name, 10 no book open.

The reader takes packets only in order and says every quarter window, and at least every second, how far it is. A
sender keeps no more than the window on the way, goes back when it is told a packet is missing or hears nothing new for
1.5 s, and asks again when an answer does not come.

## In the code

| Where | What |
| --- | --- |
| `src/bluetooth/BookReceiver` | the protocol, without radio or card |
| `src/bluetooth/PacketRing.h` | packets from the Bluetooth task to the main loop |
| `src/bluetooth/BleBookLink` | the radio (NimBLE as a peripheral) |
| `src/bluetooth/SdBookCard` | the file on the card |
| `src/activities/network/BluetoothReceiveActivity` | the screen |
| CrossDeck-apps, `docs/send/` | the sending page; `protocol.js` is the other side of the protocol |

Tests: `test/book_receiver` here, and `tests/send.mjs` in CrossDeck-apps, which runs the page's `protocol.js` against
the reader's code over a link that loses packets.

## To try on a reader

- X4 or X3 first: the screen opens, with or without a page turner paired, and the log line `Ready as` shows how much
  memory is left. Send a small book, a large one, three in a row. Open one of them. Note the speed.
- Walk away in the middle of a book, press Back in the middle, put the reader to sleep: no half book is left, and the
  next transfer works.
- Send a book that is there already, both ways. Type wrong codes.
- The Bluetooth page turner still connects as before. NimBLE's peripheral half is new in the build, so compare its
  `HID begin heap` and `HID begin kept` lines with 0.4.0's: the start on the X3 has little memory to spare.
- X4 Pro: the same, and that Home comes back without a restart.
