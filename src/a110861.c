/* A110861: even binary isodual, non-self-dual coordinate-permutation classes.
 * Copyright (c) 2026 Carlo Corti. Canonical C17 / Linux implementation.
 * Build: make -C src. Backend: pinned nauty 2.9.3, dense, 64-bit, no TLS.
 *
 * Generate rank n codes containing 1 by odd-column canonical augmentation
 * from I_n. Force the last parity column; still apply canonical deletion.
 * Graph: coordinates first, complete weight layers through spanning rank.
 * Exact group order uses userlevelproc integer indices, never floating size.
 * All final ambient classes enter mass BEFORE self-dual/weight/dual filters.
 * Known A110861 values are deliberately absent from this program.
 *
 * Durable authority: plan/bind + hash-chained journal of unit/code ranges.
 * A committed DFS stack, not an entire subtree, is the recovery quantum.
 * No official campaign is authorized by building or testing this source.
 */
#define _POSIX_C_SOURCE 200809L
#define _FILE_OFFSET_BITS 64
#include "nauty.h"
#include <openssl/evp.h>
#include <openssl/sha.h>
#include <sys/file.h>
#include <sys/resource.h>
#include <sys/prctl.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <errno.h>
#include <fcntl.h>
#include <inttypes.h>
#include <limits.h>
#include <math.h>
#include <signal.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

#ifndef SOURCE_SHA
#error Build with the canonical Makefile to bind source and backend identities.
#endif
#ifndef MAKE_SHA
#error Missing Makefile identity.
#endif
#ifndef BACKEND_SHA
#error Missing backend identity.
#endif
#ifndef __has_feature
#define __has_feature(x) 0
#endif
#if defined(__SANITIZE_ADDRESS__) || __has_feature(address_sanitizer)
#define ASAN_BUILD 1
#else
#define ASAN_BUILD 0
#endif
__extension__ typedef unsigned __int128 U128;
enum { NMAX=11, LMAX=22, WORDS=2048, VMAX=2069, USIZE=512, CSIZE=128,
       NUNITS=6, BATCH=4096, JOURNAL_MAX=512, CACHE_BYTES=3280 };
enum { TRIED, ACCEPTED, AMBIENT, SD, FSD, ISO, MASS, CALLS, NCNT };
typedef struct {
    unsigned n, root_weight, depth, done;
    uint16_t columns[NMAX], next[NMAX+1];
    U128 count[NCNT];
} Unit;
typedef struct {
    uint32_t key[NMAX];
    int lab[LMAX], orbit[LMAX];
    uint16_t column_orbit[WORDS];
    U128 aut;
    unsigned singleton;
    bool valid;
} Canon;
typedef struct {
    uint32_t rows[NMAX], words[WORDS];
    unsigned n, length;
    bool action, invalid, timed, step_timeout;
    Canon *out;
    U128 group;
} Backend;
typedef struct {
    int dir, codes, units, journal;
    unsigned n, number;
    uint64_t quota, code_end, unit_end, journal_end, seq;
    uint64_t last_start, latest[NUNITS];
    unsigned char chain[32];
    Unit work[NUNITS];
    char plan[256], bind[512];
} Run;
static Backend backend;
static volatile sig_atomic_t stopping;
static double backend_deadline;
static double work_deadline;
static double step_deadline;
static unsigned step_seconds=30;
static const char *fault;
static bool io_failed;
static FILE *audit_stream;
static pid_t child_pids[4];
static bool child_process;
static bool verification_active;

static void reap_children(void)
{
    if(child_process)return;
    for(unsigned i=0;i<4;i++)if(child_pids[i]>0)kill(child_pids[i],SIGKILL);
    for(unsigned i=0;i<4;i++)if(child_pids[i]>0){
        while(waitpid(child_pids[i],NULL,0)<0 && errno==EINTR){}
        child_pids[i]=0;
    }
}

static _Noreturn void die(const char *s)
{
    fprintf(stderr,"a110861: ERROR: %s%s%s\n",s,errno?": ":"",errno?strerror(errno):"");
    exit(2);
}
static _Noreturn void fail(const char *s)
{ errno=0;die(s); }
static void signal_stop(int sig) { (void)sig; stopping=1; }
static double clock_now(void)
{
    struct timespec ts;
    if(clock_gettime(CLOCK_MONOTONIC,&ts))die("clock_gettime");
    return (double)ts.tv_sec+(double)ts.tv_nsec/1e9;
}
/* Cooperative verification cancellation, including paths with no nauty call.
 * Synchronous syscalls may finish after the deadline; poll on their return.
 * Disabled for enumeration/recovery and after an audit transaction begins. */
static void verify_guard(void)
{
    if(!verification_active)return;
    if(stopping)fail("verification interrupted (no record verdict)");
    if(clock_now()>=work_deadline)fail("verification invocation deadline (no record verdict)");
}
/* Audit durability may be interrupted by a handled signal. Before receipt
 * admission a guard still cancels; after admission it is disabled so EINTR
 * retries finish the validated transaction. Other I/O failures remain fatal. */
static void audit_sync(int fd,const char *message)
{
    for(;;){
        if(fsync(fd)==0)return;
        if(errno!=EINTR)die(message);
        verify_guard();
    }
}
static bool isfault(const char *s) { return fault && strcmp(fault,s)==0; }
static U128 add128(U128 a,U128 b)
{
    if(a>~(U128)0-b){errno=0;die("U128 addition overflow");}
    return a+b;
}
static U128 mul128(U128 a,U128 b)
{
    if(b && a>~(U128)0/b){errno=0;die("U128 multiplication overflow");}
    return a*b;
}
static U128 factorial(unsigned n)
{
    U128 r=1;for(unsigned i=2;i<=n;i++)r=mul128(r,i);return r;
}
static U128 gaussian(unsigned n)
{
    U128 g[21][11]={{0}}; unsigned top=2*n-2,k=n-1;
    for(unsigned a=0;a<=top;a++){
        g[a][0]=1;
        for(unsigned b=1;b<=k && b<=a;b++)
            g[a][b]=add128(g[a-1][b-1],mul128((U128)1<<b,g[a-1][b]));
    }
    return g[top][k];
}
static char *decimal(U128 x,char b[40])
{
    char t[40];unsigned p=0;do{t[p++]=(char)('0'+(unsigned)(x%10));x/=10;}while(x);
    for(unsigned i=0;i<p;i++)b[i]=t[p-1-i];
    b[p]='\0';return b;
}
static uint64_t number(const char *s,uint64_t low,uint64_t high)
{
    uint64_t x=0;
    if(!s || !*s){errno=0;die("empty decimal integer");}
    for(const unsigned char *p=(const unsigned char *)s;*p;p++){
        if(*p<'0'||*p>'9'||(unsigned)(*p-'0')>high||x>(high-(unsigned)(*p-'0'))/10){errno=0;die("invalid/out-of-range decimal integer");}
        x=x*10+(unsigned)(*p-'0');
    }
    if(x<low || x>high){errno=0;die("integer outside accepted domain");}return x;
}
static void digest(const void *p,size_t n,unsigned char out[32])
{
    if(!SHA256(p,n,out))die("SHA256");
}
static void hex(const unsigned char h[32],char out[65])
{
    static const char d[]="0123456789abcdef";
    for(unsigned i=0;i<32;i++){out[2*i]=d[h[i]>>4];out[2*i+1]=d[h[i]&15];}out[64]='\0';
}
static bool unhex(const char *s,unsigned char h[32])
{
    if(strlen(s)!=64)return false;
    for(unsigned i=0;i<32;i++){
        unsigned v=0;for(unsigned j=0;j<2;j++){
            char c=s[2*i+j];unsigned z;
            if(c>='0'&&c<='9')z=(unsigned)(c-'0');
            else if(c>='a'&&c<='f')z=(unsigned)(c-'a'+10);else return false;
            v=v*16+z;
        }h[i]=(unsigned char)v;
    }return true;
}
static bool write_all(int fd,const void *p,size_t size)
{
    const unsigned char *b=p;
    while(size){
        if(isfault("IOERROR")){errno=EIO;return false;}
        size_t chunk=isfault("SHORT") && size>3?3:size;
        ssize_t z=write(fd,b,chunk);
        if(z<0 && errno==EINTR)continue;
        if(z<=0)return false;
        b+=(size_t)z;size-=(size_t)z;
    }return true;
}
static bool read_at(int fd,void *p,size_t size,uint64_t offset)
{
    verify_guard();
    unsigned char *b=p;
    while(size){
        if(offset>(uint64_t)INT64_MAX){errno=EOVERFLOW;return false;}
        ssize_t z=pread(fd,b,size,(off_t)offset);
        verify_guard();
        if(z<0 && errno==EINTR)continue;
        if(z<=0)return false;
        b+=(size_t)z;size-=(size_t)z;offset+=(uint64_t)z;
    }return true;
}
static void hash_range(int fd,uint64_t start,uint64_t end,unsigned char out[32])
{
    verify_guard();
    EVP_MD_CTX *ctx=EVP_MD_CTX_new();unsigned char b[16384];unsigned len;
    if(!ctx || end<start || EVP_DigestInit_ex(ctx,EVP_sha256(),NULL)!=1)die("digest context");
    while(start<end){
        size_t z=end-start>sizeof b?sizeof b:(size_t)(end-start);
        if(!read_at(fd,b,z,start) || EVP_DigestUpdate(ctx,b,z)!=1)die("hash input range");
        start+=(uint64_t)z;
    }
    if(EVP_DigestFinal_ex(ctx,out,&len)!=1 || len!=32)die("digest final");
    EVP_MD_CTX_free(ctx);
    verify_guard();
}
static uint64_t file_size(int fd)
{
    struct stat s;if(fstat(fd,&s)||!S_ISREG(s.st_mode)||s.st_size<0)die("regular file required");return (uint64_t)s.st_size;
}
static void put64(unsigned char *p,uint64_t v)
{for(unsigned i=0;i<8;i++){p[i]=(unsigned char)(v&255);v>>=8;}}
static uint64_t get64(const unsigned char *p)
{uint64_t v=0;for(unsigned i=0;i<8;i++)v|=(uint64_t)p[i]<<(8*i);return v;}
static void put128(unsigned char *p,U128 v)
{put64(p,(uint64_t)v);put64(p+8,(uint64_t)(v>>64));}
static U128 get128(const unsigned char *p)
{return (U128)get64(p)|((U128)get64(p+8)<<64);}
static void put16(unsigned char *p,unsigned v) {p[0]=(unsigned char)v;p[1]=(unsigned char)(v>>8);}
static unsigned get16(const unsigned char *p) {return (unsigned)p[0]+((unsigned)p[1]<<8);}
static void put32(unsigned char *p,uint32_t v)
{for(unsigned i=0;i<4;i++)p[i]=(unsigned char)(v>>(8*i));}
static uint32_t get32(const unsigned char *p)
{uint32_t v=0;for(unsigned i=0;i<4;i++)v|=(uint32_t)p[i]<<(8*i);return v;}

/* Highest-pivot elimination, followed by full reduction: basis independent. */
static unsigned make_basis(const uint32_t *rows,unsigned n,unsigned length,uint32_t b[LMAX])
{
    memset(b,0,LMAX*sizeof(*b));unsigned rank=0;
    for(unsigned i=0;i<n;i++){
        uint32_t v=rows[i];
        for(int j=(int)length-1;j>=0;j--)if(v&(UINT32_C(1)<<(unsigned)j)){
            if(b[j])v^=b[j];else{b[j]=v;rank++;break;}
        }
    }return rank;
}
static bool contains(const uint32_t b[LMAX],uint32_t v,unsigned length)
{
    for(int j=(int)length-1;j>=0;j--)if(v&(UINT32_C(1)<<(unsigned)j))v^=b[j];
    return v==0;
}
static void rref(const uint32_t *rows,unsigned n,unsigned length,uint32_t out[NMAX])
{
    uint32_t b[LMAX];if(make_basis(rows,n,length,b)!=n){errno=0;die("rank loss");}
    for(unsigned j=0;j<length;j++)if(b[j])
        for(unsigned k=j+1;k<length;k++)if(b[k]&(UINT32_C(1)<<j))b[k]^=b[j];
    unsigned k=0;for(int j=(int)length-1;j>=0;j--)if(b[j])out[k++]=b[j];
}
static void codewords(const uint32_t *rows,unsigned n,uint32_t out[WORDS])
{
    out[0]=0;for(unsigned i=1;i<(1u<<n);i++)out[i]=out[i&(i-1)]^rows[(unsigned)__builtin_ctz(i)];
}
static uint32_t permute_word(uint32_t x,const int *p,unsigned length)
{
    uint32_t r=0;for(unsigned j=0;j<length;j++)if(x&(UINT32_C(1)<<j))r|=UINT32_C(1)<<(unsigned)p[j];return r;
}
static unsigned root_of(uint16_t *p,unsigned x)
{
    while(p[x]!=x){p[x]=p[p[x]];x=p[x];}return x;
}
static void union_orbit(uint16_t *p,unsigned a,unsigned b)
{
    a=root_of(p,a);b=root_of(p,b);if(a<b)p[b]=(uint16_t)a;else p[a]=(uint16_t)b;
}
static void group_level(int *lab,int *ptn,int level,int *orbits,statsblk *stats,
                        int tv,int index,int tcell,int cells,int children,int vertices)
{
    (void)lab;(void)ptn;(void)level;(void)orbits;(void)stats;(void)tv;(void)tcell;(void)children;
    if(cells==vertices)backend.group=1;
    else if(index<=0 || backend.group>factorial(backend.length)/(unsigned)index)backend.invalid=true;
    else backend.group*=(unsigned)index;
}
static void group_generator(int count,int *p,int *orbits,int norb,int stab,int vertices)
{
    (void)count;(void)orbits;(void)norb;(void)stab;(void)vertices;
    unsigned n=backend.n,length=backend.length;
    uint32_t basis[LMAX],t[NMAX];
    (void)make_basis(backend.rows,n,length,basis);
    for(unsigned j=0;j<length;j++)if(p[j]<0 || p[j]>=(int)length){backend.invalid=true;return;}
    for(unsigned i=0;i<n;i++){
        uint32_t transformed=permute_word(backend.rows[i],p,length);
        if(!contains(basis,transformed,length))backend.invalid=true;
        t[i]=transformed&((1u<<n)-1);
        if(backend.action){
            uint32_t check=0;for(unsigned j=0;j<n;j++)if(t[i]&(1u<<j))check^=backend.rows[j];
            if(check!=transformed)backend.invalid=true;
        }
    }
    if(backend.action)for(unsigned v=1;v<(1u<<n);v+=1){
        if((__builtin_popcount(v)&1)==0)continue;
        unsigned w=0;for(unsigned i=0;i<n;i++)w|=(unsigned)(__builtin_parity(t[i]&v))<<i;
        if((__builtin_popcount(w)&1)==0){backend.invalid=true;return;}
        union_orbit(backend.out->column_orbit,v,w);
    }
}
static void graph_node(graph *g,int *lab,int *ptn,int level,int cells,int tc,int code,int m,int vertices)
{
    (void)g;(void)lab;(void)ptn;(void)level;(void)cells;(void)tc;(void)code;(void)m;(void)vertices;
    if(isfault("BACKEND"))nauty_kill_request=1;
    else if(stopping || isfault("DEADLINE") || clock_now()>=work_deadline){backend.timed=true;nauty_kill_request=1;}
    else if(isfault("STEP_TIMEOUT") || clock_now()>=backend_deadline){backend.step_timeout=true;nauty_kill_request=1;}
}
static bool canonical(const uint32_t *rows,unsigned n,unsigned length,bool action,Canon *out,Unit *u)
{
    backend.out=NULL;
    backend_deadline=fmin(work_deadline,step_deadline>0?step_deadline:clock_now()+step_seconds);
    uint32_t basis[LMAX];
    if(n<1||n>NMAX||length<n||length>LMAX||make_basis(rows,n,length,basis)!=n)return false;
    memset(out,0,sizeof *out);memset(&backend,0,sizeof backend);
    backend.n=n;backend.length=length;backend.action=action;backend.out=out;
    memcpy(backend.rows,rows,n*sizeof(*rows));codewords(rows,n,backend.words);
    uint32_t span[LMAX]={0};unsigned rank=0,cutoff=0,selected[WORDS],ns=0;
    for(unsigned weight=1;weight<=length;weight++){
        for(unsigned i=1;i<(1u<<n);i++)if((unsigned)__builtin_popcount(backend.words[i])==weight){
            selected[ns++]=i;uint32_t v=backend.words[i];
            for(int j=(int)length-1;j>=0;j--)if(v&(1u<<(unsigned)j)){
                if(span[j])v^=span[j];else{span[j]=v;rank++;break;}
            }
        }
        cutoff=weight;if(rank==n)break;
    }
    (void)cutoff;
    unsigned vertices=length+ns;
    if(rank!=n || vertices>VMAX){backend.out=NULL;return false;}
    int v=(int)vertices,m=SETWORDSNEEDED(v);
    size_t size=(size_t)m*vertices;
    graph *g=calloc(size,sizeof *g),*cg=calloc(size,sizeof *cg);
    int *lab=malloc(vertices*sizeof *lab),*ptn=malloc(vertices*sizeof *ptn),*orb=malloc(vertices*sizeof *orb);
    if(!g||!cg||!lab||!ptn||!orb)die("canonical graph allocation");
    for(unsigned i=0;i<vertices;i++){lab[i]=(int)i;ptn[i]=1;}
    /* nauty ptn[i]==0 ENDS the colour cell, rather than starting one. */
    ptn[length-1]=0;ptn[vertices-1]=0;
    for(unsigned i=0;i<ns;i++){
        uint32_t w=backend.words[selected[i]];
        if(__builtin_popcount(w)==1)out->singleton|=w;
        for(unsigned j=0;j<length;j++)if(w&(1u<<j))ADDONEEDGE(g,(int)j,(int)(length+i),(size_t)m);
        if(i+1<ns && __builtin_popcount(w)!=__builtin_popcount(backend.words[selected[i+1]]))ptn[length+i]=0;
    }
    for(unsigned i=0;i<(1u<<n);i++)out->column_orbit[i]=(uint16_t)i;
    DEFAULTOPTIONS_GRAPH(options);
    options.getcanon=TRUE;options.defaultptn=FALSE;
    options.userlevelproc=group_level;options.userautomproc=group_generator;options.usernodeproc=graph_node;
    statsblk stats;nauty_kill_request=0;
    nauty_check(WORDSIZE,m,v,NAUTYVERSIONID);
    densenauty(g,lab,ptn,orb,&options,&stats,m,v,cg);
    bool ok=stats.errstatus==0 && !backend.invalid && !backend.timed && !backend.step_timeout;
    if(ok){
        int p[LMAX];uint32_t reordered[NMAX];
        for(unsigned i=0;i<length;i++){out->lab[i]=lab[i];out->orbit[i]=orb[i];p[lab[i]]=(int)i;}
        for(unsigned i=0;i<n;i++)reordered[i]=permute_word(rows[i],p,length);
        rref(reordered,n,length,out->key);out->aut=backend.group;out->valid=true;
        if(out->aut==0 || factorial(length)%out->aut)ok=false;
        for(unsigned i=0;i<(1u<<n);i++)out->column_orbit[i]=(uint16_t)root_of(out->column_orbit,i);
        if(u)u->count[CALLS]=add128(u->count[CALLS],1);
    }
    free(g);free(cg);free(lab);free(ptn);free(orb);backend.out=NULL;return ok;
}
static void matrix(const Unit *u,uint32_t rows[NMAX])
{
    for(unsigned i=0;i<u->n;i++){
        uint32_t w=1u<<i;
        for(unsigned j=0;j<u->depth;j++)if(u->columns[j]&(1u<<i))w|=1u<<(u->n+j);
        rows[i]=w;
    }
}
static void dual_basis(const uint32_t *rows,unsigned n,uint32_t dual[NMAX])
{
    unsigned length=2*n;uint32_t a[NMAX];unsigned pivot[NMAX],rank=0;
    memcpy(a,rows,n*sizeof *a);
    for(unsigned j=0;j<length;j++){
        unsigned k=rank;while(k<n && !(a[k]&(1u<<j)))k++;
        if(k==n)continue;
        uint32_t z=a[k];a[k]=a[rank];a[rank]=z;
        for(k=0;k<n;k++)if(k!=rank && (a[k]&(1u<<j)))a[k]^=a[rank];
        pivot[rank++]=j;if(rank==n)break;
    }
    if(rank!=n){errno=0;die("dual rank");}
    unsigned d=0;
    for(unsigned j=0;j<length;j++){
        bool fixed=false;for(unsigned i=0;i<n;i++)if(pivot[i]==j)fixed=true;
        if(fixed)continue;
        uint32_t w=1u<<j;for(unsigned i=0;i<n;i++)if(a[i]&(1u<<j))w|=1u<<pivot[i];dual[d++]=w;
    }
    if(d!=n){errno=0;die("dual dimension");}
}
static void histogram(const uint32_t *rows,unsigned n,unsigned h[LMAX+1])
{
    uint32_t w[WORDS];codewords(rows,n,w);memset(h,0,(LMAX+1)*sizeof *h);
    for(unsigned i=0;i<(1u<<n);i++)h[(unsigned)__builtin_popcount(w[i])]++;
}
static bool macwilliams(const unsigned *h,const unsigned *d,unsigned n)
{
    int64_t b[LMAX+1][LMAX+1]={{0}};unsigned length=2*n;
    for(unsigned i=0;i<=length;i++){b[i][0]=b[i][i]=1;for(unsigned j=1;j<i;j++)b[i][j]=b[i-1][j-1]+b[i-1][j];}
    for(unsigned j=0;j<=length;j++){
        int64_t sum=0;
        for(unsigned i=0;i<=length;i++){
            int64_t k=0;for(unsigned s=0;s<=j;s++)if(s<=i && j-s<=length-i){
                int64_t z=b[i][s]*b[length-i][j-s];k+=(s&1)?-z:z;
            }
            sum+=(int64_t)h[i]*k;
        }
        if(sum<0 || sum!=(int64_t)(1u<<n)*d[j])return false;
    }return true;
}
static bool self_dual(const uint32_t *rows,unsigned n)
{
    for(unsigned i=0;i<n;i++)for(unsigned j=0;j<n;j++)if(__builtin_parity(rows[i]&rows[j]))return false;
    return true;
}
static void encode_code(const uint32_t *rows,unsigned n,unsigned uid,const int *p,U128 aut,unsigned char out[CSIZE])
{
    memset(out,0,CSIZE);out[0]=(unsigned char)n;out[1]=1;put32(out+4,uid);
    for(unsigned i=0;i<n;i++)put32(out+8+4*i,rows[i]);
    for(unsigned i=0;i<2*n;i++)out[52+i]=(unsigned char)p[i];
    put128(out+80,aut);digest(out,96,out+96);
}
/* Classification returns 0 on backend error; type 1=SD, 2=ISO, 3=FSD-only, 4=other. */
static bool classify(const uint32_t *rows,unsigned n,const Canon *c,Unit *u,unsigned uid,int fd,unsigned *type)
{
    unsigned length=2*n;uint32_t basis[LMAX],d[NMAX];
    unsigned char positive_record[CSIZE];bool positive=false;
    (void)make_basis(rows,n,length,basis);
    if(!contains(basis,(1u<<length)-1,length))return false;
    for(unsigned i=0;i<n;i++)if(__builtin_parity(rows[i]))return false;
    u->count[AMBIENT]=add128(u->count[AMBIENT],1);
    u->count[MASS]=add128(u->count[MASS],factorial(length)/c->aut);
    *type=4;
    if(self_dual(rows,n)){u->count[SD]=add128(u->count[SD],1);u->count[FSD]=add128(u->count[FSD],1);*type=1;}
    else{
        unsigned h[LMAX+1],dh[LMAX+1];dual_basis(rows,n,d);histogram(rows,n,h);histogram(d,n,dh);
        if(!macwilliams(h,dh,n))return false;
        if(memcmp(h,dh,sizeof h)==0){
            u->count[FSD]=add128(u->count[FSD],1);*type=3;Canon dc;
            if(!canonical(d,n,length,false,&dc,u))return false;
            /* Aut(C)=Aut(C^perp): coordinate permutations preserve the inner
             * product and (C^perp)^perp=C. Inequality is a backend error. */
            if(dc.aut!=c->aut)return false;
            if(memcmp(c->key,dc.key,n*sizeof(uint32_t))==0){
                int p[LMAX],pc[LMAX];uint32_t db[LMAX];
                for(unsigned i=0;i<length;i++)pc[c->lab[i]]=(int)i;
                for(unsigned i=0;i<length;i++)p[i]=dc.lab[pc[i]];
                (void)make_basis(d,n,length,db);
                for(unsigned i=0;i<n;i++)if(!contains(db,permute_word(rows[i],p,length),length))return false;
                encode_code(rows,n,uid,p,c->aut,positive_record);positive=true;
                if(fd>=0 && !write_all(fd,positive_record,sizeof positive_record)){io_failed=true;return false;}
                u->count[ISO]=add128(u->count[ISO],1);*type=2;
            }
        }
    }
    if(audit_stream){
        char a[40];fprintf(audit_stream,"{\"class\":%u,\"aut\":\"%s\",\"rows\":[",*type,decimal(c->aut,a));
        for(unsigned i=0;i<n;i++)fprintf(audit_stream,"%s%u",i?",":"",rows[i]);
        fputs("]",audit_stream);
        if(positive){
            fputs(",\"record_hex\":\"",audit_stream);
            for(unsigned i=0;i<CSIZE;i++)fprintf(audit_stream,"%02x",positive_record[i]);
            fputs("\"",audit_stream);
        }
        fputs("}\n",audit_stream);
    }return true;
}

static bool parent_test(const Canon *c,unsigned length)
{
    int first=-1;
    for(unsigned k=0;k<length;k++)if(!(c->singleton&(1u<<(unsigned)c->lab[k]))){first=c->lab[k];break;}
    return first>=0 && c->orbit[length-1]==c->orbit[first];
}
/* A step is transactional in memory. A failure leaves the caller's unit unchanged. */
static bool step(Unit *u,Canon frames[NMAX+1],unsigned uid,int fd)
{
    if(u->done)return true;
    Unit x=*u;unsigned n=x.n,depth=x.depth,length=n+depth,v=0;
    if(depth==0){
        if(x.next[0]){x.done=1;*u=x;return true;}
        v=(1u<<x.root_weight)-1;x.next[0]=1;
    }else if(length==2*n-1){
        if(x.next[depth]){x.depth--;*u=x;return true;}
        v=(1u<<n)-1;for(unsigned j=0;j<depth;j++)v^=x.columns[j];x.next[depth]=1;
    }else{
        uint32_t rows[NMAX];matrix(&x,rows);
        if(!frames[depth].valid && !canonical(rows,n,length,true,&frames[depth],&x))return false;
        for(v=x.next[depth];v<(1u<<n);v++)
            if((__builtin_popcount(v)&1) && frames[depth].column_orbit[v]==v)break;
        if(v==(1u<<n)){x.depth--;*u=x;return true;}
        x.next[depth]=(uint16_t)(v+1);
    }
    if((__builtin_popcount(v)&1)==0 || depth>=n)return false;
    x.count[TRIED]=add128(x.count[TRIED],1);x.columns[depth]=(uint16_t)v;x.depth++;
    uint32_t rows[NMAX];matrix(&x,rows);Canon child;
    if(!canonical(rows,n,length+1,length+1<2*n,&child,&x))return false;
    if(!parent_test(&child,length+1)){x.depth--;*u=x;return true;}
    x.count[ACCEPTED]=add128(x.count[ACCEPTED],1);
    if(length+1==2*n){unsigned type;if(!classify(rows,n,&child,&x,uid,fd,&type))return false;x.depth--;}
    else {x.next[x.depth]=0;frames[x.depth]=child;}
    *u=x;return true;
}

static void encode_unit(const Unit *u,unsigned char b[USIZE])
{
    memset(b,0,USIZE);memcpy(b,"A11UNT01",8);
    put32(b+8,u->n);put32(b+12,u->root_weight);put32(b+16,u->depth);put32(b+20,u->done);
    for(unsigned i=0;i<NMAX;i++)put16(b+28+2*i,u->columns[i]);
    for(unsigned i=0;i<=NMAX;i++)put16(b+50+2*i,u->next[i]);
    for(unsigned i=0;i<NCNT;i++)put128(b+80+16*i,u->count[i]);
    digest(b,480,b+480);
}
static bool decode_unit(const unsigned char b[USIZE],Unit *u)
{
    unsigned char expected[USIZE];memset(u,0,sizeof *u);
    if(memcmp(b,"A11UNT01",8))return false;
    u->n=get32(b+8);u->root_weight=get32(b+12);u->depth=get32(b+16);u->done=get32(b+20);
    if(u->n<1||u->n>NMAX||u->root_weight<1||u->root_weight>u->n||!(u->root_weight&1)||u->depth>=u->n||u->done>1)return false;
    for(unsigned i=0;i<NMAX;i++){u->columns[i]=(uint16_t)get16(b+28+2*i);if(u->columns[i]>=(1u<<u->n))return false;}
    for(unsigned i=0;i<=NMAX;i++){u->next[i]=(uint16_t)get16(b+50+2*i);if(u->next[i]>(1u<<u->n))return false;}
    for(unsigned i=0;i<NCNT;i++)u->count[i]=get128(b+80+16*i);
    if(u->count[ACCEPTED]>u->count[TRIED] || u->count[FSD]>u->count[AMBIENT] ||
       u->count[SD]>u->count[FSD] || u->count[ISO]>u->count[FSD]-u->count[SD] ||
       (u->done && (u->depth!=0 || u->next[0]!=1)))return false;
    for(unsigned i=0;i<u->depth;i++)if((__builtin_popcount(u->columns[i])&1)==0)return false;
    encode_unit(u,expected);return memcmp(b,expected,USIZE)==0;
}
static int open_file(int dir,const char *name,int flags)
{
    int fd=openat(dir,name,flags|O_CLOEXEC|O_NOFOLLOW,0600);if(fd<0)die(name);
    (void)file_size(fd);return fd;
}
static void binding(char b[512])
{
    int fd=open("/proc/self/exe",O_RDONLY|O_CLOEXEC);unsigned char h[32];char exe[65];
    if(fd<0)die("executable identity");
    hash_range(fd,0,file_size(fd),h);close(fd);hex(h,exe);
    int z=snprintf(b,512,"{\"schema\":1,\"source\":\"%s\",\"makefile\":\"%s\",\"backend\":\"%s\",\"executable\":\"%s\"}\n",SOURCE_SHA,MAKE_SHA,BACKEND_SHA,exe);
    if(z<0 || z>=512)fail("binding width");
}
static void read_exact_text(int dir,const char *name,const char *expected)
{
    int fd=open_file(dir,name,O_RDONLY);size_t n=strlen(expected);char b[1024];
    if(n>=sizeof b || file_size(fd)!=n || !read_at(fd,b,n,0) || memcmp(b,expected,n)){errno=0;die("immutable plan/binding mismatch");}close(fd);
}
static void create_text(int dir,const char *name,const char *text)
{
    int fd=open_file(dir,name,O_WRONLY|O_CREAT|O_EXCL);
    if(!write_all(fd,text,strlen(text)) || fsync(fd))die("create durable text");
    close(fd);
}
static void plan_text(Run *r)
{
    int z=snprintf(r->plan,sizeof r->plan,"{\"schema\":1,\"n\":%u,\"quota_bytes\":%" PRIu64 ",\"units\":%u,\"unit_bytes\":512,\"code_bytes\":128}\n",r->n,r->quota,r->number);
    if(z<0 || (size_t)z>=sizeof r->plan)fail("plan width");
}
static void atomic_text(Run *r,const char *name,const char *temp,const char *text,bool immutable)
{
    struct stat st;
    if(fstatat(r->dir,temp,&st,AT_SYMLINK_NOFOLLOW)==0){
        if(!S_ISREG(st.st_mode)||unlinkat(r->dir,temp,0))die("stale derived temporary");
    }else if(errno!=ENOENT)die("temporary stat");
    errno=0;create_text(r->dir,temp,text);
    if(immutable){
        if(linkat(r->dir,temp,r->dir,name,0)){if(errno!=EEXIST)die("immutable result link");read_exact_text(r->dir,name,text);}
        if(unlinkat(r->dir,temp,0))die("remove result staging");
    }else if(renameat(r->dir,temp,r->dir,name))die("state rename");
    if(fsync(r->dir))die("directory fsync");
}
static void initial_units(Run *r)
{
    for(unsigned i=0;i<NUNITS;i++)r->latest[i]=UINT64_MAX;
    for(unsigned i=0;i<r->number;i++){memset(&r->work[i],0,sizeof r->work[i]);r->work[i].n=r->n;r->work[i].root_weight=2*i+1;}
    char seed[768];int z=snprintf(seed,sizeof seed,"%s%s",r->plan,r->bind);
    if(z<0 || (size_t)z>=sizeof seed)fail("chain seed width");
    digest(seed,(size_t)z,r->chain);
}
static void validate_positive(const unsigned char record[CSIZE],unsigned n,unsigned uid,bool full)
{
    unsigned char hash[32];digest(record,96,hash);
    if(memcmp(hash,record+96,32)||record[0]!=n||record[1]!=1||get32(record+4)!=uid){errno=0;die("positive record identity/hash");}
    uint32_t rows[NMAX],dual[NMAX],db[LMAX];int p[LMAX];unsigned seen=0;
    for(unsigned i=0;i<n;i++){rows[i]=get32(record+8+4*i);if(rows[i]>=(1u<<(2*n))){errno=0;die("record coordinate width");}}
    for(unsigned i=0;i<2*n;i++){
        p[i]=record[52+i];if(p[i]>=(int)(2*n)||(seen&(1u<<(unsigned)p[i]))){errno=0;die("witness permutation");}seen|=1u<<(unsigned)p[i];
    }
    unsigned char normalized[CSIZE];encode_code(rows,n,uid,p,get128(record+80),normalized);
    if(memcmp(normalized,record,CSIZE)){errno=0;die("reserved record bytes");}
    if(full){
        if(self_dual(rows,n)){errno=0;die("self-dual positive record");}
        dual_basis(rows,n,dual);if(make_basis(dual,n,2*n,db)!=n)fail("dual record rank");
        for(unsigned i=0;i<n;i++)if(__builtin_parity(rows[i])||!contains(db,permute_word(rows[i],p,2*n),2*n)){errno=0;die("positive membership/witness");}
        Canon c;
        if(!canonical(rows,n,2*n,false,&c,NULL)){
            if(stopping)fail("positive verification interrupted (no record verdict)");
            if(backend.timed)fail("positive verification invocation deadline (no record verdict)");
            if(backend.step_timeout)fail("positive verification step timeout (no record verdict)");
            fail("positive verification backend failure (no record verdict)");
        }
        if(c.aut!=get128(record+80))fail("stored automorphism order mismatch");
    }
}
static void summary(Run *r,char out[2048]);
/* The cache accelerates operational resume, not verification of old payloads.
 * Full verify ignores it and replays every committed range. At ordinary resume
 * validate this bounded checkpoint, every latest snapshot and its journal anchor.
 */
static void cache_bytes(Run *r,unsigned char b[CACHE_BYTES])
{
    memset(b,0,CACHE_BYTES);memcpy(b,"A11CAC01",8);put32(b+8,r->n);put32(b+12,r->number);
    put64(b+16,r->quota);put64(b+24,r->seq);put64(b+32,r->code_end);put64(b+40,r->unit_end);
    put64(b+48,r->journal_end);put64(b+56,r->last_start);memcpy(b+64,r->chain,32);
    char seed[768];int z=snprintf(seed,sizeof seed,"%s%s",r->plan,r->bind);digest(seed,(size_t)z,b+96);
    for(unsigned i=0;i<NUNITS;i++){
        put64(b+128+8*i,r->latest[i]);
        if(i<r->number)encode_unit(&r->work[i],b+176+USIZE*i);
    }
    digest(b,CACHE_BYTES-32,b+CACHE_BYTES-32);
}
static void cache_text(Run *r,char out[8704])
{
    unsigned char b[CACHE_BYTES];cache_bytes(r,b);char state[2048];summary(r,state);
    size_t pos=(size_t)snprintf(out,8704,"{\"schema\":1,\"cache\":\"");
    static const char digits[]="0123456789abcdef";
    for(unsigned i=0;i<CACHE_BYTES;i++){out[pos++]=digits[b[i]>>4];out[pos++]=digits[b[i]&15];}
    int z=snprintf(out+pos,8704-pos,"\",\"summary\":%.*s}\n",(int)strlen(state)-1,state);
    if(z<0 || (size_t)z>=8704-pos)fail("cache width");
}
static void save_cache(Run *r)
{
    char cache[8704];cache_text(r,cache);atomic_text(r,"state.json","state.new",cache,false);
}
static bool read_cache(Run *r)
{
    int fd=openat(r->dir,"state.json",O_RDONLY|O_NOFOLLOW|O_CLOEXEC);
    if(fd<0){if(errno==ENOENT)return false;die("state cache open");}
    char text[8704],normalized[8704];uint64_t size=file_size(fd);
    if(size>=sizeof text || !read_at(fd,text,(size_t)size,0)){close(fd);return false;}close(fd);text[size]='\0';
    const char *prefix="{\"schema\":1,\"cache\":\"";size_t start=strlen(prefix);
    if(strncmp(text,prefix,start)||size<start+2*CACHE_BYTES+3)return false;
    unsigned char b[CACHE_BYTES],got[32];
    for(unsigned i=0;i<CACHE_BYTES/32;i++){
        char chunk[65];memcpy(chunk,text+start+64*i,64);chunk[64]='\0';if(!unhex(chunk,b+32*i))return false;
    }
    /* CACHE_BYTES is not a multiple of 32: decode its final 16 bytes separately. */
    for(unsigned i=(CACHE_BYTES/32)*32;i<CACHE_BYTES;i++){
        char chunk[65];memset(chunk,'0',64);chunk[64]='\0';chunk[0]=text[start+2*i];chunk[1]=text[start+2*i+1];unsigned char h[32];if(!unhex(chunk,h))return false;b[i]=h[0];
    }
    digest(b,CACHE_BYTES-32,got);
    if(memcmp(b,"A11CAC01",8)||get32(b+8)!=r->n||get32(b+12)!=r->number||get64(b+16)!=r->quota||memcmp(got,b+CACHE_BYTES-32,32)||memcmp(b+96,r->chain,32))return false;
    Run x=*r;x.seq=get64(b+24);x.code_end=get64(b+32);x.unit_end=get64(b+40);x.journal_end=get64(b+48);x.last_start=get64(b+56);memcpy(x.chain,b+64,32);
    if(x.seq>(uint64_t)INT64_MAX/USIZE || x.unit_end!=x.seq*USIZE || x.code_end%CSIZE ||
       x.unit_end>file_size(r->units)||x.code_end>file_size(r->codes)||x.journal_end>file_size(r->journal))return false;
    U128 positives=0;
    for(unsigned i=0;i<NUNITS;i++){
        x.latest[i]=get64(b+128+8*i);
        if(i>=r->number){if(x.latest[i]!=UINT64_MAX)return false;continue;}
        if(!decode_unit(b+176+USIZE*i,&x.work[i])||x.work[i].n!=r->n||x.work[i].root_weight!=2*i+1)return false;
        if(x.latest[i]!=UINT64_MAX){
            unsigned char ub[USIZE];
            if(x.latest[i]%USIZE || x.latest[i]>=x.unit_end || !read_at(r->units,ub,USIZE,x.latest[i]) || memcmp(ub,b+176+USIZE*i,USIZE))return false;
        }else{
            unsigned char ub[USIZE];encode_unit(&r->work[i],ub);if(memcmp(ub,b+176+USIZE*i,USIZE))return false;
        }
        positives=add128(positives,x.work[i].count[ISO]);
    }
    if(positives!=x.code_end/CSIZE)return false;
    if(x.seq){
        if(x.journal_end<=x.last_start||x.journal_end-x.last_start>=JOURNAL_MAX)return false;
        size_t len=(size_t)(x.journal_end-x.last_start);char line[JOURNAL_MAX];
        if(!read_at(r->journal,line,len,x.last_start)||line[len-1]!='\n')return false;
        line[len-1]='\0';char *last=strrchr(line,'\t');unsigned char h[32];
        if(!last||!unhex(last+1,h)||memcmp(h,x.chain,32))return false;
        digest(line,(size_t)(last-line)+1,h);if(memcmp(h,x.chain,32))return false;
    }else if(x.code_end||x.unit_end||x.journal_end||x.last_start||memcmp(x.chain,r->chain,32))return false;
    cache_text(&x,normalized);if(strcmp(normalized,text))return false;
    *r=x;return true;
}
/* Read-only scan first. Recovery trims ONLY bytes outside the valid commit prefix. */
static void literal(char **p,const char *expected)
{
    size_t n=strlen(expected);
    if(strncmp(*p,expected,n)){errno=0;die("plan grammar");}
    *p+=n;
}
static uint64_t plan_number(char **p,uint64_t low,uint64_t high)
{
    char text[21];unsigned n=0;
    while(**p>='0' && **p<='9'){
        if(n>=20){errno=0;die("plan integer width");}
        text[n++]=*(*p)++;
    }
    text[n]='\0';return number(text,low,high);
}
static void load_run(Run *r,const char *root,bool writable,bool full)
{
    verify_guard();
    memset(r,0,sizeof *r);r->dir=open(root,O_RDONLY|O_DIRECTORY|O_NOFOLLOW|O_CLOEXEC);
    if(r->dir<0 || flock(r->dir,((writable||!full)?LOCK_EX:LOCK_SH)|LOCK_NB))die("exclusive/shared run lock");
    int pf=open_file(r->dir,"plan.json",O_RDONLY);char p[256];uint64_t size=file_size(pf);
    if(size>=sizeof p || !read_at(pf,p,(size_t)size,0))die("read plan");
    p[size]='\0';close(pf);
    char *cursor=p;literal(&cursor,"{\"schema\":1,\"n\":");
    unsigned n=(unsigned)plan_number(&cursor,1,NMAX);
    literal(&cursor,",\"quota_bytes\":");uint64_t quota=plan_number(&cursor,1048576,(uint64_t)INT64_MAX);
    literal(&cursor,",\"units\":");unsigned units=(unsigned)plan_number(&cursor,1,NUNITS);
    literal(&cursor,",\"unit_bytes\":512,\"code_bytes\":128}\n");
    if(*cursor || units!=(n+1)/2){errno=0;die("invalid plan");}
    r->n=n;r->number=units;r->quota=quota;plan_text(r);binding(r->bind);
    read_exact_text(r->dir,"plan.json",r->plan);read_exact_text(r->dir,"bind.json",r->bind);initial_units(r);
    r->codes=open_file(r->dir,"codes.bin",writable?O_RDWR:O_RDONLY);
    r->units=open_file(r->dir,"units.bin",writable?O_RDWR:O_RDONLY);
    r->journal=open_file(r->dir,"journal.tsv",writable?O_RDWR:O_RDONLY);
    if(writable && read_cache(r)){
        if(lseek(r->journal,(off_t)r->journal_end,SEEK_SET)<0)die("cache journal offset");
    }
    FILE *f=fdopen(dup(r->journal),"r");if(!f)die("journal stream");
    char line[JOURNAL_MAX];uint64_t offset=r->journal_end;
    while(fgets(line,sizeof line,f)){
        verify_guard();
        size_t len=strlen(line);
        if(!len || line[len-1]!='\n'){
            if(!feof(f)){errno=0;die("overlong journal row");}break;
        }
        char original[JOURNAL_MAX];memcpy(original,line,len+1);
        line[len-1]='\0';char *fields[9],*save=NULL;unsigned nf=0;
        for(char *v=strtok_r(line,"\t",&save);v && nf<9;v=strtok_r(NULL,"\t",&save))fields[nf++]=v;
        if(nf!=8){errno=0;die("malformed committed journal row");}
        uint64_t seq=number(fields[0],1,UINT64_MAX),uid64=number(fields[1],0,r->number-1),uo=number(fields[2],0,(uint64_t)INT64_MAX),ce=number(fields[3],0,(uint64_t)INT64_MAX);
        unsigned uid=(unsigned)uid64;unsigned char ch[32],uh[32],prev[32],rh[32];
        if(!unhex(fields[4],ch)||!unhex(fields[5],uh)||!unhex(fields[6],prev)||!unhex(fields[7],rh))fail("journal digest grammar");
        char prefix[JOURNAL_MAX];int z=snprintf(prefix,sizeof prefix,"%" PRIu64 "\t%u\t%" PRIu64 "\t%" PRIu64 "\t%s\t%s\t%s\t",seq,uid,uo,ce,fields[4],fields[5],fields[6]);
        if(z<0||(size_t)z+65!=len||memcmp(prefix,original,(size_t)z)||memcmp(fields[7],original+z,64))fail("noncanonical journal encoding");
        unsigned char got[32];digest(prefix,(size_t)z,got);
        if(seq!=r->seq+1||uo!=r->unit_end||ce<r->code_end||(ce-r->code_end)%CSIZE||memcmp(prev,r->chain,32)||memcmp(got,rh,32))fail("journal chain/range mismatch");
        unsigned char ub[USIZE];Unit u;
        if(!read_at(r->units,ub,USIZE,uo)||!decode_unit(ub,&u)||u.n!=n||u.root_weight!=2*uid+1||memcmp(uh,ub+480,32))fail("committed unit snapshot");
        for(unsigned j=0;j<NCNT;j++)if(u.count[j]<r->work[uid].count[j])fail("decreasing committed counter");
        if(r->work[uid].done && !u.done)fail("completed unit reopened");
        if(u.count[ISO]-r->work[uid].count[ISO]!=(ce-r->code_end)/CSIZE)fail("positive count/range mismatch");
        hash_range(r->codes,r->code_end,ce,got);if(memcmp(got,ch,32))fail("committed positive range hash");
        if(full)for(uint64_t i=r->code_end;i<ce;i+=CSIZE){unsigned char b[CSIZE];if(!read_at(r->codes,b,CSIZE,i))die("read positive");validate_positive(b,n,uid,true);}
        r->latest[uid]=uo;r->last_start=offset;
        r->work[uid]=u;r->seq=seq;r->code_end=ce;r->unit_end+=USIZE;memcpy(r->chain,rh,32);offset+=(uint64_t)len;r->journal_end=offset;
    }
    if(ferror(f))die("read journal");
    fclose(f);
    verify_guard();
    if(writable){
        if(ftruncate(r->codes,(off_t)r->code_end)||ftruncate(r->units,(off_t)r->unit_end)||ftruncate(r->journal,(off_t)r->journal_end))die("trim uncommitted tails");
        /* A visible complete row may have survived process death BEFORE its
         * fsync. Persist payload/truncations, then journal, even if no further
         * commit is needed, before publishing any derived cache or result. */
        if(isfault("RECOVER_FSYNC")){errno=EIO;die("recovered prefix fsync");}
        if(fsync(r->codes)||fsync(r->units)||fsync(r->journal))die("recovered prefix fsync");
        if(lseek(r->codes,0,SEEK_END)<0||lseek(r->units,0,SEEK_END)<0||lseek(r->journal,0,SEEK_END)<0)die("append offsets");
    }else if(file_size(r->codes)!=r->code_end||file_size(r->units)!=r->unit_end||file_size(r->journal)!=r->journal_end){errno=0;die("uncommitted tails: next invocation must recover first");}
}
static void close_run(Run *r)
{close(r->codes);close(r->units);close(r->journal);close(r->dir);}
/* Re-read authenticated journal ranges under the held exclusive audit lock.
 * Only selected records need expensive validation; their owner is the journal
 * uid, never the uid asserted by the record itself. No per-record index file. */
static void verify_records(Run *r,uint64_t cursor,uint64_t count)
{
    verify_guard();
    if(!count)return;
    if(lseek(r->journal,0,SEEK_SET)<0)die("verification journal rewind");
    FILE *f=fdopen(dup(r->journal),"r");if(!f)die("verification native journal stream");
    uint64_t begin=cursor*CSIZE,end=(cursor+count)*CSIZE,start=0,checked=0;
    char line[JOURNAL_MAX];
    while(start<end && fgets(line,sizeof line,f)){
        verify_guard();
        char *save=NULL,*seq=strtok_r(line,"\t",&save),*id=strtok_r(NULL,"\t",&save);
        char *uo=strtok_r(NULL,"\t",&save),*ce=strtok_r(NULL,"\t",&save);
        if(!seq||!id||!uo||!ce)fail("verification native range grammar");
        unsigned uid=(unsigned)number(id,0,r->number-1);
        uint64_t stop=number(ce,start,r->code_end);
        for(uint64_t pos=start>begin?start:begin;pos<stop && pos<end;pos+=CSIZE){
            unsigned char record[CSIZE];
            if(!read_at(r->codes,record,CSIZE,pos))die("verification record read");
            validate_positive(record,r->n,uid,true);checked++;
        }
        start=stop;
    }
    if(ferror(f))die("verification native journal read");
    fclose(f);if(checked!=count)fail("verification native range coverage");
    verify_guard();
}
/* Bounded positive audit. The native journal is rehashed; graph/witness work
 * resumes at the sequential range recorded in ONE auxiliary audit.tsv file.
 * Default verify (without MAX_RECORDS) remains a read-only complete audit.
 */
static void verify_chunk(const char *root,uint64_t maximum)
{
    Run r;verification_active=true;work_deadline=clock_now()+3500;load_run(&r,root,false,false);
    char result[2048];summary(&r,result);
    if(!strstr(result,"\"COMPLETE\"")){errno=0;die("chunked audit requires completed native enumeration");}
    read_exact_text(r.dir,"result.json",result);
    uint64_t total=r.code_end/CSIZE,cursor=0,valid=0;char generation[65];hex(r.chain,generation);
    unsigned char chain[32];char seed[1024];int seed_len=snprintf(seed,sizeof seed,"A110861 verification\n%s%s%s",r.plan,r.bind,generation);
    if(seed_len<0||(size_t)seed_len>=sizeof seed)fail("verification seed width");
    digest(seed,(size_t)seed_len,chain);
    int fd=open_file(r.dir,"audit.tsv",O_RDWR|O_CREAT);FILE *stream=fdopen(dup(fd),"r");
    if(!stream)die("verification journal stream");
    char line[JOURNAL_MAX];
    while(fgets(line,sizeof line,stream)){
        verify_guard();
        size_t len=strlen(line);
        if(!len||line[len-1]!='\n'){if(!feof(stream))fail("overlong verification receipt");break;}
        char original[JOURNAL_MAX];memcpy(original,line,len+1);line[len-1]='\0';
        char *fields[7],*save=NULL;unsigned nf=0;
        for(char *v=strtok_r(line,"\t",&save);v && nf<7;v=strtok_r(NULL,"\t",&save))fields[nf++]=v;
        if(nf!=6)fail("verification receipt grammar");
        uint64_t first=number(fields[0],0,total),count=number(fields[1],1,total),all=number(fields[2],0,total);
        unsigned char prev[32],h[32],computed[32];
        if(first!=cursor||all!=total||count>total-cursor||strcmp(fields[3],generation)||!unhex(fields[4],prev)||!unhex(fields[5],h)||memcmp(prev,chain,32))fail("verification range/binding mismatch");
        char prefix[JOURNAL_MAX];int z=snprintf(prefix,sizeof prefix,"%" PRIu64 "\t%" PRIu64 "\t%" PRIu64 "\t%s\t%s\t",first,count,total,generation,fields[4]);
        if(z<0||(size_t)z+65!=len||memcmp(prefix,original,(size_t)z)||memcmp(fields[5],original+z,64))fail("noncanonical verification receipt");
        digest(prefix,(size_t)z,computed);if(memcmp(computed,h,32))fail("verification receipt hash");
        cursor+=count;valid+=(uint64_t)len;memcpy(chain,h,32);
    }
    if(ferror(stream))die("read verification receipt");
    fclose(stream);
    verify_guard();
    if(ftruncate(fd,(off_t)valid)||lseek(fd,0,SEEK_END)<0)die("trim uncommitted verification receipt");
    uint64_t count=total-cursor<maximum?total-cursor:maximum;
    verify_records(&r,cursor,count);
    if(count){
        char previous[65],row[65];unsigned char h[32];hex(chain,previous);
        int z=snprintf(line,sizeof line,"%" PRIu64 "\t%" PRIu64 "\t%" PRIu64 "\t%s\t%s\t",cursor,count,total,generation,previous);
        if(z<0||(size_t)z+65>=sizeof line)fail("verification row width");
        digest(line,(size_t)z,h);hex(h,row);
        memcpy(line+z,row,64);line[z+64]='\n';size_t len=(size_t)z+65;
        U128 used=(U128)r.code_end+r.unit_end+r.journal_end+valid+len+32768;
        if(used>r.quota){errno=ENOSPC;die("verification storage quota");}
        /* Final cancellation boundary. Once admitted, finish this receipt's
         * append+fsync transaction; a later signal cannot revoke its coverage. */
        verify_guard();verification_active=false;
        if(isfault("CRASH_AUDIT")){if(!write_all(fd,line,len/2)||fsync(fd))die("verification fault injection");_exit(93);}
        if(!write_all(fd,line,len))die("verification receipt append");
        audit_sync(fd,"verification receipt fsync");
        cursor+=count;
    }
    audit_sync(fd,"verification receipt durability");
    audit_sync(r.dir,"verification receipt directory durability");
    close(fd);
    verify_guard();
    printf("{\"verification\":\"%s\",\"n\":%u,\"verified_records\":%" PRIu64 ",\"total_records\":%" PRIu64 ",\"journal_chain\":\"%s\",\"step_limit_seconds\":%u}\n",cursor==total?"COMPLETE":"INCOMPLETE",r.n,cursor,total,generation,step_seconds);
    close_run(&r);
}
static void summary(Run *r,char out[2048])
{
    U128 totals[NCNT]={0};bool complete=true;char b[NCNT+1][40];
    for(unsigned i=0;i<r->number;i++){
        if(!r->work[i].done)complete=false;
        for(unsigned j=0;j<NCNT;j++)totals[j]=add128(totals[j],r->work[i].count[j]);
    }
    U128 expected=gaussian(r->n);
    if(totals[MASS]>expected || (complete && totals[MASS]!=expected)){errno=0;die("ambient Gaussian mass mismatch");}
    for(unsigned j=0;j<NCNT;j++)decimal(totals[j],b[j]);
    decimal(expected,b[NCNT]);
    int z=snprintf(out,2048,"{\"status\":\"%s\",\"n\":%u,\"tried\":\"%s\",\"accepted\":\"%s\",\"ambient\":\"%s\",\"self_dual\":\"%s\",\"formally_self_dual\":\"%s\",\"a\":\"%s\",\"mass\":\"%s\",\"backend_calls_completed\":\"%s\",\"expected_mass\":\"%s\",\"commits\":%" PRIu64 ",\"eta\":null}\n",complete?"COMPLETE":"INCOMPLETE",r->n,b[TRIED],b[ACCEPTED],b[AMBIENT],b[SD],b[FSD],b[ISO],b[MASS],b[CALLS],b[NCNT],r->seq);
    if(z<0||z>=2048)die("summary width");
}
static void commit(Run *r,unsigned uid,const Unit *u,int fd)
{
    uint64_t bytes=file_size(fd);if(bytes<USIZE||bytes>USIZE+BATCH*CSIZE||(bytes-USIZE)%CSIZE)fail("worker payload length");
    uint64_t delta=bytes-USIZE;
    if(u->count[ISO]<r->work[uid].count[ISO]||u->count[ISO]-r->work[uid].count[ISO]!=delta/CSIZE)fail("worker positive accounting");
    U128 usage=(U128)r->code_end+r->unit_end+r->journal_end;
    if(usage>r->quota){errno=ENOSPC;die("configured cumulative storage quota");}
    uint64_t need=(uint64_t)usage;
    if(delta>r->quota-need || USIZE+JOURNAL_MAX+32768>r->quota-need-delta){errno=ENOSPC;die("configured cumulative storage quota");}
    unsigned char b[CSIZE];
    for(uint64_t pos=USIZE;pos<bytes;pos+=CSIZE){
        if(!read_at(fd,b,CSIZE,pos))die("worker positive read");
        validate_positive(b,r->n,uid,false);
        if(!write_all(r->codes,b,CSIZE))die("positive append");
    }
    if(fsync(r->codes))die("positive fsync");
    if(isfault("CRASH_CODES"))_exit(90);
    unsigned char ub[USIZE];encode_unit(u,ub);
    if(!write_all(r->units,ub,USIZE)||fsync(r->units))die("unit snapshot append/fsync");
    if(isfault("CRASH_UNITS"))_exit(91);
    unsigned char ch[32],rh[32];char codes[65],unit[65],previous[65],row[65],line[JOURNAL_MAX];
    hash_range(r->codes,r->code_end,r->code_end+delta,ch);hex(ch,codes);hex(ub+480,unit);hex(r->chain,previous);
    int z=snprintf(line,sizeof line,"%" PRIu64 "\t%u\t%" PRIu64 "\t%" PRIu64 "\t%s\t%s\t%s\t",r->seq+1,uid,r->unit_end,r->code_end+delta,codes,unit,previous);
    if(z<0||(size_t)z+66>sizeof line)fail("journal row width");
    digest(line,(size_t)z,rh);hex(rh,row);
    memcpy(line+z,row,64);line[z+64]='\n';
    if(!write_all(r->journal,line,(size_t)z+65))die("journal append");
    if(isfault("CRASH_PREFSYNC"))_exit(94);
    if(fsync(r->journal))die("journal fsync");
    if(isfault("CRASH_JOURNAL"))_exit(92);
    r->last_start=r->journal_end;r->latest[uid]=r->unit_end;
    r->seq++;r->unit_end+=USIZE;r->code_end+=delta;r->journal_end+=(uint64_t)z+65;r->work[uid]=*u;memcpy(r->chain,rh,32);
}
static void worker(Unit u,unsigned uid,int fd,uint64_t steps,double deadline)
{
#if !ASAN_BUILD
    struct rlimit limit={UINT64_C(805306368),UINT64_C(805306368)};
    if(setrlimit(RLIMIT_AS,&limit))_exit(80);
#endif
    Canon frames[NMAX+1];memset(frames,0,sizeof frames);io_failed=false;
    if(lseek(fd,USIZE,SEEK_SET)<0)_exit(81);
    work_deadline=deadline;unsigned status=0;double start=clock_now();
    for(uint64_t i=0;i<steps && !u.done;i++){
        if(stopping||clock_now()>=deadline||clock_now()-start>=0.5)break;
        step_deadline=fmin(deadline,clock_now()+step_seconds);
        if(!step(&u,frames,uid,fd)){
            if(io_failed || (!backend.timed && !backend.step_timeout))status=83;
            else if(backend.step_timeout)status=85;
            else if(!stopping)status=86;
            break;
        }
    }
    unsigned char b[USIZE];encode_unit(&u,b);
    if(lseek(fd,0,SEEK_SET)<0||!write_all(fd,b,USIZE))_exit(82);
    _exit((int)status);
}
static void next_run(const char *root,unsigned seconds,unsigned workers,uint64_t maxsteps)
{
    double start=clock_now(),deadline=start+seconds;Run r;load_run(&r,root,true,false);
    uint64_t batches=0,issued=0;bool failed=false,deadline_cut=false;unsigned cursor=0;double last_report=start;
    const char *failure="WORKER_ERROR";
    for(;;){
        bool complete=true;for(unsigned i=0;i<r.number;i++)if(!r.work[i].done)complete=false;
        if(complete||stopping||clock_now()>=deadline-0.05||issued>=maxsteps)break;
        struct {pid_t pid;FILE *file;unsigned uid;bool finished;double started;} jobs[4];unsigned launched=0,selected=0;
        unsigned available=0;for(unsigned i=0;i<r.number;i++)if(!r.work[i].done)available++;
        unsigned slots=available<workers?available:workers;
        uint64_t share=(maxsteps-issued+slots-1)/slots;
        if(share>BATCH)share=BATCH;
        for(unsigned i=0;i<r.number && launched<workers && issued<maxsteps;i++){
            unsigned uid=(cursor+i)%r.number;if(r.work[uid].done || (selected&(1u<<uid)))continue;selected|=1u<<uid;
            /* MAX_STEPS bounds allocated work, including unused reservations.
             * Split a small budget across available workers before charging. */
            uint64_t steps=maxsteps-issued>share?share:maxsteps-issued;
            FILE *f=tmpfile();if(!f)die("unlinked worker temporary");int fd=fileno(f);pid_t owner=getpid(),pid=fork();
            if(pid<0)die("fork worker");
            if(pid==0){
                child_process=true;
                if(prctl(PR_SET_PDEATHSIG,SIGKILL)||getppid()!=owner)_exit(84);
                worker(r.work[uid],uid,fd,steps,deadline);
            }
            child_pids[launched]=pid;
            jobs[launched].pid=pid;jobs[launched].file=f;jobs[launched].uid=uid;jobs[launched].finished=false;jobs[launched].started=clock_now();launched++;issued+=steps;
        }
        cursor=(cursor+1)%r.number;unsigned remaining=launched;
        while(remaining){
            for(unsigned i=0;i<launched;i++)if(!jobs[i].finished){
                int status=0;pid_t got=waitpid(jobs[i].pid,&status,WNOHANG);
                if(got<0&&errno==EINTR)continue;
                if(got<0)die("waitpid");
                if(got==0){
                    if(clock_now()>fmin(deadline+2,jobs[i].started+step_seconds+2.5)){kill(jobs[i].pid,SIGKILL);failed=true;}
                    continue;
                }
                jobs[i].finished=true;child_pids[i]=0;remaining--;
                if(!WIFEXITED(status)||(WEXITSTATUS(status)!=0 && WEXITSTATUS(status)!=86)){
                    failed=true;if(WIFEXITED(status)&&WEXITSTATUS(status)==85)failure="STEP_TIMEOUT";
                }
                else{
                    if(WEXITSTATUS(status)==86)deadline_cut=true;
                    unsigned char b[USIZE];Unit u;int fd=fileno(jobs[i].file);
                    if(!read_at(fd,b,USIZE,0)||!decode_unit(b,&u)||u.n!=r.n||u.root_weight!=2*jobs[i].uid+1)fail("worker snapshot");
                    unsigned char before[USIZE];encode_unit(&r.work[jobs[i].uid],before);
                    if(memcmp(before,b,USIZE)){commit(&r,jobs[i].uid,&u,fd);batches++;}
                    else if(file_size(fd)!=USIZE)fail("unchanged worker has positive payload");
                }
                fclose(jobs[i].file);
            }
            if(remaining){struct timespec pause={0,1000000};nanosleep(&pause,NULL);}
        }
        save_cache(&r);
        if(failed||deadline_cut)break;
        if(clock_now()-last_report>=1.0){
            char state[2048];summary(&r,state);
            fprintf(stderr,"next_unit=%u next_level=%u workers=%u batches=%" PRIu64 " elapsed=%.0fs %s",cursor,r.n+r.work[cursor].depth,workers,batches,clock_now()-start,state);
            last_report=clock_now();
        }
    }
    char state[2048];summary(&r,state);save_cache(&r);
    if(!failed && strstr(state,"\"COMPLETE\""))atomic_text(&r,"result.json","result.new",state,true);
    fprintf(stderr,"n=%u stop=%s elapsed=%.0fs committed_batches=%" PRIu64 " step_limit=%us ETA=UNKNOWN\n",r.n,failed?failure:stopping?"SIGNAL":strstr(state,"\"COMPLETE\"")?"COMPLETE":deadline_cut?(batches?"DEADLINE_CUT":"DEADLINE_CUT_NO_PROGRESS"):"LIMIT",clock_now()-start,batches,step_seconds);
    fputs(state,stdout);close_run(&r);if(failed)exit(2);
}
static void init_run(const char *root,unsigned n,uint64_t quota)
{
    if(mkdir(root,0700))die("initialize requires a new directory (no-clobber)");
    Run r;memset(&r,0,sizeof r);r.n=n;r.number=(n+1)/2;r.quota=quota;
    r.dir=open(root,O_RDONLY|O_DIRECTORY|O_NOFOLLOW|O_CLOEXEC);if(r.dir<0||flock(r.dir,LOCK_EX|LOCK_NB))die("new run lock");
    int parent=openat(r.dir,"..",O_RDONLY|O_DIRECTORY|O_CLOEXEC);
    if(parent<0||fsync(parent))die("new run parent directory fsync");
    close(parent);
    plan_text(&r);binding(r.bind);create_text(r.dir,"plan.json",r.plan);create_text(r.dir,"bind.json",r.bind);
    r.codes=open_file(r.dir,"codes.bin",O_RDWR|O_CREAT|O_EXCL);r.units=open_file(r.dir,"units.bin",O_RDWR|O_CREAT|O_EXCL);r.journal=open_file(r.dir,"journal.tsv",O_RDWR|O_CREAT|O_EXCL);
    if(fsync(r.codes)||fsync(r.units)||fsync(r.journal)||fsync(r.dir))die("initialize fsync");
    initial_units(&r);save_cache(&r);close_run(&r);
}
static void audit(unsigned n)
{
    Run r;memset(&r,0,sizeof r);r.n=n;r.number=(n+1)/2;initial_units(&r);audit_stream=stdout;
    work_deadline=clock_now()+30;
    for(unsigned i=0;i<r.number;i++){
        Canon frames[NMAX+1];memset(frames,0,sizeof frames);
        while(!r.work[i].done)if(!step(&r.work[i],frames,i,-1)){errno=0;die("audit interrupted/backend error");}
    }
    audit_stream=NULL;char state[2048];summary(&r,state);fputs(state,stdout);
}
static void classify_command(unsigned n,char **args)
{
    uint32_t rows[NMAX];for(unsigned i=0;i<n;i++)rows[i]=(uint32_t)number(args[i],1,(1u<<(2*n))-1);
    Unit u;memset(&u,0,sizeof u);u.n=n;Canon c;unsigned type;
    work_deadline=clock_now()+30;audit_stream=stdout;
    if(!canonical(rows,n,2*n,false,&c,&u)||!classify(rows,n,&c,&u,0,-1,&type)){errno=0;die("classify requires a full-rank even all-one code; backend must succeed");}
}
static void bounds_command(void)
{
    U128 mass=gaussian(NMAX),trials=mul128(mul128(NMAX+1,1u<<(NMAX-1)),mass),fac=factorial(LMAX);
    unsigned mb=0,tb=0;for(U128 x=mass;x;x>>=1)mb++;for(U128 x=trials;x;x>>=1)tb++;
    if(mb!=102||tb!=116){errno=0;die("numeric bound regression");}
    unsigned char encoded[USIZE];Unit u,decoded;memset(&u,0,sizeof u);u.n=NMAX;u.root_weight=1;u.count[TRIED]=trials;u.count[MASS]=mass;
    encode_unit(&u,encoded);if(!decode_unit(encoded,&decoded)||decoded.count[TRIED]!=trials||decoded.count[MASS]!=mass)fail("numeric serialization bound regression");
    unsigned char wide[16];put128(wide,~(U128)0);if(get128(wide)!=~(U128)0)fail("U128 serialization");
    char a[40],b[40],c[40];
    printf("{\"n_max\":11,\"mass\":\"%s\",\"mass_bits\":%u,\"trial_bound\":\"%s\",\"trial_bits\":%u,\"factorial_22\":\"%s\",\"graph_vertices\":2069,\"dense_graph_bytes_each\":546216,\"wide_serialization\":true}\n",decimal(mass,a),mb,decimal(trials,b),tb,decimal(fac,c));
}
int main(int argc,char **argv)
{
    _Static_assert(sizeof(uint32_t)==4 && sizeof(U128)==16,"required integer widths");
    _Static_assert(sizeof(off_t)>=8,"64-bit file offsets required");
    /* Explicit persistent POSIX dispositions, independent of feature-macro
     * dependent signal() semantics. Block both cancellation signals while the
     * minimal handler runs; later deliveries continue to set the same flag. */
    struct sigaction stop={0},ignore={0};
    stop.sa_handler=signal_stop;stop.sa_flags=SA_RESTART;
    ignore.sa_handler=SIG_IGN;
    if(sigemptyset(&stop.sa_mask)||sigaddset(&stop.sa_mask,SIGINT)||
       sigaddset(&stop.sa_mask,SIGTERM)||sigemptyset(&ignore.sa_mask)||
       sigaction(SIGINT,&stop,NULL)||sigaction(SIGTERM,&stop,NULL)||
       sigaction(SIGPIPE,&ignore,NULL))die("install signal dispositions");
    if(atexit(reap_children))die("register child cleanup");
#if !ASAN_BUILD
    /* Sum of address-space ceilings: 256 MiB + 4*768 MiB = 3.25 GiB.
     * A worker may raise its inherited soft limit only up to the hard limit.
     * ASan reserves a large virtual shadow and is measured separately.
     */
    struct rlimit memory_limit={UINT64_C(268435456),UINT64_C(805306368)};
    if(setrlimit(RLIMIT_AS,&memory_limit))die("coordinator memory ceiling");
#endif
    fault=getenv("A110861_FAULT");
    if(fault && !isfault("SHORT")&&!isfault("IOERROR")&&!isfault("BACKEND")&&!isfault("CRASH_CODES")&&!isfault("CRASH_UNITS")&&!isfault("CRASH_JOURNAL")&&!isfault("CRASH_AUDIT")&&!isfault("CRASH_PREFSYNC")&&!isfault("RECOVER_FSYNC")&&!isfault("DEADLINE")&&!isfault("STEP_TIMEOUT")){errno=0;die("unknown fault-injection request");}
    const char *step_config=getenv("A110861_STEP_SECONDS");
    if(step_config)step_seconds=(unsigned)number(step_config,1,3500);
    if(argc==2 && strcmp(argv[1],"bounds")==0){bounds_command();return 0;}
    if(argc==5 && strcmp(argv[1],"init")==0){init_run(argv[2],(unsigned)number(argv[3],1,NMAX),number(argv[4],1048576,(uint64_t)INT64_MAX));return 0;}
    if(argc==6 && strcmp(argv[1],"next")==0){next_run(argv[2],(unsigned)number(argv[3],1,3500),(unsigned)number(argv[4],1,4),number(argv[5],1,UINT64_C(1000000000000)));return 0;}
    if(argc==4 && strcmp(argv[1],"verify")==0){verify_chunk(argv[2],number(argv[3],1,UINT64_C(1000000000000)));return 0;}
    if(argc==3 && strcmp(argv[1],"verify")==0){
        Run r;verification_active=true;work_deadline=clock_now()+3500;load_run(&r,argv[2],false,true);char state[2048];summary(&r,state);
        struct stat st;
        if(strstr(state,"\"COMPLETE\""))read_exact_text(r.dir,"result.json",state);
        else if(fstatat(r.dir,"result.json",&st,AT_SYMLINK_NOFOLLOW)==0){errno=0;die("incomplete run has a result file");}
        else if(errno!=ENOENT)die("result stat");
        verify_guard();
        fputs(state,stdout);close_run(&r);return 0;
    }
    if(argc==3 && strcmp(argv[1],"audit")==0){audit((unsigned)number(argv[2],1,4));return 0;}
    if(argc>=3 && strcmp(argv[1],"classify")==0){unsigned n=(unsigned)number(argv[2],1,NMAX);if(argc!=(int)n+3){errno=0;die("classify requires exactly n row masks");}classify_command(n,argv+3);return 0;}
    fprintf(stderr,"Usage:\n  a110861 init NEW_ROOT N QUOTA_BYTES\n  a110861 next ROOT SECONDS WORKERS MAX_STEPS\n  a110861 verify ROOT [MAX_RECORDS]\n  a110861 audit N  (1..4, definition-oracle export)\n  a110861 classify N ROW_MASK...  (fixed-input diagnostic)\n  a110861 bounds\nDomain: n=1..11. next: seconds 1..3500, workers 1..4, steps 1..1E12.\nMAX_STEPS caps allocated steps, including unused worker reservations.\nA110861_STEP_SECONDS=1..3500 (default30), bounded by invocation deadline.\nBoth verify modes use a cooperative 3500s budget, including rehash.\nSynchronous I/O may overrun; chunk progress requires rehash to fit.\nAn admitted audit receipt finishes durably despite later cancellation.\nChunked verify writes one consolidated audit.tsv; full verify is read-only.\n");return 2;
}
