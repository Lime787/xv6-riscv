# File-backed `mmap` in xv6-riscv

This is my CS3500 Operating Systems Lab 7 work. I added basic support for
memory-mapped files to the xv6-riscv teaching operating system.

In simple terms, `mmap` lets a program use a file as if the file were part of
its memory. Instead of calling `read()` to copy file contents into a buffer,
the program can access the mapped memory directly.

## What I added

- Two new system calls: `mmap()` and `munmap()`.
- Lazy loading: `mmap()` only records the mapping. A page is read from the
  file only when the program first accesses that page.
- `MAP_PRIVATE`: writing to the mapping creates a private copy of that page.
  The original file is not changed.
- `MAP_SHARED`: processes mapping the same file page use the same physical
  page. Changes are written back to the file when the page is unmapped.
- Support for `fork()`: the child receives the parent’s mappings.
- Cleanup on `munmap()` and `exit()`.

## System-call interface

```c
void *mmap(void *addr, size_t len, int prot, int flags, int fd, off_t offset);
int munmap(void *addr, size_t len);
```

The lab supports this smaller subset of normal Unix `mmap`:

- `addr` and `offset` must both be `0`.
- `len` must be greater than zero.
- Permissions can use `PROT_READ`, `PROT_WRITE`, and `PROT_EXEC`.
- Mapping types are `MAP_PRIVATE` and `MAP_SHARED`.
- `munmap()` can remove the start, end, or all of a mapping.

`mmap()` returns `(void *)-1` on failure. `munmap()` returns `-1` on failure.

## How a mapped page is loaded

```text
Program calls mmap()
        |
        v
xv6 saves the mapping details (file, size, permissions, and type)
        |
        v
Program accesses the mapped address for the first time
        |
        v
A page fault occurs
        |
        v
xv6 reads that page from the file and maps it into the program's memory
```

For shared mappings, xv6 keeps a small locked table of file pages. This lets
different processes reuse the same physical page. For private mappings, the
first write makes a new copy of the page for that process.

## Important files

- `kernel/sysfile.c` — implements `mmap()` and `munmap()`.
- `kernel/trap.c` — handles page faults for mapped memory.
- `kernel/file.c` — tracks physical pages used by shared mappings.
- `kernel/proc.c` and `kernel/proc.h` — store mappings for each process and
  handle `fork()` and `exit()`.
- `kernel/vm.c` — handles mapped pages during page-table copying and cleanup.
- `user/mmaptest.c` and `user/mmapsharedtest.c` — test the implementation.

## Build and test

Install a RISC-V cross compiler and QEMU, then run:

```sh
make clean
make qemu
```

At the xv6 shell:

```sh
mmaptest
mmapsharedtest
usertests -q
```

`conf/lab.mk` enables the mmap lab and puts the mmap test programs in the xv6
file-system image.

## Based on xv6

This project is based on the [MIT PDOS xv6-riscv](https://github.com/mit-pdos/xv6-riscv)
teaching operating system. See the [LICENSE](LICENSE) for xv6 licensing details.
