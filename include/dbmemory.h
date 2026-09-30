/*
 * include
 *
 * Copyright (c) 1988 Eurico Schmidt <euricoalvesschmidt@gmail.com>
 * All rights reserved.
 *
 * PROPRIETARY AND CONFIDENTIAL:
 * This software and associated documentation are the proprietary property of
 * Eurico Schmidt. Unauthorized copying, reverse engineering, decompilation,
 * distribution, or public display of this file or compiled binaries, via any
 * medium, is strictly prohibited without prior written permission.
 *
 * Provided under the terms of the Evaluation & Commercial License.
 * See LICENSE in the repository root for details.
 */

#ifndef DBMEMORY_H
#define DBMEMORY_H

#include <errno.h>
#include <stdint.h>
#include <stddef.h>
#include <stdlib.h>
#include <string.h>

/* Orcamento de uma unidade de trabalho; tamanho em bytes, sem sufixos.
 * Configuracao invalida falha fechada, nunca desabilita o limite. */
typedef struct { size_t used, limit; } Tmemory;
typedef union {
    struct { Tmemory *owner; size_t size; } info;
    max_align_t alignment;
} Tmemory_block;

static inline void *Tmemory_alloc(Tmemory *m, size_t size) {
    if(size>SIZE_MAX-sizeof(Tmemory_block)||m->used>m->limit||
       size+sizeof(Tmemory_block)>m->limit-m->used) return NULL;
    Tmemory_block *p=calloc(1,sizeof(*p)+size);
    if(!p) return NULL;
    p->info.owner=m;p->info.size=sizeof(*p)+size;m->used+=p->info.size;
    return p+1;
}
static inline void Tmemory_free(void *ptr) {
    if(!ptr) return;
    Tmemory_block *p=(Tmemory_block *)ptr-1;
    p->info.owner->used-=p->info.size;free(p);
}
static inline void *Tmemory_realloc(Tmemory *m, void *ptr, size_t size) {
    if(!ptr)return Tmemory_alloc(m,size);
    Tmemory_block *old=(Tmemory_block *)ptr-1;
    size_t before=old->info.size;
    if(old->info.owner!=m||size>SIZE_MAX-sizeof(*old)||m->used<before)return NULL;
    size_t after=size+sizeof(*old),others=m->used-before;
    if(others>m->limit||after>m->limit-others)return NULL;
    Tmemory_block *next=realloc(old,after);if(!next)return NULL;
    next->info.size=after;m->used=others+after;return next+1;
}
static inline void Tmemory_cleanup(void *address) {
    void *ptr;memcpy(&ptr,address,sizeof(ptr));Tmemory_free(ptr);
}
static inline char *Tmemory_strdup(Tmemory *m, const char *text) {
    size_t size=strlen(text)+1;
    char *p=Tmemory_alloc(m,size);if(p) memcpy(p,text,size);return p;
}

static inline size_t Tmemory_limit(void) {
    const char *s = getenv("SCHIP_MEMORY_LIMIT");
    /* 2 GiB: o maior valor que os dois dialetos aceitam e' 1 GiB (campo do
     * PostgreSQL, `max_allowed_packet` maximo do MariaDB), e uma instrucao
     * que o grava e devolve precisa de ~1,25x isso (medido com 1000 MiB nas
     * duas portas). Com 64 MiB, um valor de 100 MiB ja' era recusado. */
    if(!s) return (size_t)2u * 1024u * 1024u * 1024u;
    if(!*s || *s < '0' || *s > '9') return 0;
    char *end;
    errno = 0;
    unsigned long long n = strtoull(s, &end, 10);
    return errno || *end || !n || n > SIZE_MAX ? 0 : (size_t)n;
}

/* Crescimento atomico: falha preserva ponteiro, capacidade e contabilidade.
 * A capacidade pode crescer menos que o dobro para caber no orcamento. */
static inline void *Tmemory_reserve(Tmemory *m, void *ptr, size_t *capacity,
                                    size_t need, size_t item_size) {
    if(need <= *capacity) return ptr;
    if(!item_size || need > SIZE_MAX / item_size || m->used > m->limit) return NULL;
    size_t available = (m->limit - m->used) / item_size;
    if(need - *capacity > available) return NULL;
    size_t target = *capacity ? *capacity : 8;
    while(target < need && target <= SIZE_MAX / 2) target *= 2;
    if(target < need || target - *capacity > available) {
        /* Perto do orcamento, manter alguma folga evita realocar um vetor
         * grande a cada elemento. Metade do saldo deixa espaco para as
         * outras estruturas que compartilham o mesmo orcamento. */
        size_t growth=available/2;
        target=growth>need-*capacity&&growth<=SIZE_MAX-*capacity
            ? *capacity+growth : need;
    }
    if(target > SIZE_MAX / item_size) target = need;
    void *next = realloc(ptr, target * item_size);
    if(!next) return NULL;
    memset((char *)next + *capacity * item_size, 0,
           (target - *capacity) * item_size);
    m->used += (target - *capacity) * item_size;
    *capacity = target;
    return next;
}

static inline void Tmemory_release(Tmemory *m, void *ptr, size_t capacity,
                                   size_t item_size) {
    if(ptr) { m->used -= capacity * item_size; free(ptr); }
}
#endif
