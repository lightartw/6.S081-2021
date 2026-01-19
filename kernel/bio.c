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

struct {
  struct spinlock bucket_lock[NBUCKET]; // <prime number to reduce collisions>
  struct buf *bucket[NBUCKET];

  struct spinlock lock;
  struct buf buf[NBUF];
} bcache;

static inline int hash(uint dev, uint blockno) {
  return (dev + blockno) % NBUCKET;
}

void
binit(void)
{
  struct buf *b;

  initlock(&bcache.lock, "bcache");
  for (int i = 0; i < NBUCKET; i++) {
    initlock(&bcache.bucket_lock[i], "bcache_lock");
    bcache.bucket[i] = 0;
  }

  for (b = bcache.buf; b < bcache.buf+NBUF; b++) {
    initsleeplock(&b->lock, "buffer");
    b->refcnt = 0;
    b->lastuse = 0;
    // put into bucket 0
    b->next = bcache.bucket[0];
    bcache.bucket[0] = b;
  }
}

// Look through buffer cache for block on device dev.
// If not found, allocate a buffer.
// In either case, return locked buffer.
static struct buf*
bget(uint dev, uint blockno)
{
  int id = hash(dev, blockno);
  struct buf *b;

  acquire(&bcache.bucket_lock[id]);
  // Is the block already cached?
  for(b = bcache.bucket[id]; b != 0; b = b->next){
    if(b->dev == dev && b->blockno == blockno){
      b->refcnt++;
      release(&bcache.bucket_lock[id]);
      acquiresleep(&b->lock);
      return b;
    }
  }
  release(&bcache.bucket_lock[id]);

  // Not cached.
  // find a LRU buffer base on ticks
  acquire(&bcache.lock); // must hold global lock to keep consistency

  // 1. second check
  // when two threads both cache miss for the same block, one will wait for the global lock; 
  // when the other one finished, this thread when will check again if the block still cache miss
  // if we don't check, there will be two cache blocks hold same content
  for (b = bcache.bucket[id]; b != 0; b = b->next) {
    if (b->dev == dev && b->blockno == blockno) {
      acquire(&bcache.bucket_lock[id]);
      b->refcnt++;
      release(&bcache.bucket_lock[id]);
      release(&bcache.lock);
      acquiresleep(&b->lock);
      return b;
    }
  }

  // 2. still not cached, then we will find a new buf
  struct buf *victim = 0;
  int holding_id = -1;
  for (int i = 0; i < NBUCKET; i++) {
    acquire(&bcache.bucket_lock[i]);
    int found = 0;
    for (b = bcache.bucket[i]; b != 0; b = b->next) {
      if (b->refcnt == 0) {
        if (!victim || b->lastuse < victim->lastuse) {
          victim = b;
          found = 1;
        }
      }
    }
    if (!found) {
      release(&bcache.bucket_lock[i]);
    }
    else {
      if (holding_id != -1)
        release(&bcache.bucket_lock[holding_id]);
      holding_id = i;
    }
  }
  if (!victim) {
    panic("bget: no buffers");
  }
  
  // Remove from old hash bucket
  if (holding_id != id) {
    // remove
    if (bcache.bucket[holding_id] == victim) {
      bcache.bucket[holding_id] = victim->next;
    } 
    else {
      struct buf *prev = bcache.bucket[holding_id];
      while (prev && prev->next != victim)
        prev = prev->next;
      if (prev) {
        prev->next = victim->next;  
      }
    }
    release(&bcache.bucket_lock[holding_id]);
    // add to id bucket
    acquire(&bcache.bucket_lock[id]);
    victim->next = bcache.bucket[id];
    bcache.bucket[id] = victim;
  }
  

  // init new bucket
  victim->dev = dev;
  victim->blockno = blockno;
  victim->refcnt = 1;
  victim->valid = 0;
  victim->lastuse = ticks;
  release(&bcache.bucket_lock[id]);
  release(&bcache.lock);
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
  acquire(&bcache.bucket_lock[id]);
  b->refcnt--;
  if (b->refcnt == 0) {
    // no one is waiting for it.
    b->lastuse = ticks;
  }
  release(&bcache.bucket_lock[id]);
}

void
bpin(struct buf *b) {
  int id = hash(b->dev, b->blockno);
  acquire(&bcache.bucket_lock[id]);
  b->refcnt++;
  release(&bcache.bucket_lock[id]);
}

void
bunpin(struct buf *b) { 
  int id = hash(b->dev, b->blockno);
  acquire(&bcache.bucket_lock[id]);
  b->refcnt--;
  release(&bcache.bucket_lock[id]);
}


