# Building

Open Watcom C 2.0 (`wcc386`, `wasm`, `wlink`). Nothing from the IBM DDK and no NASM required.

## Linux (cross build)

```sh
source /usr/bin/watcom/owsetenv.sh    # or set WATCOM and PATH=$WATCOM/binl64:$WATCOM/binl:$PATH
export INCLUDE=
make -C src
```

The output is a single unified mixed 16/32-bit LX `PHYSDEVICE` driver: `src/RTL8821.OS2` (with its link map `src/RTL8821.map`), containing both the RTL8821AE (`src/rtw/`) and RTL8821CE (`src/rtw88/`) back ends. Objects go to `src/obj/`. `make -C src clean` removes `obj/` and the outputs.

## OS/2 / ArcaOS

Open Watcom `binp` on the `PATH`, `WATCOM` set, `INCLUDE` empty; in `src` run `build.cmd`.

## Flags and rules

* C (`wcc386`): `-bt=os2v2 -5r -omlinear -s -wx -ze -zl -zq -zdp -zff -zgf -mf -zp1 -j -nt=CODE32`
* ASM (`wasm`): `-5p -bt=os2 -zq -i=os2`
* Link (`wlink @rtl8821.lnk`): `system os2v2 physdevice`, `option ... int,tog,dosseg,eliminate,nodefaultlibs,alignment=16`.
* **4-object LX layout** (modeled on `uniaud32`, MultiMac, and `psmedley/iwlwifi` `exp/mixed-16-32`):
  * Object 1 (`DATA16`, 16-bit shared): `RTWHLP$` -> `WRND32$` device headers at offset 0, NDIS 2.0.1 tables, INIT buffers.
  * Object 2 (`CODE16`, 16-bit): strategy/INIT/IRQ/context-hook/NDIS 16-bit stubs and `DevHlp` trampoline.
  * Object 3 (`CGROUP`, 32-bit flat `CODE32`): permanently locked with `KernVMLock` during INIT (~71 KB for both back ends).
  * Object 4 (`DGROUP`, 32-bit flat `DATA`/`CONST`/`BSS`): permanently locked with `KernVMLock` during INIT (~83 KB including both chips' register tables, 16 KB status buffer, and 9 KB ioctl bounce buffer).
* `startup16.obj` MUST be linked first (`RTWHLP$` header at `DATA16:0000`), `end16.obj` MUST be linked last (resident-end and `KernVMLock` end markers).
* No C runtime (`-zl`, `nodefaultlibs`). All KEE32 ordinals and Ring-3 INIT `DOSCALLS` ordinals are imported directly in `src/rtl8821.lnk`.
* In 32-bit flat mode `FAR` expands to empty; 16:16 selector:offset pointers inside OS/2 request packets and NDIS wire structures are typed explicitly as `FARPTR16` (`ULONG`).

## Generated tables

RTL8821CE: `src/rtw88/r88_tbl.c` is written by `tools/gen_tbl88.py` from Linux rtw88's `rtw8821c_table.c`:

```sh
python3 tools/gen_tbl88.py <linux>/drivers/net/wireless/realtek/rtw88/rtw8821c_table.c src/rtw88/r88_tbl.c
```

RTL8821AE: `src/rtw/rtw_tbl.c` is written by `tools/gen_tbl.py` from the Realtek vendor tables (`hal/phydm/rtl8821a/halhwimg8821a_mac.c`, `_bb.c`, `_rf.c` of morrownr/8821au-20210708), evaluated for a PCIe interface:

```sh
python3 tools/gen_tbl.py <8821au-20210708>/hal/phydm/rtl8821a src/rtw/rtw_tbl.c pcie
```

## Host tests

`sh tests/llc/run.sh` and `sh tests/ba_reorder/run.sh` (gcc) test the Ethernet <-> 802.11 conversion and the Block Ack reorder buffer of `src/wlan/sta.c`.
