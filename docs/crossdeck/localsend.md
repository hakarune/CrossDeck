# Books from LocalSend

Tools -> **LocalSend** takes books from the free [LocalSend](https://localsend.org) app on a phone, tablet or
computer on the same Wi-Fi. Nothing else has to be installed.

**Not tried on a reader yet.** The transfer rules and the network code are tested on a computer, against a sender that
behaves like LocalSend 1.19.1.

## Using it

1. On the reader open Tools, then LocalSend. It joins the Wi-Fi and shows its name, such as `CrossDeck A1B2`.
2. In LocalSend choose Send, pick the books, and tap the reader in the list.
3. The reader shows who wants to send. Choose Accept. The same device is not asked about again until you leave the
   screen.

EPUB, MOBI, AZW3, TXT, MD, XTC and XTCH are taken, up to 512 MB each; pictures and messages are not. Books go to the card's `Books`
folder, or to the top of the card when it has none. A book whose name is there already is kept as it is and not sent
again. Nothing is kept of half a book. The screen closes after ten minutes without use, and the X4 and X3 restart
quickly on the way out, as they do after every use of Wi-Fi.

## The reader is not in the list

- Refresh the list in LocalSend, with the reader's screen open.
- Both must be on the same Wi-Fi. Guest networks often keep devices apart.
- Some networks and computers block the messages by which devices find each other. LocalSend then asks every address on
  the network instead, but only in its own mode, which the reader does not speak. Turn **Encryption** off in
  LocalSend's settings (Network, with Advanced settings on), send, and turn it on again.
- On Windows the port LocalSend uses, 53317, can be reserved by Hyper-V or WSL. `netsh interface ipv4 show
  excludedportrange protocol=udp` lists the reserved ranges; they change at a restart.

## Who can send

- The reader listens only while the screen is open.
- Every new sender needs your Accept, and can add books and nothing else: folders in names are dropped, and hidden
  files, other kinds of files and books that exist are refused.
- The transfer to the reader is **not encrypted**: it tells senders to use plain HTTP. Somebody on the same network
  could read the books on their way.

## The parts

It is the receiving half of the [LocalSend protocol](https://github.com/localsend/protocol), version 2: UDP multicast to
be found, and `info`, `register`, `prepare-upload`, `upload` and `cancel` over HTTP. Sending from the reader, the PIN and
the checksum are not there. CrossPoint's web server cannot read a body sent in chunks, which is how LocalSend sends
files, so this has a small one of its own.

| File | What |
| --- | --- |
| `src/localsend/LocalSendReceiver` | the protocol, without sockets or card |
| `src/localsend/LocalSendLink` | the sockets |
| `src/bluetooth/SdBookCard` | the file on the card, shared with [Bluetooth](bluetooth-transfer.md) |
| `src/activities/network/LocalSendActivity` | the screen |
| `test/localsend/` | tests |

LocalSend uploads two files at a time. The second one waits, held back by the network, until the first is on the card.
