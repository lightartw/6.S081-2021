// Buffer cache.
//
// The buffer cache is a linked list of buf structures holding
// cached copies of disk block contents.  Caching disk blocks
// in memory reduces the number of disk reads and also provides
// a synchronization point for disk blocks used by multiple processes.
//
// Interface:
// * To get a buffer for a particular disk block, call bread.
// * After changing buffer data, call bwrite to write it to disk.
// * When done with the buffer, call brelse.
// * Do not use the buffer after calling brelse.
// * Only one process at a time can use a buffer,
//     so do not keep them longer than necessary.


#include "types.h"
#include "param.h"
#include "spinlock.h"
#include "sleeplock.h"
#include "riscv.h"
#include "defs.h"
#include "fs.h"
#include "buf.h"

#define NBUCKET 13
#define BUFFERSIZE (NBUF / NBUCKET) * 3


struct {
  struct spinlock lock; // <prime number to reduce collisions>
  struct buf buf[BUFFERSIZE];
} bcachebucket[NBUCKET];

static inline int hash(uint dev, uint blockno) {
  return (dev + blockno) % NBUCKET;
}

void
binit(void)
{
  struct buf *b;

  for (int i = 0; i < NBUCKET; i++) {
    initlock(&bcachebucket[i].lock, "bcache_lock");
  }

  for (int i = 0; i < NBUCKET; i++) {
    for (int j = 0; j < BUFFERSIZE; j++) {
      b = &bcachebucket[i].buf[j];
      initsleeplock(&b->lock, "buffer");
      b->refcnt = 0;
      b->lastuse = 0;
    }
  }
}

// Look through buffer cache for block on device dev.
// If not found, allocate a buffer.
// In either case, return locked buffer.
static struct buf*
bget(uint dev, uint blockno)
{
  struct buf *b;
  int id = hash(dev, blockno);
  acquire(&bcachebucket[id].lock);

  // Is the block already cached?
  for(int i = 0; i < BUFFERSIZE; i++){
    b = &bcachebucket[id].buf[i];
    if(b->dev == dev && b->blockno == blockno){
      b->refcnt++;
      b->lastuse = ticks;
      release(&bcachebucket[id].lock);
      acquiresleep(&b->lock);
      return b;
    }
  }

  // Not cached.
  // find a LRU buffer base on ticks
  struct buf *victim = 0;
  // 1. find in this bucket
  for (int i = 0; i < BUFFERSIZE; i++) {
    b = &bcachebucket[id].buf[i];
    if (b->refcnt == 0) {
      if (victim == 0 || b->lastuse < victim->lastuse) {
        victim = b;
      }
    }
  }
  if (!victim) {
    panic("bget: no buffers");
  }

  victim->dev = dev;
  victim->blockno = blockno;
  victim->refcnt = 1;
  victim->valid = 0;
  victim->lastuse = ticks;

  // release lock
  release(&bcachebucket[id].lock);
  acquiresleep(&victim->lock);
  return victim;
}

// Return a locked buf with the contents of the indicated block.
struct buf*
bread(uint dev, uint blockno)
{
  struct buf *b;

  b = bget(dev, blockno);
  if(!b->valid) {
    virtio_disk_rw(b, 0);
    b->valid = 1;
  }
  return b;
}

// Write b's contents to disk.  Must be locked.
void
bwrite(struct buf *b)
{
  if(!holdingsleep(&b->lock))
    panic("bwrite");
  virtio_disk_rw(b, 1);
}

// Release a locked buffer.
// Move to the head of the most-recently-used list.
void
brelse(struct buf *b)
{
  if(!holdingsleep(&b->lock))
    panic("brelse");

  releasesleep(&b->lock);

  int id = hash(b->dev, b->blockno);
  acquire(&bcachebucket[id].lock);
  b->refcnt--;
  if (b->refcnt == 0) {
    // no one is waiting for it.
    b->lastuse = ticks;
  }
  release(&bcachebucket[id].lock);
}

void
bpin(struct buf *b) {
  int id = hash(b->dev, b->blockno);
  acquire(&bcachebucket[id].lock);
  b->refcnt++;
  release(&bcachebucket[id].lock);
}

void
bunpin(struct buf *b) {
  int id = hash(b->dev, b->blockno);
  acquire(&bcachebucket[id].lock);
  b->refcnt--;
  release(&bcachebucket[id].lock);
}


