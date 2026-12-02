# SPDX-License-Identifier: GPL-2.0-only
# Unified mixed 16/32-bit LX PHYSDEVICE build with Open Watcom 2.0 (wcc386, wasm, wlink).
# Cross build on Linux (binl64 on PATH, WATCOM set):  make
# Native build on OS/2 / ArcaOS:  build.cmd
#
# One driver binary comes out of this tree:
#   RTL8821.OS2   Realtek RTL8821AE (PCI 10EC:8821, back end rtw/) AND
#                 Realtek RTL8821CE (PCI 10EC:C821, B821, back end rtw88/),
#                 dispatched at run time through rtl_mux.c.
CFLAGS = -bt=os2v2 -5r -omlinear -s -wx -ze -zl -zq -zdp -zff -zgf -mf -zp1 -j -nt=CODE32 -i=os2 -i=wlan
AFLAGS = -5p -bt=os2 -zq -i=os2

ASM    = startup16 ndis16 rt32 end16
OS2C   = strat pci mem ndis genmac dbg
WLANC  = sta
MUXC   = rtl_mux
RTWC   = rtw_io rtw_hal rtw_phy rtw_trx rtw_sta rtw_tbl
R88C   = r88_io r88_hal r88_phy r88_trx r88_sta r88_tbl
HDRS   = os2/kee.h os2/drv.h os2/os2dd.h os2/ndis.h wlan/hw.h wlan/wlan.h

OBJS   = $(addprefix obj/,$(addsuffix .obj,$(ASM) $(OS2C) $(WLANC) $(MUXC) $(RTWC) $(R88C)))

all: RTL8821.OS2

RTL8821.OS2: obj $(OBJS) rtl8821.lnk
	wlink @rtl8821.lnk

obj:
	mkdir -p obj

obj/%.obj: os2/%.asm os2/segments.inc
	wasm $(AFLAGS) -fo=$@ $<

obj/%.obj: os2/%.c $(HDRS)
	wcc386 $(CFLAGS) -fo=$@ $<

obj/%.obj: wlan/%.c $(HDRS)
	wcc386 $(CFLAGS) -fo=$@ $<

obj/%.obj: %.c $(HDRS)
	wcc386 $(CFLAGS) -fo=$@ $<

obj/%.obj: rtw/%.c $(HDRS) rtw/rtw.h
	wcc386 $(CFLAGS) -i=rtw -fo=$@ $<

obj/%.obj: rtw88/%.c $(HDRS) rtw88/r88.h
	wcc386 $(CFLAGS) -i=rtw88 -fo=$@ $<

clean:
	rm -rf obj RTL8821.OS2 RTL8821.map

.PHONY: all clean
