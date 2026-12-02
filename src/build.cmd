@echo off
rem SPDX-License-Identifier: GPL-2.0-only
rem Build unified mixed 16/32-bit RTL8821.OS2 (RTL8821AE + RTL8821CE) on OS/2 / ArcaOS
rem with Open Watcom 2.0 (wcc386, wasm, wlink).
rem usage: build    (run in rtl8821\src; objects go to obj\, the driver to RTL8821.OS2)
if "%WATCOM%"=="" set WATCOM=C:\WATCOM
set PATH=%WATCOM%\binp;%PATH%
set beginlibpath=%WATCOM%\binp\dll
set INCLUDE=
if not exist obj mkdir obj
for %%f in (startup16 ndis16 rt32 end16) do wasm -5p -bt=os2 -zq -i=os2 -fo=obj\%%f.obj os2\%%f.asm
for %%f in (strat pci mem ndis genmac dbg) do wcc386 -bt=os2v2 -5r -omlinear -s -wx -ze -zl -zq -zdp -zff -zgf -mf -zp1 -j -nt=CODE32 -i=os2 -i=wlan -fo=obj\%%f.obj os2\%%f.c
for %%f in (sta) do wcc386 -bt=os2v2 -5r -omlinear -s -wx -ze -zl -zq -zdp -zff -zgf -mf -zp1 -j -nt=CODE32 -i=os2 -i=wlan -fo=obj\%%f.obj wlan\%%f.c
for %%f in (rtl_mux) do wcc386 -bt=os2v2 -5r -omlinear -s -wx -ze -zl -zq -zdp -zff -zgf -mf -zp1 -j -nt=CODE32 -i=os2 -i=wlan -fo=obj\%%f.obj %%f.c
for %%f in (rtw_io rtw_hal rtw_phy rtw_trx rtw_sta rtw_tbl) do wcc386 -bt=os2v2 -5r -omlinear -s -wx -ze -zl -zq -zdp -zff -zgf -mf -zp1 -j -nt=CODE32 -i=os2 -i=wlan -i=rtw -fo=obj\%%f.obj rtw\%%f.c
for %%f in (r88_io r88_hal r88_phy r88_trx r88_sta r88_tbl) do wcc386 -bt=os2v2 -5r -omlinear -s -wx -ze -zl -zq -zdp -zff -zgf -mf -zp1 -j -nt=CODE32 -i=os2 -i=wlan -i=rtw88 -fo=obj\%%f.obj rtw88\%%f.c
wlink @rtl8821.lnk
