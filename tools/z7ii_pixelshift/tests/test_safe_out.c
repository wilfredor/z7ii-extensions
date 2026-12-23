/* SPDX-License-Identifier: MIT */
/* safe_out: an error of an earlier write is reported at the close, although later writes and
 * the close itself succeed, and the earlier file survives. The rest: tests/cli_outputs.sh. */
#if defined(__APPLE__)
#define _DARWIN_C_SOURCE 1
#else
#define _GNU_SOURCE 1
#endif
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/resource.h>
#include <unistd.h>

#include "safe_out.h"

static int bad;
#define CHECK(c) do { if (!(c)) { fprintf(stderr, "FAIL line %d: %s\n", __LINE__, #c); bad = 1; } } while (0)

static void content(const char *path, char *buf, size_t size)
{
    FILE *f = fopen(path, "r");
    size_t n = f ? fread(buf, 1, size - 1, f) : 0;
    buf[n] = 0;
    if (f) fclose(f);
}

int main(void)
{
    char dir[] = "/tmp/z7ps_safe_out.XXXXXX", path[64], buf[64];
    if (!mkdtemp(dir)) return 1;
    snprintf(path, sizeof path, "%s/report", dir);
    safe_out o;
    CHECK(!safe_out_open(&o, path, "w"));
    if (o.f) fputs("one", o.f);
    CHECK(!safe_out_close(&o, 1));
    content(path, buf, sizeof buf);
    CHECK(!strcmp(buf, "one"));
    CHECK(safe_out_close(&o, 1) == -1);   /* closed already */

    CHECK(!safe_out_open(&o, path, "w"));
    if (o.f) {
        struct rlimit old, none;
        setvbuf(o.f, 0, _IONBF, 0);
        signal(SIGXFSZ, SIG_IGN);
        getrlimit(RLIMIT_FSIZE, &old);
        none = old;
        none.rlim_cur = 0;
        setrlimit(RLIMIT_FSIZE, &none);
        CHECK(fputs("lost", o.f) == EOF);
        setrlimit(RLIMIT_FSIZE, &old);
        fputs("two", o.f);
    }
    CHECK(safe_out_close(&o, 1) == -1);
    content(path, buf, sizeof buf);
    CHECK(!strcmp(buf, "one"));
    CHECK(!unlink(path));
    CHECK(!rmdir(dir));                   /* no temporary file left */
    if (!bad) printf("safe_out: OK\n");
    return bad;
}
