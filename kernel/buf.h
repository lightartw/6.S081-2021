struct buf {
  int valid;   // has data been read from disk?
  int disk;    // does disk "own" buf?
  uint dev;
  uint blockno;
  struct sleeplock lock;
  uint refcnt;
  struct buf *next;  // <For hash table chaining>
  uchar data[BSIZE];
  uint lastuse; // <For LRU caching>
};

