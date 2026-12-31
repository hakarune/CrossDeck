# The clean-room rule

CrossDeck's app runtime is a new implementation of an interface that Free-Ink
designed for Dessen. Dessen's code had no licence on 2026-12-20, so none of it
may be copied, translated or paraphrased into this repository. The runtime is
written from a specification instead, by someone who has not read that code.

## Since 2026-12-29: looking is allowed, copying is not

The project's owner lifted the ban on looking. Dessen's documentation, its interface
listing, its apps and CrossPoint's use of it may be read, to know what they do and to keep
CrossDeck compatible.

What did not change: Dessen's repository still has no licence, so **no code of it goes into
CrossDeck**, not copied, not translated and not as a submodule. Anything here is still
written from our own specification. `dessen-apps` and `dessen-cli` are under the MIT
licence and may be used under its terms. Look at the licence of each plugin before using it.

First comparison, the same day, with the interface on Dessen's `master`: all 59 of its calls
are in CrossDeck's runtime with the same numbers, names and arguments, except `describe`,
which only its desktop runner has. That compares the lists.

On 2026-12-30 four ready-made apps of `eszter007/dessen-matcha-plugins` (MIT) were run on
CrossDeck in an emulator. As an X4 Pro, Insights, Ticket (at the end of a book) and the
Matcha home screen opened and worked but for book covers; Flashcards opened, but could not
take in a word list. As an X4, Ticket worked. Two calls answered differently, going by how
those apps use them:

- `book_cover`: Dessen puts the width and the height (two 16-bit numbers) before the
  picture and answers the bytes written. CrossDeck gives the picture alone and answers its
  width.
- `fs_write`: Dessen answers 0 when the file is written. CrossDeck answers its length, which
  its own apps check.

Since then an app without `deck` in its manifest gets Dessen's answers to both
([spec.md](../runtime/spec.md), 9.1). Tried again as an X4 Pro: covers in Ticket and Matcha,
and Flashcards takes in a word list and keeps its progress. On a reader without PSRAM Ticket
does not ask for the cover: it looks for it in `/.crosspoint/`. Apps may read the covers and
titles there and nothing else ([spec.md](../runtime/spec.md), 7), and CrossDeck makes the cover
before it opens the end-of-book app when there is none yet.

The runtime was finished under the rules below, which are kept as the record of how.

## The rules until then: who did what

| Role | May read | Writes |
| --- | --- | --- |
| **Spec writer** (whoever wrote `docs/runtime/`) | Dessen's public docs and interface listing | `docs/runtime/spec.md` and the other docs, in its own words: facts only, no code |
| **Builder** (whoever writes the runtime) | this repository, the RISC-V specification, CrossPoint and FreeInk SDK code | the runtime, the SDK and the apps |

## Rules for the builder

1. **Do not open, fetch, clone or search** any of these, in a browser, a tool
   or a package manager:
   - `github.com/Free-Ink/dessen`, `Free-Ink/dessen-cli`, `Free-Ink/dessen-apps`;
   - `XPUI-Framework/xpui-framework` and `xpui-backends`;
   - CrossPoint's `feat/dessen-apps` branch and pull request #4559, and, since that
     was merged as `a7821a29`, its `develop` branch from there on
     ([upstream.md](upstream.md) says how to take a fix from it);
   - any copy, fork or mirror of them.
2. **Never add a `dessen` submodule** or a dependency that pulls one in.
3. Write the interpreter from the RISC-V specification
   (riscv.org, "The RISC-V Instruction Set Manual, Volume I: Unprivileged
   ISA", the RV32I base and the M extension), not from any existing
   interpreter's source.
4. When `spec.md` does not answer a question, **do not look at Dessen to find
   out.** Decide, write the decision into `spec.md` marked
   **CrossDeck defines**, and carry on.
5. Keep a log: each piece of work adds a line to `docs/runtime/build-log.md` with the
   date, what it built and the sources it read beyond this repository. That
   log is the record that the rule was kept.

## If Dessen gets a licence

If Free-Ink publishes Dessen under a licence compatible with CrossDeck's
GPL-3.0-or-later distribution, the rule no longer matters for what comes
after: CrossDeck may compare the two runtimes and use whichever is better, or
Dessen itself. Record the change here with the date and the licence.
