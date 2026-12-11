/* Copyright (C) 2012,2022 Matthew Fluet.
 * Copyright (C) 1999-2006 Henry Cejtin, Matthew Fluet, Suresh
 *    Jagannathan, and Stephen Weeks.
 * Copyright (C) 1997-2000 NEC Research Institute.
 *
 * MLton is released under a HPND-style license.
 * See the file MLton-LICENSE for details.
 */

/* getSequenceLengthp (p)
 *
 * Returns a pointer to the length for the sequence pointed to by p.
 */
GC_sequenceLength* getSequenceLengthp (pointer a) {
  return (GC_sequenceLength*)(a
                              - GC_HEADER_SIZE
                              - GC_SEQUENCE_LENGTH_SIZE);
}

/* getSequenceLength (p)
 *
 * Returns the length for the sequence pointed to by p.
 */
GC_sequenceLength getSequenceLength (pointer a) {
  return *(getSequenceLengthp (a));
}

uintmax_t GC_getSequenceLength (pointer a) {
  return ((uintmax_t)(getSequenceLength (a)));
}

/* getSequenceCounterp (p)
 *
 * Returns a pointer to the counter for the sequence pointed to by p.
 */
GC_sequenceCounter* getSequenceCounterp (pointer a) {
  return (GC_sequenceCounter*)(a
                               - GC_HEADER_SIZE
                               - GC_SEQUENCE_LENGTH_SIZE
                               - GC_SEQUENCE_COUNTER_SIZE);
}

/* getSequenceCounter (p)
 *
 * Returns the counter for the sequence pointed to by p.
 */
GC_sequenceCounter getSequenceCounter (pointer a) {
  return *(getSequenceCounterp (a));
}


#if ASSERT
pointer indexSequenceAtObjptrIndex (GC_state s, pointer a,
                                    GC_sequenceCounter sequenceIndex,
                                    uint32_t objptrIndex) {
  GC_header header;
  uint16_t bytesNonObjptrs;
  uint16_t numObjptrs;
  GC_objectTypeTag tag;

  header = getHeader (a);
  splitHeader(s, header, &tag, NULL, &bytesNonObjptrs, &numObjptrs);
  assert (tag == SEQUENCE_TAG);

  return a
    + (sequenceIndex * (bytesNonObjptrs + (numObjptrs * OBJPTR_SIZE)))
    + bytesNonObjptrs
    + (objptrIndex * OBJPTR_SIZE);
}
#endif


/* GC_sequenceCopy (ad, as, as, ss, l)
 *
 * Copy l elements of as starting at ss to ad starting at as.
 */
void GC_sequenceCopy (GC_state s, pointer ad, size_t ds, pointer as, size_t ss, size_t l) {
  GC_header header;
  uint16_t bytesNonObjptrs;
  uint16_t numObjptrs;
  GC_objectTypeTag tag;
  size_t eltSize;

  header = getHeader (ad);
  splitHeader(s, header, &tag, NULL, &bytesNonObjptrs, &numObjptrs);
  assert (tag == SEQUENCE_TAG);

  if (numObjptrs > 0 and l > 0) {
    markCard (s, ad);
  }

  eltSize = bytesNonObjptrs + (numObjptrs * OBJPTR_SIZE);
  GC_memmove (as + eltSize * ss, ad + eltSize * ds, eltSize * l);
}

/* Bytes of the prefix that GC_sequenceFill stores with a typed loop,
 * and the size of the block it then copies over the rest of the sequence.
 */
#define FILL_PREFIX_BYTES 256
#define FILL_BLOCK_BYTES 4096

/* GC_sequenceFill (a)
 *
 * Set every element of a to the value of element 0.
 */
void GC_sequenceFill (GC_state s, pointer a) {
  GC_header header;
  uint16_t bytesNonObjptrs;
  uint16_t numObjptrs;
  GC_objectTypeTag tag;
  size_t eltSize, len, filled, total, block;

  len = getSequenceLength (a);
  header = getHeader (a);
  splitHeader(s, header, &tag, NULL, &bytesNonObjptrs, &numObjptrs);
  assert (tag == SEQUENCE_TAG);

  eltSize = bytesNonObjptrs + (numObjptrs * OBJPTR_SIZE);
  if (len <= 1 or eltSize == 0)
    return;
  if (numObjptrs > 0) {
    markCard (s, a);
  }

  total = eltSize * len;
  /* Element 0 is a single repeated byte (e.g. Word8, or 0, or ~1): one memset. */
  if (eltSize <= 16) {
    size_t i;
    for (i = 1; i < eltSize and a[i] == a[0]; i++)
      ;
    if (i == eltSize) {
      memset (a + eltSize, a[0], total - eltSize);
      return;
    }
  }
  /* Short prefix: a plain store loop for 4- and 8-byte elements
   * (cheaper than several small memcpys); otherwise element 0 alone.
   */
  filled = eltSize;
  if (eltSize == 8) {
    uint64_t x, *p;
    size_t i, n;
    memcpy (&x, a, 8);
    p = (uint64_t*)a;
    n = len < FILL_PREFIX_BYTES / 8 ? len : FILL_PREFIX_BYTES / 8;
    for (i = 1; i < n; i++)
      p[i] = x;
    filled = n * 8;
  } else if (eltSize == 4) {
    uint32_t x, *p;
    size_t i, n;
    memcpy (&x, a, 4);
    p = (uint32_t*)a;
    n = len < FILL_PREFIX_BYTES / 4 ? len : FILL_PREFIX_BYTES / 4;
    for (i = 1; i < n; i++)
      p[i] = x;
    filled = n * 4;
  }
  /* Double the filled prefix up to a block that stays in the L1 cache,
   * then copy that block over the rest.  The copies never overlap and
   * are whole elements, since the block is.
   */
  while (filled < total and filled < FILL_BLOCK_BYTES) {
    size_t n = total - filled < filled ? total - filled : filled;
    memcpy (a + filled, a, n);
    filled += n;
  }
  block = filled;
  while (filled < total) {
    size_t n = total - filled < block ? total - filled : block;
    memcpy (a + filled, a, n);
    filled += n;
  }
}
