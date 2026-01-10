//
// Support functions for system calls that involve file descriptors.
//

#include "types.h"
#include "riscv.h"
#include "defs.h"
#include "param.h"
#include "fs.h"
#include "spinlock.h"
#include "sleeplock.h"
#include "file.h"
#include "stat.h"
#include "proc.h"

struct devsw devsw[NDEV];
struct {
  struct spinlock lock;
  struct file file[NFILE];
} ftable;

#ifdef LAB_MMAP
#define MAX_SHARED 64
#define min(a, b) ((a) < (b) ? (a) : (b))

struct file_data {
  struct inode* ip;
  uint64 offset;
  int ref_count;
  void* pa;
};

struct file_data file_registry[MAX_SHARED];
struct spinlock file_registry_spinlock;

void* get_or_create_registry(struct VMA *vma, uint64 offset) {
  struct inode* ip = vma->fp->ip;
  void* pa = 0;
  acquire(&file_registry_spinlock);
  for (int i = 0; i < MAX_SHARED; i++) {
    if (file_registry[i].ref_count > 0 && file_registry[i].ip == ip && file_registry[i].offset == offset) {
      file_registry[i].ref_count++;
      pa = file_registry[i].pa;
      release(&file_registry_spinlock);
      return pa;
    }
  }

  if ((pa = kalloc()) == 0) {
    release(&file_registry_spinlock);
    return 0;
  }
  memset(pa, 0, PGSIZE);

  release(&file_registry_spinlock);
  begin_op();
  ilock(ip);
  if (readi(ip, 0, (uint64)pa, offset, PGSIZE) == -1) {
    kfree(pa);
    iunlock(ip);
    end_op();
    return 0;
  }
  iunlock(ip);
  end_op();
  acquire(&file_registry_spinlock);

  for (int i = 0; i < MAX_SHARED; i++) {
    if (file_registry[i].ref_count == 0) {
      file_registry[i].ref_count = 1;
      file_registry[i].ip = ip;
      file_registry[i].offset = offset;
      file_registry[i].pa = pa;
      release(&file_registry_spinlock);
      return pa;
    }
  }
  panic("file registry filled");
}

void* get_helper(struct VMA* vma, uint64 addr) {
  return get_or_create_registry(vma, addr - vma->initial_start_addr);
}

void free_registry(struct VMA *vma, uint64 offset) {
  struct inode* ip = vma->fp->ip;
  acquire(&file_registry_spinlock);
  int i;
  for (i = 0; i < MAX_SHARED; i++) {
    if (file_registry[i].ref_count > 0 && file_registry[i].ip == ip && file_registry[i].offset == offset) {
      file_registry[i].ref_count--;
      break;
    }
  }
  if (i == MAX_SHARED) {
    release(&file_registry_spinlock);
    return;
  }
  if (file_registry[i].ref_count == 0) {
    file_registry[i].ip = 0;
    file_registry[i].offset = 0;
    kfree(file_registry[i].pa);
    file_registry[i].pa = 0;
  }
  release(&file_registry_spinlock);
}

void write_back_dirty_pages(struct VMA *vma, uint64 offset, void* pa) {
  struct inode *ip = vma->fp->ip;
  acquire(&file_registry_spinlock);
  for (int i = 0; i < MAX_SHARED; i++) {
    if (file_registry[i].ref_count > 0 && file_registry[i].ip == ip && file_registry[i].offset == offset) {
      if (pa != file_registry[i].pa) {
        // freeing the cow page allocated in MAP_PRIVATE
        kfree(pa);
      } else {
        release(&file_registry_spinlock);
        begin_op();
        ilock(ip);
        writei(ip, 0, (uint64)file_registry[i].pa, offset, min(PGSIZE, ip->size - offset));
        iunlock(ip);
        end_op();
        acquire(&file_registry_spinlock);
      }
      break;
    }
  }
  release(&file_registry_spinlock);
}
#endif

void
fileinit(void)
{
  initlock(&ftable.lock, "ftable");
#ifdef LAB_MMAP
  initlock(&file_registry_spinlock, "file registry");
  for (int i = 0; i < MAX_SHARED; i++) {
    file_registry[i].ip = 0;
    file_registry[i].offset = 0;
    file_registry[i].pa = 0;
    file_registry[i].ref_count = 0;
  }
#endif
}

// Allocate a file structure.
struct file*
filealloc(void)
{
  struct file *f;

  acquire(&ftable.lock);
  for(f = ftable.file; f < ftable.file + NFILE; f++){
    if(f->ref == 0){
      f->ref = 1;
      release(&ftable.lock);
      return f;
    }
  }
  release(&ftable.lock);
  return 0;
}

// Increment ref count for file f.
struct file*
filedup(struct file *f)
{
  acquire(&ftable.lock);
  if(f->ref < 1)
    panic("filedup");
  f->ref++;
  release(&ftable.lock);
  return f;
}

// Close file f.  (Decrement ref count, close when reaches 0.)
void
fileclose(struct file *f)
{
  struct file ff;

  acquire(&ftable.lock);
  if(f->ref < 1)
    panic("fileclose");
  if(--f->ref > 0){
    release(&ftable.lock);
    return;
  }
  ff = *f;
  f->ref = 0;
  f->type = FD_NONE;
  release(&ftable.lock);

  if(ff.type == FD_PIPE){
    pipeclose(ff.pipe, ff.writable);
  } else if(ff.type == FD_INODE || ff.type == FD_DEVICE){
    begin_op();
    iput(ff.ip);
    end_op();
  }
}

// Get metadata about file f.
// addr is a user virtual address, pointing to a struct stat.
int
filestat(struct file *f, uint64 addr)
{
  struct proc *p = myproc();
  struct stat st;
  
  if(f->type == FD_INODE || f->type == FD_DEVICE){
    ilock(f->ip);
    stati(f->ip, &st);
    iunlock(f->ip);
    if(copyout(p->pagetable, addr, (char *)&st, sizeof(st)) < 0)
      return -1;
    return 0;
  }
  return -1;
}

// Read from file f.
// addr is a user virtual address.
int
fileread(struct file *f, uint64 addr, int n)
{
  int r = 0;

  if(f->readable == 0)
    return -1;

  if(f->type == FD_PIPE){
    r = piperead(f->pipe, addr, n);
  } else if(f->type == FD_DEVICE){
    if(f->major < 0 || f->major >= NDEV || !devsw[f->major].read)
      return -1;
    r = devsw[f->major].read(1, addr, n);
  } else if(f->type == FD_INODE){
    ilock(f->ip);
    if((r = readi(f->ip, 1, addr, f->off, n)) > 0)
      f->off += r;
    iunlock(f->ip);
  } else {
    panic("fileread");
  }

  return r;
}

// Write to file f.
// addr is a user virtual address.
int
filewrite(struct file *f, uint64 addr, int n)
{
  int r, ret = 0;

  if(f->writable == 0)
    return -1;

  if(f->type == FD_PIPE){
    ret = pipewrite(f->pipe, addr, n);
  } else if(f->type == FD_DEVICE){
    if(f->major < 0 || f->major >= NDEV || !devsw[f->major].write)
      return -1;
    ret = devsw[f->major].write(1, addr, n);
  } else if(f->type == FD_INODE){
    // write a few blocks at a time to avoid exceeding
    // the maximum log transaction size, including
    // i-node, indirect block, allocation blocks,
    // and 2 blocks of slop for non-aligned writes.
    // this really belongs lower down, since writei()
    // might be writing a device like the console.
    int max = ((MAXOPBLOCKS-1-1-2) / 2) * BSIZE;
    int i = 0;
    while(i < n){
      int n1 = n - i;
      if(n1 > max)
        n1 = max;

      begin_op();
      ilock(f->ip);
      if ((r = writei(f->ip, 1, addr + i, f->off, n1)) > 0)
        f->off += r;
      iunlock(f->ip);
      end_op();

      if(r != n1){
        // error from writei
        break;
      }
      i += r;
    }
    ret = (i == n ? n : -1);
  } else {
    panic("filewrite");
  }

  return ret;
}

