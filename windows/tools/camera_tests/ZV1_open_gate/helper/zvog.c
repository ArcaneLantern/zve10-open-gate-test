/* SPDX-License-Identifier: GPL-3.0-only. Copyright (C) 2026 Arcane Lantern <https://github.com/ArcaneLantern> */
/*
 * zvog: the helper library of the ZV-E10 (firmware 2.03) full-sensor open-gate test kit 1 (bionz_x_map, design
 * og_zve10_v1). Based on Arcane Lantern's m3og.c (A7 III kit, a7iii-open-gate-test, m3og_v18); what changed is marked
 * "ZV-E10:" below. Removed from m3og: the TV-system pick (both 4K drives are patched at once here), the libmpr.so and
 * dmm.ko blocks, the refresh-loop and status-print switch bytes, and the levels that used them.
 *
 * How it runs (same route as the A7 III, checked statically on the ZV-E10 2.03 libJiritsu.so): the kit writes this file
 * to /tmp/jiritsu/libJit.so with the service file-write command; libJiritsu.so's adj_cmd_set_file2 then loads it with
 * dlopen, which runs the constructor below once inside the service process; the firmware calls dlclose and the kit
 * deletes the file again. Built once per level (build_zvog.sh):
 *
 *   level 1   DUMP, read-only. /proc facts, the kernel log, where av-cam sits in memory (checked against the 2.03 file),
 *             what each block of the design holds now, copies of the sensor, timing and front-end tables, and the
 *             camera core's own log lines.
 *   level 11  TEST 1. Timing only: the sensor timing rows of the two 4K drives (slot 16 = 4K 23.98p, slot 17 = 4K 25p,
 *             in the NTSC and the PAL ROM table and in the runtime table) at 1896 line pairs with the line time cut
 *             8 %: H 791 / 758 instead of 862 / 827. The frame time stays the stock one. Nothing else.
 *   level 12  TEST 2. Test 1 plus 312 more sensor rows (window 186 + 3708 instead of 342 + 3396), the active height 3688
 *             in the size row and the runtime table, every 4K line count of the front end's lists + 312, its output
 *             size, its drive table's height words, and both camera-core records (+312 rule): 1.092 squeeze into
 *             3840 x 2160.
 *   level 13  TEST 3. Timing only for the full height: 2052 line pairs, H 730 / 701 (15 % shorter line time).
 *   level 14  TEST 4. Test 3 plus the whole sensor height: window 30 + 4020, active 4000, everything + 624: 1.185 squeeze.
 *   level 31  PUT BACK. Writes the 2.03 bytes back wherever a test changed them.
 *
 * Memory: av-cam.bin runs from RAM at physical = link address - 0x60000000; its LIRO image starts at 0x035C6000 and the
 * reservation 0x02E68000 + 0x1A5E000 ends where av-cam's data ends (kemco memory map of the ZV-E10 2.03, the same as
 * the A7 III's). It is read and written with pread/pwrite on /dev/mem. Before anything else the LIRO header and three
 * code ranges must equal the 2.03 file, or nothing is written. The first 64 KB of the image are reported only.
 *
 * A write level writes only bytes of its blocks, only where the 2.03 values and the target differ, only if every byte
 * of every block holds the 2.03 byte or the target byte (put back: or any test's byte). Each run of bytes is read back;
 * on any mismatch every byte written is put back. A restart undoes everything: av-cam is loaded again at start-up.
 *
 * It writes ONE file: /tmp_network/zvog_result.txt (a RAM tmpfs in service mode), or if that cannot be created,
 * /tmp/jiritsu/zvog_result.txt. If either already exists it does nothing at all. No other file is written, no ioctl,
 * no mmap, no process, no library call (the library has no imports).
 */
typedef unsigned char u8;
typedef unsigned short u16;
typedef unsigned int u32;
typedef unsigned long long u64;

#ifndef LEVEL
#define LEVEL 1
#endif
#if LEVEL != 1 && !(LEVEL >= 11 && LEVEL <= 14) && LEVEL != 31
#error "LEVEL must be 1, 11 to 14 or 31"
#endif
#if LEVEL >= 11 && LEVEL <= 14
#define TEST_IDX (LEVEL - 11)
#endif
#define WRITES (LEVEL != 1)

struct ident { const char *name; u32 va; u32 len; u8 sha[32]; };
/* poff[n]: where in PATCHES the bytes of test n+1 that differ from stock start; npatch[n] triplets {offset low,
 * offset high, value} */
struct block { const char *name; u32 va; u32 len; const u8 *stock; u16 poff[4]; u16 npatch[4]; };
struct range { const char *name; u32 va; u32 len; };
#include "zvog_design.h"

#if N_STEPS != 4
#error "the state names below are for four tests"
#endif

#define VERSION "zvog_v1"
#define KLOG_PHYS 0x035A5000u
#define KLOG_LEN 0x20000u
#define RESULT_CAP (900u * 1024u)        /* /tmp_network is a 1024 KB tmpfs: the log copies stop here */
#define FILE_CAP (64 * 1024)

/* ------------------------------------------------------------------ system calls (ARM EABI, ARM state) */

#define NR_read 3
#define NR_write 4
#define NR_open 5
#define NR_close 6
#define NR_getpid 20
#define NR_fsync 118
#define NR_pread64 180
#define NR_pwrite64 181
#define NR_geteuid32 201
#define O_RDONLY 0
#define O_WRONLY 1
#define O_RDWR 2
#define O_CREAT 0x40
#define O_EXCL 0x80
#define EEXIST 17

/* always inlined: each system call keeps its own "mov r7, #n ; svc 0", which emu_zvog.py's audit reads */
static inline __attribute__((always_inline)) long sc6(long n, long a, long b, long c, long d, long e, long f)
{
    register long r0 __asm__("r0") = a;
    register long r1 __asm__("r1") = b;
    register long r2 __asm__("r2") = c;
    register long r3 __asm__("r3") = d;
    register long r4 __asm__("r4") = e;
    register long r5 __asm__("r5") = f;
    register long r7 __asm__("r7") = n;
    __asm__ volatile("svc 0" : "+r"(r0) : "r"(r1), "r"(r2), "r"(r3), "r"(r4), "r"(r5), "r"(r7) : "memory");
    return r0;
}
#define sc3(n, a, b, c) sc6((n), (long)(a), (long)(b), (long)(c), 0, 0, 0)

static int sys_open(const char *p, int flags, int mode) { return (int)sc3(NR_open, p, flags, mode); }
static long sys_read(int fd, void *b, u32 n) { return sc3(NR_read, fd, b, n); }
static long sys_write(int fd, const void *b, u32 n) { return sc3(NR_write, fd, b, n); }
static void sys_close(int fd) { sc3(NR_close, fd, 0, 0); }
/* EABI: the 64-bit offset goes in an even register pair (r4, r5); r3 is padding */
static long sys_pread(int fd, void *b, u32 n, u32 off) { return sc6(NR_pread64, fd, (long)b, n, 0, (long)off, 0); }
#if WRITES                                   /* the read-only dump build has no write call at all */
static long sys_pwrite(int fd, const void *b, u32 n, u32 off) { return sc6(NR_pwrite64, fd, (long)b, n, 0, (long)off, 0); }
#endif

/* ------------------------------------------------------------------ small library */

__attribute__((visibility("hidden"))) void *memcpy(void *d, const void *s, unsigned n)
{
    u8 *o = d;
    const u8 *i = s;
    while (n--) *o++ = *i++;
    return d;
}
__attribute__((visibility("hidden"))) void *memset(void *d, int v, unsigned n)
{
    u8 *o = d;
    while (n--) *o++ = (u8)v;
    return d;
}
static u32 slen(const char *s) { u32 n = 0; while (s[n]) n++; return n; }
static int same(const u8 *a, const u8 *b, u32 n) { for (u32 i = 0; i < n; i++) if (a[i] != b[i]) return 0; return 1; }

/* ------------------------------------------------------------------ the result file */

static int out_fd = -1;
static u32 out_total;
static char obuf[8192];
static u32 olen;

static void flush(void)
{
    u32 off = 0;
    while (off < olen) {
        long r = sys_write(out_fd, obuf + off, olen - off);
        if (r <= 0) break;
        off += (u32)r;
    }
    out_total += olen;
    olen = 0;
}
static void put(const char *s, u32 n)
{
    while (n) {
        u32 room = sizeof obuf - olen, k = n < room ? n : room;
        memcpy(obuf + olen, s, k);
        olen += k; s += k; n -= k;
        if (olen == sizeof obuf) flush();
    }
}
static void ps(const char *s) { put(s, slen(s)); }
static const char HEX[] = "0123456789abcdef";
static void phex(u32 v, int digits)
{
    char b[10];
    b[0] = '0'; b[1] = 'x';
    for (int i = 0; i < digits; i++) b[2 + i] = HEX[(v >> (4 * (digits - 1 - i))) & 15];
    put(b, 2 + digits);
}
static void px(u32 v) { phex(v, 8); }
static void pdec(u32 v)
{
    char b[10];
    int n = 0;
    do { b[n++] = (char)('0' + v % 10); v /= 10; } while (v);
    while (n) put(&b[--n], 1);
}
static void pbytes(const u8 *b, u32 n)
{
    char t[2];
    for (u32 i = 0; i < n; i++) { t[0] = HEX[b[i] >> 4]; t[1] = HEX[b[i] & 15]; put(t, 2); }
}
static void nl(void) { put("\n", 1); }

/* ------------------------------------------------------------------ SHA-256 */

static const u32 K256[64] = {
    0x428a2f98, 0x71374491, 0xb5c0fbcf, 0xe9b5dba5, 0x3956c25b, 0x59f111f1, 0x923f82a4, 0xab1c5ed5, 0xd807aa98, 0x12835b01,
    0x243185be, 0x550c7dc3, 0x72be5d74, 0x80deb1fe, 0x9bdc06a7, 0xc19bf174, 0xe49b69c1, 0xefbe4786, 0x0fc19dc6, 0x240ca1cc,
    0x2de92c6f, 0x4a7484aa, 0x5cb0a9dc, 0x76f988da, 0x983e5152, 0xa831c66d, 0xb00327c8, 0xbf597fc7, 0xc6e00bf3, 0xd5a79147,
    0x06ca6351, 0x14292967, 0x27b70a85, 0x2e1b2138, 0x4d2c6dfc, 0x53380d13, 0x650a7354, 0x766a0abb, 0x81c2c92e, 0x92722c85,
    0xa2bfe8a1, 0xa81a664b, 0xc24b8b70, 0xc76c51a3, 0xd192e819, 0xd6990624, 0xf40e3585, 0x106aa070, 0x19a4c116, 0x1e376c08,
    0x2748774c, 0x34b0bcb5, 0x391c0cb3, 0x4ed8aa4a, 0x5b9cca4f, 0x682e6ff3, 0x748f82ee, 0x78a5636f, 0x84c87814, 0x8cc70208,
    0x90befffa, 0xa4506ceb, 0xbef9a3f7, 0xc67178f2};
struct sha { u32 h[8]; u8 buf[64]; u32 n; u32 total; };
#define ROR(x, r) (((x) >> (r)) | ((x) << (32 - (r))))
static void sha_block(struct sha *s, const u8 *p)
{
    u32 w[64], a, b, c, d, e, f, g, h;
    for (int i = 0; i < 16; i++) w[i] = (u32)p[4 * i] << 24 | (u32)p[4 * i + 1] << 16 | (u32)p[4 * i + 2] << 8 | p[4 * i + 3];
    for (int i = 16; i < 64; i++) {
        u32 s0 = ROR(w[i - 15], 7) ^ ROR(w[i - 15], 18) ^ (w[i - 15] >> 3);
        u32 s1 = ROR(w[i - 2], 17) ^ ROR(w[i - 2], 19) ^ (w[i - 2] >> 10);
        w[i] = w[i - 16] + s0 + w[i - 7] + s1;
    }
    a = s->h[0]; b = s->h[1]; c = s->h[2]; d = s->h[3]; e = s->h[4]; f = s->h[5]; g = s->h[6]; h = s->h[7];
    for (int i = 0; i < 64; i++) {
        u32 t1 = h + (ROR(e, 6) ^ ROR(e, 11) ^ ROR(e, 25)) + ((e & f) ^ (~e & g)) + K256[i] + w[i];
        u32 t2 = (ROR(a, 2) ^ ROR(a, 13) ^ ROR(a, 22)) + ((a & b) ^ (a & c) ^ (b & c));
        h = g; g = f; f = e; e = d + t1; d = c; c = b; b = a; a = t1 + t2;
    }
    s->h[0] += a; s->h[1] += b; s->h[2] += c; s->h[3] += d; s->h[4] += e; s->h[5] += f; s->h[6] += g; s->h[7] += h;
}
static void sha_init(struct sha *s)
{
    static const u32 iv[8] = {0x6a09e667, 0xbb67ae85, 0x3c6ef372, 0xa54ff53a, 0x510e527f, 0x9b05688c, 0x1f83d9ab, 0x5be0cd19};
    for (int i = 0; i < 8; i++) s->h[i] = iv[i];
    s->n = 0; s->total = 0;
}
static void sha_add(struct sha *s, const u8 *p, u32 n)
{
    s->total += n;
    while (n) {
        u32 k = 64 - s->n;
        if (k > n) k = n;
        memcpy(s->buf + s->n, p, k);
        s->n += k; p += k; n -= k;
        if (s->n == 64) { sha_block(s, s->buf); s->n = 0; }
    }
}
static void sha_end(struct sha *s, u8 out[32])
{
    u32 bits = s->total << 3, hi = s->total >> 29;
    u8 pad = 0x80, z = 0;
    sha_add(s, &pad, 1);
    while (s->n != 56) sha_add(s, &z, 1);
    u8 len[8] = {(u8)(hi >> 24), (u8)(hi >> 16), (u8)(hi >> 8), (u8)hi, (u8)(bits >> 24), (u8)(bits >> 16), (u8)(bits >> 8), (u8)bits};
    sha_add(s, len, 8);
    for (int i = 0; i < 8; i++) { out[4 * i] = (u8)(s->h[i] >> 24); out[4 * i + 1] = (u8)(s->h[i] >> 16); out[4 * i + 2] = (u8)(s->h[i] >> 8); out[4 * i + 3] = (u8)s->h[i]; }
}

/* ------------------------------------------------------------------ reading files */

static u8 fbuf[FILE_CAP];

static void dump_file(const char *path)
{
    ps("== file "); ps(path); nl();
    int fd = sys_open(path, O_RDONLY, 0);
    if (fd < 0) { ps("!! open failed "); px((u32)fd); ps("\n== end 0 bytes\n"); return; }
    u32 got = 0;
    for (;;) {
        if (got == FILE_CAP) break;
        long r = sys_read(fd, fbuf + got, FILE_CAP - got);
        if (r <= 0) break;
        got += (u32)r;
    }
    sys_close(fd);
    /* /proc/cpuinfo on ARM can carry a "Serial" line: it is not copied */
    u32 i = 0;
    while (i < got) {
        u32 j = i;
        while (j < got && fbuf[j] != '\n') j++;
        if (j - i >= 6 && fbuf[i] == 'S' && fbuf[i + 1] == 'e' && fbuf[i + 2] == 'r' && fbuf[i + 3] == 'i' && fbuf[i + 4] == 'a' && fbuf[i + 5] == 'l')
            ps("Serial\t\t: (not copied by zvog)");
        else
            put((const char *)fbuf + i, j - i);
        if (j < got) nl();
        i = j + 1;
    }
    if (got && fbuf[got - 1] != '\n') nl();
    ps("== end "); px(got); ps(" bytes"); if (got == FILE_CAP) ps(" (cut at the cap)"); nl();
}

/* ------------------------------------------------------------------ memory */

static int mem_fd = -1;
static int mem_rd(u32 phys, u8 *b, u32 n) { return sys_pread(mem_fd, b, n, phys) == (long)n; }
#if WRITES
static int mem_wr(u32 phys, const u8 *b, u32 n) { return sys_pwrite(mem_fd, b, n, phys) == (long)n; }
#endif

static u8 page[4096];

/* the first 64 KB of the image hold data that changes while the camera runs (A7 III): hashed page by page and
 * reported, never required. Up to four pages that differ are remembered for the dump. */
static u32 live_pages[4];
static int n_live;

static void image_pages(void)
{
    for (u32 k = 0; k < N_PAGES; k++) {
        struct sha s;
        u8 d[32];
        u32 va = PAGES_VA + 0x1000 * k;
        ps("page va "); px(va);
        if (!mem_rd(va - PHYS_DELTA, page, sizeof page)) { ps("  read failed (not required)\n"); continue; }
        sha_init(&s); sha_add(&s, page, sizeof page); sha_end(&s, d);
        ps(" sha256 "); pbytes(d, 32);
        if (same(d, PAGE_SHA[k], 32)) ps("  matches 2.03\n");
        else {
            ps("  differs from 2.03 (live data, not required)\n");
            if (n_live < 4) live_pages[n_live++] = va;
        }
    }
}

/* *loc: the LIRO header is where the kit expects it. Return: the location and every required code range match the
 * 2.03 file (writes are allowed only then). */
static int identity(int *loc)
{
    int ok = 1;
    u8 hdr[16];
    *loc = 0;
    ps("== identity\n");
    if (!mem_rd(AVCAM_PHYS, hdr, 16)) {
        ps("!! /dev/mem read at "); px(AVCAM_PHYS); ps(" failed\n");
        return 0;
    }
    ps("lirohdr phys "); px(AVCAM_PHYS); ps(" bytes "); pbytes(hdr, 16);
    if (same(hdr, LIROHDR, 16)) ps("  SAME as the 2.03 file\n"); else { ps("  DIFFERS from the 2.03 file\n"); ok = 0; }
    if (!ok) return 0;
    *loc = 1;
    for (int i = 0; i < N_IDENT; i++) {
        struct sha s;
        u8 d[32];
        sha_init(&s);
        int rd_ok = 1;
        for (u32 o = 0; o < IDENT[i].len; o += sizeof page) {
            u32 k = IDENT[i].len - o < sizeof page ? IDENT[i].len - o : sizeof page;
            if (!mem_rd(IDENT[i].va - PHYS_DELTA + o, page, k)) { rd_ok = 0; break; }
            sha_add(&s, page, k);
        }
        sha_end(&s, d);
        ps("range "); ps(IDENT[i].name); ps(" va "); px(IDENT[i].va); ps(" len "); px(IDENT[i].len);
        if (!rd_ok) { ps("  READ FAILED\n"); ok = 0; continue; }
        ps(" sha256 "); pbytes(d, 32);
        if (same(d, IDENT[i].sha, 32)) ps("  SAME as the 2.03 file\n"); else { ps("  DIFFERS from the 2.03 file\n"); ok = 0; }
    }
    image_pages();
    return ok;
}

/* ------------------------------------------------------------------ the blocks */

/* ZV-E10: one set of blocks for every camera (both 4K drives, both TV-system tables), so no TV-system pick */
static u32 boff[N_BLOCKS];
static u8 cur_pool[POOL_STEP];
static u8 tgt_pool[N_STEPS][POOL_STEP];
#define CUR(i) (cur_pool + boff[i])
#define TGT(n, i) (tgt_pool[n] + boff[i])
static u32 eq[N_BLOCKS];                /* bit 0: every byte is the stock byte; bit n: every byte is test n's byte */
enum { ST_STOCK, ST_T1, ST_MIXED = ST_T1 + N_STEPS, ST_OTHER, ST_UNREAD };
static const char *const STATE_NAME[] = {"STOCK", "TEST1", "TEST2", "TEST3", "TEST4", "MIXED", "OTHER", "NOT READ"};

static void take_blocks(void)
{
    u32 used = 0;
    for (int i = 0; i < N_BLOCKS; i++) {
        const struct block *b = &BLK[i];
        boff[i] = used;
        used += b->len;
        for (int n = 0; n < N_STEPS; n++) {
            memcpy(TGT(n, i), b->stock, b->len);
            for (u32 k = 0; k < b->npatch[n]; k++) {
                const u8 *p = PATCHES + b->poff[n] + 3 * k;
                TGT(n, i)[p[0] | (u32)p[1] << 8] = p[2];
            }
        }
    }
}

/* state of one block from its current bytes */
static int block_state(int i)
{
    const struct block *b = &BLK[i];
    u32 ds = 0, d[N_STEPS], other = 0;
    for (int n = 0; n < N_STEPS; n++) d[n] = 0;
    for (u32 k = 0; k < b->len; k++) {
        u8 c = CUR(i)[k];
        int known = c == b->stock[k];
        if (!known) ds++;
        for (int n = 0; n < N_STEPS; n++) {
            if (c != TGT(n, i)[k]) d[n]++; else known = 1;
        }
        if (!known) other++;
    }
    int st = ST_MIXED;
    eq[i] = ds == 0;
    for (int n = N_STEPS - 1; n >= 0; n--) if (d[n] == 0) { eq[i] |= 2u << n; st = ST_T1 + n; }
    if (ds == 0) st = ST_STOCK;
    else if (st == ST_MIXED && other) st = ST_OTHER;
    ps("block "); ps(b->name); ps(" va "); px(b->va); ps(" len "); phex(b->len, 4);
    ps(" differs from stock "); phex(ds, 4);
    for (int n = 0; n < N_STEPS; n++) { ps(" from test"); pdec((u32)n + 1); ps(" "); phex(d[n], 4); }
    ps("  "); ps(STATE_NAME[st]); nl();
    if (other) {
        u32 shown = 0;
        for (u32 k = 0; k < b->len && shown < 16; k++) {
            u8 c = CUR(i)[k];
            int known = c == b->stock[k];
            for (int n = 0; n < N_STEPS; n++) known = known || c == TGT(n, i)[k];
            if (!known) {
                ps("  other at "); px(b->va + k); ps(" now "); phex(c, 2); ps(" stock "); phex(b->stock[k], 2); nl();
                shown++;
            }
        }
    }
    return st;
}

static int blk_rd(int i, u32 off, u8 *b, u32 n) { return mem_rd(BLK[i].va - PHYS_DELTA + off, b, n); }
#if WRITES
static int blk_wr(int i, u32 off, const u8 *b, u32 n) { return mem_wr(BLK[i].va - PHYS_DELTA + off, b, n); }
#endif

static int read_blocks(int st[N_BLOCKS])
{
    int ok = 1;
    ps("== blocks\n");
    for (int i = 0; i < N_BLOCKS; i++) {
        eq[i] = 0;
        if (!blk_rd(i, 0, CUR(i), BLK[i].len)) { st[i] = ST_UNREAD; ps("block "); ps(BLK[i].name); ps("  READ FAILED\n"); ok = 0; continue; }
        st[i] = block_state(i);
    }
    return ok;
}

static void verdict(int idok, const int st[N_BLOCKS])
{
    ps("VERDICT ");
    if (!idok) { ps("NOT READY (av-cam is not where or what the 2.03 file says)\n"); return; }
    u32 all = (2u << N_STEPS) - 1;
    for (int i = 0; i < N_BLOCKS; i++) all &= st[i] == ST_UNREAD ? 0 : eq[i];
    if (all & 1) { ps("READY (stock)\n"); return; }
#ifdef TEST_IDX
    if (all & (2u << TEST_IDX)) { ps("READY (test "); pdec((u32)TEST_IDX + 1); ps(" applied)\n"); return; }
#endif
    for (int n = 0; n < N_STEPS; n++)
        if (all & (2u << n)) { ps("READY (test "); pdec((u32)n + 1); ps(" applied)\n"); return; }
    ps("NOT READY (the design's bytes are partly applied or changed by something else)\n");
}

#if LEVEL == 1
static void dump_range(const char *name, u32 va, u32 len)
{
    ps("== mem "); ps(name); ps(" va "); px(va); ps(" phys "); px(va - PHYS_DELTA); ps(" len "); px(len); nl();
    for (u32 o = 0; o < len; o += 32) {
        u32 k = len - o < 32 ? len - o : 32;
        u8 b[32];
        if (!mem_rd(va - PHYS_DELTA + o, b, k)) { ps("!! read failed\n"); break; }
        px(va + o); ps(" "); pbytes(b, k); nl();
    }
    ps("== end\n");
}

static int hexd(u8 c) { return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F'); }

/* A log ring as text: printable bytes as they are, zero bytes dropped, anything else as '.' (a run of them as one
 * '.' when squeeze is set), MAC-address-like patterns (hh:hh:hh:hh:hh:hh) blanked. Stops when the result file would
 * pass RESULT_CAP, so the closing lines of the result always fit. */
static void dump_log(const char *name, u32 phys, u32 len, int squeeze)
{
    ps("== "); ps(name); ps(" phys "); px(phys); ps(" len "); px(len); nl();
    u32 col = 0;
    int dot = 0, cut = 0;
    for (u32 o = 0; o < len && !cut; o += sizeof page) {
        u32 n = len - o < sizeof page ? len - o : sizeof page;
        if (!mem_rd(phys + o, page, n)) { ps("\n!! read failed\n"); break; }
        for (u32 k = 0; k + 17 <= n; k++) {
            int mac = 1;
            for (u32 j = 0; j < 17 && mac; j++) mac = (j % 3 == 2) ? page[k + j] == ':' : hexd(page[k + j]);
            if (mac) for (u32 j = 0; j < 17; j++) if (j % 3 != 2) page[k + j] = 'x';
        }
        for (u32 k = 0; k < n; k++) {
            u8 c = page[k];
            if (c == '\n') { nl(); col = 0; dot = 0; continue; }
            if (c == 0) continue;
            int printable = c >= 0x20 && c < 0x7f;
            if (!printable && squeeze && dot) continue;
            dot = !printable;
            char t = printable ? (char)c : '.';
            put(&t, 1);
            if (++col >= 200) { nl(); col = 0; }
        }
        if (out_total + olen > RESULT_CAP) cut = 1;
    }
    ps(cut ? "\n== cut (result size limit)\n" : "\n== end\n");
}

static u32 le32(const u8 *p) { return p[0] | (u32)p[1] << 8 | (u32)p[2] << 16 | (u32)p[3] << 24; }

/* One area of the camera core's log. The log module's area header is 0x24 bytes: "RBUF", the area's data as av-cam
 * sees it (physical + PHYS_DELTA) at +4, the data size at +8 (A7 III run 13). ZV-E10: the areas sit where the 2.03
 * /setting/ulogio.bin layout puts them (zvog_design.h); copied as text only if those three words are as expected. */
static void dump_camlog(const char *name, u32 phys, u32 size)
{
    u8 h[0x24];
    ps("camlog area "); ps(name); ps(" phys "); px(phys); ps(" size "); px(size);
    if (!mem_rd(phys, h, sizeof h)) { ps("  HEADER NOT READ\n"); return; }
    ps(" header "); pbytes(h, sizeof h);
    if (le32(h) != 0x46554252u || le32(h + 4) != phys + 0x24 + PHYS_DELTA || le32(h + 8) != size - 0x24) { ps("  NOT AS EXPECTED, not copied\n"); return; }
    ps("  as expected, written up to "); px(le32(h + 20) - le32(h + 4)); nl();
    dump_log(name, phys + 0x24, size - 0x24, 1);
}

static void dump_camlogs(void)
{
    u8 h[12];
    ps("== camlog\n");
    ps("camlog subsystem phys "); px(ULOG_SUB_PHYS);
    if (!mem_rd(ULOG_SUB_PHYS, h, sizeof h)) { ps("  NOT READ\n"); return; }
    ps(" header "); pbytes(h, sizeof h);
    ps(le32(h + 4) == 3 && le32(h + 8) == ULOG_SUB_TOTAL ? "  as expected\n" : "  NOT AS EXPECTED\n");
    dump_camlog("camlog_first", CAMLOG_FIRST_PHYS, CAMLOG_FIRST_SIZE);
    dump_camlog("camlog_last", CAMLOG_LAST_PHYS, CAMLOG_LAST_SIZE);
}
#endif

#if WRITES
/* the target of this level for block i */
static const u8 *target(int i)
{
#ifdef TEST_IDX
    return TGT(TEST_IDX, i);
#else
    return BLK[i].stock;
#endif
}

struct run { int blk; u32 off; u32 len; };
static struct run done_runs[512];
static int n_done;

static void undo(void)
{
    int bad = 0;
    for (int r = n_done - 1; r >= 0; r--) {
        struct run *w = &done_runs[r];
        u8 back[64];
        if (blk_rd(w->blk, w->off, back, w->len) && same(back, CUR(w->blk) + w->off, w->len)) continue;
        if (!blk_wr(w->blk, w->off, CUR(w->blk) + w->off, w->len) ||
            !blk_rd(w->blk, w->off, back, w->len) || !same(back, CUR(w->blk) + w->off, w->len))
            bad = 1;
    }
    ps(bad ? "!! UNDO INCOMPLETE: battery out for ten seconds now\n" : "everything written was put back\n");
}

static void write_level(int idok, const int st[N_BLOCKS])
{
    ps("== write level "); phex(LEVEL, 2); nl();
    if (!idok) { ps("NOT DONE: av-cam identity not confirmed; nothing is written\n"); return; }
    u32 total = 0;
    /* every byte must already be the stock byte or this level's target byte (put back: or any test's byte) */
    for (int i = 0; i < N_BLOCKS; i++) {
        if (st[i] == ST_UNREAD) { ps("NOT DONE: a block could not be read; nothing is written\n"); return; }
        const u8 *t = target(i);
        for (u32 k = 0; k < BLK[i].len; k++) {
            u8 c = CUR(i)[k];
            int fine = c == BLK[i].stock[k] || c == t[k], test_byte = 0;
            for (int n = 0; n < N_STEPS; n++) test_byte = test_byte || c == TGT(n, i)[k];
#if LEVEL == 31
            fine = fine || test_byte;
#endif
            if (!fine) {
                ps("NOT DONE: block "); ps(BLK[i].name); ps(" byte at "); px(BLK[i].va + k); ps(" holds "); phex(c, 2);
                if (test_byte) ps(" (another test is applied: run the put-back first)");
                ps("; nothing is written\n");
                return;
            }
        }
    }
    for (int i = 0; i < N_BLOCKS; i++) {
        const u8 *t = target(i);
        u32 k = 0;
        while (k < BLK[i].len) {
            if (CUR(i)[k] == t[k]) { k++; continue; }
            u32 s = k;
            while (k < BLK[i].len && CUR(i)[k] != t[k] && k - s < 64) k++;
            u8 back[64];
            u32 n = k - s;
            if (n_done >= (int)(sizeof done_runs / sizeof done_runs[0])) { ps("NOT DONE: too many runs\n"); undo(); return; }
            int okw = blk_wr(i, s, t + s, n);
            done_runs[n_done].blk = i; done_runs[n_done].off = s; done_runs[n_done].len = n; n_done++;
            if (!okw || !blk_rd(i, s, back, n) || !same(back, t + s, n)) {
                ps("NOT DONE: write or read-back at "); px(BLK[i].va + s); ps(" failed; putting back\n");
                undo();
                return;
            }
            total += n;
        }
    }
    if (!total) { ps("NOTHING TO DO: every byte already holds the target\n"); return; }
    ps("DONE: "); px(total); ps(" bytes written in "); px((u32)n_done); ps(" runs, each read back\n");
}
#endif

/* ------------------------------------------------------------------ the constructor */

static const char *const LEVEL_NAME =
#if LEVEL == 1
    "dump";
#elif LEVEL == 11
    "test1";
#elif LEVEL == 12
    "test2";
#elif LEVEL == 13
    "test3";
#elif LEVEL == 14
    "test4";
#else
    "putback";
#endif

__attribute__((constructor, used)) static void zvog_main(void)
{
    static const char *const paths[2] = {"/tmp_network/zvog_result.txt", "/tmp/jiritsu/zvog_result.txt"};
    for (int i = 0; i < 2 && out_fd < 0; i++) {
        int fd = sys_open(paths[i], O_WRONLY | O_CREAT | O_EXCL, 0644);
        if (fd == -EEXIST) return;                      /* an earlier result is still there: do nothing at all */
        if (fd >= 0) out_fd = fd;
    }
    if (out_fd < 0) return;

    ps("zvog "); ps(VERSION); ps(" level "); ps(LEVEL_NAME); ps(" for ZV-E10 2.03"); nl();
    ps("build "); ps(PB_BUILD); nl();                   /* the design's build id: the kit's runner checks it */
    ps("euid "); px((u32)sc3(NR_geteuid32, 0, 0, 0)); ps(" pid "); px((u32)sc3(NR_getpid, 0, 0, 0)); nl();
    dump_file("/proc/cmdline");
    dump_file("/proc/version");
#if LEVEL == 1
    dump_file("/proc/uptime");
    dump_file("/proc/cpuinfo");
    dump_file("/proc/meminfo");
    dump_file("/proc/iomem");
    dump_file("/proc/modules");
    dump_file("/proc/mounts");
    dump_file("/proc/self/maps");
#endif

    mem_fd = sys_open("/dev/mem", WRITES ? O_RDWR : O_RDONLY, 0);
    if (mem_fd < 0) {
        ps("!! /dev/mem open failed "); px((u32)mem_fd); nl();
        ps("VERDICT NOT READY (no /dev/mem)\n");
    } else {
        int st[N_BLOCKS];
        int loc = 0;
        int idok = identity(&loc);
        take_blocks();
        /* the blocks are read (and the dump copies its ranges) once the location is confirmed, so a code-range
         * mismatch still shows what the tables hold; writes need the full identity */
        if (loc) read_blocks(st);
        else for (int i = 0; i < N_BLOCKS; i++) st[i] = ST_UNREAD;
        verdict(idok, st);
#if WRITES
        write_level(idok, st);
        if (idok) {
            ps("after:\n");
            read_blocks(st);
            verdict(idok, st);
        }
#else
        if (loc) {
            for (int i = 0; i < N_DUMP; i++) dump_range(DUMP[i].name, DUMP[i].va, DUMP[i].len);
            for (int i = 0; i < N_BLOCKS; i++) dump_range(BLK[i].name, BLK[i].va, BLK[i].len);
            for (int i = 0; i < n_live; i++) dump_range("image_page", live_pages[i], 0x1000);
        }
        dump_log("klog", KLOG_PHYS, KLOG_LEN, 0);
        dump_camlogs();
#endif
        sys_close(mem_fd);
    }
    ps("== done, bytes before this line: ");
    px(out_total + olen);
    nl();
    flush();
    sc3(NR_fsync, out_fd, 0, 0);
    sys_close(out_fd);
}
