// Melee Lab edition, the practice loop: the run ring (version 3). Pure
// functions over the ring's header and two RAM block buffers, included by
// practice.c and by tests/practice_menu_test.c, which runs them on the host.
//
// The ring is the file's blocks 1..n-1, 256 records each. RAM holds the block
// the next record goes in (the head block); a block that fills is kept in the
// other buffer until a write has put it on the card, then that buffer takes
// the next block. Starting a block clears it: the oldest records in it (a
// lap ago) go early, so the ring holds capacity - 255 records for certain,
// capacity at best. A reader keeps every record whose seq is new to it.

typedef struct PracticeRingState
{
    PracticeRing *hdr;  // the file's ring header (block 0)
    u8 *buf[2];         // two 8 KB block buffers
    int cur;            // which of them holds the head block
    int cur_block;      // the head block's index in the file (1..)
    int full_block;     // a filled block not on the card yet: its index; -1 none
    int full_buf;       // ...and the buffer it is in
} PracticeRingState;

// the block a slot is in
static int PracticeRing_Block(u32 slot)
{
    return 1 + (int)(slot / PRACTICE_REC_PER_BLOCK);
}

// Set up for a header just read; the head block's records are loaded into
// buf[0] by the caller (they're on the card already).
static void PracticeRing_Start(PracticeRingState *r)
{
    r->cur = 0;
    r->cur_block = PracticeRing_Block(r->hdr->slot);
    r->full_block = -1;
    r->full_buf = 1;
}

// One record in: its seq given here. 1 when kept; 0 when the ring can't take
// it (the block before is full and not written yet) and it is counted dropped.
static int PracticeRing_Append(PracticeRingState *r, const PracticeRecord *rec)
{
    PracticeRing *h = r->hdr;
    if (h->capacity < PRACTICE_REC_PER_BLOCK || h->slot >= h->capacity)
        return 0;
    int block = PracticeRing_Block(h->slot);
    if (block != r->cur_block) {
        // the head block is full: keep it for the next write, start the next
        if (r->full_block >= 0) {
            h->dropped++;
            return 0;
        }
        r->full_block = r->cur_block;
        r->full_buf = r->cur;
        r->cur ^= 1;
        r->cur_block = block;
        memset(r->buf[r->cur], 0, PRACTICE_REC_PER_BLOCK * sizeof(PracticeRecord));
    }
    PracticeRecord *dst = (PracticeRecord *)r->buf[r->cur] + (h->slot % PRACTICE_REC_PER_BLOCK);
    *dst = *rec;
    dst->seq = h->next_seq++;
    h->slot = (h->slot + 1) % h->capacity;
    return 1;
}

// a write put the full block on the card: its buffer is free again
static void PracticeRing_Written(PracticeRingState *r)
{
    r->full_block = -1;
}
