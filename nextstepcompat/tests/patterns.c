/* Run with a fresh writable UFS directory as the only argument.
   SPDX-License-Identifier: 0BSD */
#include <unistd.h>
#include <sys/stat.h>
#include <sys/mman.h>
#include <fcntl.h>
#include <errno.h>
#include <glob.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>

static int checks;
#define CHECK(e) do { ++checks; if (!(e)) { \
  printf("FAIL %d %s errno=%d\n", __LINE__, #e, errno); return 1; } } while (0)

static int advice(void)
{
  const int modes[] = { POSIX_MADV_NORMAL, POSIX_MADV_RANDOM,
    POSIX_MADV_SEQUENTIAL, POSIX_MADV_WILLNEED, POSIX_MADV_DONTNEED };
  size_t n = getpagesize();
  unsigned char *p = mmap(0, n*3, PROT_READ | PROT_WRITE,
                          MAP_PRIVATE | MAP_ANON, -1, 0);
  CHECK(p != MAP_FAILED);
  p[0] = 51;
  p[n*2-1] = 79;
  for (int i = 0; i < 5; i++) {
    errno = EDOM;
    CHECK(posix_madvise(p, n+1, modes[i]) == 0 && errno == EDOM);
    CHECK(p[0] == 51 && p[n*2-1] == 79);
  }
  errno = EDOM;
  CHECK(posix_madvise(p, 1, -1) == EINVAL && errno == EDOM);
  CHECK(posix_madvise(p+1, n, modes[0]) == EINVAL && errno == EDOM);
  CHECK(posix_madvise(p, 0, modes[0]) == EINVAL && errno == EDOM);
  CHECK(posix_madvise(p, (size_t)-1, modes[0]) == ENOMEM && errno == EDOM);
  CHECK(!munmap(p+n, n));
  errno = EDOM;
  CHECK(posix_madvise(p, 3*n, modes[4]) == ENOMEM && errno == EDOM);
  CHECK(!munmap(p, n));
  CHECK(!munmap(p+2*n, n));
  return 0;
}

static int errors, stop;
static int on_error(const char *path, int err)
{
  if (err == ENOENT && !strcmp(path, "missing/")) errors++;
  else errors = -100;
  return stop;
}

static int touch(const char *name)
{
  int fd = open(name, O_CREAT | O_EXCL | O_WRONLY, 0600);
  return fd < 0 ? -1 : close(fd);
}

static int paths(void)
{
  glob_t g;
  CHECK(!mkdir("dir", 0700));
  CHECK(!touch("dir/z.c") && !touch("dir/a.c") && !touch("dir/.h.c"));
  CHECK(!touch("literal*") && !touch("literal\\x"));
  CHECK(!symlink("dir", "link") && !symlink("absent", "lost"));
  CHECK(glob("*/[az].?", GLOB_ERR, 0, &g) == 0);
  CHECK(g.gl_pathc == 4 && g.gl_offs == 0 && !g.gl_pathv[4]);
  CHECK(!strcmp(g.gl_pathv[0], "dir/a.c") && !strcmp(g.gl_pathv[1], "dir/z.c"));
  CHECK(!strcmp(g.gl_pathv[2], "link/a.c") && !strcmp(g.gl_pathv[3], "link/z.c"));
  globfree(&g);
  CHECK(glob("dir/*.c", GLOB_PERIOD, 0, &g) == 0 && g.gl_pathc == 3);
  CHECK(!strcmp(g.gl_pathv[0], "dir/.h.c"));
  globfree(&g);
  CHECK(glob("dir/*.c", GLOB_NOSORT, 0, &g) == 0 && g.gl_pathc == 2);
  CHECK(strcmp(g.gl_pathv[0], g.gl_pathv[1]) && !g.gl_pathv[2]);
  globfree(&g);
  CHECK(glob("literal\\*", 0, 0, &g) == 0 && g.gl_pathc == 1);
  CHECK(!strcmp(g.gl_pathv[0], "literal*"));
  globfree(&g);
  CHECK(glob("literal\\*", GLOB_NOESCAPE, 0, &g) == 0 && g.gl_pathc == 1);
  CHECK(!strcmp(g.gl_pathv[0], "literal\\x"));
  globfree(&g);
  CHECK(glob("*/", GLOB_ERR, 0, &g) == 0 && g.gl_pathc == 2);
  CHECK(!strcmp(g.gl_pathv[0], "dir/") && !strcmp(g.gl_pathv[1], "link/"));
  globfree(&g);
  g.gl_offs = 2;
  CHECK(glob("l???", GLOB_MARK | GLOB_DOOFFS, 0, &g) == 0 && g.gl_pathc == 2);
  CHECK(!g.gl_pathv[0] && !g.gl_pathv[1] && !g.gl_pathv[4]);
  CHECK(!strcmp(g.gl_pathv[2], "link/") && !strcmp(g.gl_pathv[3], "lost"));
  char *first = g.gl_pathv[2];
  CHECK(!glob("dir/*.c", GLOB_DOOFFS | GLOB_APPEND, 0, &g));
  CHECK(g.gl_offs == 2 && g.gl_pathc == 4 && !g.gl_pathv[6]);
  CHECK(g.gl_pathv[2] == first && !strcmp(g.gl_pathv[4], "dir/a.c"));
  CHECK(glob("no?", GLOB_DOOFFS | GLOB_APPEND, 0, &g) == GLOB_NOMATCH);
  CHECK(g.gl_pathc == 4 && !strcmp(g.gl_pathv[5], "dir/z.c"));
  globfree(&g);
  CHECK(!g.gl_pathv && !g.gl_pathc);
  CHECK(glob("lost", 0, 0, &g) == 0 && g.gl_pathc == 1);
  globfree(&g);
  CHECK(glob("nomatch*", GLOB_NOCHECK, 0, &g) == 0 && g.gl_pathc == 1);
  CHECK(!strcmp(g.gl_pathv[0], "nomatch*"));
  globfree(&g);
  CHECK(glob("missing/*", 0, on_error, &g) == GLOB_NOMATCH && errors == 1);
  globfree(&g);
  CHECK(glob("missing/*", GLOB_ERR, on_error, &g) == GLOB_ABORTED && errors == 2);
  globfree(&g);
  stop = 1;
  CHECK(glob("missing/*", GLOB_NOCHECK, on_error, &g) == GLOB_ABORTED && errors == 3);
  CHECK(!g.gl_pathc);
  globfree(&g);
  g.gl_offs = (size_t)-1;
  CHECK(glob("dir", GLOB_DOOFFS, 0, &g) == GLOB_NOSPACE);
  globfree(&g);
  CHECK(!unlink("link") && !unlink("lost"));
  CHECK(!unlink("literal*") && !unlink("literal\\x"));
  CHECK(!unlink("dir/a.c") && !unlink("dir/z.c") && !unlink("dir/.h.c"));
  CHECK(!rmdir("dir"));
  return 0;
}

int main(int argc, char **argv)
{
  if (argc != 2 || chdir(argv[1])) return 2;
  const char *dir = strrchr(argv[0], '/');
  dir = dir ? dir+1 : argv[0];
  CHECK(!mkdir(dir, 0700) && !chdir(dir));
  int status = advice();
  status |= paths();
  CHECK(!chdir(".."));
  if (status) return 1;
  CHECK(!rmdir(dir));
  printf("advice and glob checks=%d failures=0\n", checks);
  return 0;
}
