# MOBI and AZW3 books

Put a `.mobi`, `.azw3` or `.azw` file with your other books and open it. Its cover,
title and author are in the Library before it is opened for the first time.

**Copy-protected books do not open.** Most books bought from Amazon are. The reader
says so.

## What happens

The first opening takes longer. The pages inside a MOBI file are HTML, as in an EPUB,
but packed in another way. The book is unpacked once into its folder in `/.crosspoint`,
and from then on it is as fast as an EPUB. Search, notes, highlights, links and the
table of contents work the same.

Your file is not changed. The unpacked book takes about as much room again as the
file, up to three times as much for a book of text only. Clearing the reading cache
removes it, and it is made again when it is needed.

In an emulator of the X4, a book of 0.5 MB took 4 seconds and one of 1.7 MB took 15.
The rare Huffman books take longer for their size. A real card has not been timed.

## What works

| | |
| --- | --- |
| Formats | MOBI (Mobipocket, version 6 and older), AZW3 (KF8), and files with both, where KF8 is used |
| Compression | all three: none, PalmDoc and Huffman |
| Text | UTF-8 and Windows-1252 |
| Pictures | JPEG, PNG, GIF and BMP |
| Not yet | fonts inside the book, drawings (SVG) that are more than a frame around a picture, a table of contents that is only a page of the book |
| Not planned | KFX, Topaz, and copy protection |

## For developers

`lib/Mobi` does it in about 20 KB of memory, and about 90 KB for the rare Huffman
books, or less when there is less. The text goes through a temporary file on the card.
`test/mobi` has the tests.
