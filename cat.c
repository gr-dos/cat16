/*
 * cat - concatenate files to standard output
 *
 * A POSIX-style cat for 16-bit real-mode DOS (Open Watcom C with
 * libc16), for the 8086 and up.
 *
 *   cat [-u] [file ...]
 *
 * Each operand is copied to standard output in order, byte for byte,
 * through one fixed 4 KB buffer.  "-" is standard input, as is no
 * operand at all.  An operand with * or ? in its last part is a DOS
 * wildcard, expanded here with libc16_glob (COMMAND.COM does not), its
 * matches copied in case-insensitive name order.
 *
 * All file I/O is DOS handle I/O (INT 21h 3Fh/40h), so nothing is
 * translated: CR, LF and ^Z in a disk file are copied like any other
 * byte.  Only input from a character device (the console, AUX) ends at
 * a ^Z, which is how DOS devices mark the end of input.
 *
 * Output to the console is the one exception, as in head16 and tail16:
 * there every line ending (CR LF, LF or CR) is written as CR LF, so
 * that Unix and Mac text reads properly on the screen.  To a file, a
 * pipe or any other device the bytes go out unchanged.
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <errno.h>
#include <dos.h>
#include <libc16.h>

#ifndef VERSION
#define VERSION   "unknown"
#endif

#define BUFSIZE   4096          /* the copy buffer */
#define PATHMAX   128           /* a DOS path, with its terminator */
#define CTRL_Z    0x1A
#define CR        0x0D
#define LF        0x0A

static const char *progname = "cat";

static unsigned char buf[BUFSIZE];
static int status = 0;
static int console = 0;         /* standard output is the console */
static int pendcr = 0;          /* the last byte copied was a CR */

/* Writes "cat: NAME: TEXT" to standard error. */
static void complain(const char *name, const char *text)
{
    fputs(progname, stderr);
    fputs(": ", stderr);
    if (name != NULL) {
        fputs(name, stderr);
        fputs(": ", stderr);
    }
    fputs(text, stderr);
    fputs("\n", stderr);
}

/* As complain, and remembers that cat failed. */
static void fail(const char *name, const char *text)
{
    complain(name, text);
    status = 1;
}

/* Writes "cat: WHAT 'ARG'" and the --help hint to standard error. */
static void bad_arg(const char *what, const char *arg)
{
    fputs(progname, stderr);
    fputs(": ", stderr);
    fputs(what, stderr);
    fputs(" '", stderr);
    fputs(arg, stderr);
    fputs("'\n", stderr);
    fputs("Try 'cat --help' for more information.\n", stderr);
}

static void usage(FILE *fp)
{
    fputs(
        "Usage: cat [-u] [FILE]...\n"
        "Concatenate FILEs to standard output.\n"
        "\n"
        "With no FILE, or when FILE is -, read standard input.\n"
        "A FILE with * or ? in its name is a DOS wildcard; its matching\n"
        "files are copied in name order.\n"
        "\n"
        "  -u             unbuffered output (always the case; accepted)\n"
        "  -h, --help     display this help and exit\n"
        "      --version  output version information and exit\n"
        "  --             end of options: later arguments are FILEs\n"
        "\n"
        "Bytes are copied unchanged, except that on the console each line\n"
        "ending (CR LF, LF or CR) is shown as CR LF.  From the console,\n"
        "Ctrl+Z then Enter ends input.  Do not redirect to a file that is\n"
        "also an input.\n",
        fp);
}

/* Writes all N bytes at P to standard output, or exits: once output has
   failed there is nothing more cat can usefully do. */
static void put(const unsigned char *p, unsigned n)
{
    unsigned done;

    while (n > 0) {
        if (_dos_write(1, p, n, &done) != 0) {
            complain("write error", strerror(errno));
            exit(1);
        }
        if (done < n && console && p[done] == CTRL_Z) {
            done++;             /* a console driver that stops at a */
        } else if (done == 0) { /* ^Z: skip it, and write the rest */
            complain("write error", strerror(ENOSPC));
            exit(1);            /* DOS writes short on a full disk */
        }
        p += done;
        n -= done;
    }
}

/* Handle H's device information (INT 21h 4400h), or 0 if DOS has none:
   bit 7 is a character device, and for one, bit 1 the console output. */
static unsigned devinfo(int h)
{
    union REGS r;

    r.x.ax = 0x4400;
    r.x.bx = h;
    intdos(&r, &r);
    return r.x.cflag ? 0 : r.x.dx;
}

/* Rewrites the N bytes read into the top half of buf at its start, with
   each line ending (CR LF, LF or CR) as CR LF, and returns their new
   length.  A byte gives at most two, so the bytes written never pass
   the next byte to read.  pendcr carries a CR whose LF may come in the
   next read, or the next operand. */
static unsigned crlf(unsigned n)
{
    const unsigned char *s = buf + BUFSIZE / 2;
    unsigned char *d = buf;
    unsigned char c;

    while (n-- > 0) {
        c = *s++;
        if (c == LF && pendcr) {        /* CR LF went out at the CR */
            pendcr = 0;
            continue;
        }
        pendcr = c == CR;
        if (c == CR || c == LF) {
            *d++ = CR;
            c = LF;
        }
        *d++ = c;
    }
    return (unsigned)(d - buf);
}

/* Copies handle H, named NAME in messages, to standard output, until the
   end of the file, or for a device a ^Z.  To the console, half a buffer
   is read at a time, and its line endings made CR LF in place. */
static void copy(int h, const char *name)
{
    int dev = (devinfo(h) & 0x80) != 0;
    unsigned char *in = console ? buf + BUFSIZE / 2 : buf;
    unsigned room = console ? BUFSIZE / 2 : BUFSIZE;
    unsigned n;
    unsigned char *z;
    int end = 0;

    while (!end) {
        if (_dos_read(h, in, room, &n) != 0) {
            fail(name, strerror(errno));
            return;
        }
        if (n == 0)
            return;
        if (dev && (z = memchr(in, CTRL_Z, n)) != NULL) {
            n = (unsigned)(z - in);
            end = 1;
        }
        if (console)
            n = crlf(n);
        put(buf, n);
    }
}

/* Copies the file NAME (no wildcards) to standard output. */
static void cat_file(const char *name)
{
    int h;
    int e;
    unsigned attr;

    if (_dos_open(name, 0, &h) != 0) {      /* 0: read only */
        e = errno;
        if (_dos_getfileattr(name, &attr) == 0 && (attr & _A_SUBDIR))
            fail(name, "Is a directory");
        else
            fail(name, strerror(e));
        return;
    }
    copy(h, name);
    _dos_close(h);
}

/* Expands the wildcard PAT and copies each ordinary file it matches, in
   name order.  libc16_glob does the matching with DOS's own search
   (INT 21h 4Eh/4Fh), leaves out directories, the volume label and
   hidden and system files, and sorts the paths ignoring case.  A
   search that fails part way gives no paths at all, so a short list is
   never copied.  The paths are freed before the next operand. */
static void cat_wild(const char *pat)
{
    libc16_glob_t g;
    unsigned i;

    switch (libc16_glob(pat, 0, &g)) {
    case 0:
        break;
    case LIBC16_GLOB_NOMATCH:
        fail(pat, "no matching files");
        return;
    default:            /* no such path, a disk error, out of memory */
        fail(pat, strerror(errno));
        return;
    }
    for (i = 0; i < g.gl_pathc; i++)
        cat_file(g.gl_pathv[i]);
    libc16_globfree(&g);
}

/* Copies operand ARG: "-" for standard input, a wildcard, or a file. */
static void cat_operand(const char *arg)
{
    const char *p;
    int wild = 0;

    if (strcmp(arg, "-") == 0) {
        copy(0, "-");
        return;
    }
    for (p = arg; *p != '\0'; p++) {
        if (*p == '*' || *p == '?') {
            wild = 1;
        } else if (wild && (*p == '\\' || *p == '/' || *p == ':')) {
            fail(arg, "wildcards are allowed only in the file name");
            return;
        }
    }
    if (!wild)
        cat_file(arg);
    else if (p - arg >= PATHMAX)
        fail(arg, "path too long");
    else
        cat_wild(arg);
}

int main(int argc, char **argv)
{
    int i;
    int operands = 0;
    const char *p;

    /* Options come before the first operand (POSIX); "--" ends them. */
    for (i = 1; i < argc; i++) {
        const char *a = argv[i];

        if (a[0] != '-' || a[1] == '\0')
            break;                          /* an operand, or "-" */
        if (strcmp(a, "--") == 0) {
            i++;
            break;
        }
        if (strcmp(a, "--help") == 0) {
            usage(stdout);
            return 0;
        }
        if (strcmp(a, "--version") == 0) {
            fputs("cat (dos-cat16) " VERSION "\n", stdout);
            return 0;
        }
        if (a[1] == '-') {
            bad_arg("unrecognized option", a);
            return 1;
        }
        for (p = a + 1; *p != '\0'; p++) {
            if (*p == 'h' || *p == '?') {
                usage(stdout);
                return 0;
            }
            if (*p != 'u') {                /* -u: output is unbuffered */
                bad_arg("invalid option", a);
                return 1;
            }
        }
    }

    /* The console: a character device that is the console output, not
       NUL, PRN or AUX, nor a device that is only the console input. */
    console = (devinfo(1) & 0x82) == 0x82;

    for (; i < argc; i++) {
        cat_operand(argv[i]);
        operands++;
    }
    if (operands == 0)
        copy(0, "-");
    return status;
}
