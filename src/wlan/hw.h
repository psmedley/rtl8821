/* SPDX-License-Identifier: GPL-2.0-only */
/*
 * hw.h - the contract between the chip-independent part of the driver (OS/2 plumbing in os2/, the station in
 * wlan/) and the chip back ends (rtw/ for Realtek RTL8821AE and rtw88/ for Realtek RTL8821CE), dispatched
 * at run time through rtl_mux.c according to the PCI device ID found at INIT.
 *
 * All functions run at task time under nic_lock() unless marked otherwise.
 */
#ifndef HW_H
#define HW_H

struct net_s;

/* ---- back-end operations table (implemented by rtw/ and rtw88/) ----------------------------------- */
typedef struct hw_ops_s {
   int    (*pci_match)(USHORT ven, USHORT dev, USHORT subven, USHORT subdev);
   char  *(*name)(void);
   char  *(*fw_name)(void);
   int    (*fw_is_mine)(UCHAR FAR *head, USHORT n);
   int    (*up)(void);
   void   (*down)(void);
   void   (*service)(void);
   int    (*wait)(USHORT *flag, USHORT ms);
   USHORT (*irq)(void);
   void   (*hook)(void);
   void   (*status)(void (*ps)(const char *), void (*ph)(ULONG v, USHORT digits), void (*nl)(void));
   int    (*cmd)(char *c);
   int    (*scan)(void);
   int    (*chan_vht80)(UCHAR ch);
   int    (*chan_ht40)(UCHAR ch);
   int    (*join_prepare)(struct net_s *n);
   int    (*join_complete)(void);
   void   (*leave)(void);
   int    (*mgmt_tx)(UCHAR FAR *frame, USHORT len);
   int    (*key_set)(UCHAR FAR *key, USHORT klen, USHORT pairwise, UCHAR idx);
   int    (*key_clear)(USHORT pairwise, UCHAR idx);
   int    (*data_tx)(UCHAR FAR *hdr, USHORT hlen, UCHAR FAR *body, USHORT blen, USHORT flags);
} hw_ops_t;

extern const hw_ops_t g_rtw_ops;                /* RTL8821AE back end (src/rtw/)                     */
extern const hw_ops_t g_r88_ops;                /* RTL8821CE back end (src/rtw88/)                   */

/* ---- identity ------------------------------------------------------------------------------------- */
int    hw_pci_match(USHORT ven, USHORT dev, USHORT subven, USHORT subdev); /* INIT: 1 = supported    */
char  *hw_name(void);                           /* the adapter's name (after a match)                */
char  *hw_fw_name(void);                        /* the firmware file the device needs                */
int    hw_fw_is_mine(UCHAR FAR *head, USHORT n);   /* 1 = firmware for the active chipset            */
int    hw_fw_is_other(UCHAR FAR *head, USHORT n);  /* 1 = firmware for another supported chipset     */
UCHAR  hw_vendor_oui(USHORT i);                 /* OID_GEN_VENDOR_ID bytes 0..2                      */

/* ---- state ---------------------------------------------------------------------------------------- */
extern USHORT g_hw_ready;                       /* firmware running, station usable                  */
extern USHORT g_hw_failed;                      /* bring-up failed; "up" on the device retries       */
extern USHORT g_hw_state;                       /* bring-up step reached (status text)               */
extern UCHAR  g_hw_mac[6];                      /* the adapter's own address (eFuse)                 */
extern UCHAR  g_hw_nss;                         /* receive spatial streams (1T1R = 1)                */

int    hw_up(void);                             /* full bring-up; 0 = ready                          */
void   hw_down(void);
void   hw_service(void);                        /* process completed work: never blocks              */
int    hw_wait(USHORT *flag, USHORT ms);        /* service until *flag != 0; 0 = set, -1 = timeout   */
USHORT hw_irq(void);                            /* INTERRUPT TIME: 1 = ours (device masked)          */
void   hw_hook(void);                           /* context hook: service, then unmask the interrupt  */
void   hw_status(void (*ps)(const char *), void (*ph)(ULONG v, USHORT digits), void (*nl)(void));
int    hw_cmd(char *c);                         /* a debug command line the back end knows: 1 = ok   */

/* ---- station operations --------------------------------------------------------------------------- */
int    hw_scan(void);                           /* blocking full scan; results through sta_beacon()  */
int    hw_chan_vht80(UCHAR ch);                 /* 1 = 80 MHz (VHT) is allowed on this channel       */
int    hw_chan_ht40(UCHAR ch);                  /* 1 = 40 MHz is allowed on this channel             */
int    hw_join_prepare(struct net_s *n);        /* go to the AP's channel, prepare hardware          */
int    hw_join_complete(void);                  /* associated: AID, rates, HT/VHT from g_j*          */
void   hw_leave(void);                          /* undo hw_join_prepare / hw_join_complete           */
int    hw_mgmt_tx(UCHAR FAR *frame, USHORT len);   /* a complete management frame; 0 = queued        */
int    hw_ba_start(UCHAR tid, USHORT ssn, USHORT win);
int    hw_ba_stop(UCHAR tid);
int    hw_txagg_active(void);
int    hw_txagg_ok(void);
USHORT hw_qos_sn(void);
void   hw_txagg_offer(UCHAR tid, USHORT win);
void   hw_txagg_stop(UCHAR tid);
int    hw_key_set(UCHAR FAR *key, USHORT klen, USHORT pairwise, UCHAR idx);
int    hw_key_clear(USHORT pairwise, UCHAR idx);

/* An 802.11 data frame: hdr = 802.11 header (24 bytes, To-DS), body = LLC/SNAP + payload.
 * flags: HWTX_PROTECT = encrypt with the pairwise key. Returns 0 queued, -2 busy. */
#define HWTX_PROTECT    0x0001
#define HWTX_EAPOL      0x0002
int    hw_data_tx(UCHAR FAR *hdr, USHORT hlen, UCHAR FAR *body, USHORT blen, USHORT flags);

#endif
