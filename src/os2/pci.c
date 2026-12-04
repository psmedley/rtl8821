/* SPDX-License-Identifier: GPL-2.0-only */
/*
 * pci.c - PCI discovery, flat 32-bit register-BAR MMIO (8/16/32-bit), IRQ entry,
 * and serialized 16-bit DevHlp context hook.
 *
 * The back end names which BAR holds its registers via g_bar_cfg (10h = BAR0, 18h = BAR2)
 * and its size via g_bar_len; "g_bar0" holds the physical address of that register BAR.
 */
#include "drv.h"

#define PCI_ADDR_PORT   0x0CF8
#define PCI_DATA_PORT   0x0CFC

#define PCI_CMD_MEM     0x0002
#define PCI_CMD_MASTER  0x0004
#define PCI_CMD_INTXDIS 0x0400

USHORT g_pci_bdf = 0xFFFF;
USHORT g_pci_ven, g_pci_dev, g_pci_subven, g_pci_subdev;
UCHAR  g_pci_rev, g_pci_irq;
ULONG  g_bar0;
UCHAR  g_bar_cfg = 0x10;                        /* configuration offset of register BAR (set by hw_pci_match) */
ULONG  g_bar_len = 0x00010000UL;

static volatile UCHAR *g_bar0_va;
USHORT g_nbarsel;                               /* 1 when register BAR flat mapping is active */
USHORT g_irq_hooked, g_irq_count, g_irq_spurious;

/* ---- PCI configuration mechanism #1 ------------------------------------------------- */
static ULONG cfg_addr(USHORT bdf, UCHAR reg)
{
   return 0x80000000UL | ((ULONG)bdf << 8) | ((ULONG)(reg & 0xFC));
}

static ULONG cfg_rd(USHORT bdf, UCHAR reg)
{
   USHORT fl;
   ULONG  v;

   fl = rt_irq_save();
   dd_outpd(PCI_ADDR_PORT, cfg_addr(bdf, reg));
   v = dd_inpd(PCI_DATA_PORT);
   rt_irq_restore(fl);
   return v;
}

static void cfg_wr(USHORT bdf, UCHAR reg, ULONG v)
{
   USHORT fl;

   fl = rt_irq_save();
   dd_outpd(PCI_ADDR_PORT, cfg_addr(bdf, reg));
   dd_outpd(PCI_DATA_PORT, v);
   rt_irq_restore(fl);
}

ULONG  pci_cfg_rd32(UCHAR reg)          { return cfg_rd(g_pci_bdf, reg); }
void   pci_cfg_wr32(UCHAR reg, ULONG v) { cfg_wr(g_pci_bdf, reg, v); }

USHORT pci_cfg_rd16(UCHAR reg)
{
   ULONG v = cfg_rd(g_pci_bdf, reg);
   return (USHORT)((reg & 2) ? (v >> 16) : (v & 0xFFFFUL));
}

void pci_cfg_wr16(UCHAR reg, USHORT val)
{
   ULONG v = cfg_rd(g_pci_bdf, reg);
   if (reg & 2) v = (v & 0x0000FFFFUL) | ((ULONG)val << 16);
   else         v = (v & 0xFFFF0000UL) | (ULONG)val;
   cfg_wr(g_pci_bdf, reg, v);
}

int pci_find(void)
{
   USHORT bus, dev, fn, bdf;
   U32    id, r, sub;

   for (bus = 0; bus < 256; bus++)
      for (dev = 0; dev < 32; dev++)
         for (fn = 0; fn < 8; fn++) {
            bdf = (USHORT)((bus << 8) | (dev << 3) | fn);
            id.l = cfg_rd(bdf, 0x00);
            if (id.w[0] == 0xFFFF) {
               if (fn == 0) break;
               continue;
            }
            sub.l = cfg_rd(bdf, 0x2C);
            if (hw_pci_match(id.w[0], id.w[1], sub.w[0], sub.w[1])) {
               g_pci_bdf    = bdf;
               g_pci_ven    = id.w[0];
               g_pci_dev    = id.w[1];
               r.l          = cfg_rd(bdf, 0x08);
               g_pci_rev    = r.b[0];
               g_pci_subven = sub.w[0];
               g_pci_subdev = sub.w[1];
               r.l          = cfg_rd(bdf, 0x3C);
               g_pci_irq    = r.b[0];
               r.l          = cfg_rd(bdf, g_bar_cfg);
               g_bar0       = r.l & 0xFFFFFFF0UL;
               if (r.b[0] & 0x01) {
                  dd_err("the register BAR is an I/O BAR", r.l);
                  g_bar0 = 0;
               } else if ((r.b[0] & 0x06) == 0x04 && cfg_rd(bdf, (UCHAR)(g_bar_cfg + 4)) != 0UL) {
                  dd_err("the register BAR is above 4 GB, not reachable", cfg_rd(bdf, (UCHAR)(g_bar_cfg + 4)));
                  g_bar0 = 0;
               }
               return 0;
            }
            if (fn == 0) {
               r.l = cfg_rd(bdf, 0x0C);
               if (!(r.b[2] & 0x80)) break;
            }
         }
   return -1;
}

int pci_enable(void)
{
   USHORT cmd, st;
   UCHAR  cap;
   USHORT guard = 0;

   cmd = pci_cfg_rd16(0x04);
   cmd |= PCI_CMD_MEM | PCI_CMD_MASTER;
   cmd &= ~PCI_CMD_INTXDIS;
   pci_cfg_wr16(0x04, cmd);

   st = pci_cfg_rd16(0x06);
   if (!(st & 0x0010))
      return 0;
   cap = (UCHAR)(pci_cfg_rd16(0x34) & 0xFC);
   while (cap && guard++ < 48) {
      U32 c;

      c.l = pci_cfg_rd32(cap);
      if (c.b[0] == 0x10) {
         USHORT lc = pci_cfg_rd16((UCHAR)(cap + 0x10));

         pci_cfg_wr16((UCHAR)(cap + 0x10), (USHORT)(lc & ~0x0003));
         break;
      }
      cap = (UCHAR)(c.b[1] & 0xFC);
   }
   return 0;
}

/* ---- Flat 32-bit BAR MMIO (8/16/32-bit) --------------------------------------------- */
int bar_map(void)
{
   if (g_bar0_va)
      return 0;
   if (!g_bar0)
      return -1;
   g_bar0_va = (volatile UCHAR *)phys_ioremap(g_bar0, g_bar_len ? g_bar_len : 0x10000UL);
   if (!g_bar0_va)
      return -2;
   g_nbarsel = 1;
   return 0;
}

ULONG mmio_rd(ULONG off)
{
   if (!g_bar0_va || off + 4 > g_bar_len)
      return 0xFFFFFFFFUL;
   return *(volatile ULONG *)(g_bar0_va + off);
}

void mmio_wr(ULONG off, ULONG v)
{
   if (!g_bar0_va || off + 4 > g_bar_len)
      return;
   *(volatile ULONG *)(g_bar0_va + off) = v;
}

USHORT mmio_rd16(ULONG off)
{
   if (!g_bar0_va || off + 2 > g_bar_len)
      return 0xFFFF;
   return *(volatile USHORT *)(g_bar0_va + off);
}

void mmio_wr16(ULONG off, USHORT v)
{
   if (!g_bar0_va || off + 2 > g_bar_len)
      return;
   *(volatile USHORT *)(g_bar0_va + off) = v;
}

UCHAR mmio_rd8(ULONG off)
{
   if (!g_bar0_va || off >= g_bar_len)
      return 0xFF;
   return *(volatile UCHAR *)(g_bar0_va + off);
}

void mmio_wr8(ULONG off, UCHAR v)
{
   if (!g_bar0_va || off >= g_bar_len)
      return;
   *(volatile UCHAR *)(g_bar0_va + off) = v;
}

/* ---- Serialized 16-bit DevHlp context hook (SMP safe with SOCKETS.SYS) -------------- */
static ULONG  g_hook;
static USHORT g_hook_ok;
USHORT        g_hook_runs, g_hook_armfail, g_lat_max, g_lat_n;
ULONG         g_lat_sum, g_busy_tot, g_busy_win, g_win_t;
USHORT        g_busy_max, g_in_hook;
static ULONG  g_irq_t;

/* Microsecond timing with the processor's time-stamp counter (low 32 bits: intervals up to about a second). */
extern ULONG rdtsc_lo(void);
#pragma aux rdtsc_lo = "rdtsc" value [eax] modify [edx];
ULONG         g_tpms;                                      /* time-stamp counter ticks per millisecond (0 = not measured yet) */
ULONG         g_hk_d_sum, g_hk_d_max, g_hk_b_sum, g_hk_b_max;   /* IRQ to hook delay, hook run time: ticks (sums in units of 256) */
USHORT        g_hk_tn;
static ULONG  g_irq_tsc, g_irq_pend, g_cal_tsc, g_cal_ms;

int hook_init(void)
{
   USHORT rc;

   if (g_hook_ok)
      return 0;
   KernSerialize16BitDD();
   rc = dd_dh_alloc_ctxhook(dd_ctxhook_offset(), &g_hook);
   KernUnserialize16BitDD();
   if (rc != 0)
      return -1;
   g_hook_ok = 1;
   return 0;
}

void hook_arm(void)
{
   if (g_hook_ok && dd_dh_arm_ctxhook(0UL, g_hook) != 0)
      g_hook_armfail++;
}

/* Called from startup16.asm:ctxhook_entry_16 -> rt32.asm:CTXHOOK32_. */
void __cdecl dd_hook_c(void)
{
   USHORT d = (USHORT)(dd_ms() - g_irq_t);
   ULONG  t0, t1, k0, k1, tn;

   if (d < 1000) {
      if (d > g_lat_max) g_lat_max = d;
      g_lat_sum += d;
      g_lat_n++;
   }
   g_hook_runs++;
   t0 = dd_ms();
   k0 = rdtsc_lo();
   if (g_irq_pend) {                                       /* delay from the first interrupt since the last run */
      tn = k0 - g_irq_tsc;
      if (tn > g_hk_d_max) g_hk_d_max = tn;
      g_hk_d_sum += tn >> 8;
      g_irq_pend = 0;
      g_hk_tn++;
   }
   if (g_cal_ms == 0 || (long)(t0 - g_cal_ms) > 1000L) {   /* ticks per ms, from two hook runs 200 ms to 1 s apart */
      g_cal_ms = t0;
      g_cal_tsc = k0;
   } else if ((long)(t0 - g_cal_ms) >= 200L) {
      g_tpms = (k0 - g_cal_tsc) / (t0 - g_cal_ms);
      g_cal_ms = t0;
      g_cal_tsc = k0;
   }
   g_in_hook = 1;
   hw_hook();
   g_in_hook = 0;
   ndis_hook_deliver();
   t1 = dd_ms();
   k1 = rdtsc_lo() - k0;
   if (k1 > g_hk_b_max) g_hk_b_max = k1;
   g_hk_b_sum += k1 >> 8;
   g_busy_tot += t1 - t0;
   g_busy_win += t1 - t0;
   if ((long)(t1 - g_win_t) >= 1000L) {
      if (g_busy_win > g_busy_max && g_busy_win < 1000UL * 2)
         g_busy_max = (USHORT)g_busy_win;
      g_busy_win = 0;
      g_win_t = t1;
   }
}

/* Interrupt time (called from startup16.asm:irq_entry_16 -> rt32.asm:IRQ32_). */
USHORT __cdecl dd_irq_c(void)
{
   if (!g_bar0_va || !hw_irq()) {
      g_irq_spurious++;
      return 0;
   }
   g_irq_count++;
   g_irq_t = dd_ms();
   if (!g_irq_pend) {
      g_irq_tsc = rdtsc_lo();
      g_irq_pend = 1;
   }
   dd_dh_eoi(g_pci_irq);
   hook_arm();
   return 1;
}

int irq_hook(void)
{
   USHORT rc;

   if (g_irq_hooked)
      return 0;
   if (g_pci_irq == 0 || g_pci_irq == 0xFF)
      return -1;
   KernSerialize16BitDD();
   rc = dd_dh_setirq(dd_irq_offset(), g_pci_irq, 1);
   KernUnserialize16BitDD();
   if (rc)
      return -2;
   g_irq_hooked = 1;
   return 0;
}

void irq_unhook(void)
{
   if (g_irq_hooked) {
      KernSerialize16BitDD();
      dd_dh_unsetirq(g_pci_irq);
      KernUnserialize16BitDD();
      g_irq_hooked = 0;
   }
}
