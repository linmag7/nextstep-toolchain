/* Anonymous memory and regular file mappings on NeXT Mach.
   SPDX-License-Identifier: 0BSD */
#include <unistd.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <mach/mach.h>
#include <fcntl.h>
#include <errno.h>
#include <limits.h>

extern kern_return_t map_fd(int, vm_offset_t, vm_offset_t *, boolean_t, vm_size_t);
extern int native_mmap(void *, int, int, int, int, off_t) __asm__("_mmap");

static int mach_error(kern_return_t kr)
{
  if (kr == KERN_SUCCESS) return 0;
  if (kr == KERN_PROTECTION_FAILURE) errno = EACCES;
  else if (kr == KERN_INVALID_ARGUMENT) errno = EINVAL;
  else errno = ENOMEM;
  return -1;
}

static int range(vm_address_t addr, size_t len, int prot, vm_size_t *size)
{
  vm_size_t mask = vm_page_size - 1;
  if (!len || (addr & mask) || (prot & ~(PROT_READ | PROT_WRITE | PROT_EXEC))) {
    errno = EINVAL;
    return -1;
  }
  if (len > UINT_MAX - mask || ((*size = (len + mask) & ~mask) > UINT_MAX - addr)) {
    errno = ENOMEM;
    return -1;
  }
  return 0;
}

int ns33_mprotect(void *base, size_t len, int prot)
{
  vm_address_t addr = (vm_address_t)base;
  vm_size_t size;
  if (range(addr, len, prot, &size)) return -1;
  /* NeXT vm_protect silently skips holes. Check every region first,
     including when the start is in a gap before the next region. */
  vm_address_t cursor = addr, end = addr + size;
  while (cursor < end) {
    vm_address_t start = cursor;
    vm_size_t length;
    vm_prot_t current, maximum;
    vm_inherit_t inherit;
    boolean_t shared;
    memory_object_name_t object = 0;
    vm_offset_t offset;
    kern_return_t kr = vm_region(task_self(), &start, &length, &current,
                                 &maximum, &inherit, &shared, &object, &offset);
    if (mach_error(kr)) return -1;
    if (object) port_deallocate(task_self(), object);
    if (start > cursor || cursor - start >= length) { errno = ENOMEM; return -1; }
    if (prot & ~maximum) { errno = EACCES; return -1; }
    if (length >= end - start) break;
    cursor = start + length;
  }
  /* The BSD entry point can succeed without changing the map. */
  return mach_error(vm_protect(task_self(), addr, size, FALSE, prot));
}

int ns33_munmap(void *base, size_t len)
{
  vm_address_t addr = (vm_address_t)base;
  vm_size_t size;
  if (range(addr, len, 0, &size)) return -1;
  return mach_error(vm_deallocate(task_self(), addr, size));
}

void *ns33_mmap(void *hint, size_t len, int prot, int flags, int fd, off_t off)
{
  int shared = flags & MAP_SHARED, anon = flags & MAP_ANON;
  int readonly = 0;
  vm_address_t addr = 0;
  vm_size_t size;
  kern_return_t kr;
  if (range(0, len, prot, &size)) return MAP_FAILED;
  if (!!shared == !!(flags & MAP_PRIVATE)
      || (flags & ~(MAP_SHARED | MAP_PRIVATE | MAP_ANON | MAP_FIXED))
      || off < 0 || (off & (vm_page_size - 1)) || (anon && off)) {
    errno = EINVAL;
    return MAP_FAILED;
  }
  /* Mach has no atomic replace-at-address primitive on these releases. */
  if (flags & MAP_FIXED) {
    errno = ((vm_address_t)hint & (vm_page_size - 1)) ? EINVAL : ENOTSUP;
    return MAP_FAILED;
  }
  if (!anon) {
    struct stat st;
    int mode = fcntl(fd, F_GETFL, 0);
    if (mode == -1 || fstat(fd, &st) < 0) return MAP_FAILED;
    readonly = (mode & O_ACCMODE) == O_RDONLY;
    if ((mode & O_ACCMODE) == O_WRONLY || (shared && readonly && (prot & PROT_WRITE))) {
      errno = EACCES;
      return MAP_FAILED;
    }
    if (!S_ISREG(st.st_mode)) { errno = ENODEV; return MAP_FAILED; }
    if (size - 1 > (unsigned)(INT_MAX - off)) { errno = EOVERFLOW; return MAP_FAILED; }
  }
  if (!anon && !shared) {
    kr = map_fd(fd, off, &addr, TRUE, size);
  } else {
    addr = (vm_address_t)hint & ~(vm_page_size - 1);
    if (!addr || addr > UINT_MAX - size || vm_allocate(task_self(), &addr, size, FALSE))
      kr = vm_allocate(task_self(), &addr, size, TRUE);
    else kr = KERN_SUCCESS;
  }
  if (mach_error(kr)) return MAP_FAILED;
  if (!anon && shared) {
    /* The old BSD pager interface replaces a writable reservation. */
    if (native_mmap((void *)addr, size, prot, MAP_SHARED, fd, off) < 0)
      goto fail;
    if (readonly && mach_error(vm_protect(task_self(), addr, size, TRUE,
                                         VM_PROT_READ | VM_PROT_EXECUTE))) goto fail;
  }
  if (shared && mach_error(vm_inherit(task_self(), addr, size, VM_INHERIT_SHARE)))
    goto fail;
  if (mach_error(vm_protect(task_self(), addr, size, FALSE, prot))) goto fail;
  return (void *)addr;

fail:
  {
    int saved = errno;
    vm_deallocate(task_self(), addr, size);
    errno = saved;
    return MAP_FAILED;
  }
}
