/* SD self-dumper for Kodak Reels (NT96658 SoC). Runs as FW96658T.BIN from RAM; never writes to flash.
 * Reads all 4 MB of SPI flash (0x000000..0x400000) via read-only SPI 0x03 DMA, locates or creates a
 * >= 4 MB DUMP.BIN on the FAT32 SD card, writes it via SDIO (0xb0420000), shows a status splash with the
 * firmware type, code and Ver string, and boots the installed firmware normally.
 * Build with -DDUMPER_CREATE to create DUMP.BIN (FAT entries, root entry, FSInfo) when it is missing or
 * not exactly 4 MB; the safe pre-allocated overwrite path is used whenever a 4 MB file is present.
 */
typedef unsigned int u32;
typedef unsigned short u16;
typedef unsigned char u8;
#include "sig.h"
#include "splashgen.h"
#include "types.h"

#define FW        ((volatile u32 *)0x80000000)
#define BUF       ((u8 *)0x86000000)            /* 4 MB SPI flash dump buffer */
#define BUFU      ((u8 *)0xa6000000)            /* uncached alias of BUF */
#define SGBUF     ((u8 *)0x86800000)            /* assembled splash JPEG + scratch sector */
#define SGBUFU    ((u8 *)0xa6800000)
#define HANDOFF   ((volatile u32 *)0x87000080)
#define REG(a)    (*(volatile u32 *)(a))
#define SPI(o)    REG(0xb0230000 + (o))
#define SD(o)     REG(0xb0420000 + (o))
#define TIMER_US  REG(0xb0040108)
#define TIMER_EN  REG(0xb0040100)
#define SPIN      0x10000000u
#define DUMP_SZ   0x00400000u                   /* 4 MB */

#define dflush    ((void (*)(void))0x8ff04110)
#define iinval    ((void (*)(void))0x8ff040b4)

static u32 sg_acc __attribute__((section(".data"))), sg_n __attribute__((section(".data"))),
           sg_len __attribute__((section(".data")));
static u32 g_sdhc __attribute__((section(".data")));

static u32 le32(const u8 *p) { return (u32)p[0] | ((u32)p[1] << 8) | ((u32)p[2] << 16) | ((u32)p[3] << 24); }
static u16 le16(const u8 *p) { return (u16)p[0] | ((u16)p[1] << 8); }
static u32 be32(const u8 *p) { return ((u32)p[0] << 24) | ((u32)p[1] << 16) | ((u32)p[2] << 8) | p[3]; }

__attribute__((noinline, noreturn)) static void halt(void)
{
    for (;;)
        ;
}

static void cache_all(void)
{
    u32 a;
    for (a = 0x80000000; a < 0x80004000; a += 32)
        __asm__ volatile("cache 1, 0(%0)" : : "r"(a));
    __asm__ volatile("sync");
    for (a = 0x80000000; a < 0x80004000; a += 32)
        __asm__ volatile("cache 0, 0(%0)" : : "r"(a));
    __asm__ volatile("sync; ehb");
}

static void dcache_wb(const void *addr, u32 len)
{
    u32 a = (u32)addr & ~31u;
    u32 end = ((u32)addr + len + 31u) & ~31u;
    for (; a < end; a += 32)
        __asm__ volatile("cache 0x19, 0(%0)" : : "r"(a));
    __asm__ volatile("sync");
}

static void dcache_inv(void *addr, u32 len)
{
    u32 a = (u32)addr & ~31u;
    u32 end = ((u32)addr + len + 31u) & ~31u;
    for (; a < end; a += 32)
        __asm__ volatile("cache 0x11, 0(%0)" : : "r"(a));
    __asm__ volatile("sync");
}

/* ---- SPI flash read-only (0x03) ---- */

static int wait_st(u32 bit, u32 us)
{
    u32 n, t0 = TIMER_US;
    for (n = 0; n < SPIN; n++) {
        if (SPI(4) & bit)
            return 0;
        if (TIMER_US - t0 > us)
            return -1;
    }
    return -1;
}

static int spi_read_chunk(u32 addr, u32 len, u32 dst_va)
{
    int r = 0;
    dcache_inv((void *)dst_va, len);
    SPI(0) &= ~0x8000u;
    SPI(0) &= ~0x100u;
    SPI(0x18) = (SPI(0x18) & ~0x30000u) | 3;
    if (wait_st(1, 50000) < 0)
        r = -1;
    else {
        SPI(0x10) = 0x03 | ((addr >> 16) & 0xff) << 8 | ((addr >> 8) & 0xff) << 16 | (addr & 0xff) << 24;
        if (wait_st(2, 50000) < 0)
            r = -1;
        else {
            (void)SPI(0xc);
            SPI(4) = 0x1ff;
            SPI(0x20) = (len + 15) & ~15u;
            SPI(0x24) = dst_va;
            SPI(0) &= ~0x200000u;
            SPI(0x1c) = 1;
            if (wait_st(0x40, 10000000) < 0)
                r = -1;
            SPI(4) = 0x1ff;
        }
    }
    SPI(0) |= 0x8000u;
    dcache_inv((void *)dst_va, len);
    return r;
}

static int read_full_flash(void)
{
    u32 off;
    TIMER_EN = 1;
    REG(0xb0020064) |= 0x40;
    REG(0xb0010004) |= 0x2002;
    for (off = 0; off < DUMP_SZ; off += 0x10000) {
        if (spi_read_chunk(off, 0x10000, (u32)(BUF + off)) < 0) {
            REG(0xb0020064) &= ~0x40u;
            REG(0xb0010004) &= ~0x2002u;
            TIMER_EN = 0;
            return -1;
        }
    }
    REG(0xb0020064) &= ~0x40u;
    REG(0xb0010004) &= ~0x2002u;
    TIMER_EN = 0;
    return 0;
}

/* ---- SDIO (0xb0420000) block read / write ---- */

static int sd_cmd(u32 cmd, u32 arg, u32 *resp)
{
    u32 st, n;
    SD(0x04) = arg;
    SD(0x00) = cmd | 0x200u;
    for (n = 0; n < SPIN; n++) {
        if (SD(0x28) & 0x40)
            break;
    }
    if (n == SPIN)
        return -1;
    SD(0x28) = 0x40;
    if (cmd & 0x80u) {                          /* 4-word response (CMD2) */
        for (n = 0; n < SPIN; n++) {
            st = SD(0x28);
            if (st & 5) {
                SD(0x28) = 0x15;
                return -1;
            }
            if (st & 0x10) {
                SD(0x28) = 0x15;
                if (resp) {
                    resp[0] = SD(0x08);
                    resp[1] = SD(0x0c);
                    resp[2] = SD(0x10);
                    resp[3] = SD(0x14);
                }
                return 0;
            }
        }
        return -1;
    }
    if (cmd & 0x40u) {
        for (n = 0; n < SPIN; n++) {
            st = SD(0x28);
            if (st & 5) {
                SD(0x28) = 0x15;
                return -1;
            }
            if (st & 0x10) {
                SD(0x28) = 0x15;
                if (resp)
                    *resp = SD(0x08);
                return 0;
            }
        }
        return -1;
    }
    return 0;
}

static void sd_delay(void)
{
    u32 n;
    for (n = 0; n < 500000u; n++)
        __asm__ volatile("nop");
}

/* The bootloader calls 0x87f07210 (SD deinit: SD(0x3c)=0, clear 0xb0020064 bit 2)
 * on every handoff, so the card program must initialise SDIO itself. This is the
 * bootloader init at 0x87f07248, minus the optional CMD19 tuning (we stay 1-bit). */
static int sd_init(void)
{
    u32 resp[4], n, rca, v;
    int cmd8_ok = 0;

    REG(0xb0010004) = 0x4000;               /* SD pin mux */
    REG(0xb0020064) |= 4;                   /* SD clock enable */
    SD(0x00) |= 0x400;                      /* controller reset */
    while (SD(0x00) & 0x400)
        ;
    SD(0x38) = 0x600;
    REG(0xb0020020) &= ~0x30u;
    REG(0xb002003c) = 0x77;
    SD(0x38) = 0x200;
    sd_delay();

    if (sd_cmd(0x00, 0, 0) < 0)             /* CMD0 */
        return -1;
    if (sd_cmd(0x48, 0x1aa, resp) == 0)     /* CMD8 */
        cmd8_ok = 1;
    for (n = 0; n < 4000; n++) {            /* ACMD41 */
        if (sd_cmd(0x77, 0, resp) < 0)
            return -1;
        if (sd_cmd(0x69, (cmd8_ok ? 0x40000000u : 0) | 0x00ff8000u, resp) < 0)
            return -1;
        if (resp[0] & 0x80000000u)
            break;
    }
    if (n == 4000)
        return -1;
    g_sdhc = (cmd8_ok && (resp[0] & 0x40000000u)) ? 1u : 0u;
    *(volatile u32 *)0x87f08fe8 = g_sdhc;

    if (sd_cmd(0xc2, 0, resp) < 0)          /* CMD2 */
        return -1;
    if (sd_cmd(0x43, 0, &rca) < 0)          /* CMD3 -> RCA */
        return -1;
    *(volatile u32 *)0x87f08fec = rca;

    v = SD(0x38);
    SD(0x38) = v | 0x400u;
    SD(0x38) = 0x600;
    v = REG(0xb002003c);
    REG(0xb002003c) = (v & ~0x1ffu) | 1u;
    SD(0x38) = 0x200;

    if (sd_cmd(0x47, rca, resp) < 0)        /* CMD7 */
        return -1;
    SD(0x3c) = 0;                           /* 1-bit bus */
    if (sd_cmd(0x50, 512, resp) < 0)        /* CMD16 */
        return -1;
    return 0;
}

static u32 sd_rca(void)
{
    /* Bootloader stores RCA at 0x87f08fec (-0x7014 from 0x87f10000). */
    u32 r = *(volatile u32 *)0x87f08fec;
    return r ? r : 0x10000u;
}

static int sd_wait_tran(void)
{
    u32 resp = 0, n, rca = sd_rca();
    for (n = 0; n < 0x100000u; n++) {
        if (sd_cmd(0x4d, rca, &resp) < 0)
            return -1;
        if ((resp & 0x1e00u) == 0x800u)
            return 0;
    }
    return -1;
}

static int sd_xfer(u32 lba, u32 count, void *buf, int write)
{
    u32 bytes = count << 9, st, n, cmd = write ? 0x59 : 0x52;
    u32 arg = g_sdhc ? lba : (lba << 9);
    if (sd_wait_tran() < 0)
        return -1;
    if (write)
        dcache_wb(buf, bytes);
    else
        dcache_inv(buf, bytes);

    SD(0x20) = 0x016e3600u;
    SD(0x110) = (u32)buf & 0x1fffffffu;
    SD(0x104) = bytes;
    SD(0x1c) = (512u << 16) | 0x240u;
    SD(0x10c) = write ? 6u : 2u;
    SD(0x10c) = write ? 7u : 3u;
    SD(0x28) = 0xff;
    SD(0x04) = arg;
    SD(0x00) = cmd | 0x200u;

    for (n = 0; n < SPIN; n++) {
        if (SD(0x28) & 0x40)
            break;
    }
    SD(0x28) = 0x40;
    for (n = 0; n < SPIN; n++) {
        st = SD(0x28);
        if (st & 5) {
            SD(0x28) = 0x15;
            goto fail;
        }
        if (st & 0x10) {
            SD(0x28) = 0x15;
            break;
        }
    }
    for (n = 0; n < SPIN; n++) {
        st = SD(0x28);
        if (st & 0x0a) {
            SD(0x28) = 0xaa;
            goto fail;
        }
        if (st & 0xa0) {
            SD(0x28) = 0xaa;
            break;
        }
    }
    if (!write)
        dcache_inv(buf, bytes);
    sd_cmd(0x84c, 0, 0);
    return sd_wait_tran();

fail:
    SD(0x10c) = 0;
    while (SD(0x10c) & 1)
        ;
    SD(0x1c) = 0;
    SD(0x00) |= 0x400u;
    while (SD(0x00) & 0x400u)
        ;
    sd_cmd(0x84c, 0, 0);
    return -1;
}

/* ---- FAT32 allocation for the optional create build ---- */
#ifdef DUMPER_CREATE
static void put32(u8 *p, u32 v)
{
    p[0] = v & 0xff;
    p[1] = (v >> 8) & 0xff;
    p[2] = (v >> 16) & 0xff;
    p[3] = (v >> 24) & 0xff;
}

static int fat_get(u32 fat_lba, u32 clus, u32 *val)
{
    u8 *sec = SGBUF + 0x10000;
    if (sd_xfer(fat_lba + (clus >> 7), 1, sec, 0) < 0)
        return -1;
    *val = le32(sec + ((clus & 127) << 2));
    return 0;
}

static int fat_set(u32 fat_lba, u32 nfats, u32 fatsz, u32 clus, u32 val)
{
    u8 *sec = SGBUF + 0x10000;
    u32 i, o = (clus & 127) << 2, s = fat_lba + (clus >> 7);
    for (i = 0; i < nfats; i++) {
        if (sd_xfer(s + i * fatsz, 1, sec, 0) < 0)
            return -1;
        put32(sec + o, (le32(sec + o) & 0xf0000000u) | (val & 0x0fffffffu));
        if (sd_xfer(s + i * fatsz, 1, sec, 1) < 0)
            return -1;
    }
    return 0;
}

static int fat_free_chain(u32 fat_lba, u32 nfats, u32 fatsz, u32 max_clus, u32 first)
{
    u32 c = first, n = 0, v;
    while (c >= 2 && c < max_clus && c < 0x0ffffff8u && n++ < 0x1000000u) {
        if (fat_get(fat_lba, c, &v) < 0)
            return -1;
        if (fat_set(fat_lba, nfats, fatsz, c, 0) < 0)
            return -1;
        c = v & 0x0fffffffu;
    }
    return (int)n;
}

static int alloc_one(u32 fat_lba, u32 nfats, u32 fatsz, u32 max_clus, u32 *out)
{
    u32 c, v;
    for (c = 2; c < max_clus; c++) {
        if (fat_get(fat_lba, c, &v) < 0)
            return -1;
        if ((v & 0x0fffffffu) == 0) {
            if (fat_set(fat_lba, nfats, fatsz, c, 0x0fffffffu) < 0)
                return -1;
            *out = c;
            return 0;
        }
    }
    return -1;
}

static int zero_cluster(u32 lba, u32 spc)
{
    u8 *sec = SGBUF + 0x10000;
    u32 i;
    for (i = 0; i < 512; i++)
        sec[i] = 0;
    for (i = 0; i < spc; i++)
        if (sd_xfer(lba + i, 1, sec, 1) < 0)
            return -1;
    return 0;
}

/* Keep the FAT32 free-cluster summary in step with the allocation.  This is
 * advisory, so a failure here must not turn a completed dump into an error. */
static int fsinfo_update(u32 part_lba, u32 fsinfo, u32 alloc, u32 freed, u32 next)
{
    u8 *sec = SGBUF + 0x10000;
    u32 fc;
    if (!fsinfo || fsinfo == 0xffffu)
        return 0;
    if (sd_xfer(part_lba + fsinfo, 1, sec, 0) < 0)
        return -1;
    if (le32(sec) != 0x41615252u || le32(sec + 484) != 0x61417272u)
        return 0;
    fc = le32(sec + 488);
    if (fc != 0xffffffffu) {
        fc = fc >= alloc ? fc - alloc : 0;
        fc += freed;
        put32(sec + 488, fc);
    }
    if (next < 0xffffffffu)
        put32(sec + 492, next);
    if (sd_xfer(part_lba + fsinfo, 1, sec, 1) < 0)
        return -1;
    return 0;
}
#endif

/* ---- FAT32 cluster-chain overwrite, plus optional create, for DUMP.BIN ---- */

static int dump_to_sd(void)
{
    u8 *sec = SGBUF + 0x10000;
    u32 part_lba = 0, spc, rsvd, nfats, fatsz, fat_lba, data_lba, root_clus;
    u32 clus, s, i, fclus = 0, fsize = 0, rem, nsec, off;

    if (sd_init() < 0)
        return -1;
    if (sd_xfer(0, 1, sec, 0) < 0)
        return -1;
    if (sec[510] != 0x55 || sec[511] != 0xaa)
        return -1;
    if (sec[0x52] == 'F' && sec[0x53] == 'A' && sec[0x54] == 'T' && sec[0x55] == '3' && sec[0x56] == '2')
        part_lba = 0;
    else {
        part_lba = le32(sec + 0x1be + 8);
        if (!part_lba || sd_xfer(part_lba, 1, sec, 0) < 0)
            return -1;
    }
    if (le16(sec + 11) != 512)
        return -1;
    spc = sec[13];
    rsvd = le16(sec + 14);
    nfats = sec[16];
    fatsz = le32(sec + 36);
    root_clus = le32(sec + 44);
    if (!spc || !fatsz || root_clus < 2)
        return -1;
    fat_lba = part_lba + rsvd;
    data_lba = fat_lba + nfats * fatsz;

#ifdef DUMPER_CREATE
    {
        u32 tot_sec, dclus, max_clus, free_lba = 0, free_off = 0;
        u32 fsinfo, freed = 0, allocated = 0, next_free = 0xffffffffu;
        int have_free = 0, have_dump = 0;

        tot_sec = le16(sec + 19);
        if (!tot_sec)
            tot_sec = le32(sec + 32);
        if (!tot_sec || rsvd + nfats * fatsz >= tot_sec)
            return -1;
        fsinfo = le16(sec + 48);
        dclus = (tot_sec - (rsvd + nfats * fatsz)) / spc;
        if (!dclus)
            return -1;
        max_clus = dclus + 2;
        if (max_clus > fatsz * 128)
            max_clus = fatsz * 128;

        /* Find DUMP.BIN, the first free root entry, or the end of the root. */
        clus = root_clus;
        while (clus >= 2 && clus < max_clus && clus < 0x0ffffff8u) {
            u32 lba = data_lba + (clus - 2) * spc;
            for (s = 0; s < spc; s++) {
                if (sd_xfer(lba + s, 1, sec, 0) < 0)
                    return -1;
                for (i = 0; i < 512; i += 32) {
                    u8 *e = sec + i;
                    if (e[0] == 0) {
                        if (!have_free) {
                            free_lba = lba + s;
                            free_off = i;
                            have_free = 1;
                        }
                        goto root_done;
                    }
                    if (e[0] == 0xe5) {
                        if (!have_free) {
                            free_lba = lba + s;
                            free_off = i;
                            have_free = 1;
                        }
                        continue;
                    }
                    if (e[11] & 0x18)
                        continue;
                    if (!have_dump &&
                        e[0]=='D' && e[1]=='U' && e[2]=='M' && e[3]=='P' &&
                        e[4]==' ' && e[5]==' ' && e[6]==' ' && e[7]==' ' &&
                        e[8]=='B' && e[9]=='I' && e[10]=='N') {
                        fclus = ((u32)le16(e + 20) << 16) | le16(e + 26);
                        fsize = le32(e + 28);
                        have_dump = 1;
                        free_lba = lba + s;
                        free_off = i;
                        have_free = 1;
                    }
                }
            }
            if (fat_get(fat_lba, clus, &clus) < 0)
                return -1;
            clus &= 0x0fffffffu;
        }
root_done:
        if (have_dump && fclus >= 2 && fsize == DUMP_SZ)
            goto overwrite;

        /* An undersized file is deleted and its clusters are freed. */
        if (have_dump && fclus >= 2) {
            if (sd_xfer(free_lba, 1, sec, 0) < 0)
                return -1;
            sec[free_off] = 0xe5;
            if (sd_xfer(free_lba, 1, sec, 1) < 0)
                return -1;
            {
                int fr = fat_free_chain(fat_lba, nfats, fatsz, max_clus, fclus);
                if (fr < 0)
                    return -1;
                freed = (u32)fr;
            }
        }

        /* If the root directory has no free slot, extend it by one cluster. */
        if (!have_free) {
            u32 last = root_clus, next, n = 0, newc;
            while (last >= 2 && last < max_clus && last < 0x0ffffff8u && n++ < 0x1000000u) {
                if (fat_get(fat_lba, last, &next) < 0)
                    return -1;
                next &= 0x0fffffffu;
                if (next >= 0x0ffffff8u)
                    break;
                last = next;
            }
            if (alloc_one(fat_lba, nfats, fatsz, max_clus, &newc) < 0)
                return -2;
            if (zero_cluster(data_lba + (newc - 2) * spc, spc) < 0)
                return -1;
            if (fat_set(fat_lba, nfats, fatsz, last, newc) < 0)
                return -1;
            allocated++;
            free_lba = data_lba + (newc - 2) * spc;
            free_off = 0;
            have_free = 1;
        }

        /* Allocate the chain, writing the data as each cluster is claimed. */
        {
            u32 need = (DUMP_SZ + (spc << 9) - 1) / (spc << 9);
            u32 first = 0, prev = 0, got = 0, cb = spc << 9;
            u32 c = 2;
            u8 *scan = SGBUF + 0x20000;
            while (c < max_clus && got < need) {
                u32 idx = c & 127, secidx = c >> 7;
                if (sd_xfer(fat_lba + secidx, 1, scan, 0) < 0)
                    return -1;
                for (; idx < 128 && c < max_clus && got < need; idx++, c++) {
                    u32 v = le32(scan + (idx << 2)) & 0x0fffffffu;
                    if (v != 0)
                        continue;
                    clus = c;
                    if (fat_set(fat_lba, nfats, fatsz, clus, 0x0fffffffu) < 0)
                        return -1;
                    if (!first)
                        first = clus;
                    else if (fat_set(fat_lba, nfats, fatsz, prev, clus) < 0)
                        return -1;
                    {
                        u32 lba = data_lba + (clus - 2) * spc;
                        u32 n = DUMP_SZ - got * cb;
                        u32 ns = n < cb ? (n + 511) >> 9 : spc;
                        if (sd_xfer(lba, ns, BUF + got * cb, 1) < 0) {
                            u32 c2 = first, v2, nn = 0;
                            while (c2 >= 2 && c2 < max_clus && c2 < 0x0ffffff8u && nn++ < 0x1000000u) {
                                if (fat_get(fat_lba, c2, &v2) < 0)
                                    break;
                                fat_set(fat_lba, nfats, fatsz, c2, 0);
                                c2 = v2 & 0x0fffffffu;
                            }
                            return -1;
                        }
                    }
                    prev = clus;
                    got++;
                }
            }
            if (got < need)
                return -2;
            allocated += got;
            next_free = prev + 1 < max_clus ? prev + 1 : 0xffffffffu;

            /* Write the directory entry last, so a power loss leaves an
             * unlinked chain rather than a half-valid file. */
            if (sd_xfer(free_lba, 1, sec, 0) < 0)
                return -1;
            for (i = 0; i < 32; i++)
                sec[free_off + i] = 0;
            sec[free_off + 0] = 'D'; sec[free_off + 1] = 'U';
            sec[free_off + 2] = 'M'; sec[free_off + 3] = 'P';
            sec[free_off + 4] = ' '; sec[free_off + 5] = ' ';
            sec[free_off + 6] = ' '; sec[free_off + 7] = ' ';
            sec[free_off + 8] = 'B'; sec[free_off + 9] = 'I';
            sec[free_off + 10] = 'N';
            sec[free_off + 11] = 0x20;              /* archive */
            sec[free_off + 16] = 0x87;              /* 2026-12-07 */
            sec[free_off + 17] = 0x5d;
            sec[free_off + 18] = 0x87;
            sec[free_off + 19] = 0x5d;
            sec[free_off + 20] = (first >> 16) & 0xff;
            sec[free_off + 21] = (first >> 24) & 0xff;
            sec[free_off + 24] = 0x87;
            sec[free_off + 25] = 0x5d;
            sec[free_off + 26] = first & 0xff;
            sec[free_off + 27] = (first >> 8) & 0xff;
            sec[free_off + 28] = DUMP_SZ & 0xff;
            sec[free_off + 29] = (DUMP_SZ >> 8) & 0xff;
            sec[free_off + 30] = (DUMP_SZ >> 16) & 0xff;
            sec[free_off + 31] = (DUMP_SZ >> 24) & 0xff;
            if (sd_xfer(free_lba, 1, sec, 1) < 0)
                return -1;
        }
        if (fsinfo_update(part_lba, fsinfo, allocated, freed, next_free) < 0)
            ;
        return 0;
    }
#else
    /* Find DUMP    BIN in root directory */
    clus = root_clus;
    while (clus >= 2 && clus < 0x0ffffff8u && !fclus) {
        u32 lba = data_lba + (clus - 2) * spc;
        for (s = 0; s < spc && !fclus; s++) {
            if (sd_xfer(lba + s, 1, sec, 0) < 0)
                return -1;
            for (i = 0; i < 512; i += 32) {
                if (sec[i] == 0)
                    break;
                if (sec[i] == 0xe5 || (sec[i + 11] & 0x18))
                    continue;
                if (sec[i+0]=='D' && sec[i+1]=='U' && sec[i+2]=='M' && sec[i+3]=='P' &&
                    sec[i+4]==' ' && sec[i+5]==' ' && sec[i+6]==' ' && sec[i+7]==' ' &&
                    sec[i+8]=='B' && sec[i+9]=='I' && sec[i+10]=='N') {
                    fclus = ((u32)le16(sec + i + 20) << 16) | le16(sec + i + 26);
                    fsize = le32(sec + i + 28);
                    break;
                }
            }
        }
        if (!fclus) {
            if (sd_xfer(fat_lba + (clus >> 7), 1, sec, 0) < 0)
                return -1;
            clus = le32(sec + ((clus & 127) << 2)) & 0x0fffffffu;
        }
    }
    if (!fclus || fsize < DUMP_SZ)
        return -2;                              /* No DUMP.BIN (or < 4 MB) */
#endif

#ifdef DUMPER_CREATE
overwrite:
#endif
    /* Write all 4 MB following the cluster chain */
    clus = fclus;
    rem = DUMP_SZ >> 9;
    off = 0;
    while (rem > 0) {
        if (clus < 2 || clus >= 0x0ffffff8u)
            return -1;
        u32 lba = data_lba + (clus - 2) * spc;
        nsec = rem < spc ? rem : spc;
        if (sd_xfer(lba, nsec, BUF + off, 1) < 0)
            return -1;
        off += nsec << 9;
        rem -= nsec;
        if (rem > 0) {
            if (sd_xfer(fat_lba + (clus >> 7), 1, sec, 0) < 0)
                return -1;
            clus = le32(sec + ((clus & 127) << 2)) & 0x0fffffffu;
        }
    }
    return 0;
}

/* ---- Splash assembly (reused from pldr.c) ---- */

static void sg_byte(u8 b)
{
    SGBUF[sg_len++] = b;
    if (b == 0xff)
        SGBUF[sg_len++] = 0;
}

static void sg_put(u32 v, u32 n)
{
    while (n--) {
        sg_acc = (sg_acc << 1) | ((v >> n) & 1);
        if (++sg_n == 8) {
            sg_byte(sg_acc);
            sg_acc = sg_n = 0;
        }
    }
}

static void sg_bits(u32 off, u32 n)
{
    u32 i;
    for (i = off; i < off + n; i++)
        sg_put((sg_data[i >> 3] >> (7 - (i & 7))) & 1, 1);
}

static void sg_dc(const u32 (*tab)[2], int diff)
{
    u32 a = diff < 0 ? -diff : diff, c = 0;
    while (a >> c)
        c++;
    sg_put(tab[c][0], tab[c][1]);
    if (c)
        sg_put(diff < 0 ? (u32)(diff + (1 << c) - 1) : (u32)diff, c);
}

#if SG_VROWS
static u8 ver_idx(u8 c)
{
    if (c >= '0' && c <= '9')
        return (u8)(1 + c - '0');
    if (c >= 'A' && c <= 'Z')
        return (u8)(11 + c - 'A');
    if (c == '.')
        return 37;
    if (c == '-')
        return 38;
    return 0;
}

static int find_ver_range(const volatile u8 *b, u32 start, u32 end, u8 *ver)
{
    u32 i, j;
    u8 c;
    for (i = start; i + 8 < end; i++) {
        if (b[i] == 'D' && b[i + 1] == 'V' && b[i + 2] == '2' && b[i + 3] == '8' && b[i + 4] == '0' &&
            ((b[i + 5] >= 'A' && b[i + 5] <= 'Z' && b[i + 6] == '.') || b[i + 5] == '.')) {
            for (j = 0; j < 28 && i + j < end; j++) {
                c = b[i + j];
                if (c < 0x20 || c > 0x7e)
                    break;
                ver[j] = ver_idx(c);
            }
            return 1;
        }
    }
    return 0;
}

static void find_ver(u32 usz, u8 *ver)
{
    const volatile u8 *b = (const volatile u8 *)FW;
    u32 i;
    for (i = 0; i < 28; i++)
        ver[i] = 0;
    if (usz > 0x320000 && find_ver_range(b, 0x320000, usz < 0x338000 ? usz : 0x338000, ver))
        return;
    find_ver_range(b, 0, usz, ver);
}
#endif

static u32 type_of(u32 usz, u32 sum)
{
    u32 i;
    for (i = 0; i < NTYPEROW; i++)
        if (usz == type_size[i] && (type_sum[i] == 0xffffffffu || sum == type_sum[i]))
            return type_id[i];
    return NTYPE - 1;
}

static u32 sg_compose(u32 scr, const u8 *code, const u8 *ver)
{
    u32 i, it, slot;
    int py = 0, pb = 0, pr = 0;
    const int *x;
    for (i = 0; i < SG_HDR; i++)
        SGBUF[i] = sg_hdr[i];
    sg_len = SG_HDR;
    sg_acc = sg_n = 0;
    for (i = sg_scr[scr][0]; i < sg_scr[scr][0] + sg_scr[scr][1]; i++) {
        it = sg_prog[i];
        if (it & 0x8000) {
            slot = (it >> 4) & 0xff;
#if SG_VROWS
            if (slot >= 14)
                x = sg_item[SG_NITEM + 16 * SG_ROWS + ver[slot - 14] * SG_VROWS + (it & 0xf)];
            else
#endif
                x = sg_item[SG_NITEM + code[slot] * SG_ROWS + (it & 0xf)];
        } else {
            x = sg_item[it];
        }
        sg_dc(sg_dcl, x[0] - py); sg_bits(x[6], x[7]);
        sg_dc(sg_dcc, x[1] - pb); sg_bits(x[8], x[9]);
        sg_dc(sg_dcc, x[2] - pr); sg_bits(x[10], x[11]);
        py = x[3]; pb = x[4]; pr = x[5];
    }
    if (sg_n) {
        while (sg_n < 8) { sg_acc = (sg_acc << 1) | 1; sg_n++; }
        sg_byte(sg_acc);
    }
    SGBUF[sg_len++] = 0xff;
    SGBUF[sg_len++] = 0xd9;
    return sg_len;
}

static int code_ref(u32 va, u32 usz)
{
    u32 hi = (va + 0x8000) >> 16, lo = va & 0xffff, i, j, w, rt, end = (usz < 0x400000 ? usz : 0x400000) >> 2;
    for (i = 0; i + 6 < end; i++) {
        w = FW[i];
        if ((w >> 26) != 0x0f || (w & 0xffff) != hi) continue;
        rt = (w >> 16) & 31;
        for (j = 1; j <= 6; j++) {
            w = FW[i + j];
            if ((w >> 26) == 0x09 && ((w >> 21) & 31) == rt && (w & 0xffff) == lo)
                return 1;
        }
    }
    return 0;
}

static u32 jpeg_len(u32 o, u32 usz)
{
    const volatile u8 *b = (const volatile u8 *)FW;
    u32 s, e;
    if (o + 0x400 >= usz || b[o] != 0xff || b[o + 1] != 0xd8 || b[o + 2] != 0xff) return 0;
    for (s = o + 2; s < o + 0x400; s++)
        if (b[s] == 0xff && b[s + 1] == 0xc0) break;
    if (s >= o + 0x400 || b[s + 5] != 0x01 || b[s + 6] != 0xe0 || b[s + 7] != 0x03 || b[s + 8] != 0x60) return 0;
    for (e = s; e < o + 0x10000 && e + 1 < usz; e++)
        if (b[e] == 0xff && b[e + 1] == 0xd9) return e + 2 - o;
    return 0;
}

static u32 find_splash(u32 usz, u32 *len)
{
    u32 o, n, end = usz < 0x380000 ? usz : 0x380000;
    for (o = 0x300000; o + 0x400 < end; o++) {
        n = jpeg_len(o, usz);
        if (n && code_ref(0x80000000 + o, usz)) { *len = n; return o; }
    }
    return 0;
}

/* ---- Own BCL1 unpack + checksum ---- */

static int own_unlz(const u8 *src, u32 csz, u8 *dst, u32 usz)
{
    u8 mk = src[0];
    u32 i = 1, o = 0, len, off, k;
    while (i < csz && o < usz) {
        u8 s = src[i++];
        if (s == mk) {
            if (i >= csz) return -1;
            if (src[i] == 0) { dst[o++] = mk; i++; }
            else {
                len = 0; do { if (i >= csz) return -1; len = (len << 7) | (src[i] & 0x7f); } while (src[i++] & 0x80);
                off = 0; do { if (i >= csz) return -1; off = (off << 7) | (src[i] & 0x7f); } while (src[i++] & 0x80);
                if (!off || off > o) return -1;
                for (k = 0; k < len && o < usz; k++) dst[o + k] = dst[o - off + k];
                o += k;
            }
        } else dst[o++] = s;
    }
    return o == usz ? 0 : -1;
}

static u32 fw_ck16(const u8 *d, u32 len)
{
    u32 i, n = len >> 1, sum = (n - 1) * n >> 1;
    const u16 *p = (const u16 *)d;
    for (i = 0; i < n; i++) sum += p[i];
    return sum & 0xffffu;
}

void pldr_main(void)
{
    u32 i, ldr = 1, rc, usz, csz, sum = 0, off, len = 0, n, ti;
    u8 code[14], ver[28];
    volatile u8 *b = (volatile u8 *)FW;

    for (i = 0; i < NSIG; i++)
        if (*(volatile u32 *)sig_addr[i] != sig_val[i])
            ldr = 0;
    g_sdhc = ldr ? *(volatile u32 *)0x87f08fe8 : 1u;

    /* 1. Read all 4 MB of SPI flash into BUF (read-only 0x03) */
    if (read_full_flash() < 0)
        halt();

    /* 2. Write all 4 MB to pre-allocated DUMP.BIN on SD card */
    rc = (u32)dump_to_sd();

    /* 3. Unpack installed firmware from BUF + 0x4000 (already in RAM!) */
    if (be32(BUF + 0x4000) != 0x42434c31u)
        halt();
    usz = be32(BUF + 0x4008);
    csz = be32(BUF + 0x400c);
    if (usz < 0x1000 || usz > 0x05000000u || 0x4010u + csz > DUMP_SZ)
        halt();
    if (own_unlz(BUF + 0x4010, csz, (u8 *)FW, usz) < 0)
        halt();
    if (FW[0x68 >> 2] != usz || fw_ck16((const u8 *)FW, usz) != 0)
        halt();

    /* 4. Replace splash with Dump status, type, firmware code and version */
    for (i = 0; i < (usz >> 2); i++)
        sum += FW[i];
    for (i = 0; i < 8; i++)
        code[i] = (sum >> (28 - 4 * i)) & 15;
    for (i = 0; i < 6; i++)
        code[8 + i] = (usz >> (20 - 4 * i)) & 15;
#if SG_VROWS
    find_ver(usz, ver);
#else
    for (i = 0; i < 28; i++)
        ver[i] = 0;
#endif
    ti = type_of(usz, sum);
    off = find_splash(usz, &len);
    if (off && len) {
        u32 scr = (rc == 0 ? 0 : (rc == (u32)-2 ? 1 : 2)) * NTYPE + ti;
        n = sg_compose(scr, code, ver);
        if (n <= len)
            for (i = 0; i < len; i++)
                b[off + i] = i < n ? SGBUF[i] : 0;
    }

    /* 5. Normal handoff to installed firmware */
    for (i = 0; i < 10; i++)
        FW[0x20 + i] = HANDOFF[i];
    FW[0x94 >> 2] = (HANDOFF[(0x94 - 0x80) >> 2] & ~4u) | 8u;
    FW[0x98 >> 2] = FW[0x68 >> 2];
    if (ldr) { dflush(); iinval(); } else cache_all();
    ((void (*)(void))FW[0])();
    halt();
}
