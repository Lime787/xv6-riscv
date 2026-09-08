# xv6-riscv: lazy file-backed `mmap` (CS3500 Lab 7)

This repository is an xv6-riscv lab implementation that adds a small,
file-backed version of `mmap` and `munmap`. It is based on the
[MIT PDOS xv6-riscv](https://github.com/mit-pdos/xv6-riscv) teaching kernel;
the mmap work is kept on the `mmap` branch on top of the lab base commit.

The goal is educational rather than POSIX completeness: mappings are created
lazily, private mappings use copy-on-write on the first write, and shared
mappings use the same physical page across processes.

## What was added

| Area | Implementation |
| --- | --- |
| System-call interface | `mmap` and `munmap` syscall numbers, user stubs, prototypes, and `PROT_*` / `MAP_*` constants. |
| VMA bookkeeping | A fixed array of 16 virtual-memory areas in every `struct proc`. Each VMA retains its range, protection, mapping kind, file, and original offset. |
| Lazy faults | `mmap` reserves virtual addresses but does not allocate a page or read the file. The first access traps into `usertrap`, which loads and maps one page. |
| Private mappings | Pages begin backed by the file-page registry. A write fault on a writable `MAP_PRIVATE` page allocates and copies a private page, so the file and other mappings are unaffected. |
| Shared mappings | A locked registry (`MAX_SHARED = 64`) keys pages by inode and file-page offset. Faulting processes reuse a registered page and the registry reference count controls its lifetime. |
| Unmapping and exit | `munmap` supports removing the beginning, end, or all of a VMA. Dirty shared pages are written back before removal; `exit` unmaps all remaining VMAs. |
| Fork | The child inherits VMA metadata and file references. Existing shared pages are retained in the registry; private pages are copied by the normal page-table-copy path. |

## Supported interface

```c
void *mmap(void *addr, size_t len, int prot, int flags, int fd, off_t offset);
int munmap(void *addr, size_t len);
```

The implementation deliberately follows the lab contract:

- `addr` must be `0`; xv6 chooses the address.
- `offset` must be `0`.
- `len` must be positive.
- `prot` supports `PROT_READ`, `PROT_WRITE`, and `PROT_EXEC`.
- `flags` supports `MAP_PRIVATE` and `MAP_SHARED`.
- A mapping is limited to the per-process VMA table and the shared-page
  registry (16 VMAs and 64 registered shared file pages, respectively).
- Partial `munmap` is supported at either edge of a VMA, not in its middle.

On failure, `mmap` returns `(void *)-1`; `munmap` returns `-1`.

## How it works

```text
user mmap(fd, len, prot, flags)
        |
        v
sys_mmap: allocate VMA + install an "unmapped" PTE marker
        |
        | first read/write/execute access
        v
usertrap page fault -> locate VMA -> fetch/create file-page registry entry
        |                                   |
        |                                   +-- first mapper reads file page
        v
map page with VMA permissions
        |
        +-- private write fault: copy page and grant PTE_W

munmap / exit -> write dirty shared page -> release registry page -> close VMA file ref
```

The implementation is concentrated in these files:

- `kernel/sysfile.c` — validates arguments, creates/removes VMAs, and handles
  dirty-page write-back.
- `kernel/trap.c` — resolves mmap-related page faults and private write faults.
- `kernel/file.c` — owns the locked shared file-page registry.
- `kernel/proc.[ch]` — defines VMAs and preserves/cleans them across `fork` and
  `exit`.
- `kernel/vm.c` — teaches page-table copying and unmapping about lazy/dead mmap
  PTE markers.
- `user/mmaptest.c`, `user/mmapsharedtest.c` — exercise private, shared, lazy,
  unmap, and fork behavior.

## Build and run

Install a RISC-V cross compiler and QEMU with RISC-V system emulation, then:

```sh
make clean
make qemu
```

At the xv6 shell, run:

```sh
mmaptest
mmapsharedtest
usertests -q
```

`conf/lab.mk` sets `LAB=mmap`, which enables the mmap code and includes the two
test programs in the file-system image.

## Repository history and upstream

The `mmap` branch is rooted at the xv6/lab baseline and then contains the mmap
lab setup and implementation commits. To keep an existing clone connected to
the original project, configure it once with:

```sh
git remote add upstream https://github.com/mit-pdos/xv6-riscv.git
git fetch upstream
```

GitHub only displays the **forked from** relationship when the repository is
created as a fork in GitHub's UI. If this repository was originally created as
a standalone repository, create a fork of `mit-pdos/xv6-riscv` on GitHub and
push this branch to that fork (or ask GitHub Support to detach/reattach the
existing repository). A Git remote alone cannot change that GitHub metadata.

## Attribution

xv6 is a re-implementation of Unix Version 6 for RISC-V, maintained for
teaching by MIT PDOS. See the upstream [LICENSE](LICENSE) and the
[xv6 book](https://pdos.csail.mit.edu/6.1810/).
