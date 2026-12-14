#include "cxsa_main.h"

#include "cxsa_locking.h"

/*************************
 * initialization section 
 ************************/

autoxs_hashkey * CXSAccessor_last_hashkey = NULL;
autoxs_hashkey * CXSAccessor_hashkeys = NULL;
HashTable* CXSAccessor_reverse_hashkeys = NULL;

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

