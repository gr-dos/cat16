# cat16

A POSIX-style `cat` for 16-bit real-mode DOS, built with Open Watcom
and [libc16](https://github.com/gr-dos/libc16).

`cat.exe` is a small-model 8086 executable (about 5 KB on disk, 12 KB
of conventional memory) that runs on any DOS from 2.0 and an original
PC up. It copies files, or its standard input, to standard output byte
for byte (on the console, with each line ending shown as CR LF), and
expands DOS wildcards itself, since `COMMAND.COM` does not. It is not a GNU coreutils clone: the formatting switches (`-n`,
`-b`, `-s`, `-v`, `-E`, `-T` and so on) are left out.

It follows the [gr-dos/hello16](https://github.com/gr-dos/hello16)
conventions, as a layout 1 (C only) utility.

## Usage

    cat [-u] [--] [FILE]...

    cat FILE                 copy FILE to standard output
    cat A.TXT B.TXT >C.TXT   C.TXT is A.TXT then B.TXT, nothing between
    cat *.TXT >ALL.OUT       every matching file, in name order
    cat >NEW.TXT             type the file; Ctrl+Z (or F6), Enter ends it
    cat                      copy standard input to standard output
    cat A.TXT - B.TXT        - is standard input, in its place
    cat --help               show help (also -h, -?)
    cat --version            show version

The exit status is 0 when everything was copied, and 1 if any input
could not be opened or read, a wildcard matched no file, the output
failed, or an option was bad.

**Never redirect the output to one of the inputs.** `COMMAND.COM`
creates (empties) the redirected file before `cat` runs, so
`cat A.TXT B.TXT >A.TXT` loses `A.TXT`. The same goes for wildcards,
which `cat` expands after the shell has already created the output:
`cat *.TXT >ALL.TXT` empties `ALL.TXT` and then copies it too. Use an
output name the pattern does not match, such as `cat *.TXT >ALL.OUT`.

### Operands

- **Files** are copied in command-line order, each to its end, with
  nothing added between them: no names, separators or newlines.
- **`-`** is standard input, wherever it appears among the operands.
  With no operands at all, `cat` copies standard input. Standard input
  is never reopened or rewound: a second `-` reads on from where the
  first stopped, so after redirected input has reached its end it
  copies nothing more, while at the console it reads what is typed
  next, as a Unix `cat` does at a terminal.
- **Wildcards.** An operand with `*` or `?` in its last part is a DOS
  wildcard, matched by DOS itself (INT 21h 4Eh/4Fh, through libc16's
  `libc16_glob`) as `DIR` matches it, in 8.3 names: `*.TXT`, `CH??.DOC`, `SUB\*.TXT`, `A:*.*`,
  `C:\NOTES\*.TXT`. `cat` collects the matches of each operand, sorts
  them by name ignoring case (ASCII order, `A` to `Z` folded to `a` to
  `z`), and copies them in that order. Operands stay in command-line
  order, so `cat FIRST.TXT *.DOC LAST.TXT` copies `FIRST.TXT`, the
  `.DOC` files in name order, then `LAST.TXT`. Wildcards match only
  ordinary files (read-only and archive ones too): never directories,
  the volume label, or hidden or system files, which `DIR` does not
  show either. Such a file can still be named in full. A wildcard is
  never taken as a literal name. A wildcard that matches nothing,
  whose directory does not exist, or with `*` or `?` before its last
  part (`S*\X.TXT`) is an error.
- **Errors in one operand** (a missing file, a directory, an unmatched
  wildcard) are reported on standard error, and `cat` goes on with the
  next operand; it exits with status 1 at the end. A directory search
  that fails part way (a disk error) is reported too, and none of that
  wildcard's matches are copied, rather than a short list.

### Options

- **`-u`** is accepted, as POSIX requires, and does nothing more:
  `cat` never holds output back, since each block it reads is written
  at once. It changes no byte and prints nothing. `-uu` is accepted too.
- **`--`** ends the options, so that a file whose name starts with `-`
  can be named: `cat -- -NOTE.TXT`.
- Options come before the operands (POSIX). After the first operand,
  everything is an operand: `cat A.TXT -u` is the files `A.TXT` and
  `-u`.
- `--help` (`-h`, `-?`) and `--version` are as in hello16. Any other
  option is an error (status 1, nothing copied).

### Bytes, and the end of the input

All input and output is DOS handle I/O (INT 21h 3Fh and 40h), with no
text-mode translation: CR, LF, NUL, bytes from 80h up and Ctrl+Z (1Ah)
in a disk file are copied like any other byte, and a disk file is
copied to its end, past any Ctrl+Z, whatever it holds. The same holds
for standard input redirected from a file (`cat <FILE`) or from a pipe,
which `COMMAND.COM` makes with a temporary file. Output to the console
is the one exception (below).

Input from a character device, such as the console, ends at a Ctrl+Z,
which is how DOS devices mark the end of input: `cat` copies what came
before it and stops. Typing at the console, DOS hands `cat` a line at a
time, when Enter is pressed, with the line's CR LF. So to end input,
type **Ctrl+Z, then Enter** (in MS-DOS, F6 types the Ctrl+Z too), on a
line of its own or after the last text, which is then copied without a
line ending. Ctrl+C or Ctrl+Break stops `cat` as it stops any DOS
program, with the input up to the last full line already written.

### Line endings on the console

As in [head16](https://github.com/gr-dos/head16) and
[tail16](https://github.com/gr-dos/tail16):

- **To the console**, every line ending (CR LF, a lone LF or a lone CR)
  is written as CR LF, so that a Unix (LF) or classic Mac (CR) file
  reads properly on the screen, with no staircase and no lines written
  over each other. A CR LF stays one CR LF, also when its CR ends one
  read buffer or operand and its LF starts the next: the operands are
  one stream, with nothing added between them. Nothing is added after
  a last line that has no ending.
- **To a file, a pipe or another device**, the bytes are copied
  unchanged, so `cat UNIX.TXT >NEW.TXT` gives a file with LF endings.

"The console" is a character device that DOS marks as the console
output (bits 7 and 1 of its device information, INT 21h 4400h): `CON`.
`NUL`, `PRN` and `AUX` get the bytes unchanged, and so does a device
that is only the console input.

A Ctrl+Z (1Ah) in the output is not removed: `cat` sends it to the
console like any other byte. Some console drivers end a write at a
Ctrl+Z, writing only the bytes before it; for those, when the console
takes fewer bytes than asked and the next one is a Ctrl+Z, `cat` skips
that one byte and writes the rest, so a file that holds one is still
shown in full (and is not taken for a full disk). A console that takes
the Ctrl+Z keeps its own behavior: DOSBox-X's, for one, shows it as a
character (an arrow). This is about output only: input from the
console or another device still ends at its Ctrl+Z, as above, and
output to a file, a pipe or another device keeps every Ctrl+Z. Other
control characters (bell, backspace, NUL) are written as they are; what the
console does with them is up to it. To the console `cat` reads 2 KB at
a time, half its buffer, and rewrites the line endings into the whole
buffer, so the memory is the same.

### Errors

Messages go to standard error as `cat: NAME: REASON`, for example
`cat: MISSING.TXT: No such file or directory`, `cat: SUB: Is a
directory`, `cat: NONE*.TXT: no matching files`, and
`cat: write error: No space left on device`. A write that fails, or
writes fewer bytes than asked (a full disk), ends `cat` at once with
status 1: there is no point copying further operands.

## Resources

`cat.exe` 0.02, linked with libc16 0.21:

| | Bytes |
|---|---|
| `cat.exe` file | 5,678 |
| Disk space, 360 KB floppy (1 KB clusters) | 6,144 |
| Disk space, 1.44 MB floppy (512-byte clusters) | 6,144 |
| Conventional memory to load (PSP 256 + image 5,630, to a paragraph 5,632, + BSS and stack 6,624) | 12,512 |
| of which the copy buffer | 4,096 |

Files are streamed through one fixed 4 KB buffer, whatever their size.
The only other memory is for wildcards. `libc16_glob` keeps the paths
matched by one operand, from the near heap above the stack, while they
are sorted and copied, and they are freed before the next operand is
expanded. Each path is a heap block of its length plus 3 bytes, rounded
up to 4 (the pattern's drive and directory, then the 8.3 name), and an
array of 2-byte pointers that doubles as it grows: about 4,100 bytes
for a full 224-entry floppy root directory of 12-character names given
as `*.*`, and about 5,900 for the same names as `C:\NOTES\*.*`. A
wildcard matching more files than fit in what is left of the small
model's 64 KB data segment (a few thousand) is reported as `Not enough
memory`.

Expanding wildcards with libc16's `libc16_glob` and `libc16_globfree`
(#3) rather than cat16's own find-first and find-next loop cost 430
bytes of `cat.exe` and 288 bytes of conventional memory to load (0.01,
with its own loop: 4,986 bytes, 5,120 on either floppy, 11,968 to load,
and 13 bytes of heap per name), for the same behavior. Console line
endings (#4) added 262 more (5,416 to 5,678 bytes).

The sizes are from the `.EXE` header (`image` and `min alloc`) and
`cat.map`.

## Building

Everything is built and tested on a Linux host with GNU make, as in
hello16 (rule 1):

    make         # builds cat.exe
    make test    # runs the test suite under DOSBox-X
    make dist    # builds build/cat16-VERSION.zip
    make clean

`make` runs `scripts/fetch-libc16`, which downloads the pinned libc16
release, 0.21, checks its SHA-256 and unpacks it into `build/libc16`;
the release's `tools/fetch-watcom` then fetches the Open Watcom snapshot
libc16 names into `build/tools`. This needs `curl`, `unzip`,
`sha256sum` and `xz`. To use a local libc16 checkout built with its own
`make`:

    make LIBC16_ROOT=../libc16
    make test LIBC16_ROOT=../libc16

`cat.c` is compiled with libc16's consumer flags (its `docs/ABI.md`),
`wcc -zl -zld -x -ms -0 -s -bt=dos`, against libc16's headers only, and
linked with `wlink option nodefaultlibs`: no Open Watcom runtime. `-0`
means 8086 instructions only. The DOS calls it makes are all in libc16
(`_dos_open`, `_dos_read`, `_dos_write`, and `libc16_glob`'s
`_dos_findfirst` and `_dos_findnext`).

To move to a newer libc16, set `version` and `sha256` in
`scripts/fetch-libc16` to the new release's, in the same change.

## Tests

`make test` runs `tests/run.sh` under a headless DOSBox-X, emulating an
8086 (`cputype=8086`). It needs `dosbox-x`, `nasm` (for the test
helpers), `mtools` (for the floppy images) and `perl` (for the expected
console output). Set `KEEP=1` to keep the
work directory, and `DOSBOX=` for another DOSBox-X binary.

As in hello16, one batch file runs every DOS-side step, recording each
step's exit status and standard output, and the results are checked on
the host. Outputs are compared byte for byte with what the inputs
should give. The steps cover:

- files: text with LF and CR LF, a file of all 256 byte values plus
  NUL, Ctrl+Z, CR and LF runs, an empty file, a 20 KB file spanning
  several buffers, several files in one command;
- 300 matches of one wildcard, created in reverse order;
- wildcards: `*` and `?`, mixed-case host names, `SUB\*.TXT`,
  `C:\SUB\*.*`, `C:SUB\?.TXT`, wildcards mixed with plain files, an
  unmatched pattern (with a later file still copied), a missing
  directory, a wildcard in the directory part; and on a FAT floppy image
  whose files are in unsorted directory order, with a volume label, a
  subdirectory and hidden and system files matching the pattern: name
  order, and only the ordinary files;
- a directory and a missing file as operands;
- standard input redirected from a file and from a pipe, `-` among
  files, and `-` twice;
- `-u` with and without operands, `--`, a `-NAME` file, unknown
  options, `-u` after an operand, help and version (checked against
  `VERSION`);
- the console: keystrokes are put in the BIOS keyboard buffer by
  `tests/keys.asm`, so `cat` reads them from `CON` as typed text, ended
  by Ctrl+Z and Enter, on a line of its own, mid-line, and between
  files (DOSBox-X's own `AUTOTYPE` cannot type Ctrl+Z, and its console
  does not turn F6 into one as MS-DOS does);
- line endings on the console: `tests/fakecon.asm` runs `cat` with its
  standard output, really a file, reported by INT 21h 4400h as the
  console, and with writes stopping at a Ctrl+Z as some console
  drivers' do (so the Ctrl+Z is not in what it records), so the exact
  bytes can be checked: CR LF, LF, CR, mixed
  and consecutive endings, an empty file, a last line with no ending,
  CR LF across the 2 KB and 4 KB read boundaries and a lone CR across
  one, CR LF split between two operands and between a file and
  standard input, binary files with Ctrl+Z, and redirected input.
  Each is compared with the input made CR LF by `perl`;
- the same files unchanged when `fakecon` reports `NUL`, `AUX` or a
  console-input-only device, to a file, through a pipe, and to `NUL`;
- the real console: `cat` writes LF, CR and mixed files to the DOSBox-X
  screen, and `tests/scrdump.asm` (from head16) reads the screen back:
  every line starts at the left, one per row;
- a full disk: a 200 KB file sent to a 160 KB floppy image fails with
  status 1;
- a directory search that fails part way: `tests/findfail.asm` runs
  `cat` with every DOS "find next" (INT 21h 4Fh) failing, as a disk
  error mid-search would, and `cat` must report it and exit 1 rather
  than copy a short list of matches;
- the diagnostics on standard error, captured with `tests/err2out.asm`
  (from hello16), since DOS shells cannot redirect standard error;
- the help topic: its header, plain ASCII, lines of at most 79
  columns.

The tests run under DOSBox-X only; on GR-DOS itself (QEMU or XT-class
hardware) they have not been run yet.

## GR-DOS help topic

`help/topics/CAT.txt` is `cat`'s topic for GR-DOS's `HELP CAT`, in the
format of GR-DOS's own `help/topics/*.txt`. The release archive carries
it at `help/topics/CAT.txt`, the path proposed in
[gr-dos/gr-dos#90](https://github.com/gr-dos/gr-dos/issues/90), so
that `dist16` can take the topic from the same pinned release as
`CAT.EXE`. Update it with any change of behavior.

## Conventions

These are hello16's (see its README for the full text).

- **`main` is protected:** it changes only by a merged pull request,
  the `test` check of `ci.yml` must pass, administrators included, and
  force pushes and deletion are not allowed.
- **CI** (`.github/workflows/ci.yml`) builds, runs `make test` and
  `make dist` on every pull request and every push to `main`.
- **`--version`** prints `cat (dos-cat16) VERSION`, the one line of
  `VERSION`, compiled in by the `Makefile`. Versions are MS-DOS style:
  `0.01`, `0.02`, ... `1.00`.
- **Releases** (`.github/workflows/release.yml`): on a push to `main`
  (a merge) whose `VERSION` has no `v<VERSION>` tag yet, the workflow
  builds and tests, tags the commit, and publishes a release with
  `cat.exe` and `cat16-VERSION.zip` (`cat.exe`, `help/topics/CAT.txt`,
  `README.md`, `VERSION`, `LICENSE` and libc16's license as
  `LICENSE.libc16`). To release, bump `VERSION` in the PR.

## Files

- `cat.c`: the program
- `Makefile`: Open Watcom and libc16 build (`make`, `make test`,
  `make dist`, `make clean`)
- `scripts/fetch-libc16`: fetch the pinned libc16 release
- `VERSION`: the version, compiled in and printed by `--version`
- `help/topics/CAT.txt`: the GR-DOS help topic
- `tests/run.sh`: the test suite, run under DOSBox-X by `make test`
- `tests/err2out.asm`, `tests/findfail.asm`, `tests/keys.asm`,
  `tests/fakecon.asm`, `tests/scrdump.asm`: 8086 test helpers (stderr
  capture, a failing directory search, typed keystrokes, standard output
  taken for a device, the screen read back)
- `.github/workflows/ci.yml`: build and test on PRs and pushes to `main`
- `.github/workflows/release.yml`: tag and release when `VERSION` changes

## License

MIT. See `LICENSE`. `cat.exe` includes code from libc16, also MIT.
