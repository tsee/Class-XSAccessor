#include "cxsa_main.h"

#include "cxsa_locking.h"

/*************************
 * initialization section 
 ************************/

autoxs_hashkey * CXSAccessor_last_hashkey = NULL;
autoxs_hashkey * CXSAccessor_hashkeys = NULL;
HashTable* CXSAccessor_reverse_hashkeys = NULL;


/* TODO the array index storage is still thought to not be 100%
 * thread-safe during re-allocation and concurrent access by an
 * implementation XSUB. Requires the same linked-list dance as the
 * hash case. */
U32 CXSAccessor_no_arrayindices = 0;
U32 CXSAccessor_free_arrayindices_no = 0;
I32* CXSAccessor_arrayindices = NULL;

U32 CXSAccessor_reverse_arrayindices_length = 0;
I32* CXSAccessor_reverse_arrayindices = NULL;

/*************************
 * implementation section 
 *************************/

/* implement hash containers */

STATIC
autoxs_hashkey *
_new_hashkey(pTHX_ const char* key, const I32 len) {
  autoxs_hashkey * retval;
  cxa_malloc(retval, 1, autoxs_hashkey);
  retval->next = NULL;
  cxa_malloc(retval->key, len + 1, char);
  cxa_memcpy(retval->key, key, len, char);
  retval->key[len] = '\0';
  retval->len = len;
  PERL_HASH(retval->hash, key, len);

  if (CXSAccessor_last_hashkey != NULL) { /* append to list */
    CXSAccessor_last_hashkey->next = retval;
  }
  else { /* init */
    CXSAccessor_hashkeys = retval;
  }
  CXSAccessor_last_hashkey = retval;

  return retval;
}

autoxs_hashkey *
get_hashkey(pTHX_ const char* key, const I32 len) {
  autoxs_hashkey * hashkey;

  if (len < 0 || len > 10000000)
    croak("Hash key length exceeds maximum supported length (10000000)");

  CXSA_ACQUIRE_GLOBAL_LOCK(CXSAccessor_lock);

  /* init */
  if (CXSAccessor_reverse_hashkeys == NULL)
    CXSAccessor_reverse_hashkeys = CXSA_HashTable_new(aTHX_ 16, 0.9);

  hashkey = (autoxs_hashkey *) CXSA_HashTable_fetch(CXSAccessor_reverse_hashkeys, key, (STRLEN)len);
  if (hashkey == NULL) { /* does not exist */
    hashkey = _new_hashkey(aTHX_ key, len);
    /* store the new hash key in the reverse lookup table */
    CXSA_HashTable_store(aTHX_ CXSAccessor_reverse_hashkeys, key, len, hashkey);
  }

  CXSA_RELEASE_GLOBAL_LOCK(CXSAccessor_lock);

  return hashkey;
}



/* implement array containers */

STATIC
void
_resize_array(I32** array, U32* len, U32 newlen) {
  cxa_realloc(*array, newlen, I32);
  *len = newlen;
}

STATIC
void
_resize_array_init(I32** array, U32* len, U32 newlen, I32 init) {
  U32 i;
  if (newlen == 0)
    return;
  cxa_realloc(*array, newlen, I32);
  for (i = *len; i < newlen; ++i)
    (*array)[i] = init;
  *len = newlen;
}

/* this is private, call get_internal_array_index instead */
I32
_new_internal_arrayindex() {
  if (CXSAccessor_no_arrayindices == CXSAccessor_free_arrayindices_no) {
    U32 extend = 2 + CXSAccessor_no_arrayindices * 2;
    /*printf("extending array index storage by %u\n", extend);*/
    _resize_array(&CXSAccessor_arrayindices, &CXSAccessor_no_arrayindices, extend);
  }
  return CXSAccessor_free_arrayindices_no++;
}

I32 get_internal_array_index(I32 object_ary_idx) {
  I32 new_index;

  if (object_ary_idx < 0 || object_ary_idx > 10000000)
    croak("Invalid array index %" IVdf ": must be between 0 and 10000000", (IV)object_ary_idx);

  CXSA_ACQUIRE_GLOBAL_LOCK(CXSAccessor_lock);

  if (CXSAccessor_reverse_arrayindices_length <= (U32)object_ary_idx)
    _resize_array_init( &CXSAccessor_reverse_arrayindices,
                        &CXSAccessor_reverse_arrayindices_length,
                        object_ary_idx+1, -1 );

  /* -1 == "undef" */
  if (CXSAccessor_reverse_arrayindices[object_ary_idx] > -1) {
    CXSA_RELEASE_GLOBAL_LOCK(CXSAccessor_lock);
    return CXSAccessor_reverse_arrayindices[object_ary_idx];
  }

  new_index = _new_internal_arrayindex();
  CXSAccessor_reverse_arrayindices[object_ary_idx] = new_index;

  CXSA_RELEASE_GLOBAL_LOCK(CXSAccessor_lock);

  return new_index;
}

