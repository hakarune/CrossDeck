# The clean-room rule

CrossDeck's app runtime is a new implementation of an interface that Free-Ink
designed for Dessen. Dessen's code had no licence on 2026-12-20, so none of it
may be copied, translated or paraphrased into this repository. The runtime is
written from a specification instead, by someone who has not read that code.

## Who does what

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
