/* SPDX-License-Identifier: GPL-2.0-only */
/*
 * rtl_mux.c - Runtime chipset dispatcher unifying the RTL8821AE (src/rtw/) and
 * RTL8821CE (src/rtw88/) back ends into a single RTL8821.OS2 driver binary.
 *
 * At INIT, pci_find() probes each PCI function through hw_pci_match():
 *   - 10EC:8821        -> selects g_rtw_ops (RTL8821AE, rtlwifi-based back end)
 *   - 10EC:C821 / B821 -> selects g_r88_ops (RTL8821CE, rtw88-based back end)
 * All subsequent hw_* calls forward directly to the selected operations table.
 */
#include "drv.h"

USHORT g_hw_ready, g_hw_failed, g_hw_state;
UCHAR  g_hw_mac[6];
UCHAR  g_hw_nss = 1;                            /* both RTL8821AE and RTL8821CE are 1T1R (1 stream) */

static const hw_ops_t *g_hw;
static char *g_unmatched_name = "no Realtek RTL8821AE / RTL8821CE adapter";

int hw_pci_match(USHORT ven, USHORT dev, USHORT subven, USHORT subdev)
{
   if (g_rtw_ops.pci_match(ven, dev, subven, subdev)) {
      g_hw = &g_rtw_ops;
      return 1;
   }
   if (g_r88_ops.pci_match(ven, dev, subven, subdev)) {
      g_hw = &g_r88_ops;
      return 1;
   }
   if (!g_hw && ven == 0x10EC && dev == 0x8812)
      g_unmatched_name = "Realtek RTL8812AE (2x2): recognised, not supported by this driver";
   return 0;
}

char *hw_name(void)
{
   return g_hw ? g_hw->name() : g_unmatched_name;
}

char *hw_fw_name(void)
{
   return g_hw ? g_hw->fw_name() : "RTL8821AE.FW or RTL8821CE.FW";
}

int hw_fw_is_mine(UCHAR *head, USHORT n)
{
   return g_hw ? g_hw->fw_is_mine(head, n) : 0;
}

int hw_fw_is_other(UCHAR *head, USHORT n)
{
   const hw_ops_t *other;

   if (!g_hw)
      return 0;
   other = (g_hw == &g_rtw_ops) ? &g_r88_ops : &g_rtw_ops;
   return other->fw_is_mine(head, n);
}

UCHAR hw_vendor_oui(USHORT i)
{
   static const UCHAR rtk[3] = { 0x00, 0xE0, 0x4C };

   if (g_hw_mac[0] | g_hw_mac[1] | g_hw_mac[2])
      return g_hw_mac[i < 3 ? i : 0];
   return rtk[i < 3 ? i : 0];
}

int    hw_up(void)                                               { return g_hw ? g_hw->up() : -1; }
void   hw_down(void)                                             { if (g_hw) g_hw->down(); }
void   hw_service(void)                                          { if (g_hw) g_hw->service(); }
int    hw_wait(USHORT *flag, USHORT ms)                          { return g_hw ? g_hw->wait(flag, ms) : -1; }
USHORT hw_irq(void)                                              { return g_hw ? g_hw->irq() : 0; }
void   hw_hook(void)                                             { if (g_hw) g_hw->hook(); }
void   hw_status(void (*ps)(const char *), void (*ph)(ULONG v, USHORT digits), void (*nl)(void))
{
   if (g_hw) g_hw->status(ps, ph, nl);
}
int    hw_cmd(char *c)                                           { return g_hw ? g_hw->cmd(c) : 0; }
int    hw_scan(void)                                             { return g_hw ? g_hw->scan() : -1; }
int    hw_chan_vht80(UCHAR ch)                                   { return g_hw ? g_hw->chan_vht80(ch) : 0; }
int    hw_chan_ht40(UCHAR ch)                                    { return g_hw ? g_hw->chan_ht40(ch) : 0; }
int    hw_join_prepare(struct net_s *n)                          { return g_hw ? g_hw->join_prepare(n) : -1; }
int    hw_join_complete(void)                                    { return g_hw ? g_hw->join_complete() : -1; }
void   hw_leave(void)                                            { if (g_hw) g_hw->leave(); }
int    hw_mgmt_tx(UCHAR *frame, USHORT len)                      { return g_hw ? g_hw->mgmt_tx(frame, len) : -1; }
int    hw_key_set(UCHAR *key, USHORT klen, USHORT pw, UCHAR idx) { return g_hw ? g_hw->key_set(key, klen, pw, idx) : -1; }
int    hw_key_clear(USHORT pw, UCHAR idx)                        { return g_hw ? g_hw->key_clear(pw, idx) : -1; }
int    hw_data_tx(UCHAR *hdr, USHORT hlen, UCHAR *body, USHORT blen, USHORT flags)
{
   return g_hw ? g_hw->data_tx(hdr, hlen, body, blen, flags) : -1;
}

/* Receive BA is handled autonomously by both chips' MACs + wlan/sta.c reorder buffer; TX aggregation is not offered. */
int    hw_ba_start(UCHAR tid, USHORT ssn, USHORT win)            { (void)tid; (void)ssn; (void)win; return 0; }
int    hw_ba_stop(UCHAR tid)                                     { (void)tid; return 0; }
int    hw_txagg_active(void)                                     { return 0; }
int    hw_txagg_ok(void)                                         { return 0; }
USHORT hw_qos_sn(void)                                           { return 0; }
void   hw_txagg_offer(UCHAR tid, USHORT win)                     { (void)tid; (void)win; }
void   hw_txagg_stop(UCHAR tid)                                  { (void)tid; }
