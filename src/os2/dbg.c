/* SPDX-License-Identifier: GPL-2.0-only */
/*
 * dbg.c - COM1 trace, helpers, firmware upload, debug commands, and \DEV\WRND32$ status text.
 */
#include "drv.h"

extern ULONG g_cs32_start, g_cs32_len, g_ds32_start, g_ds32_len;

ULONG g_last_err;
char *g_last_err_txt = "";

/* ---- helpers (native 32-bit) -------------------------------------------------------- */
ULONG  u32_div(ULONG n, ULONG d)            { return d ? (n / d) : 0UL; }
void   put16(UCHAR *p, USHORT v)            { p[0] = (UCHAR)v; p[1] = (UCHAR)(v >> 8); }
void   put32(UCHAR *p, ULONG v)             { p[0] = (UCHAR)v; p[1] = (UCHAR)(v >> 8); p[2] = (UCHAR)(v >> 16); p[3] = (UCHAR)(v >> 24); }
USHORT get16(UCHAR *p)                      { return (USHORT)(p[0] | ((USHORT)p[1] << 8)); }
ULONG  get32(UCHAR *p)                      { return (ULONG)p[0] | ((ULONG)p[1] << 8) | ((ULONG)p[2] << 16) | ((ULONG)p[3] << 24); }

void fmemcpy(UCHAR *d, UCHAR *s, USHORT n)  { if (n) rt_movmem(d, s, n); }
void fmemset(UCHAR *d, UCHAR c, USHORT n)   { if (n) rt_setmem(d, c, n); }

int fmemeq(UCHAR *a, UCHAR *b, USHORT n)
{
   while (n--)
      if (*a++ != *b++)
         return 0;
   return 1;
}

/* ---- trace -------------------------------------------------------------------------- */
void tstr(const char *s)
{
   while (*s)
      tcom(*s++);
}

void th8(UCHAR b)
{
   static const char hx[] = "0123456789ABCDEF";

   tcom(hx[(b >> 4) & 0x0F]);
   tcom(hx[b & 0x0F]);
}

void th16(USHORT w) { th8((UCHAR)(w >> 8)); th8((UCHAR)w); }
void th32(ULONG v)  { th16((USHORT)(v >> 16)); th16((USHORT)v); }
void tnl(void)      { tcom(13); tcom(10); }

void dd_err(const char *what, ULONG v)
{
   g_last_err_txt = (char *)what;
   g_last_err = v;
   tstr("[" DRV_NAME ": ");
   tstr(what);
   tcom(' ');
   th32(v);
   tcom(']');
   tnl();
}

/* ---- upload / command stream -------------------------------------------------------- */
#define K_NONE     0
#define K_FW       1
#define K_WRONGFW  2
#define K_TEXT     3

static USHORT g_wr_sfn = 0xFFFF, g_wr_kind, g_wr_err;
static USHORT g_wr_ign;
static USHORT g_wr_n, g_wr_first, g_wr_kindlast, g_wr_errlast, g_wr_rc, g_wr_streams, g_wr_closed;
static UCHAR  g_wr_head[4];
static char   g_cmd[82];
static USHORT g_cmdn;
static USHORT g_rd_sfn = 0xFFFF, g_rd_done;
static ULONG  g_dbg_val, g_dbg_addr;
static USHORT g_dbg_n;

static ULONG hexval(const char *p)
{
   ULONG v = 0;

   while (*p == ' ') p++;
   for (;; p++) {
      char c = *p;
      USHORT d;

      if (c >= '0' && c <= '9') d = (USHORT)(c - '0');
      else if (c >= 'a' && c <= 'f') d = (USHORT)(c - 'a' + 10);
      else if (c >= 'A' && c <= 'F') d = (USHORT)(c - 'A' + 10);
      else break;
      v = (v << 4) | d;
   }
   return v;
}

static void run_cmd(void)
{
   char *c = g_cmd;

   while (*c == ' ') c++;
   if (c[0] == 'u' && c[1] == 'p') {
      if (!g_hw_ready) { g_hw_failed = 0; hw_up(); }
   } else if (c[0] == 's' && c[1] == 'c') {
      if (g_hw_ready) hw_scan();
   } else if (c[0] == 'j' && c[1] == 'o') {
      if (g_hw_ready) {
         char *q = c + 2;
         UCHAR n = 0;

         while (*q == ' ') q++;
         while (q[n] && n < 32) n++;
         sta_set_want((UCHAR *)q, n, 1);
         tstr("[join rc "); th16((USHORT)(sta_join(NULL, 1) & 0xFFFF)); tstr(" fail "); th16(g_jfail); tcom(']'); tnl();
      }
   } else if (c[0] == 'l' && c[1] == 'e') {
      if (g_hw_ready) sta_leave();
   } else if (c[0] == 'r' && c[1] == ' ') {
      if (bar_map() == 0) {
         ULONG a = hexval(c + 2);

         g_dbg_addr = a;
         g_dbg_val = mmio_rd(a);
         g_dbg_n++;
         tstr("[r "); th32(a); tcom('='); th32(g_dbg_val); tcom(']'); tnl();
      }
   } else if (hw_cmd(c)) {
      g_dbg_n++;
   }
}

void dd_dev_open(USHORT sfn)
{
   (void)sfn;
}

void dd_dev_close(USHORT sfn)
{
   if (sfn == g_rd_sfn)
      g_rd_sfn = 0xFFFF;
   if (sfn != g_wr_sfn)
      return;
   nic_lock();
   g_wr_closed++;
   g_wr_kindlast = g_wr_kind;
   g_wr_errlast = g_wr_err;
   if (g_wr_kind == K_WRONGFW) {
      tstr("[firmware copy ignored: image is for the other RTL8821 chipset]"); tnl();
   } else if (g_wr_kind == K_FW && g_wr_ign) {
      tstr("[firmware copy ignored: the adapter is running]"); tnl();
   } else if (g_wr_kind == K_FW) {
      g_fwblob.done = (USHORT)(g_wr_err ? 0 : 1);
      tstr("[fw ");
      th32(g_fwblob.len);
      tstr(g_wr_err ? " FAILED]" : " loaded]");
      tnl();
      if (!g_wr_err && !g_hw_ready) {
         g_hw_failed = 0;
         hw_up();
      }
   } else if (g_wr_kind == K_TEXT && g_cmdn) {
      g_cmd[g_cmdn] = 0;
      run_cmd();
   }
   g_wr_sfn = 0xFFFF;
   g_wr_kind = K_NONE;
   g_cmdn = 0;
   nic_unlock();
}

void dd_dev_write(USHORT sfn, ULONG phys, USHORT n)
{
   UCHAR *va;
   USHORT i;

   if (!n)
      return;
   nic_lock();
   g_wr_n++;
   if (sfn != g_wr_sfn) {
      UCHAR  head[32];
      USHORT k = (n < sizeof(head)) ? n : (USHORT)sizeof(head);

      g_wr_streams++;
      g_wr_first = n;
      g_wr_rc = 0;
      g_wr_sfn = sfn;
      g_wr_err = 0;
      g_wr_ign = 0;
      g_cmdn = 0;
      rt_setmem(head, 0, sizeof(head));
      va = (UCHAR *)phys_ioremap(phys, k);
      if (va) {
         rt_movmem(head, va, k);
         phys_iounmap(va);
      }
      for (i = 0; i < 4; i++)
         g_wr_head[i] = head[i];
      if (hw_fw_is_mine(head, k))
         g_wr_kind = K_FW;
      else if (hw_fw_is_other(head, k))
         g_wr_kind = K_WRONGFW;
      else
         g_wr_kind = K_TEXT;
      g_wr_kindlast = g_wr_kind;
      if (g_wr_kind == K_FW) {
         if (g_hw_ready) {
            g_wr_ign = 1;
            g_wr_err = 1;
         } else {
            blob_reset(&g_fwblob);
         }
      }
   }
   if (g_wr_kind == K_WRONGFW) {
      /* Ignore bytes of a firmware file belonging to the other chipset */
   } else if (g_wr_kind == K_FW) {
      if (!g_wr_err) {
         int rc = blob_write(&g_fwblob, phys, n);

         if (rc) {
            g_wr_err = 1;
            g_wr_rc = (USHORT)(-rc);
         }
      }
   } else {
      va = (UCHAR *)phys_ioremap(phys, n);
      if (va) {
         for (i = 0; i < n; i++) {
            char c = (char)va[i];

            if (c == '\r' || c == '\n') {
               if (g_cmdn) {
                  g_cmd[g_cmdn] = 0;
                  run_cmd();
                  g_cmdn = 0;
               }
            } else if (g_cmdn < sizeof(g_cmd) - 1)
               g_cmd[g_cmdn++] = c;
         }
         phys_iounmap(va);
      }
   }
   nic_unlock();
}

/* ---- status text (16 KB in flat DATA32) --------------------------------------------- */
static char   g_txt[16384];
static USHORT g_tn;

static void ps(const char *s) { while (*s && g_tn < sizeof(g_txt) - 1) g_txt[g_tn++] = *s++; }
static void pfs(char *s, USHORT max) { while (max-- && *s && g_tn < sizeof(g_txt) - 1) g_txt[g_tn++] = *s++; }
static void ph(ULONG v, USHORT digits)
{
   static const char hx[] = "0123456789ABCDEF";
   USHORT i;

   for (i = digits; i > 0; i--) {
      USHORT d = (USHORT)((v >> ((i - 1) * 4)) & 0x0FUL);

      if (g_tn < sizeof(g_txt) - 1) g_txt[g_tn++] = hx[d];
   }
}
static void nl(void) { ps("\r\n"); }

extern ULONG  g_tpms, g_hk_d_sum, g_hk_d_max, g_hk_b_sum, g_hk_b_max;
extern ULONG  g_hk_tn, g_hk_runs32;
extern USHORT g_ind_drop_busy, g_ind_drop_off, g_ind_tmo, g_ind_reent, g_q_hi, g_hook_n, g_hook_max;
extern USHORT g_hook_runs, g_lat_max, g_lat_n, g_busy_max;
extern ULONG  g_lat_sum, g_busy_tot;
extern ULONG  g_oidlog[], g_oidlog_st[];
extern UCHAR  g_oidlog_set[];
extern USHORT g_oidlog_n, g_ioctl_n, g_bad_n, g_bad_cf;
USHORT ndis_state(USHORT what);

static void build_status(void)
{
   USHORT i;

   g_tn = 0;
   ps("DRIVER=" DRV_NAME " " DRV_VERSION " " DRV_BUILD " built " __DATE__ " " __TIME__); nl();
   ps("MIXED32 CODE="); ph(g_cs32_start, 8); ps(" LEN="); ph(g_cs32_len, 8);
   ps(" DATA="); ph(g_ds32_start, 8); ps(" LEN="); ph(g_ds32_len, 8);
   ps(" DMACHUNKS="); ph(dma_nchunks(), 2); ps(" DATA16SEL="); ph(g_data16_sel, 4); nl();
   {
      USHORT c;

      ps("DMAPOOL free bytes per chunk:");
      for (c = 0; c < dma_nchunks(); c++) { ps(" "); ph(dma_chunk_free(c), 4); }
      nl();
   }
   ps("ADAPTER="); ps(hw_name()); nl();
   ps("PCI="); ph(g_pci_bdf, 4); ps(" ID="); ph(g_pci_ven, 4); ps(":"); ph(g_pci_dev, 4);
   ps(" SUB="); ph(g_pci_subven, 4); ps(":"); ph(g_pci_subdev, 4);
   ps(" REV="); ph(g_pci_rev, 2); ps(" IRQ="); ph(g_pci_irq, 2); ps(" BAR2="); ph(g_bar0, 8); nl();
   ps("WRITE streams="); ph(g_wr_streams, 4); ps(" closed="); ph(g_wr_closed, 4); ps(" writes="); ph(g_wr_n, 4);
   ps(" first="); ph(g_wr_first, 4); ps(" head="); for (i = 0; i < 4; i++) ph(g_wr_head[i], 2);
   ps(" kind="); ph(g_wr_kindlast, 1); ps(" (1 fw, 2 other-fw, 3 text) err="); ph(g_wr_errlast, 1); ps(" rc="); ph(g_wr_rc, 1);
   ps(" blocks="); ph(g_fwblob.nblk, 2); nl();
   ps("FWFILE="); ps(hw_fw_name()); ps(" LEN="); ph(g_fwblob.len, 8); ps(g_fwblob.done ? " loaded" : " missing"); nl();
   ps("STATE="); ph(g_hw_state, 4); ps(g_hw_ready ? " READY" : (g_hw_failed ? " FAILED" : " DOWN")); nl();
   ps("MAC=");
   for (i = 0; i < 6; i++) { ph(g_mymac[i], 2); if (i < 5) ps(":"); }
   ps(g_cfgmac ? " (PROTOCOL.INI NETADDRESS)" : (g_mac_late ? " (placeholder: the stack bound before the firmware)" : " (adapter)")); ps(" HWMAC=");
   for (i = 0; i < 6; i++) { ph(g_hw_mac[i], 2); if (i < 5) ps(":"); }
   nl();
   ps("NETS="); ph(g_nnet, 4); ps(" IRQS="); ph(g_irq_count, 4); ps(" SPUR="); ph(g_irq_spurious, 4);
   ps(" HOOK="); ph(g_hook_runs, 4); ps(" IRQHOOKED="); ph(g_irq_hooked, 1);
   ps(" MSI="); ph(g_msi, 1); ps("/"); ph(g_msi_irq, 2); ps("/stage"); ph(g_msi_stage, 1); ps("/att"); ph(g_psd_attach_rc, 4);
   ps("/rc"); ph((ULONG)g_msi_rc, 8); ps("/sirq"); ph(g_msi_sirq, 4); ps("/calls"); ph(g_irq_calls, 2); ps("/ar"); ph(g_msi_ar, 4);
   ps(" RM=stage"); ph(g_rm_stage, 1); ps("/"); ph((ULONG)g_rm_rc, 4); ps("/irq"); ph((ULONG)g_rm_irq_rc, 4);
   ps(" PIN="); ph(g_pci_pin, 1); ps(" BARWIN="); ph(g_nbarsel, 2); nl();
   ps("IOCTLS="); ph(g_ioctl_n, 4); ps(" OTHER="); ph(g_bad_n, 4); ps(" LASTOTHER(cat/func)="); ph(g_bad_cf, 4);
   ps(" LANNUM="); ph(g_lannum, 2); nl();
   {
      USHORT n = g_oidlog_n, first = (n > 16) ? (USHORT)(n - 16) : 0, k;

      for (k = first; k < n; k++) {
         ps(g_oidlog_set[k % 16] ? "SET " : "GET "); ph(g_oidlog[k % 16], 8);
         ps(" -> "); ph(g_oidlog_st[k % 16], 8); nl();
      }
   }
   ps("LASTERR="); ps(g_last_err_txt); ps(" "); ph(g_last_err, 8); nl();
   ps("DBG=");  ph(g_dbg_n, 4); ps(" ADDR="); ph(g_dbg_addr, 8); ps(" VAL="); ph(g_dbg_val, 8); nl();
   ps("LINK="); ps(g_joined ? "JOINED " : "none "); ph(g_jch, 2); ps(" AID="); ph(g_jaid, 4);
   ps(" JFAIL="); ph(g_jfail, 2); ps(g_open_net ? " OPEN" : " RSN"); ps(g_ptk_on ? " PTK" : " nokey");
   ps(g_authorized ? " AUTHORIZED" : ""); ps(g_jht ? (g_j80 ? " VHT80" : (g_j40 ? " HT40" : " HT20")) : " legacy"); ps(" NSS="); ph(g_jnss, 1); ps(" SCO="); ph(g_jsco, 1); nl();
   ps("BAND mode="); ph(g_bandmode, 1); ps(" (0 auto, 5 only 5 GHz, 2 only 2.4 GHz) fail5="); ph(g_fail5, 1); nl();
   ps("WIDTH maxwidth="); ph(g_maxw, 1);
   if (g_jnet) {
      ps(" ap: vhtcaps="); ph(g_jnet->vht, 1); ps(" vht80="); ph(g_jnet->vhtw, 1); ps(" centre="); ph(g_jnet->vcf0, 2);
      ps(" ht40="); ph(g_jnet->ht40, 1); ph(g_jnet->htw, 1); ps(" sco="); ph(g_jnet->sco, 1);
      ps(" nvm80="); ph(hw_chan_vht80(g_jnet->ch), 1); ps(" nvm40="); ph(hw_chan_ht40(g_jnet->ch), 1);
   }
   nl();
   ps("DATA rx="); ph(g_rx_data, 4); ps(" ndis="); ph(g_rx_ndis, 4); ps(" eapol="); ph(g_rx_eapol, 4);
   ps(" nobuf="); ph(g_rx_nobuf, 4); ps(" drop="); for (i = 0; i < 8; i++) { ph(g_rx_drop[i], 4); ps(i < 7 ? "," : ""); }
   ps(" 8023 rx="); ph(g_rx_8023, 4); ps(" 8023 tx="); ph(g_tx_8023, 4); ps(" tx="); ph(g_tx_data, 4); ps(" txbusy="); ph(g_tx_busy, 4); ps(" EAPOLQ="); ph(sta_eapol_count(), 2); nl();
   {
      ULONG tpu = u32_div(g_tpms, 1000);                  /* ticks per microsecond                              */

      if (tpu == 0) tpu = 1;
      ps("LATUS (microseconds, first interrupt to hook run / hook run time) delay avg="); ph(g_hk_tn ? u32_div(u32_div(g_hk_d_sum, g_hk_tn) << 8, tpu) : 0, 6);
      ps(" max="); ph(u32_div(g_hk_d_max, tpu), 6);
      ps(" run avg="); ph(g_hk_runs32 ? u32_div(u32_div(g_hk_b_sum, g_hk_runs32) << 8, tpu) : 0, 6);
      ps(" max="); ph(u32_div(g_hk_b_max, tpu), 6); ps(" ticks/ms="); ph(g_tpms, 8); nl();
   }
   ps("NDISIND dropped(busy,off)="); ph(g_ind_drop_busy, 4); ps(","); ph(g_ind_drop_off, 4); ps(" timeouts="); ph(g_ind_tmo, 4);
   ps(" reentered="); ph(g_ind_reent, 4); ps(" queue-high="); ph(g_q_hi, 2); ps(" hook-runs="); ph(g_hook_n, 4); ps(" hook-max="); ph(g_hook_max, 4); nl();
   ps("NDIS reg="); ph(ndis_state(8), 1); ps(" status="); ph(ndis_state(0), 4); ps(" filter="); ph(ndis_state(1), 4);
   ps(" rxbufs="); ph(ndis_state(6), 2); ps(" txbuf="); ph(ndis_state(7), 1); ps(" tx="); ph(ndis_state(2), 4);
   ps(" txhw="); ph(ndis_state(3), 4); ps(" rx="); ph(ndis_state(4), 4); ps(" nobuf="); ph(ndis_state(5), 4); nl();
   ps("MGMTRX(from the AP, subtype 0-15; 1 assoc resp, 11 auth, 12 deauth, 10 disassoc, 13 action)=");
   for (i = 0; i < 16; i++) { ph(g_rx_mgmt[i], 2); ps(i < 15 ? "," : ""); }
   nl();
   ps("BA(rx aggregation) sessions="); ph(g_ba_started, 4); ps(" refused="); ph(g_ba_refused, 4); ps(" ended="); ph(g_ba_stopped, 4);
   ps(" direct="); ph(g_ba_direct, 4); ps(" reordered="); ph(g_ba_rel, 4); ps(" old="); ph(g_ba_old, 4);
   ps(" dup="); ph(g_ba_dup, 4); ps(" timeouts="); ph(g_ba_to, 4); ps(" maxheld="); ph(g_ba_max, 2);
   ps(" refusedwhy(nobuf,hw)="); ph(g_ba_why_nobuf, 2); ps(","); ph(g_ba_why_hw, 2);
   ps(" bufs="); ph(g_ba_nbufs, 2); ps(" refusedtids="); ph(g_ba_ref_tids, 4); ps(" lastpar="); ph(g_ba_ref_par, 4); nl();
   ps("TXBA(tx aggregation) qosframes="); ph(g_tx_qos, 4); ps(" addba="); ph(g_atx_req, 4); ps(" accepted="); ph(g_atx_ok, 4);
   ps(" refused="); ph(g_atx_refused, 4); ps(" timeouts="); ph(g_atx_timeout, 4); ps(" delba="); ph(g_atx_delba, 4); nl();
   ps("LAT irq2hook max="); ph(g_lat_max, 4); ps("ms n="); ph(g_lat_n, 4);
   ps(" avg="); ph(g_lat_n ? u32_div(g_lat_sum, g_lat_n) : 0, 4); ps("ms service busy total="); ph(g_busy_tot, 8);
   ps("ms worst-second="); ph(g_busy_max, 4); ps("ms hooks="); ph(g_hook_runs, 4); ps(" irqs="); ph(g_irq_count, 4); nl();
   {
      USHORT k, n = (g_ev_n > 24) ? 24 : g_ev_n, c, a;
      ULONG  t;

      ps("EV (time ms, code, arg; newest last; codes in wlan.h) total="); ph(g_ev_n, 4); nl();
      for (k = 0; k < n; k++) {
         t = ev_get(k, &c, &a);
         ps("EV "); ph(t, 8); ps(" "); ph(c, 2); ps(" "); ph(a, 4); nl();
      }
   }
   hw_status(ps, ph, nl);
   for (i = 0; i < g_nnet; i++) {
      ps("NET="); ph(g_net[i].ch, 2); ps(" ");
      ph((ULONG)(UCHAR)g_net[i].rssi, 2); ps(g_net[i].htc ? " HT " : " -- ");
      pfs(g_net[i].ssid, g_net[i].len); nl();
   }
}

USHORT dd_dev_read(USHORT sfn, ULONG phys, USHORT n)
{
   UCHAR *va;
   USHORT k;

   if (sfn == g_rd_sfn && g_rd_done)
      return 0;
   g_rd_sfn  = sfn;
   g_rd_done = 1;
   nic_lock();
   build_status();
   k = (g_tn < n) ? g_tn : n;
   va = (UCHAR *)phys_ioremap(phys, k ? k : 1);
   if (va) {
      if (k)
         rt_movmem(va, g_txt, k);
      phys_iounmap(va);
   } else {
      k = 0;
   }
   nic_unlock();
   return k;
}
