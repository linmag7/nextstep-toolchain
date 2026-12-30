/* Run with a fresh writable UFS directory as the only argument.
   SPDX-License-Identifier: 0BSD */
#include <unistd.h>
#include <sys/stat.h>
#include <sys/mman.h>
#include <fcntl.h>
#include <errno.h>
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

int main(int argc, char **argv)
{
  if (argc != 2 || chdir(argv[1])) return 2;
  const char *dir = strrchr(argv[0], '/');
  dir = dir ? dir+1 : argv[0];
  CHECK(!mkdir(dir, 0700) && !chdir(dir));
  int status = advice();
  CHECK(!chdir(".."));
  if (status) return 1;
  CHECK(!rmdir(dir));
  printf("advice checks=%d failures=0\n", checks);
  return 0;
}
